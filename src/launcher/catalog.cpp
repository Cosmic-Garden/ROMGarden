#include "catalog.hpp"
#include "../shared/themes.hpp"
#include "library.hpp"
#include <QCryptographicHash>
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSqlQuery>
#include <QSqlError>
#include <QUrl>
#include <QUuid>
#include <algorithm>

namespace {
QString platform(const QFileInfo& file) {
    auto ext = file.suffix().toUpper();
    return ext == "GB" || ext == "GBC" || ext == "GBA" || ext == "NDS" ? ext : QString{};
}

QJsonDocument read(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 1024*1024) return {};
    return QJsonDocument::fromJson(file.readAll());
}

QString localFile(const QDir& dir, QString name) {
    if (name.isEmpty() || name.contains('/') || name.contains('\\') || name.contains(':')) return {};
    QFileInfo file(dir, name);
    if (!file.isFile() || file.isSymLink() || file.canonicalPath() != dir.canonicalPath()) return {};
    return file.absoluteFilePath();
}

struct PlayStats {
    qint64 total{}, count{}, longest{}, last{};
    QVariantList rows;
};

PlayStats playStats(const QString& data, bool details = false) {
    PlayStats stats;
    if (data.isEmpty()) return stats;
    for (int i = 1; i <= 9; ++i) {
        QString name = i == 1 ? "default" : QString::number(i);
        auto meta = read(data+"/Profiles/"+name+"/profile.json").object();
        auto ms = meta["playedMs"].toInteger();
        if (ms <= 0 || ms >= 10000000000000LL || meta["id"].toInt() != i ||
            meta["rom"].toString() != QFileInfo(data).fileName()) continue;
        stats.total += ms;
        const auto count = meta["sessionCount"].toInteger();
        const auto longest = meta["longestMs"].toInteger();
        const auto sessions = meta["sessions"].toArray();
        if (count < sessions.size() || count > ms || longest <= 0 || longest > ms ||
            sessions.isEmpty() || sessions.size() > 10) continue;
        stats.count += count;
        stats.longest = std::max(stats.longest,longest);
        auto label = QString("Profile %1").arg(i);
        const auto custom = meta["name"].toString().trimmed();
        if (!custom.isEmpty()) label += "  /  " + custom;
        for (auto value : sessions) {
            auto item = value.toObject();
            auto at = item["at"].toInteger();
            auto duration = item["ms"].toInteger();
            if (at <= 0 || at > 253402300799999LL || duration <= 0 || duration > longest) continue;
            stats.last = std::max(stats.last,at);
            if (details) stats.rows.append(QVariantMap{{"at",at},{"profile",label},{"ms",duration},
                {"date",QDateTime::fromMSecsSinceEpoch(at).toString("d MMM yyyy   HH:mm")}});
        }
    }
    return stats;
}

QString folded(const QString& text) {
    return text.normalized(QString::NormalizationForm_C).toCaseFolded();
}
}

Catalog::Catalog(const QString& path) : root(path),
    db(QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString())) {
    root.mkpath("Library");
    root.mkpath("Data");
    root.mkpath("Config");
    groups = read(root.filePath("Config/collections.json")).object();
    const int saved = read(root.filePath("Config/library.json")).object()["sort"].toInt();
    if (saved >= 0 && saved <= 2) order = saved;
    db.setDatabaseName(root.filePath("Data/library.db"));
    rebuild();
}

QVariantList Catalog::themesList() const {
    QVariantList result;
    auto hex = [](themes::Color c) {
        return QString("#%1").arg((c.r << 16) | (c.g << 8) | c.b,6,16,QChar('0'));
    };
    for (auto& p : themes::palettes)
        result.append(QVariantMap{{"name",QString::fromLatin1(p.name)},
            {"background",hex(p.background)},
            {"panel",hex(p.panel)},
            {"selection",hex(p.selection)},
            {"accent",hex(p.accent)},
            {"highlight",hex(p.highlight)},
            {"info",hex(p.info)},
            {"text",hex(p.text)},
            {"muted",hex(p.muted)},
            {"danger",hex(p.danger)},
            {"edge",hex(p.edge)}});
    return result;
}

int Catalog::themeIndex() const {
    return themes::load(root.filePath("Config").toStdWString());
}

bool Catalog::saveTheme(int index) {
    if (index < 0 || index >= int(themes::palettes.size())) return false;
    QSaveFile file(root.filePath("Config/theme.txt"));
    const QByteArray id(themes::palettes[index].id);
    if (!file.open(QIODevice::WriteOnly) || file.write(id) != id.size() || !file.commit()) return false;
    emit themeSaved(index);
    return true;
}

