#pragma once
#include "catalog.hpp"
#include "library.hpp"
#include <QApplication>
#include <QCloseEvent>
#include <QMenu>
#include <QActionGroup>
#include <QSaveFile>
#include "../shared/controller.hpp"
#include <QQuickItem>
#include <QMouseEvent>
#include <QMessageBox>
#include <QProcess>
#include <QQuickView>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUuid>
#include <qt_windows.h>
#include <list>

class LibraryView : public QQuickView {
    QPointF lastPointer = {-1,-1};
public:
    DWORD pending3ds{};
    void handoff(DWORD pid) {
        pending3ds=pid;
        rootObject()->setEnabled(!pid);
        if (!pid && isVisible()) rootObject()->forceActiveFocus();
    }
    bool event(QEvent* event) override {
        if (event->type() == QEvent::MouseMove) {
            auto position = static_cast<QMouseEvent*>(event)->globalPosition();
            if (lastPointer != position && rootObject()) {
                rootObject()->setProperty("controller",false);
                const QVariant point = static_cast<QMouseEvent*>(event)->position();
                QMetaObject::invokeMethod(rootObject(),"selectUnderPointer",Q_ARG(QVariant,point));
            }
            lastPointer = position;
        }
        return QQuickView::event(event);
    }
    void closeEvent(QCloseEvent* event) override {
        QQuickView::closeEvent(event);
        if (event->isAccepted()) QCoreApplication::quit();
    }
    void showEvent(QShowEvent* event) override {
        QQuickView::showEvent(event);
        // Reassert the window icon when Windows recreates its taskbar entry.
        setIcon(QGuiApplication::windowIcon());
    }
    void restore() {
        if (windowState() == Qt::WindowMinimized) showNormal();
        else show();
        raise();
        if (!SetForegroundWindow(reinterpret_cast<HWND>(winId()))) requestActivate();
    }
    bool nativeEvent(const QByteArray& type, void* data, qintptr* result) override {
        auto msg=static_cast<MSG*>(data);
        if (msg->message==WM_APP+72 && pending3ds) {
            const auto player=reinterpret_cast<HWND>(msg->lParam);
            DWORD pid{};
            GetWindowThreadProcessId(player,&pid);
            // Only transfer focus from this library to its own pending player.
            if (pid==pending3ds && IsWindowVisible(player) && GetForegroundWindow()==msg->hwnd)
                SetForegroundWindow(player);
            *result=0;
            return true;
        }
        if (static_cast<MSG*>(data)->message == WM_APP + 71) {
            restore();
            *result = 0;
            return true;
        }
        return QQuickView::nativeEvent(type, data, result);
    }
};

class Sessions : public QObject {
    Q_OBJECT
    struct Game {
        HANDLE process, ready;
        bool threeDS;
        ~Game() {
            if (process) CloseHandle(process);
            if (ready) CloseHandle(ready);
        }
        Game(HANDLE p, HANDLE r, bool ds) : process(p), ready(r), threeDS(ds) {}
        Game(const Game&) = delete;
    };
    std::list<Game> games;
    Catalog& catalog;
    LibraryView& view;
    QSettings settings;
    QMenu menu;
    QSystemTrayIcon tray;
    QTimer timer;
    const bool testing;

