#include "catalog.hpp"
#include "instance.hpp"
#include "sessions.hpp"
#include <QElapsedTimer>
#include "actions.hpp"
#include "library.hpp"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QApplication>
#include <QInputDialog>
#include <QPainter>
#include <QQmlContext>
#include <QQuickView>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QTimer>
#include <QKeyEvent>
#include <SDL3/SDL.h>
#include <memory>
#include "../shared/controller.hpp"

class Controller {
    SDL_Gamepad* pad = nullptr;
    controls::CentreButtons centre;
    bool held = true;
    int direction = 0;
    Uint64 repeatAt = 0;
    bool exitBlocked = true;
    Uint64 exitStart = 0;
public:
    void reset(QQuickView& view) {
        centre = {};
        held = exitBlocked = true;
        direction = 0;
        if (exitStart) view.rootObject()->setProperty("exitProgress",0.0);
        exitStart = 0;
    }
    controls::Layout layout = controls::Layout::Auto;
    Controller() {
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        SDL_Init(SDL_INIT_GAMEPAD);
    }
    ~Controller() { SDL_CloseGamepad(pad); SDL_Quit(); }
    void release(QQuickView& view) {
        if (pad) SDL_CloseGamepad(pad);
        pad=nullptr;
        reset(view);
    }
    void poll(QQuickView& view) {
        if (!view.isVisible() || !view.isActive()) { release(view); return; }
        SDL_PumpEvents();
        SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
        SDL_UpdateGamepads();
        if (pad && !SDL_GamepadConnected(pad)) {
            SDL_CloseGamepad(pad);
            pad = nullptr;
            reset(view);
        }
        if (!pad) {
            int count = 0;
            auto ids = SDL_GetGamepads(&count);
            if (count) pad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
        if (!pad || !view.isVisible() || !view.isActive()) { reset(view); return; }
        dispatch(view, pad, SDL_GetTicks(), layout);
    }
    void dispatch(QQuickView& view, SDL_Gamepad* device, Uint64 now = SDL_GetTicks(),
                  controls::Layout preference = controls::Layout::Auto) {
        auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(device,b); };
        constexpr Uint64 duration = 2000;
        const auto family = controls::detect(SDL_GetGamepadType(device), preference);
        const bool touch = SDL_GamepadHasButton(device, SDL_GAMEPAD_BUTTON_TOUCHPAD);
        view.rootObject()->setProperty("hasTouchpad",touch);
        view.rootObject()->setProperty("padLayout",QString::fromLatin1(controls::names[int(family)]));
        if (!touch) centre.update(down(SDL_GAMEPAD_BUTTON_BACK), down(SDL_GAMEPAD_BUTTON_START), now);
        if (touch ? down(SDL_GAMEPAD_BUTTON_TOUCHPAD) : centre.paired) {
            held = true;
            direction = 0;
            if (exitBlocked) return;
            if (!exitStart) {
                exitStart = now;
                view.rootObject()->setProperty("controller",true);
            }
            const auto elapsed = now - exitStart;
            if (elapsed >= duration) {
                exitBlocked = true;
                view.close();
            } else {
                view.rootObject()->setProperty("exitProgress",double(elapsed)/duration);
            }
            return;
        }
        exitBlocked = false;
        if (exitStart) view.rootObject()->setProperty("exitProgress",0.0);
        exitStart = 0;
        int x = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTX);
        int y = SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFTY);
        int key = 0;
        if (SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > (held ? 8000 : 16000)) key = Qt::Key_I;
        else if (SDL_GetGamepadAxis(device, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > (held ? 8000 : 16000)) key = Qt::Key_T;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -20000) key = Qt::Key_Left;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 20000) key = Qt::Key_Right;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -20000) key = Qt::Key_Up;
        else if (down(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 20000) key = Qt::Key_Down;
        else if (down(controls::confirm(family))) key = Qt::Key_Return;
        else if (down(controls::cancel(family))) key = Qt::Key_Escape;
        else if (down(SDL_GAMEPAD_BUTTON_WEST)) key = Qt::Key_P;
        else if (down(SDL_GAMEPAD_BUTTON_NORTH)) key = Qt::Key_V;
        else if (down(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) key = Qt::Key_Q;
        else if (down(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) key = Qt::Key_E;
        else if (touch ? down(SDL_GAMEPAD_BUTTON_BACK) : (centre.single & centre.Back)) key = Qt::Key_F;
        else if (down(SDL_GAMEPAD_BUTTON_LEFT_STICK)) key = Qt::Key_B;
        else if (down(SDL_GAMEPAD_BUTTON_RIGHT_STICK)) key = Qt::Key_S;
        else if (touch ? down(SDL_GAMEPAD_BUTTON_START) : (centre.single & centre.Start)) key = Qt::Key_F5;
        const bool arrow = key == Qt::Key_Left || key == Qt::Key_Right ||
                           key == Qt::Key_Up || key == Qt::Key_Down;
        // Allow a stick to change direction without crossing its dead zone.
        // Never repeat action buttons or accept input held across focus changes.
        const bool repeat = arrow && direction == key && now >= repeatAt;
        if (key && (!held || (arrow && direction && direction != key) || repeat)) {
            direction = arrow ? key : 0;
            repeatAt = now + (repeat ? 115 : 400);
            view.rootObject()->forceActiveFocus();
            view.rootObject()->setProperty("controller", true);
            QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier);
            QCoreApplication::sendEvent(&view, &press);
        }
        if (!arrow) direction = 0;
        held = key != 0 && (touch || !centre.single || down(SDL_GAMEPAD_BUTTON_START) || down(SDL_GAMEPAD_BUTTON_BACK));
    }
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(":/assets/library.ico"));
    bool smoke = app.arguments().contains("--smoke");
    LibraryInstance instance;
    if (!smoke) {
        auto result = instance.acquire(app.applicationDirPath());
        if (result == LibraryInstance::Activated) return 0;
        if (result == LibraryInstance::Failed) return 7;
    }
    std::unique_ptr<QTemporaryDir> temp;
    if (smoke) {
        temp = std::make_unique<QTemporaryDir>();
        if (!temp->isValid()) return 2;
        // Exercise the packaged Player probe and a managed entry without using personal data.
        try {
            QTemporaryDir source;
            if (!source.isValid()) return 2;
            QFile file(source.filePath("Cloud Orchard.gba"));
            QByteArray bytes(32768,0);
            bytes.replace(0,4,QByteArray::fromHex("2e0000ea"));
            bytes[0xb2] = char(0x96);
            bytes.replace(192,4,QByteArray::fromHex("feffffea"));
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) return 3;
            file.close();
            auto rom = library::inspect(file.fileName());
            auto cover = source.filePath("cover.png");
            auto icon = source.filePath("icon.png");
            QImage image(128,160,QImage::Format_RGB32);
            image.fill(QColor("#062a29"));
            QPainter painter(&image);
            // Exercise portrait cover fitting with the bundled greenhouse artwork.
            const QImage garden(":/garden.png");
            if (garden.isNull()) return 3;
            painter.drawImage(image.rect(),garden,QRect(803,36,360,450));
            painter.end();
            if (!image.save(cover) || !app.windowIcon().pixmap(64).save(icon)) return 3;
            auto entry = library::importRom(QDir(temp->path()),rom,"Cloud Orchard",cover,false);
            library::changeArt(entry,"icon",icon);
            QDir profile(entry.dataPath()+"/Profiles/2");
            QFile metadata(profile.filePath("profile.json"));
            if (!profile.mkpath(".") || !metadata.open(QIODevice::WriteOnly)) return 3;
            QJsonArray rows;
            for (int i = 1; i <= 10; ++i)
                rows.append(QJsonObject{{"at",1767200000000LL + 86400000LL*i},{"ms",180000*i}});
            QJsonObject stats{{"id",2},{"name","Challenge run"},{"rom",QDir(entry.dataPath()).dirName()},
                              {"sessions",rows},{"sessionCount",10},{"playedMs",9900000},{"longestMs",1800000}};
            if (metadata.write(QJsonDocument(stats).toJson()) < 0) return 3;
        } catch (const std::exception& error) {
            qWarning("%s",error.what());
            return 8;
        }
        for (auto name : {"Lunar Post.gb", "Starlight Trail.gbc", "Wildflower.gba"}) {
            QFile file(temp->filePath(name));
            if (!file.open(QIODevice::WriteOnly)) return 3;
        }
    }
    Catalog catalog(smoke ? temp->path() : app.applicationDirPath());
    // Qt widget prompts (rename, confirmation, import progress) share the
    // saved palette. Native file dialogs retain the operating system style.
    auto styleDialogs = [&](int index) {
        const auto colors = catalog.themesList().at(index).toMap();
        app.setStyleSheet(QStringLiteral(R"css(
            QDialog { background: %1; color: %2; }
            QDialog QLabel { color: %2; font: 10pt "Segoe UI"; }
            QDialog QPushButton { background: %3; color: %2; border: 1px solid %4;
                padding: 7px 14px; border-radius: 6px; min-width: 66px; }
            QDialog QPushButton:hover, QDialog QPushButton:focus, QDialog QPushButton:default {
                background: %5; border-color: %6; color: %6; }
            QDialog QLineEdit, QDialog QComboBox, QDialog QAbstractItemView {
                background: %3; color: %2; border: 1px solid %4; border-radius: 5px; padding: 5px;
                selection-background-color: %5; selection-color: %6; }
            QDialog QLineEdit:focus, QDialog QComboBox:focus { border-color: %6; }
            QDialog QProgressBar { border: none; background: %3; max-height: 8px; }
            QDialog QProgressBar::chunk { background: %6; }
        )css").arg(colors["background"].toString(),colors["text"].toString(),colors["panel"].toString(),
                   colors["edge"].toString(),colors["selection"].toString(),colors["accent"].toString()));
    };
    styleDialogs(catalog.themeIndex());
    QObject::connect(&catalog,&Catalog::themeSaved,&app,styleDialogs);
    Actions actions(catalog, smoke ? temp->path() : app.applicationDirPath());
    LibraryView view;
    Sessions sessions(catalog,view,smoke ? temp->path() : app.applicationDirPath(),smoke);
    view.rootContext()->setContextProperty("sessions", &sessions);
    view.rootContext()->setContextProperty("actions", &actions);
    view.rootContext()->setContextProperty("catalog", &catalog);
    view.setIcon(app.windowIcon());
    view.setTitle("ROMGarden");
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setMinimumSize({860,540});
    view.setSource(QUrl("qrc:/Main.qml"));
    if (view.status() != QQuickView::Ready) return 4;
    view.resize(1100,710);
    view.show();
    if (!smoke && !instance.publish(reinterpret_cast<HWND>(view.winId()))) return 7;
    Controller controller;
    controller.layout = sessions.layout;
    QObject::connect(&sessions, &Sessions::layoutChanged, [&] {
        controller.layout = sessions.layout;
        controller.reset(view);
    });
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] { if (view.pendingPlayer) controller.release(view); else controller.poll(view); });
    if (!smoke) {
        poll.start(30);
        QObject::connect(&view,&QWindow::activeChanged,[&] { controller.release(view); });
        QObject::connect(&view,&QWindow::visibleChanged,[&](bool visible) {
            if (visible) poll.start(30);
            else { poll.stop(); controller.release(view); }
        });
    }
    if (smoke) QTimer::singleShot(700, [&] {
        auto image = view.grabWindow();
        const bool preview = app.arguments().contains("--preview");
        if (preview) image.save("library.png");
        auto previewHover = [&](const char* path) {
            if (!preview) return;
            auto grid = view.rootObject()->findChild<QQuickItem*>("libraryGrid");
            auto card = grid ? grid->property("currentItem").value<QQuickItem*>() : nullptr;
            auto star = card ? card->findChild<QQuickItem*>("favouriteButton") : nullptr;
            if (star) {
                auto point = star->mapToScene(star->boundingRect().center());
                QMouseEvent move(QEvent::MouseMove, point, view.mapToGlobal(point.toPoint()),
                                 Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(&view, &move);
                // Let newly created QML canvases paint after the model changes.
                QEventLoop frame;
                QTimer::singleShot(100, &frame, &QEventLoop::quit);
                frame.exec();
                view.grabWindow().save(path);
            }
        };
        previewHover("hover.png");
        auto key = [&](int code) {
            QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier);
            QCoreApplication::sendEvent(&view, &press);
        };
        bool ok = !image.isNull() && catalog.games().size() == 4;
        if (app.arguments().contains("--library-3ds")) {
            // Use a disposable managed copy of the same idle ARM program as the standalone probe.
            try {
                QTemporaryDir source;
                if (!source.isValid() || !library::has3dsPreview()) { app.exit(20); return; }
                // Check the installer with a synthetic NCSD header in a separate library.
                QTemporaryDir sandbox;
                const QString titleId = "0004000000012300";
                const auto variant = source.filePath("Variant");
                const auto folder = variant+"/luma/titles/"+titleId;
                QByteArray image(512,0);
                image.replace(256,4,"NCSD");
                image.replace(264,8,QByteArray::fromHex("0023010000000400"));
                const auto file = source.filePath("Test.cci");
                auto put = [](QString path, QByteArray bytes) {
                    QFile f(path);
                    return f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size();
                };
                if (!sandbox.isValid() || !QDir().mkpath(folder+"/romfs/a/0") ||
                    !put(file,image) || !put(folder+"/romfs/a/0/1","original") ||
                    !put(folder+"/code.ips",QByteArray::fromHex("5041544348000001000141454f46"))) {
                    app.exit(31); return;
                }
                auto modified = library::inspectMod(file,variant);
                const auto installed = library::importRom(QDir(sandbox.path()),modified,"Modified",{},false);
                const auto modKey=installed.meta["variant"].toString();
                const auto installedPath = "M/"+modKey+"/Azahar/load/mods/"+titleId;
                if (modified.mod.files.size()!=2 || installed.meta["modTitleId"]!=titleId ||
                    !installed.dir.exists(installedPath+"/romfs/a/0/1") ||
                    !installed.dir.exists(installedPath+"/code.ips") ||
                    !put(folder+"/romfs/a/0/1","changed")) { app.exit(32); return; }
                const auto modData=installed.dataPath();
                library::selectVariant(installed,"base");
                auto original=library::load(installed.dir);
                if (original.dataPath()==modData || original.romPath()!=installed.romPath() ||
                    original.meta.contains("modTitleId")) { app.exit(36); return; }
                library::selectVariant(original,modKey);
                auto enabled=library::load(installed.dir);
                if (enabled.dataPath()!=modData || !QDir().mkpath(modData) ||
                    !put(modData+"/progress","saved")) { app.exit(37); return; }
                library::selectVariant(enabled,"base",true);
                auto archived=library::load(installed.dir);
                if (!archived.meta["variants"].toObject()[modKey].toObject()["removed"].toBool())
                    { app.exit(38); return; }
                library::selectVariant(archived,modKey);
                if (!put(folder+"/romfs/a/0/1","original")) { app.exit(39); return; }
                library::attachMod(library::load(installed.dir),modified,"Second mod");
                auto second=library::load(installed.dir);
                if (second.dataPath()==modData || second.romPath()!=installed.romPath()) { app.exit(40); return; }
                library::selectVariant(second,modKey);
                if (!QFileInfo::exists(library::load(installed.dir).dataPath()+"/progress") ||
                    !put(folder+"/romfs/a/0/1","changed")) { app.exit(41); return; }
                Catalog testCatalog(sandbox.path());
                Actions testActions(testCatalog,sandbox.path());
                const auto cardId="game:"+installed.meta["id"].toString();
                if (!testCatalog.rebuild() || testActions.modChoices(cardId).size()!=4 ||
                    !testActions.run("switch:base",cardId,{}) || testCatalog.games().size()!=1 ||
                    !testActions.run("switch:"+modKey,cardId,{}) ||
                    testCatalog.games().first().toMap()["title"]!="Modified") { app.exit(42); return; }
                try {
                    library::importRom(QDir(sandbox.path()),modified,"Changed",{},false);
                    app.exit(33); return;
                } catch (const std::runtime_error&) {}
                if (QDir(sandbox.filePath("Library")).entryList(QDir::Dirs|QDir::Hidden|QDir::NoDotAndDotDot).size()!=1 ||
                    !put(file,image.replace(264,1,"X"))) { app.exit(34); return; }
                try {
                    library::inspectMod(file,variant);
                    app.exit(35); return;
                } catch (const std::runtime_error&) {}
                QFile fixture(source.filePath("Garden Test.3dsx"));
                constexpr uint32_t words[]{0x58534433,0x00080020,0,0,4,0,0,0,0,0,0,0,0,0,0xeafffffe};
                if (!fixture.open(QIODevice::WriteOnly) ||
                    fixture.write(reinterpret_cast<const char*>(words),sizeof(words)) != sizeof(words)) {
                    app.exit(21); return;
                }
                fixture.close();
                const auto rom = library::inspect(fixture.fileName());
                const auto game = library::importRom(QDir(temp->path()),rom,"Garden Test",{},false);
                const auto id = "game:" + game.meta["id"].toString();
                if (!rom.data.isEmpty() || !catalog.addImported(game) || !catalog.rebuild()) {
                    app.exit(22); return;
                }
                key(Qt::Key_P);
                key(Qt::Key_Up);
                key(Qt::Key_Return);
                QCoreApplication::processEvents();
                if (catalog.games().size() != 1 || catalog.games().first().toMap()["id"] != id ||
                    catalog.contentHash(id) != rom.sha) { app.exit(23); return; }
                for (int run = 1; run <= 2; ++run) {
                    if (app.arguments().contains("--check-focus")) {
                        view.setTitle("ROMGarden focus test - click this title bar");
                        QElapsedTimer limit;
                        limit.start();
                        while (!view.isActive() || GetForegroundWindow()!=reinterpret_cast<HWND>(view.winId())) {
                            if (limit.elapsed()>90000) { app.exit(29); return; }
                            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents,50);
                            Sleep(10);
                        }
                        view.setTitle("ROMGarden");
                        qInfo("Foreground library verified before launch %d",run);
                    }
                    const bool nativeFocus=app.arguments().contains("--check-focus");
                    if (!nativeFocus) {
                        key(Qt::Key_Return);
                        if (!view.rootObject()->property("details").toBool()) { app.exit(24); return; }
                        if (preview) view.grabWindow().save("3ds-menu.png");
                    }
                    QEventLoop wait;
                    bool hidden = false;
                    QObject::connect(&view,&QWindow::visibleChanged,&wait,[&](bool shown) {
                        if (!shown) hidden = true;
                        else if (hidden) wait.quit();
                    });
                    QTimer::singleShot(30000,&wait,&QEventLoop::quit);
                    if (nativeFocus) sessions.play(id,true);
                    else key(Qt::Key_Return);
                    if (!view.pendingPlayer || view.rootObject()->isEnabled()) { app.exit(31); return; }
                    // A second queued Play must be ignored before the first frame.
                    sessions.play(id,true);
                    wait.exec();
                    if (view.pendingPlayer || !hidden || !view.isVisible() || catalog.history(id)["count"].toInt() != run ||
                        !game.dir.exists("Azahar/nand")) {
                        app.exit(25); return;
                    }
                }
                ok &= actions.run("remove",id,{});
                int skipped = 0;
                const auto removed = library::scanRemoved(QDir(temp->path()),skipped);
                if (skipped || removed.size() != 1) { app.exit(26); return; }
                library::restoreRemoved(QDir(temp->path()),removed.first());
                ok &= catalog.rebuild() && game.dir.exists("Azahar/nand") && catalog.history(id)["count"].toInt() == 2 &&
                      library::inspect(fixture.fileName()).sha == rom.sha;
                app.exit(ok ? 0 : 27);
            } catch (const std::exception& error) {
                qWarning("%s",error.what());
                app.exit(28);
            }
            return;
        }
        auto themePanel = view.rootObject()->findChild<QQuickItem*>("themePanel");
        if (!themePanel) { app.exit(18); return; }
        key(Qt::Key_F1);
        key(Qt::Key_Right);
        ok &= themePanel->isVisible() && catalog.themeIndex() == 0 &&
              view.rootObject()->property("themeIndex").toInt() == 1;
        if (preview) view.grabWindow().save("themes.png");
        key(Qt::Key_Escape);
        ok &= !themePanel->isVisible() && view.rootObject()->property("themeIndex").toInt() == 0;
        for (int index : {1,2,0}) {
            key(Qt::Key_F1);
            key(Qt::Key_Right);
            key(Qt::Key_Return);
            ok &= !themePanel->isVisible() && catalog.themeIndex() == index;
            if (preview) {
                view.grabWindow().save(QString("theme-%1.png").arg(index));
                view.resize(1440,620);
                QCoreApplication::processEvents();
                view.grabWindow().save(QString("wide-%1.png").arg(index));
                view.resize(1100,710);
                QCoreApplication::processEvents();
            }
        }
        auto formattedTime = [&](int minutes) {
            QVariant result;
            QMetaObject::invokeMethod(view.rootObject(),"playTime",Q_RETURN_ARG(QVariant,result),
                                      Q_ARG(QVariant,QVariant(minutes)));
            return result.toString();
        };
        ok &= formattedTime(0) == "0m" && formattedTime(59) == "59m"
            && formattedTime(60) == "1h 0m" && formattedTime(62) == "1h 2m";
        auto libraryGrid = view.rootObject()->findChild<QQuickItem*>("libraryGrid");
        if (!libraryGrid) { app.exit(15); return; }
        auto movePointer = [&](QPointF pos) {
            QMouseEvent motion(QEvent::MouseMove,pos,view.mapToGlobal(pos.toPoint()),
                               Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(&view,&motion);
        };
        auto expectSelection = [&](int expected, const char* step) {
            const int actual = libraryGrid->property("currentIndex").toInt();
            if (actual != expected) {
                qWarning("%s: expected card %d, got %d",step,expected,actual);
                ok = false;
            }
        };
        const auto second = libraryGrid->mapToScene(QPointF(
            libraryGrid->property("cellWidth").toReal()+40,40));
        movePointer(second);
        expectSelection(1,"grid hover");
        view.rootObject()->setProperty("controller",true);
        key(Qt::Key_Left);
        movePointer(second);
        expectSelection(0,"stationary mouse");
        key(Qt::Key_V);
        QMetaObject::invokeMethod(libraryGrid,"forceLayout");
        movePointer(libraryGrid->mapToScene(QPointF(40,libraryGrid->property("cellHeight").toReal()+30)));
        expectSelection(1,"list hover");
        key(Qt::Key_Up);
        key(Qt::Key_V);
        QMetaObject::invokeMethod(libraryGrid,"forceLayout");
        // The artwork checks below target the alphabetically first fixture.
        key(Qt::Key_P);
        key(Qt::Key_Left);
        ok &= view.rootObject()->property("sorting").toBool();
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        ok &= catalog.sortOrder() == 1;
        key(Qt::Key_T);
        ok &= view.rootObject()->property("platformOpen").toBool();
        key(Qt::Key_Escape);
        for (int size : {16, 32, 256})
            ok &= app.windowIcon().availableSizes().contains(QSize(size, size));
        key(Qt::Key_I);
        ok &= view.rootObject()->property("importing").toBool();
        auto rows = view.rootObject()->findChild<QQuickItem*>("menuRows");
        if (!rows) { app.exit(10); return; }
        QMetaObject::invokeMethod(rows,"forceLayout");
        auto point = rows->mapToScene(QPointF(80,60));
        QMouseEvent hover(QEvent::MouseMove, point, view.mapToGlobal(point.toPoint()),
                          Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view,&hover);
        if (view.rootObject()->property("choice").toInt() != 1) {
            qWarning("Mouse did not select the second menu row");
            ok = false;
        }
        key(Qt::Key_Up);
        ok &= view.rootObject()->property("choice").toInt() == 0;
        view.rootObject()->setProperty("controller",true);
        QMouseEvent stationary(QEvent::MouseMove,point,view.mapToGlobal(point.toPoint()),
                               Qt::NoButton,Qt::NoButton,Qt::NoModifier);
        QCoreApplication::sendEvent(&view,&stationary);
        if (view.rootObject()->property("choice").toInt() != 0 || !view.rootObject()->property("controller").toBool()) {
            qWarning("Stationary pointer displaced controller navigation");
            ok = false;
        }
        auto moved = point + QPointF(24,0);
        QMouseEvent resumeHover(QEvent::MouseMove,moved,view.mapToGlobal(moved.toPoint()),
                                Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(&view,&resumeHover);
        if (view.rootObject()->property("choice").toInt() != 1) {
            qWarning("Mouse navigation did not resume");
            ok = false;
        }
        key(Qt::Key_Up);
        if (preview) view.grabWindow().save("import.png");
        key(Qt::Key_Escape);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("details").toBool();
        ok &= view.rootObject()->property("managed").toBool();
        if (preview) {
            view.grabWindow().save("managed.png");
            view.resize(view.minimumSize());
            QCoreApplication::processEvents();
            view.grabWindow().save("managed-small.png");
            view.resize(1100,710);
            QCoreApplication::processEvents();
            QInputDialog rename;
            rename.setLabelText("Game title");
            rename.setTextValue("Cloud Orchard");
            rename.adjustSize();
            rename.grab().save("rename-dialog.png");
        }
        key(Qt::Key_Escape);
        key(Qt::Key_C);
        key(Qt::Key_Return); // New collection
        QKeyEvent typeName(QEvent::KeyPress,Qt::Key_R,Qt::NoModifier,"RPG");
        QCoreApplication::sendEvent(&view,&typeName);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("section").toInt() == 2 && catalog.games().isEmpty();
        auto emptyLibrary = view.rootObject()->findChild<QQuickItem*>("libraryEmpty");
        ok &= emptyLibrary && emptyLibrary->isVisible();
        if (preview) view.grabWindow().save("empty-collection.png");
        key(Qt::Key_Up);
        auto searchFor = [&](const QString& text) {
            key(Qt::Key_Slash);
            QKeyEvent input(QEvent::KeyPress,Qt::Key_A,Qt::NoModifier,text);
            QCoreApplication::sendEvent(&view,&input);
            key(Qt::Key_Return);
        };
        key(Qt::Key_Return); // Add or remove games
        searchFor("lUnAr");
        key(Qt::Key_Return);
        ok &= catalog.games().size() == 1 && catalog.games().first().toMap()["title"] == "Lunar Post";
        if (preview) view.grabWindow().save("picker-search.png");
        key(Qt::Key_Return);
        ok &= catalog.games().isEmpty();
        searchFor("Cloud");
        key(Qt::Key_Return);
        ok &= catalog.games().size() == 1;
        if (preview) view.grabWindow().save("membership.png");
        key(Qt::Key_Return);
        ok &= catalog.games().isEmpty();
        key(Qt::Key_Return);
        key(Qt::Key_Escape);
        if (preview) {
            view.grabWindow().save("folder.png");
            view.resize(view.minimumSize());
            QCoreApplication::processEvents();
            view.grabWindow().save("folder-small.png");
            view.resize(1100,710);
            QCoreApplication::processEvents();
        }
        key(Qt::Key_Escape);
        if (preview) view.grabWindow().save("collections.png");
        key(Qt::Key_Return); // Open directly
        ok &= view.rootObject()->property("section").toInt() == 2 && catalog.games().size() == 1;
        key(Qt::Key_Up);
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        QKeyEvent renameGroup(QEvent::KeyPress,Qt::Key_A,Qt::NoModifier,"Adventure");
        QCoreApplication::sendEvent(&view,&renameGroup);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("collection").toString() == "Adventure";
        for (bool confirm : {false,true}) {
            key(Qt::Key_Up);
            key(Qt::Key_Left);
            key(Qt::Key_Return);
            if (confirm) key(Qt::Key_Down);
            key(Qt::Key_Return);
            ok &= catalog.collections().size() == (confirm ? 0 : 1);
        }
        ok &= catalog.games().size() == 4;
        key(Qt::Key_Return);
        key(Qt::Key_Down); // Play history follows Play.
        key(Qt::Key_Return);
        auto historyPanel = view.rootObject()->findChild<QQuickItem*>("historyPanel");
        ok &= historyPanel && historyPanel->isVisible();
        auto historyList = view.rootObject()->findChild<QQuickItem*>("historyList");
        ok &= historyList && historyList->property("count").toInt() == 10;
        if (preview) view.grabWindow().save("history.png");
        for (int i=0; i<9; ++i) key(Qt::Key_Down);
        ok &= historyList && historyList->property("currentIndex").toInt() == 9;
        key(Qt::Key_Escape);
        ok &= historyPanel && !historyPanel->isVisible() && view.rootObject()->property("details").toBool();
        for (int i=0; i<6; ++i) key(Qt::Key_Down);
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("artwork").toBool();
        // Let Qt position the new delegates before hit-testing the two tiles.
        const auto artworkFrame = view.grabWindow();
        if (preview) artworkFrame.save("artwork.png");
        auto panel = view.rootObject()->findChild<QQuickItem*>("artPanel");
        if (!panel) { app.exit(15); return; }
        for (int tile : {0,1}) {
            const auto pos = panel->mapToScene(QPointF(149+tile*262,200));
            for (auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
                QMouseEvent click(type,pos,view.mapToGlobal(pos.toPoint()),Qt::LeftButton,
                                  type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
                QCoreApplication::sendEvent(&view,&click);
            }
            auto other = panel->mapToScene(QPointF(tile ? 45 : 515,200));
            QMouseEvent crossTile(QEvent::MouseMove,other,view.mapToGlobal(other.toPoint()),
                                  Qt::NoButton,Qt::NoButton,Qt::NoModifier);
            QCoreApplication::sendEvent(&view,&crossTile);
            if (panel->property("stage").toInt() != 1 || panel->property("tile").toInt() != tile) {
                app.exit(18); return;
            }
            key(Qt::Key_Escape);
            key(tile ? Qt::Key_Right : Qt::Key_Left);
            key(Qt::Key_Return);
            if (panel->property("stage").toInt() != 1 || !panel->property("custom").toBool()) {
                app.exit(16); return;
            }
            if (preview) view.grabWindow().save(tile ? "icon-options.png" : "cover-options.png");
            key(Qt::Key_Down);
            key(Qt::Key_Return);
            if (panel->property("stage").toInt() != 2 || panel->property("option").toInt() != 0) {
                app.exit(17); return;
            }
            if (preview) view.grabWindow().save(tile ? "icon-reset.png" : "cover-reset.png");
            key(Qt::Key_Return); // Cancel
            ok &= panel->property("custom").toBool();
            key(Qt::Key_Down);
            key(Qt::Key_Return);
            key(Qt::Key_Down);
            key(Qt::Key_Return);
            const auto row = catalog.games().first().toMap();
            ok &= panel->property("stage").toInt() == 0 && row["cover"].toUrl().isEmpty()
                && row["icon"].toUrl().isEmpty() == bool(tile);
            if (preview) view.grabWindow().save(tile ? "defaults.png" : "default-cover.png");
        }
        key(Qt::Key_Escape);
        ok &= view.rootObject()->property("details").toBool() && !view.rootObject()->property("artwork").toBool();
        key(Qt::Key_Escape);
        key(Qt::Key_Return);
        key(Qt::Key_Up); // Close
        key(Qt::Key_Up); // Remove from library
        if (preview) view.grabWindow().save("remove-highlight.png");
        key(Qt::Key_Return);
        ok &= view.rootObject()->property("removing").toBool();
        if (preview) view.grabWindow().save("remove.png");
        key(Qt::Key_Return); // Cancel is the default.
        ok &= !view.rootObject()->property("details").toBool() && catalog.games().size() == 4;
        key(Qt::Key_Return);
        // Launch the generated managed game via the same menu used on desktop.
        QEventLoop session;
        bool hidden = false;
        auto visibility = QObject::connect(&view,&QWindow::visibleChanged,[&](bool shown) {
            if (!shown) hidden = true;
            else if (hidden) session.quit();
        });
        QTimer::singleShot(10000,&session,&QEventLoop::quit);
        key(Qt::Key_Return);
        session.exec();
        QObject::disconnect(visibility);
        if (!hidden || !view.isVisible()) { app.exit(9); return; }
        if (app.platformName() == "windows") {
            const HWND window = reinterpret_cast<HWND>(view.winId());
            if (!SendMessageW(window,WM_GETICON,ICON_BIG,0) ||
                !SendMessageW(window,WM_GETICON,ICON_SMALL,0)) {
                qWarning("Missing native library icon after restore");
                ok = false;
            }
        }
        key(Qt::Key_F);
        key(Qt::Key_E);
        ok &= catalog.games().size() == 1;
        searchFor("zzz");
        ok &= catalog.games().isEmpty();
        ok &= emptyLibrary && emptyLibrary->isVisible();
        if (preview) view.grabWindow().save("empty-search.png");
        searchFor("orchard");
        ok &= emptyLibrary && !emptyLibrary->isVisible();
        ok &= catalog.games().size() == 1;
        key(Qt::Key_V);
        ok &= view.rootObject()->property("list").toBool();
        key(Qt::Key_Escape);
        searchFor("trail");
        ok &= catalog.games().size() == 1;
        key(Qt::Key_Escape);
        previewHover("list-hover.png");
        key(Qt::Key_P);
        ok &= view.rootObject()->property("platformOpen").toBool();
        key(Qt::Key_Down);
        key(Qt::Key_Escape);
        ok &= catalog.games().size() == 4;
        key(Qt::Key_P);
        key(Qt::Key_Down);
        if (app.arguments().contains("--preview")) view.grabWindow().save("platform.png");
        key(Qt::Key_Return);
        ok &= !view.rootObject()->property("platformOpen").toBool();
        ok &= catalog.games().size() == 1 && catalog.games().first().toMap()["platform"] == "GB";
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        const bool touchFixture = preview || app.arguments().contains("--touchpad");
        desc.nbuttons = touchFixture ? SDL_GAMEPAD_BUTTON_COUNT : SDL_GAMEPAD_BUTTON_TOUCHPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        auto id = SDL_AttachVirtualJoystick(&desc);
        auto pad = SDL_OpenGamepad(id);
        if (!pad) { app.exit(6); return; }
        auto joystick = SDL_GetGamepadJoystick(pad);
        auto sample = [&] { SDL_UpdateGamepads(); controller.dispatch(view, pad); };
        ok &= SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD) == touchFixture;
        if (!touchFixture) {
            const auto now = SDL_GetTicks();
            controller.dispatch(view,pad,now,controls::Layout::Nintendo);
            ok &= view.rootObject()->property("nintendo").toBool();
            SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_EAST,true);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,now+1,controls::Layout::Nintendo);
            ok &= view.rootObject()->property("details").toBool();
            SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_EAST,false);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,now+2,controls::Layout::Xbox);
            ok &= view.rootObject()->property("padLayout").toString() == "Xbox";
            key(Qt::Key_Escape);
        }
        sample();
        auto groupsPanel = view.rootObject()->findChild<QQuickItem*>("collectionsPanel");
        if (!groupsPanel) { app.exit(17); return; }
        auto shoulderTap = [&](SDL_GamepadButton button) {
            SDL_SetJoystickVirtualButton(joystick, button, true);
            sample();
            SDL_SetJoystickVirtualButton(joystick, button, false);
            sample();
        };
        shoulderTap(SDL_GAMEPAD_BUTTON_DPAD_UP);
        ok &= view.rootObject()->property("settingsSelected").toBool();
        shoulderTap(SDL_GAMEPAD_BUTTON_SOUTH);
        ok &= themePanel->isVisible();
        shoulderTap(SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        ok &= view.rootObject()->property("themeIndex").toInt() == 2;
        if (preview) view.grabWindow().save("theme-controller.png");
        shoulderTap(SDL_GAMEPAD_BUTTON_EAST);
        ok &= !themePanel->isVisible() && view.rootObject()->property("themeIndex").toInt() == 0;
        for (int section : {0,1}) {
            shoulderTap(section ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
            ok &= groupsPanel->isVisible();
            key(Qt::Key_Escape);
            shoulderTap(section ? SDL_GAMEPAD_BUTTON_LEFT_SHOULDER : SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
            ok &= view.rootObject()->property("section").toInt() == 1-section;
        }
        for (auto axis : {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER}) {
            SDL_SetJoystickVirtualAxis(joystick,axis,32767);
            sample();
            if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
                ok &= view.rootObject()->property("importing").toBool();
                key(Qt::Key_Escape);
                sample();
                ok &= !view.rootObject()->property("importing").toBool();
            } else {
                ok &= view.rootObject()->property("platformOpen").toBool();
                ok &= view.rootObject()->property("sorting").toBool();
                sample();
                ok &= view.rootObject()->property("platformOpen").toBool();
                key(Qt::Key_Escape);
            }
            SDL_SetJoystickVirtualAxis(joystick,axis,-32768);
            sample();
            ok &= view.rootObject()->property("platform").toInt() == 1;
        }
        auto favourite = [&] { return catalog.games().value(0).toMap().value("starred").toBool(); };
        const bool before = favourite();
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, true);
        sample();
        ok &= (favourite() != before) == touchFixture;
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_BACK, false);
        sample();
        ok &= favourite() != before;
        sample();
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, true);
        sample();
        ok &= view.rootObject()->property("platformOpen").toBool();
        if (preview) view.grabWindow().save("controller.png");
        sample();
        ok &= view.rootObject()->property("platformOpen").toBool();
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, false);
        sample();
        auto move = [&](int axis, Uint64 time, int index) {
            SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTY,axis);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
            ok &= view.rootObject()->property("highlighted").toInt() == index;
        };
        move(30000,100,2);
        move(30000,499,2);
        move(30000,500,3);
        move(-30000,501,2);
        move(-30000,901,1);
        move(0,902,1);
        auto holdExit = [&](bool pressed, Uint64 time) {
            if (SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD))
                SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_TOUCHPAD,pressed);
            else {
                SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_BACK,pressed);
                SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_START,pressed);
            }
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
        };
        for (auto button : {SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_SOUTH}) {
            SDL_SetJoystickVirtualButton(joystick,button,true);
            sample();
            SDL_SetJoystickVirtualButton(joystick,button,false);
            sample();
        }
        ok &= !view.rootObject()->property("platformOpen").toBool();
        ok &= view.rootObject()->property("platform").toInt() == 0;
        if (preview) {
            QPointF refresh(view.width()-90,42);
            QMouseEvent move(QEvent::MouseMove, refresh, view.mapToGlobal(refresh.toPoint()),
                             Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(&view,&move);
            QEventLoop delay;
            QTimer::singleShot(450,&delay,&QEventLoop::quit);
            delay.exec();
            view.grabWindow().save("refresh.png");
        }
        auto progress = [&] { return view.rootObject()->property("exitProgress").toDouble(); };
        key(Qt::Key_F5);
        ok &= view.rootObject()->property("refreshText").toString().startsWith("Refreshing");
        QEventLoop refreshWait;
        QTimer::singleShot(200,&refreshWait,&QEventLoop::quit);
        refreshWait.exec();
        ok &= view.rootObject()->property("refreshText").toString() == "Refreshed";
        // Only the disposable smoke catalog is in scope here.
        key(Qt::Key_Return);
        key(Qt::Key_Up);
        key(Qt::Key_Up);
        key(Qt::Key_Return);
        if (!view.rootObject()->property("removing").toBool()) { app.exit(12); return; }
        key(Qt::Key_Down);
        key(Qt::Key_Return);
        ok &= catalog.games().size() == 3 && QDir(temp->path()).exists("Removed");
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_LEFT_STICK,true);
        sample();
        SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_LEFT_STICK,false);
        sample();
        auto bin = view.rootObject()->findChild<QQuickItem*>("recycleBin");
        if (!bin || !bin->isVisible()) { app.exit(13); return; }
        if (preview) {
            view.grabWindow().save("bin.png");
            view.rootObject()->setProperty("controller",false);
            view.grabWindow().save("bin-keyboard.png");
            view.rootObject()->setProperty("controller",true);
        }
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= bin->property("pending").toString() == "delete";
        if (preview) view.grabWindow().save("delete.png");
        view.rootObject()->setProperty("controller",false);
        QCoreApplication::processEvents();
        auto hoverBin = [&](int index) {
            // Repeater delegates belong to the visual tree.
            auto findAction = [&](auto&& self, QQuickItem* parent) -> QQuickItem* {
                if (parent->objectName()=="binAction"+QString::number(index)) return parent;
                for (auto child : parent->childItems())
                    if (auto found=self(self,child)) return found;
                return nullptr;
            };
            auto button = findAction(findAction,bin);
            if (!button) { qWarning("Missing bin action %d",index); return false; }
            auto center = button->mapToScene(button->boundingRect().center());
            movePointer(center);
            movePointer(center + QPointF(2,0));
            if (!button->property("selected").toBool()) {
                qWarning("Hover did not select bin action %d at %d,%d",index,int(center.x()),int(center.y()));
                return false;
            }
            return button->property("removal").toBool()==(index==1);
        };
        ok &= hoverBin(1) && hoverBin(0);
        bin->setProperty("actionIndex",0);
        key(Qt::Key_Return); // Cancel
        ok &= bin->property("pending").toString().isEmpty();
        key(Qt::Key_Return); // Restore
        ok &= catalog.games().size() == 4;
        key(Qt::Key_Escape);
        ok &= !bin->isVisible();
        // Exercise both irreversible paths only on the three temporary loose fixtures.
        for (auto name : {"Lunar Post.gb", "Starlight Trail.gbc", "Wildflower.gba"})
            ok &= actions.run("remove",QString("file:")+name,{});
        key(Qt::Key_B);
        auto binCount = [&] {
            return actions.recycleBin().value("rows").toList().size();
        };
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= binCount() == 2;
        key(Qt::Key_Right);
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= bin->property("pending").toString() == "empty";
        key(Qt::Key_Right);
        key(Qt::Key_Return);
        ok &= binCount() == 0 && catalog.games().size() == 1;
        key(Qt::Key_Escape);
        // Hold Down beyond one screen and insert a title before the selection.
        // Refresh must preserve the selected ID even when its index changes.
        auto addGame = [&](QString name) {
            QFile file(temp->filePath(name+".gb"));
            return file.open(QIODevice::WriteOnly | QIODevice::NewOnly);
        };
        for (int i=10; i<26; ++i) ok &= addGame("Test "+QString::number(i));
        catalog.rebuild();
        auto grid = view.rootObject()->findChild<QQuickItem*>("libraryGrid");
        if (!grid || !view.rootObject()->property("list").toBool()) { app.exit(14); return; }
        grid->setProperty("currentIndex",0);
        auto scroll = [&](bool down, Uint64 time) {
            SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_DPAD_DOWN,down);
            SDL_UpdateGamepads();
            controller.dispatch(view,pad,time);
        };
        scroll(true,100);
        for (int i=0;i<9;++i) scroll(true,500+i*120);
        scroll(false,1600);
        auto index = [&] { return grid->property("currentIndex").toInt(); };
        ok &= index() == 10;
        auto selected = catalog.games().value(index()).toMap()["id"].toString();
        ok &= addGame("Another");
        key(Qt::Key_F5);
        QTimer::singleShot(300,&refreshWait,&QEventLoop::quit);
        refreshWait.exec();
        ok &= index() == 11 && !selected.isEmpty() &&
              catalog.games().value(index()).toMap()["id"].toString() == selected &&
              grid->property("contentY").toDouble() > 0;
        if (preview) view.grabWindow().save("scrolled.png");
        auto rail = view.rootObject()->findChild<QQuickItem*>("libraryRail");
        if (rail && rail->isVisible()) {
            auto dragRail = [&](QEvent::Type type, qreal y) {
                const auto pos = rail->mapToScene(QPointF(rail->width()/2,y));
                QMouseEvent event(type,pos,view.mapToGlobal(pos.toPoint()),
                    type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                    type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
                QCoreApplication::sendEvent(&view,&event);
            };
            dragRail(QEvent::MouseButtonPress,rail->height()-2);
            const auto bottom = grid->property("contentY").toReal();
            dragRail(QEvent::MouseMove,2);
            dragRail(QEvent::MouseButtonRelease,2);
            ok &= bottom > 0 && grid->property("contentY").toReal() < bottom;
        } else {
            qWarning("Missing scroll bar for overflowing library");
            ok = false;
        }
        holdExit(true,10);
        holdExit(false,70);
        ok &= !view.rootObject()->property("importing").toBool();
        holdExit(true,100);
        holdExit(true,1100);
        ok &= progress() == 0.5 && view.isVisible();
        if (preview) view.grabWindow().save("exit.png");
        holdExit(false,1200);
        ok &= progress() == 0 && view.rootObject()->property("platform").toInt() == 0;
        holdExit(true,1300);
        controller.reset(view);
        holdExit(true,3500);
        ok &= progress() == 0 && view.isVisible();
        holdExit(false,3600);
        holdExit(true,3700);
        holdExit(true,5699);
        ok &= view.isVisible();
        holdExit(true,5700);
        if (view.isVisible()) { qWarning("Exit did not close the window"); ok = false; }
        SDL_CloseGamepad(pad);
        SDL_DetachVirtualJoystick(id);
        app.exit(ok ? 0 : 5);
    });
    return app.exec();
}