Catalog::~Catalog() {
    auto name = db.connectionName();
    db = {};
    QSqlDatabase::removeDatabase(name);
}

bool Catalog::scan() {
    QLockFile lock(db.databaseName() + ".lock");
    if (!lock.tryLock() || !db.open()) return false;
    QSqlQuery q(db);
    // Only this derived cache can be discarded. Never edit game manifests.
    if (!q.exec("PRAGMA quick_check") || !q.next() || q.value(0) != "ok") {
        // Never move a locked, read-only or transiently unavailable database.
        auto error = q.lastError().nativeErrorCode().toInt();
        if (error && error != 11 && error != 26) return false;
        q.finish();
        db.close();
        QFile file(db.databaseName());
        if (!file.rename(file.fileName() + "." + QUuid::createUuid().toString() + ".bad") || !db.open())
            return false;
    }
    q.finish();
    if (!db.transaction() || !q.exec("DROP TABLE IF EXISTS games") ||
        !q.exec("CREATE TABLE games(id TEXT PRIMARY KEY,title TEXT,search TEXT,platform TEXT,"
                "cover TEXT,played INTEGER,favourite INTEGER,source TEXT,available INTEGER,added INTEGER,minutes INTEGER)")) return false;

    QHash<QString,QString> files, keys, iconPaths, profilePaths;
    QSet<QString> stars, ids;
    auto prefs = read(root.filePath("Config/favourites.json"));
    for (auto id : prefs.array()) stars.insert(id.toString());
    int skipped = 0;
    if (!q.prepare("INSERT INTO games VALUES(?,?,?,?,?,?,?,?,?,?,?)")) return false;
    auto add = [&](QString id, QString title, QString type, QString art, qint64 played,
                   QString source, bool available, QDateTime added, QString data) {
        if (id.isEmpty() || ids.contains(id) || title.isEmpty() || type.isEmpty()) {
            ++skipped;
            return true;
        }
        ids.insert(id);
        q.bindValue(0,id);
        q.bindValue(1,title);
        q.bindValue(2,folded(title));
        q.bindValue(3,type);
        q.bindValue(4,art);
        profilePaths.insert(id,data);
        const auto stats = playStats(data);
        q.bindValue(5,stats.last ? stats.last : played);
        q.bindValue(6,int(stars.contains(id)));
        q.bindValue(7,source);
        q.bindValue(8,int(available));
        q.bindValue(10,stats.total / 60000);
        q.bindValue(9,added.isValid() ? added.toMSecsSinceEpoch() : 0);
        return q.exec();
    };
    QDir library(root.filePath("Library"));
    QList<QPair<QDir,QJsonObject>> manifests;
    QHash<QString,int> occurrences;
    for (const auto& folder : library.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name)) {
        QDir dir(folder.absoluteFilePath());
        if (folder.isJunction()) { ++skipped; continue; }
        auto path = localFile(dir, "game.json");
        if (path.isEmpty()) { ++skipped; continue; }
        auto game = read(path).object();
        ++occurrences[game["id"].toString().trimmed()];
        manifests.append({dir,game});
    }
    for (const auto& [dir,game] : manifests) {
        auto id = game["id"].toString().trimmed();
        if (id.isEmpty() || occurrences.value(id) != 1) {
            ++skipped;
            continue;
        }
        auto rom = game["rom"].toString();
        auto cover = game["cover"].toString();
        auto ext = QFileInfo(cover).suffix().toLower();
        QString art;
        if (ext == "png" || ext == "jpg" || ext == "jpeg") art = localFile(dir,cover);
        auto stamp = QDateTime::fromString(game["lastPlayed"].toString(), Qt::ISODate);
        QString file = localFile(dir,rom);
        QString data;
        QString source = "Library";
        if (game.contains("revision")) {
            source = "Managed";
            auto name = game["icon"].toString();
            if (QStringList{"png","jpg","jpeg"}.contains(QFileInfo(name).suffix().toLower()))
                iconPaths.insert("game:"+id,localFile(dir,name));
            try {
                auto entry = library::load(dir);
                file = entry.romPath();
                data = entry.dataPath();
                // The verified import digest avoids hashing multi-GB games on each refresh.
                if (library::is3ds(file)) keys.insert("game:"+id,game["sha256"].toString());
                QFileInfo active(entry.dataPath()+"/active.json");
                if (active.exists()) stamp = active.lastModified();
            } catch (const std::exception&) { file.clear(); }
        }
        files.insert("game:"+id,file);
        if (!file.isEmpty() && !library::is3ds(file)) {
            QFile src(file);
            QCryptographicHash hash(QCryptographicHash::Sha256);
            if (src.size() <= (platform(QFileInfo(file)) == "NDS" ? 512 : 32)*1024*1024 &&
                src.open(QIODevice::ReadOnly) && hash.addData(&src))
                keys.insert("game:"+id,QString::fromLatin1(hash.result().toHex()));
        }
        if (!add("game:" + id, game["title"].toString().trimmed(),
                 library::is3ds(rom) && source == "Managed" ? "3DS" : platform(QFileInfo(rom)), art.isEmpty() ? QString{} : root.relativeFilePath(art),
                 stamp.isValid() ? stamp.toMSecsSinceEpoch() : 0, source, !file.isEmpty(), QFileInfo(dir.absolutePath()).birthTime(),data))
            return false;
    }
    // Direct Player files are discovered in place. Content keys match the Player's save folders.
    for (const auto& file : root.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name)) {
        auto type = platform(file);
        if (type.isEmpty()) continue;
        QFile rom(file.absoluteFilePath());
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (file.size() > (type == "NDS" ? 512 : 32)*1024*1024 || !rom.open(QIODevice::ReadOnly) || !hash.addData(&rom)) {
            ++skipped;
            continue;
        }
        auto key = QString::fromLatin1(hash.result().toHex());
        files.insert("file:"+file.fileName(), file.absoluteFilePath());
        keys.insert("file:"+file.fileName(), key);
        iconPaths.insert("file:"+file.fileName(),localFile(root,file.completeBaseName()+".icon.png"));
        auto active = QFileInfo(root.filePath("Data/" + key + "/active.json"));
        QString art;
        for (auto suffix : {".png", ".jpg", ".jpeg"}) {
            auto path = localFile(root, file.completeBaseName() + suffix);
            if (!path.isEmpty()) {
                art = root.relativeFilePath(path);
                break;
            }
        }
        if (!add("file:" + file.fileName(), file.completeBaseName(), type, art,
                 active.exists() ? active.lastModified().toMSecsSinceEpoch() : 0, "Local file", true, file.birthTime(),active.absolutePath()))
            return false;
    }
    if (!db.commit()) return false;
    paths = std::move(files);
    hashes = std::move(keys);
    icons = std::move(iconPaths);
    dataPaths = std::move(profilePaths);
    message = QString("%1 indexed").arg(ids.size());
    if (skipped) message += QString("   /   %1 skipped").arg(skipped);
    if (!prefs.isArray() && root.exists("Config/favourites.json")) message += "   /   Invalid favourites file";
    return true;
}