    void option(QString label, QString key) {
        auto item = menu.addAction(label);
        item->setCheckable(true);
        item->setChecked(settings.value(key,true).toBool());
        connect(item,&QAction::toggled,this,[this,key](bool checked) {
            settings.setValue(key,checked);
            settings.sync();
        });
    }
    bool hideOnPlay() const {
        return (testing || (tray.isVisible() && QSystemTrayIcon::isSystemTrayAvailable())) &&
               settings.value("hideOnPlay",true).toBool();
    }
    void checkGames() {
        bool crashed = false;
        for (auto it = games.begin(); it != games.end();) {
            if (WaitForSingleObject(it->process,0) == WAIT_TIMEOUT) {
                if (it->ready && WaitForSingleObject(it->ready,0) == WAIT_OBJECT_0) {
                    CloseHandle(it->ready);
                    it->ready = nullptr;
                    if (hideOnPlay()) view.hide();
                    if (it->threeDS && view.pending3ds==GetProcessId(it->process)) view.handoff(0);
                }
                ++it;
                continue;
            }
            DWORD code = 0;
            // Player displays its own error dialog for handled errors (exit 1).
            if (!GetExitCodeProcess(it->process,&code) || code > 1) crashed = true;
            if (it->threeDS && view.pending3ds==GetProcessId(it->process)) view.handoff(0);
            it = games.erase(it);
        }
        if (games.empty()) {
            timer.stop();
            catalog.rebuild();
            if (!view.isVisible() && settings.value("restoreOnExit",true).toBool()) view.restore();
        }
        if (crashed) {
            view.restore();
            if (testing) { qWarning("Player process failed"); return; }
            QMessageBox::warning(nullptr,"ROMGarden","The Player closed unexpectedly. Unsaved progress may be lost.");
        }
    }
public:
    controls::Layout layout = controls::Layout::Auto;
    Q_SIGNAL void layoutChanged();
    Sessions(Catalog& c, LibraryView& v, const QDir& root, bool smoke)
        : catalog(c), view(v), settings(root.filePath("Config/library.ini"),QSettings::IniFormat), testing(smoke) {
        connect(&timer,&QTimer::timeout,this,&Sessions::checkGames);
        menu.addAction("Show library",&view,&LibraryView::restore);
        const QString path = root.filePath("Config/controller.txt");
        layout = controls::preference(path.toStdWString());
        auto layouts = menu.addMenu("Controller layout");
        auto group = new QActionGroup(layouts);
        for (int i = 0; i < int(std::size(controls::names)); ++i) {
            auto item = layouts->addAction(QString::fromLatin1(controls::names[i]));
            group->addAction(item);
            item->setCheckable(true);
            item->setChecked(int(layout) == i);
            connect(item,&QAction::triggered,this,[this,path,i,group] {
                QSaveFile out(path);
                const QByteArray data(controls::names[i]);
                if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() || !out.commit()) {
                    group->actions().at(int(layout))->setChecked(true);
                    QMessageBox::warning(nullptr,"ROMGarden","Cannot save controller layout.");
                    return;
                }
                layout = controls::Layout(i);
                emit layoutChanged();
            });
        }
        menu.addSeparator();
        option("Hide library when playing","hideOnPlay");
        option("Restore after last game","restoreOnExit");
        menu.addSeparator();
        menu.addAction("Exit library",qApp,&QApplication::quit);
        if (smoke || !QSystemTrayIcon::isSystemTrayAvailable()) return;
        tray.setContextMenu(&menu);
        tray.setToolTip("ROMGarden");
        tray.setIcon(qApp->windowIcon());
        connect(&tray,&QSystemTrayIcon::activated,this,[this](auto reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                view.restore();
        });
        tray.show();
    }
    Q_INVOKABLE void play(const QString& id, bool controller = false) {
        if (!view.isVisible() || view.pending3ds) return;
        const auto file = catalog.path(id);
        if (!QFileInfo(file).isFile()) {
            QMessageBox::warning(nullptr,"ROMGarden","ROM unavailable. Refresh the library and check the game files.");
            return;
        }
        const QDir root(QCoreApplication::applicationDirPath());
        const bool threeDS = library::is3ds(file);
        if (threeDS && !library::has3dsPreview()) {
            QMessageBox::warning(nullptr,"ROMGarden","Open this game in the separate 3DS preview build.");
            return;
        }
        auto key = "Local\\ROMGarden.Ready." + QUuid::createUuid().toString(QUuid::WithoutBraces);
        HANDLE ready = CreateEventW(nullptr,TRUE,FALSE,key.toStdWString().c_str());
        if (!ready) {
            QMessageBox::warning(nullptr,"ROMGarden","Unable to monitor Player startup.");
            return;
        }
        QProcess player;
        player.setProgram(root.filePath(threeDS ? "ROMGarden.3DS.exe" : "ROMGarden.Player.exe"));
        player.setWorkingDirectory(root.absolutePath());
        QStringList args{QFileInfo(file).absoluteFilePath()};
        if (testing) args << "--smoke";
        player.setArguments(args);
        auto env = QProcessEnvironment::systemEnvironment();
        if (testing) {
            env.insert("SDL_AUDIODRIVER","dummy");
            if (threeDS && qApp->arguments().contains("--check-focus"))
                env.insert("ROMGARDEN_CHECK_FOCUS","1");
            else env.insert("SDL_VIDEODRIVER","dummy");
        }
        if (threeDS) {
            env.insert("ROMGARDEN_3DS_PAD",controller ? "1" : "0");
            env.insert("ROMGARDEN_LIBRARY_HWND",QString::number(qulonglong(view.winId())));
        }
        env.insert("ROMGARDEN_READY",key);
        env.insert("ROMGARDEN_LIBRARY_PID",QString::number(QCoreApplication::applicationPid()));
        player.setProcessEnvironment(env);
        qint64 pid = 0;
        // Detached ownership keeps games alive when the library exits.
        if (!player.startDetached(&pid)) {
            CloseHandle(ready);
            QMessageBox::warning(nullptr,"ROMGarden","Cannot start " + QFileInfo(player.program()).fileName() + ". Check the portable installation.");
            return;
        }
        HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,FALSE,DWORD(pid));
        if (!process) {
            CloseHandle(ready);
            QMessageBox::warning(nullptr,"ROMGarden","Could not track the Player. Check whether the game opened.");
            return;
        }
        // Hiding the foreground window before the player exists gives Windows
        // permission to activate an unrelated application. Freeze input instead.
        if (threeDS) {
            AllowSetForegroundWindow(DWORD(pid));
            view.handoff(DWORD(pid));
        }
        games.emplace_back(process,ready,threeDS);
        timer.start(testing ? 10 : 200);
    }
};
