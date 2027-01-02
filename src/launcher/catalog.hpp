#pragma once
#include <QDir>
#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QVariantList>
namespace library { struct Entry; struct Removed; }

class Catalog final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList games READ games NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
public:
    explicit Catalog(const QString& root);
    ~Catalog() override;
    QVariantList games() const { return results; }
    QString status() const { return message; }
    Q_INVOKABLE bool has3dsPreview() const;
    Q_INVOKABLE QVariantList themesList() const;
    Q_INVOKABLE int themeIndex() const;
    Q_INVOKABLE bool saveTheme(int index);
    Q_INVOKABLE int sortOrder() const { return order; }
    Q_INVOKABLE void setSortOrder(int value);
    Q_INVOKABLE void filter(QString text, QString platform, int section, QString collection = {});
    Q_INVOKABLE QVariantList collections() const;
    Q_INVOKABLE QVariantList collectionGames(const QString& name) const;
    Q_INVOKABLE QString editCollection(QString action, QString name, QString value);
    Q_INVOKABLE bool rebuild();
    Q_INVOKABLE QVariantMap history(const QString& id) const;
    bool addImported(const library::Entry& entry);
    bool addRestored(const library::Removed& item);
    bool forgetRemoved(const QString& id);
    Q_INVOKABLE void favourite(const QString& id);
    QString path(const QString& id) const { return paths.value(id); }
    QString contentHash(const QString& id) const { return hashes.value(id); }
    QStringList matchingGames(const QString& hash) const;
    QString duplicate(const QString& title, const QString& hash, const QString& ignore = {}) const;
signals:
    void changed();
    void themeSaved(int index);
private:
    QDir root;
    QHash<QString,QString> paths, hashes, icons, dataPaths;
    QSqlDatabase db;
    QString queryText, system, message;
    QJsonObject groups;
    QString selectedGroup;
    int section = 0;
    int order = 0;
    QVariantList results;
    bool indexGame(const QString& id, const QString& title, const QString& file,
                   const QString& cover, const QString& icon, const QString& data,
                   const QString& hash, const QFileInfo& origin);
    void refresh();
    bool scan();
};