bool Catalog::forgetRemoved(const QString& id) {
    // The move succeeded. Only the UI thread owns the SQLite connection.
    QSqlQuery q(db);
    q.prepare("DELETE FROM games WHERE id=?");
    q.addBindValue(id);
    if (!q.exec() || q.numRowsAffected()!=1) return rebuild();
    paths.remove(id);
    hashes.remove(id);
    icons.remove(id);
    dataPaths.remove(id);
    message = QString("%1 indexed").arg(paths.size());
    refresh();
    return true;
}

// importRom has already verified the new copy. Leave unrelated ROMs alone
// until a full refresh, including during multi-file folder imports.
bool Catalog::addImported(const library::Entry& entry) {
    const auto id = "game:" + entry.meta["id"].toString();
    const auto title = entry.meta["title"].toString();
    const auto file = entry.romPath();
    const auto cover = localFile(entry.dir,entry.meta["cover"].toString());
    return indexGame(id,title,file,cover,localFile(entry.dir,entry.meta["icon"].toString()),
                     entry.dataPath(),entry.meta["sha256"].toString(),QFileInfo(entry.dir.absolutePath()));
}

bool Catalog::addRestored(const library::Removed& item) {
    if (!item.gameId.isEmpty()) {
        try {
            return addImported(library::load(QDir(root.filePath("Library/"+item.name))));
        } catch (const std::exception&) { return false; }
    }
    const QFileInfo file(root,item.name);
    QString cover;
    for (auto suffix : {".png", ".jpg", ".jpeg"}) {
        cover = localFile(root,file.completeBaseName()+suffix);
        if (!cover.isEmpty()) break;
    }
    return indexGame("file:"+item.name,file.completeBaseName(),file.absoluteFilePath(),cover,
                     localFile(root,file.completeBaseName()+".icon.png"),root.filePath("Data/"+item.hash),
                     item.hash,file);
}

bool Catalog::indexGame(const QString& id, const QString& title, const QString& file,
                        const QString& cover, const QString& icon, const QString& data,
                        const QString& hash, const QFileInfo& origin) {
    const QFileInfo active(data+"/active.json");
    QSqlQuery q(db);
    q.prepare("INSERT INTO games VALUES(?,?,?,?,?,?,?,?,1,?,?)");
    q.addBindValue(id);
    q.addBindValue(title);
    q.addBindValue(folded(title));
    q.addBindValue(library::is3ds(file) ? "3DS" : platform(QFileInfo(file)));
    q.addBindValue(cover.isEmpty() ? QString{} : root.relativeFilePath(cover));
    const auto stats = playStats(data);
    q.addBindValue(stats.last ? stats.last : (active.exists() ? active.lastModified().toMSecsSinceEpoch() : 0));
    q.addBindValue(int(read(root.filePath("Config/favourites.json")).array().contains(id)));
    q.addBindValue(id.startsWith("file:") ? QStringLiteral("Local file") : QStringLiteral("Managed"));
    q.addBindValue(origin.birthTime().toMSecsSinceEpoch());
    q.addBindValue(stats.total / 60000);
    if (!q.exec()) return false;
    dataPaths.insert(id,data);
    paths.insert(id,file);
    hashes.insert(id,hash);
    icons.insert(id,icon);
    message = QString("%1 indexed").arg(paths.size());
    refresh();
    return true;
}

QVariantMap Catalog::history(const QString& id) const {
    auto stats = playStats(dataPaths.value(id),true);
    std::sort(stats.rows.begin(),stats.rows.end(),[](const QVariant& a, const QVariant& b) {
        return a.toMap().value("at").toLongLong() > b.toMap().value("at").toLongLong();
    });
    return {{"total",stats.total},{"count",stats.count},{"longest",stats.longest},
            {"rows",stats.rows.mid(0,10)}};
}

bool Catalog::has3dsPreview() const { return library::has3dsPreview(); }

bool Catalog::rebuild() {
    const bool success = scan();
    if (!success) {
        db.rollback();
        message = "Index unavailable. Check storage and SQLite.";
    }
    refresh();
    return success;
}

void Catalog::setSortOrder(int value) {
    if (value < 0 || value > 2 || value == order) return;
    order = value;
    QSaveFile file(root.filePath("Config/library.json"));
    const auto data = QJsonDocument(QJsonObject{{"sort",order}}).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
        message = "Cannot save sort order. Check Config.";
    refresh();
}

QVariantList Catalog::collectionGames(const QString& name) const {
    QVariantList rows;
    const auto ids = groups.value(name).toArray();
    QSqlQuery query(db);
    if (query.exec("SELECT id,title,platform FROM games ORDER BY search,id"))
        while (query.next()) {
            const auto id = query.value(0).toString();
            rows.append(QVariantMap{{"id",id},{"title",query.value(1)},{"platform",query.value(2)},
                                    {"member",ids.contains(id)}});
        }
    return rows;
}

QVariantList Catalog::collections() const {
    QVariantList rows;
    for (auto it = groups.begin(); it != groups.end(); ++it) {
        const auto ids = it.value().toArray();
        int count = 0;
        for (const auto& id : ids) if (paths.contains(id.toString())) ++count;
        rows.append(QVariantMap{{"name",it.key()},{"size",count}});
    }
    return rows;
}

QString Catalog::editCollection(QString action, QString name, QString value) {
    const auto path = root.filePath("Config/collections.json");
    QLockFile lock(path + ".lock");
    if (!lock.tryLock()) return "Collections are busy. Try again.";
    const auto doc = read(path);
    if (QFile::exists(path) && !doc.isObject()) return "Cannot read collections.json.";
    if (doc.object() != groups) return "Collections changed on disk. Reopen ROMGarden.";
    auto next = groups;
    for (auto it = groups.begin(); it != groups.end(); ++it)
        if (!it.value().isArray()) return "Invalid collection data.";
    if (action != "create" && !groups.contains(name)) return "Collection unavailable.";
    if (action == "create" || action == "rename") {
        value = value.trimmed();
        if (value.isEmpty() || value.size() > 40) return "Use a name of 1 to 40 characters.";
        for (const auto& key : groups.keys())
            if ((action == "create" || key != name) && folded(key) == folded(value))
                return "That collection name is already in use.";
        auto ids = action == "create" ? QJsonArray{} : next.take(name).toArray();
        next.insert(value,ids);
    } else if (action == "toggle") {
        if (!paths.contains(value)) return "Game unavailable.";
        auto ids = groups.value(name).toArray();
        if (!ids.contains(value)) ids.append(value);
        else ids.removeAt(ids.toVariantList().indexOf(value));
        next.insert(name,ids);
    } else if (action == "delete") {
        next.remove(name);
    } else return "Unknown collection action.";

    QSaveFile file(path);
    const auto bytes = QJsonDocument(next).toJson(QJsonDocument::Compact);
    if (bytes.size() > 1024*1024 || !file.open(QIODevice::WriteOnly) ||
        file.write(bytes) != bytes.size() || !file.commit()) return "Cannot save collections.";
    groups = next;
    return {};
}

void Catalog::filter(QString text, QString platform, int tab, QString collection) {
    selectedGroup = collection;
    queryText = folded(text.trimmed());
    system = platform;
    section = tab;
    refresh();
}

void Catalog::refresh() {
    results.clear();
    QSqlQuery q(db);
    q.prepare("SELECT id,title,platform,cover,played,favourite,source,available,minutes FROM games "
              "WHERE instr(search,?) AND (?='' OR platform=?) AND (?!=1 OR favourite) "
              "ORDER BY CASE WHEN ?=0 THEN max(played,added) END DESC, CASE WHEN ?=2 THEN search END DESC, search,id");
    q.addBindValue(queryText.isEmpty() ? QStringLiteral("") : queryText);
    auto type = system.isEmpty() ? QStringLiteral("") : system;
    q.addBindValue(type);
    q.addBindValue(type);
    q.addBindValue(section);
    q.addBindValue(order);
    q.addBindValue(order);
    QSet<QString> members;
    if (section == 2)
        for (const auto& id : groups.value(selectedGroup).toArray()) members.insert(id.toString());
    if (q.exec()) while (q.next()) {
        if (section == 2 && !members.contains(q.value(0).toString())) continue;
        auto art = q.value(3).toString();
        auto played = q.value(4).toLongLong();
        results.append(QVariantMap{{"id",q.value(0)}, {"title",q.value(1)}, {"platform",q.value(2)},
            {"icon",QUrl::fromLocalFile(icons.value(q.value(0).toString()))},
            {"cover",art.isEmpty() ? QUrl{} : QUrl::fromLocalFile(root.filePath(art))},
            {"minutes",q.value(8).toLongLong()},
            {"played",played ? QDateTime::fromMSecsSinceEpoch(played).toString("d MMM yyyy") : QString{}},
            {"starred",q.value(5).toBool()}, {"source",q.value(6)}, {"available",q.value(7).toBool()}});
    }
    emit changed();
}

void Catalog::favourite(const QString& id) {
    auto path = root.filePath("Config/favourites.json");
    QLockFile lock(path + ".lock");
    bool enabled = false;
    auto save = [&] {
        if (!lock.tryLock()) return false;
        auto doc = read(path);
        if (QFile::exists(path) && !doc.isArray()) return false;
        auto list = doc.array();
        enabled = !list.contains(id);
        if (enabled) list.append(id);
        else while (list.contains(id)) list.removeAt(list.toVariantList().indexOf(id));
        QSaveFile file(path);
        auto data = QJsonDocument(list).toJson();
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
    };
    if (!save()) {
        message = "Cannot update favourites. Check Config.";
        emit changed();
        return;
    }
    QSqlQuery q(db);
    q.prepare("UPDATE games SET favourite=? WHERE id=?");
    q.addBindValue(int(enabled));
    q.addBindValue(id);
    if (q.exec()) refresh();
    else rebuild();
}

QStringList Catalog::matchingGames(const QString& hash) const {
    QStringList ids;
    for (const auto& id : hashes.keys(hash))
        if (id.startsWith("game:") && library::is3ds(paths.value(id))) ids.append(id);
    return ids;
}

QString Catalog::duplicate(const QString& title, const QString& hash, const QString& ignore) const {
    bool sameTitle = false, sameContent = false;
    QSqlQuery q(db);
    if (!q.exec("SELECT id,search FROM games")) throw std::runtime_error("Cannot check duplicates. Refresh first.");
    while (q.next()) {
        auto id = q.value(0).toString();
        if (id == ignore) continue;
        sameTitle |= q.value(1).toString() == folded(title.trimmed());
        sameContent |= !hash.isEmpty() && hashes.value(id) == hash;
    }
    QString note;
    if (sameTitle) note += "Another entry has this title. ";
    if (sameContent) note += "Identical ROM content already exists. ";
    return note;
}
