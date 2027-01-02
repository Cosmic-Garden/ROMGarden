#include "library.hpp"
#include "patch.hpp"
#include "../shared/game_lock.hpp"
#include "../shared/save_size.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QImage>
#include <QImageReader>
#include <QBuffer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>
#include <algorithm>
#include <bcrypt.h>
#include <filesystem>

namespace library {
namespace fs = std::filesystem;
QString digest(QByteArrayView bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
}

namespace {
void check(bool value, const char* error = "Storage verification failed. Check permissions and free space.") {
    if (!value) throw std::runtime_error(error);
}

QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
bool validId(const QString& id) {
    return !QUuid(id).isNull() && QUuid(id).toString(QUuid::WithoutBraces) == id;
}
bool simple(const QString& name) {
    return !name.isEmpty() && name != "." && name != ".." &&
        !name.contains('/') && !name.contains('\\') && !name.contains(':');
}

void plain(const QString& path) {
    DWORD flags = GetFileAttributesW(storagePath(path.toStdWString()).c_str());
    check(flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT),
          "Missing file or unsupported link in managed storage.");
}

QByteArray read(const QString& path, qint64 limit = 1024*1024) {
    plain(path);
    QFile f(path);
    check(f.open(QIODevice::ReadOnly) && f.size() <= limit, "Cannot read file or file too large.");
    auto bytes = f.read(limit+1);
    check(bytes.size() == f.size() && bytes.size() <= limit && f.error() == QFile::NoError);
    return bytes;
}

QJsonObject json(const QString& path) {
    auto doc = QJsonDocument::fromJson(read(path, 8*1024*1024));
    check(doc.isObject(), "Invalid game or backup metadata.");
    return doc.object();
}

void write(const QString& path, const QByteArray& data) {
    QSaveFile f(path);
    check(f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit());
}
void verified(const QString& path, const QByteArray& bytes) {
    check(!QFile::exists(path), "Destination already exists.");
    write(path,bytes);
    check(read(path,bytes.size()) == bytes);
}

QString fileHash(const QString& path) {
    plain(path);
    QFile f(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    check(f.open(QIODevice::ReadOnly));
    // Stream large cartridges through Windows' accelerated SHA-256 provider.
    if (f.size() >= 8*1024*1024) {
        struct Hasher {
            BCRYPT_ALG_HANDLE provider{};
            BCRYPT_HASH_HANDLE handle{};
            ~Hasher() {
                if (handle) BCryptDestroyHash(handle);
                if (provider) BCryptCloseAlgorithmProvider(provider,0);
            }
        } h;
        check(BCryptOpenAlgorithmProvider(&h.provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0 &&
              BCryptCreateHash(h.provider,&h.handle,nullptr,0,nullptr,0,0)>=0);
        QByteArray block(1024*1024,Qt::Uninitialized);
        for (;;) {
            const auto count = f.read(block.data(),block.size());
            check(count>=0 && f.error()==QFile::NoError);
            if (!count) break;
            check(BCryptHashData(h.handle,reinterpret_cast<PUCHAR>(block.data()),ULONG(count),0)>=0);
        }
        unsigned char digest[32];
        check(BCryptFinishHash(h.handle,digest,sizeof(digest),0)>=0);
        return QString::fromLatin1(QByteArray(reinterpret_cast<const char*>(digest),sizeof(digest)).toHex());
    }
    check(hash.addData(&f) && f.error() == QFile::NoError);
    return QString::fromLatin1(hash.result().toHex());
}

// Filesystem iteration throws on inaccessible directories. A partial walk must
// never be mistaken for a complete backup, even when both walks would skip it.
QJsonObject inventory(const QDir& dir, const QDir* copy = nullptr) {
    plain(dir.absolutePath());
    QJsonObject hashes;
    auto base = storagePath(dir.filesystemAbsolutePath());
    for (const auto& item : fs::recursive_directory_iterator(base)) {
        auto relative = QString::fromStdWString(item.path().lexically_relative(base).generic_wstring());
        auto file = dir.filePath(relative);
        plain(file);
        check(!relative.startsWith("../") && !QDir::isAbsolutePath(relative));
        if (relative == "game.lock") continue;
        if (item.is_directory()) {
            if (copy) check(copy->mkpath(relative));
            continue;
        }
        check(item.is_regular_file() && item.path().filename() != L"profile.lock",
              "Close all profiles before copying progress.");
        hashes.insert(relative,fileHash(file));
        if (copy) check(QFile::copy(file,copy->filePath(relative)));
    }
    return hashes;
}

void copyTree(const QDir& from, const QDir& to) {
    check(!to.exists() && QDir().mkpath(to.absolutePath()));
    auto hashes = inventory(from,&to);
    check(hashes == inventory(to) && hashes == inventory(from), "Backup verification failed.");
}

QDir subdir(const QDir& dir, const QString& name) {
    check(simple(name));
    auto path = dir.filePath(name);
    check(dir.mkpath(name));
    plain(path);
    return QDir(path);
}

void copyArtwork(Entry& game, const QString& source, const QString& key) {
    if (source.isEmpty()) return;
    auto bytes = read(source,16*1024*1024);
    auto ext = QFileInfo(source).suffix().toLower();
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer,ext == "png" ? "PNG" : "JPEG");
    const auto size = reader.size();
    check((ext == "png" || ext == "jpg" || ext == "jpeg") && size.isValid() &&
          qint64(size.width())*size.height() <= 32000000 && !reader.read().isNull(),
          "Choose a valid PNG or JPEG up to 32 megapixels.");
    QString name = key + "-" + uuid() + "." + ext;
    verified(game.dir.filePath(name), bytes);
    game.meta[key] = name;
}

void publish(const Entry& game) {
    auto data = QJsonDocument(game.meta).toJson();
    check(data.size() <= 1024*1024, "Version history too large.");
    write(game.dir.filePath("game.json"),data);
}

void current(const Entry& game) {
    plain(game.dir.absolutePath());
    check(load(game.dir).meta == game.meta, "Library entry changed. Refresh and try again.");
}

void migrate(const Entry& from, const Entry& to, const QDir& stage, int capacity) {
    QDir old(from.dataPath());
    if (!old.exists()) return;
    plain(old.absolutePath());
    QDir target(stage.filePath("Data/"+to.meta["sha256"].toString()));
    check(QDir().mkpath(target.absolutePath()));
    if (old.exists("active.json")) verified(target.filePath("active.json"), read(old.filePath("active.json")));
    if (old.exists("screens.json")) verified(target.filePath("screens.json"),read(old.filePath("screens.json"),16384));
    if (!old.exists("Profiles")) return;
    QDir profiles(old.filePath("Profiles"));
    plain(profiles.absolutePath());
    for (auto name : profiles.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
        check(simple(name));
        QDir profile(profiles.filePath(name));
        plain(profile.absolutePath());
        auto dest = subdir(subdir(target,"Profiles"),name);
        if (profile.exists("profile.json")) {
            auto meta = json(profile.filePath("profile.json"));
            meta["rom"] = to.meta["sha256"];
            verified(dest.filePath("profile.json"), QJsonDocument(meta).toJson());
        }
        if (profile.exists("Saves/game.sav")) {
            auto save = read(profile.filePath("Saves/game.sav"),8*1024*1024);
            check(compatibleSave(save.size(),capacity), "Incompatible in-game save size. Update cancelled.");
            verified(subdir(dest,"Saves").filePath("game.sav"),save);
        }
    }
}

QString snapshot(const Entry& game) {
    check(fileHash(game.romPath()) == game.meta["sha256"].toString(), "Current ROM changed outside the library.");
    auto backups = subdir(game.dir,"Backups");
    QString id = uuid();
    QTemporaryDir stage(backups.filePath(".stage-XXXXXX"));
    check(stage.isValid());
    QDir folder(stage.path());
    copyTree(game.version(), QDir(folder.filePath("version")));
    verified(folder.filePath("game.json"), read(game.dir.filePath("game.json")));
    auto sums = QJsonDocument(inventory(folder)).toJson(QJsonDocument::Compact);
    check(sums.size() <= 8*1024*1024, "Backup file list too large for verified recovery.");
    verified(folder.filePath("checksums.json"),sums);
    check(backups.rename(stage.path(),id));
    stage.setAutoRemove(false);
    return id;
}

Entry switchTo(const Entry& old, Entry next, QTemporaryDir& stage) {
    QString backup = snapshot(old);
    auto history = old.meta["history"].toArray();
    history.prepend(QJsonObject{{"backup",backup},{"sha256",old.meta["sha256"]},
        {"checksum",fileHash(old.dir.filePath("Backups/"+backup+"/checksums.json"))},
        {"time",QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}});
    next.meta["history"] = history;
    check(QDir().rename(stage.path(),next.version().absolutePath()));
    stage.setAutoRemove(false);
    // The manifest is the sole commit point. Until it succeeds the old version
    // stays playable, even if the process exits after the directory rename.
    publish(next);
    return next;
}
}

QDir Entry::version() const {
    check(validId(revision()), "Invalid game revision.");
    return QDir(dir.filePath("Game/"+revision()));
}
QString Entry::romPath() const {
    auto name = meta["rom"].toString();
    check(simple(name), "Invalid managed filename.");
    return version().filePath(name);
}
QString Entry::dataPath() const {
    auto sha = meta["sha256"].toString();
    check(QRegularExpression("^[0-9a-f]{64}$").match(sha).hasMatch());
    auto key = meta["variant"].toString();
    if (key.isEmpty()) return version().filePath("Data/"+sha);
    check(QRegularExpression("^[0-9a-f]{8}$").match(key).hasMatch() && meta.contains("modTitleId"),
          "Invalid 3DS variant.");
    plain(dir.filePath("M"));
    plain(dir.filePath("M/"+key));
    return dir.filePath("M/"+key+"/Data/"+sha);
}

Entry load(const QDir& dir) {
    plain(dir.absolutePath());
    Entry game{dir,json(dir.filePath("game.json"))};
    check(validId(game.meta["id"].toString()) && game.meta["format"].toInt() == 1 &&
          game.meta["history"].isArray(), "This entry is not managed. Import it first.");
    plain(dir.filePath("Game"));
    plain(game.version().absolutePath());
    plain(game.romPath());
    auto dataParent = QFileInfo(game.dataPath()).absolutePath();
    if (QFileInfo::exists(dataParent)) plain(dataParent);
    if (QFileInfo::exists(game.dataPath())) plain(game.dataPath());
    return game;
}

QString moveRemoved(const QDir& root, const QString& id, const QString& file, const QString& hash) {
    const QFileInfo rom(file);
    const bool loose = id.startsWith("file:");
    check(rom.isFile() && !hash.isEmpty() && fileHash(file) == hash,
          "ROM changed or missing. Refresh the library first.");
    QString source = file;
    if (loose) {
        check(rom.absolutePath() == root.absolutePath() && id == "file:" + rom.fileName());
        const auto data = root.filePath("Data/" + hash);
        if (QFileInfo::exists(data)) {
            plain(root.filePath("Data"));
            plain(data);
            GameLock lock(data.toStdWString(),true);
        }
    } else {
        auto dir = rom.dir();
        plain(root.filePath("Library"));
        check(dir.cdUp() && dir.cdUp() && QFileInfo(dir.absolutePath()).absolutePath() ==
              QDir(root.filePath("Library")).absolutePath());
        plain(dir.absolutePath());
        GameLock lock(dir.filesystemAbsolutePath(),true);
        const auto game = load(dir);
        check(id == "game:" + game.meta["id"].toString() && file == game.romPath() &&
              hash == game.meta["sha256"].toString(), "Game changed. Refresh the library first.");
        source = dir.absolutePath();
    }
    // Windows requires the game.lock handle to be closed before renaming its parent.
    // MoveFileW never replaces an existing destination or falls back to copy/delete.
    check(root.mkpath("Removed"));
    plain(root.filePath("Removed"));
    QDir removed(root.filePath("Removed"));
    const auto slot = uuid();
    check(removed.mkdir(slot));
    const auto target = removed.filePath(slot + "/" + QFileInfo(source).fileName());
    if (!MoveFileW(storagePath(source.toStdWString()).c_str(),storagePath(target.toStdWString()).c_str())) {
        removed.rmdir(slot);
        throw std::runtime_error("Cannot move game to Removed. Close open files and try again.");
    }
    return target;
}

namespace {
// v0.7.0 stored exactly one loose file or managed folder per UUID.
Removed inspectSlot(const QDir& root, const QString& slot, bool verifyContent = false) {
    check(validId(slot));
    const QDir bin(root.filePath("Removed"));
    plain(bin.absolutePath());
    const QDir dir(bin.filePath(slot));
    plain(dir.absolutePath());
    const auto base = storagePath(dir.filesystemAbsolutePath());
    Removed result;
    result.slot = slot;
    for (const auto& entry : fs::directory_iterator(base)) {
        check(result.name.isEmpty());
        result.name = QString::fromStdWString(entry.path().filename().wstring());
    }
    check(simple(result.name));
    const auto path = dir.filePath(result.name);
    plain(path);
    if (QFileInfo(path).isDir()) {
        const auto game = load(QDir(path));
        result.gameId = game.meta["id"].toString();
        result.title = game.meta["title"].toString();
        result.hash = game.meta["sha256"].toString();
        // Listing only needs the manifest and file metadata. Verify the
        // cartridge contents before any restore or permanent deletion.
        check(!result.title.isEmpty() && QFileInfo(game.romPath()).isFile());
        if (verifyContent) check(fileHash(game.romPath()) == result.hash,
                                 "Removed ROM changed. Check the files in Removed.");
    } else {
        const QFileInfo rom(path);
        check(rom.isFile() && QStringList{"gb","gbc","gba","nds"}.contains(rom.suffix().toLower()));
        result.title = result.name;
        result.hash = fileHash(path);
    }
    // Enumerate hidden files as well. Never traverse a junction or symlink.
    for (const auto& entry : fs::recursive_directory_iterator(base)) {
        const auto& p = entry.path();
        const auto attr = GetFileAttributesW(p.c_str());
        check(attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_REPARSE_POINT));
        const auto relative = QString::fromStdWString(p.lexically_relative(base).generic_wstring());
        if (entry.is_directory()) {
            result.files.insert(relative,{0,-1});
            continue;
        }
        check(entry.is_regular_file());
        if (attr & FILE_ATTRIBUTE_READONLY) result.readOnly = true;
        auto size = qint64(entry.file_size());
        result.bytes += size;
        result.files.insert(relative,{quint64(entry.last_write_time().time_since_epoch().count()),size});
    }
    return result;
}

void verifyRemoved(const QDir& root, const Removed& item) {
    check(inspectSlot(root,item.slot,true) == item,"Removed files changed. Reopen the Recycle Bin.");
    if (!item.gameId.isEmpty()) {
        auto lock = root.filePath("Removed/"+item.slot+"/"+item.name+"/game.lock");
        if (QFileInfo::exists(lock)) GameLock busy(QFileInfo(lock).dir().filesystemAbsolutePath(),true);
    }
}
}

QList<Removed> scanRemoved(const QDir& root, int& skipped) {
    skipped = 0;
    QList<Removed> items;
    const QDir bin(root.filePath("Removed"));
    if (!bin.exists()) return items;
    plain(bin.absolutePath());
    for (const auto& file : bin.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        try { items.append(inspectSlot(root,file.fileName())); }
        catch (const std::exception&) { ++skipped; }
    }
    return items;
}

void restoreRemoved(const QDir& root, const Removed& item) {
    verifyRemoved(root,item);
    QDir parent = root;
    if (!item.gameId.isEmpty()) {
        parent = subdir(root,"Library");
        for (const auto& folder : parent.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden)) {
            plain(folder.absoluteFilePath());
            const auto manifest = QDir(folder.absoluteFilePath()).filePath("game.json");
            if (QFileInfo::exists(manifest))
                check(json(manifest)["id"].toString() != item.gameId,"That game ID is already in the library.");
        }
    }
    const QDir slot(root.filePath("Removed/"+item.slot));
    check(MoveFileW(storagePath(slot.filePath(item.name).toStdWString()).c_str(),
                    storagePath(parent.filePath(item.name).toStdWString()).c_str()),
          "Cannot restore. Check for a matching filename or open game. Nothing was overwritten.");
    root.rmdir("Removed/"+item.slot);
}

void purgeRemoved(const QDir& root, const QList<Removed>& items) {
    // Validate the whole selection before deleting anything. Only delete the
    // enumerated paths, with children before parents. Never sweep Removed.
    for (const auto& item : items) {
        verifyRemoved(root,item);
        check(!item.readOnly,"Selection contains read-only files. Nothing was deleted.");
    }
    for (const auto& item : items) {
        // A single selection was just verified. Recheck batches because
        // earlier deletions may have taken time.
        if (items.size()>1) verifyRemoved(root,item);
        const QDir slot(root.filePath("Removed/"+item.slot));
        const auto top = storagePath(slot.filePath(item.name).toStdWString());
        // Hold the same exclusive lock as a ROM update until the active ROM
        // and manifest are gone. Remove the lock and its parent last.
        std::unique_ptr<GameLock> lock;
        if (!item.gameId.isEmpty()) lock = std::make_unique<GameLock>(top,true);
        const char* failure = "Deletion stopped. Some files may remain in Removed. Check permissions and open files.";
        for (auto it = item.files.end(); it != item.files.begin();) {
            --it;
            if (lock && (it.key() == item.name || it.key() == item.name+"/game.lock")) continue;
            const auto path = storagePath(slot.filePath(it.key()).toStdWString());
            check(it.value().second < 0 ? RemoveDirectoryW(path.c_str()) : DeleteFileW(path.c_str()),failure);
        }
        if (lock) {
            lock.reset();
            check(DeleteFileW((top/L"game.lock").c_str()) && RemoveDirectoryW(top.c_str()),failure);
        }
        root.rmdir("Removed/"+item.slot);
    }
}

bool is3ds(const QString& path) {
    const auto ext = QFileInfo(path).suffix().toLower();
    return ext == "3dsx" || ext == "cci" || ext == "3ds";
}

bool has3dsPreview() {
    const QDir app(QCoreApplication::applicationDirPath());
    return QFileInfo(app,"ROMGarden.3DS.exe").isFile() && QFileInfo(app,"azahar_libretro.dll").isFile();
}

Rom inspect(const QString& path, const QString& patchPath) {
    QFileInfo info(path);
    auto type = info.suffix().toUpper();
    if (is3ds(path)) {
        check(has3dsPreview(), "Install the complete ROMGarden package to import a 3DS game.");
        check(patchPath.isEmpty(), "3DS patching is not supported.");
        plain(path);
        QFile input(path);
        check(info.isFile() && info.size() <= 8LL*1024*1024*1024 && input.open(QIODevice::ReadOnly),
              "Choose a readable 3DS image up to 8 GiB.");
        const auto header = input.read(512);
        check(type == "3DSX" ? header.size() >= 32 && header.startsWith("3DSX")
                             : header.size() == 512 && header.mid(256,4) == "NCSD",
              "Choose a .3dsx homebrew file or a decrypted .cci or .3ds cartridge image.");
        return {{},info.fileName(),fileHash(path),"3DS",0,info.absoluteFilePath(),info.size()};
    }
    const bool ds = type == "NDS";
    check(ds || type == "GB" || type == "GBC" || type == "GBA", "Choose a GB, GBC, GBA or NDS ROM.");
    auto bytes = read(path,ds ? patch::dsLimit : patch::limit);
    if (!patchPath.isEmpty()) bytes = patch::apply(bytes,read(patchPath,ds ? patch::dsLimit : 2*patch::limit),ds);
    check(bytes.size() >= 0x150, "ROM too small.");
    // mGBA can autodetect a game despite an incorrect extension.
    bool gba = static_cast<unsigned char>(bytes[0xb2]) == 0x96;
    bool gb = bytes.mid(0x104,4) == QByteArray::fromHex("ceed6666");
    check(ds || (type == "GBA" ? gba && !gb : gb), "ROM header does not match the selected platform.");
    QTemporaryDir temp;
    check(temp.isValid());
    auto file = temp.filePath("check."+type.toLower());
    verified(file,bytes);
    QProcess probe;
    probe.start(QCoreApplication::applicationDirPath()+"/ROMGarden.Player.exe",{file,"--inspect"});
    check(probe.waitForFinished(15000) && probe.exitStatus() == QProcess::NormalExit && !probe.exitCode(),
          "The Player could not validate this ROM. Check the file and installed core.");
    bool ok = false;
    // Core diagnostics may precede the Player's capacity line.
    int capacity = probe.readAllStandardOutput().trimmed().split('\n').last().trimmed().toInt(&ok);
    check(ok && capacity >= 0, "Cannot determine save capacity.");
    return {bytes, info.fileName(), digest(bytes), type, capacity};
}

Rom inspectMod(const QString& source, const QString& folder) {
    const auto type = QFileInfo(source).suffix().toLower();
    check(type == "3ds" || type == "cci", "Choose a decrypted .3ds or .cci cartridge for this mod.");
    plain(source);
    QFile cartridge(source);
    check(cartridge.open(QIODevice::ReadOnly) && cartridge.seek(256) && cartridge.read(4) == "NCSD"
          && cartridge.seek(264), "Invalid cartridge header.");
    auto id = cartridge.read(8);
    std::reverse(id.begin(),id.end());
    const auto title = QString::fromLatin1(id.toHex()).toUpper();
    check(title.size() == 16 && title.startsWith("00040000"), "Missing 3DS application title ID.");

    QDir dir(folder);
    plain(dir.absolutePath());
    for (const auto name : {"luma","titles","mods"}) {
        if (dir.exists(name)) {
            plain(dir.filePath(name));
            check(dir.cd(name));
        }
    }
    if (dir.exists(title)) {
        plain(dir.filePath(title));
        check(dir.cd(title));
    }
    check(!dir.dirName().compare(title,Qt::CaseInsensitive),
          "No matching title ID. Choose one extracted variant containing luma/titles or the game's title ID folder.");
    Mod mod{dir.absolutePath(),title};
    if (dir.exists("romfs")) {
        auto files = inventory(QDir(dir.filePath("romfs")));
        for (auto it = files.begin(); it != files.end(); ++it)
            mod.files.insert("romfs/"+it.key(),it.value());
    }
    if (dir.exists("code.ips")) {
        const auto patch = read(dir.filePath("code.ips"),64*1024*1024);
        check(patch.startsWith("PATCH") && patch.endsWith("EOF") && patch.size()>8,
              "Invalid code.ips. Choose the original extracted mod folder.");
        mod.files.insert("code.ips",digest(patch));
    }
    check(!dir.exists("code.bin") && !dir.exists("exefs") && !dir.exists("exheader.bin"),
          "This mod requires unsupported executable replacements.");
    check(!mod.files.isEmpty(), "This folder has no romfs files or code.ips.");
    for (const auto& key : mod.files.keys()) mod.bytes += QFileInfo(dir.filePath(key)).size();
    auto rom = inspect(source);
    rom.mod = mod;
    return rom;
}

namespace {
// Only the active variant's presentation is projected onto the library card.
// Save roots never move when the manifest switches between variants.
void activate(Entry& game, const QString& key, QJsonObject target, bool archive = false) {
    const auto active = game.meta.value("variant").toString("base");
    auto variants = game.meta.value("variants").toObject();
    check(active != key && !target["title"].toString().trimmed().isEmpty(), "Invalid mod selection.");
    check(active != "base" || !game.meta.contains("modTitleId"),
          "This older standalone mod has no original profile. Choose the original game's card.");
    QJsonObject previous;
    for (auto field : {"title","cover","icon","modTitleId"}) {
        if (game.meta.contains(field)) previous[field] = game.meta.take(field);
        if (target.contains(field)) game.meta[field] = target[field];
    }
    if (archive) previous["removed"] = true;
    variants.insert(active,previous);
    variants.remove(key);
    game.meta["variants"] = variants;
    if (key=="base") game.meta.remove("variant");
    else game.meta["variant"] = key;
}

void stageMod(Entry& game, const Mod& mod, const QString& title) {
    check(!mod.files.isEmpty() && !title.trimmed().isEmpty());
    auto mods = subdir(game.dir,"M");
    auto id = uuid().left(8);
    check(!game.meta["variants"].toObject().contains(id) && !mods.exists(id));
    QTemporaryDir stage(mods.filePath(".stage-XXXXXX"));
    check(stage.isValid());
    check(QRegularExpression("^00040000[0-9A-F]{8}$").match(mod.titleId).hasMatch());
    QDir dest(stage.filePath("Azahar/load/mods/"+mod.titleId));
    QDir source(mod.folder);
    for (auto it = mod.files.begin(); it != mod.files.end(); ++it) {
        const auto key = it.key();
        check((key == "code.ips" || key.startsWith("romfs/")) && QDir::cleanPath(key) == key
              && !key.contains(':') && !key.contains(QChar(92)));
        plain(source.filePath(key));
        check(dest.mkpath(QFileInfo(key).path()) && QFile::copy(source.filePath(key),dest.filePath(key)),
              "Could not copy mod files. Check permissions and free space.");
    }
    check(inventory(dest) == mod.files, "Mod files changed. Installation cancelled.");
    activate(game,id,{{"title",title.trimmed()},{"modTitleId",mod.titleId}});
    check(mods.rename(stage.path(),id),"Cannot publish the mod folder.");
    stage.setAutoRemove(false);
}
}

void attachMod(const Entry& game, const Rom& rom, const QString& title) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    check(rom.platform=="3DS" && game.meta["sha256"].toString()==rom.sha &&
          fileHash(game.romPath())==rom.sha, "Cartridge changed. Refresh the library.");
    auto next=game;
    stageMod(next,rom.mod,title);
    publish(next);
}

void selectVariant(const Entry& game, const QString& key, bool removeActive) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    auto next=game;
    const auto option=game.meta["variants"].toObject().value(key).toObject();
    check(!option.isEmpty() && (!removeActive || key=="base"),"Unknown game variant.");
    activate(next,key,option,removeActive);
    if (key!="base") {
        next.dataPath(); // validates the storage key and rejects linked variant roots
        const auto titleId=next.meta["modTitleId"].toString();
        check(QRegularExpression("^00040000[0-9A-F]{8}$").match(titleId).hasMatch());
        plain(next.dir.filePath("M/"+key+"/Azahar/load/mods/"+titleId));
    }
    publish(next);
}

Entry importRom(const QDir& root, const Rom& rom, const QString& title,
                const QString& cover, bool copyProgress, const QString& icon) {
    const bool streamed = rom.platform == "3DS";
    check(!title.trimmed().isEmpty() && simple(rom.file));
    if (streamed) {
        check(!copyProgress && is3ds(rom.file) && QFileInfo(rom.source).size() == rom.sourceSize);
        plain(rom.source);
    } else check(digest(rom.data) == rom.sha);
    auto library = subdir(root,"Library");
    auto id = uuid();
    auto label = title.trimmed().left(42).replace(QRegularExpression("[^a-zA-Z0-9 _-]"),"_");
    // Azahar builds a long SD card tree under the managed directory.
    // Preserve the full display title in game.json.
    if (streamed) label.truncate(18);
    QString name = label + " - " + id.left(8);
    QTemporaryDir temp(library.filePath(".import-XXXXXX"));
    check(temp.isValid());
    Entry game{QDir(temp.path()),{{"format",1},{"id",id},{"revision",uuid()},
        {"title",title.trimmed()},{"rom",rom.file},{"sha256",rom.sha},{"history",QJsonArray{}}}};
    check(game.dir.mkpath("Game/"+game.revision()));
    if (streamed) {
        check(QFile::copy(rom.source,game.romPath()), "Could not copy the 3DS game. Check free space.");
        check(fileHash(game.romPath()) == rom.sha, "3DS copy verification failed. Import cancelled.");
        if (!rom.mod.folder.isEmpty()) {
            game.meta["title"] = QFileInfo(rom.file).completeBaseName();
            stageMod(game,rom.mod,title);
        }
    } else verified(game.romPath(),rom.data);
    copyArtwork(game,cover,"cover");
    copyArtwork(game,icon,"icon");
    if (copyProgress) {
        auto original = root.filePath("Data/"+rom.sha);
        plain(original);
        GameLock lock(fs::path(original.toStdWString()),true);
        copyTree(QDir(original),QDir(game.dataPath()));
    }
    publish(game);
    check(library.rename(temp.path(),name), "Could not create an independent library folder.");
    temp.setAutoRemove(false);
    game.dir = QDir(library.filePath(name));
    return game;
}

Entry update(const Entry& game, const Rom& rom) {
    check(!is3ds(game.romPath()), "3DS game replacement is unavailable in this preview.");
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    check(QFileInfo(game.romPath()).suffix().toUpper() == rom.platform, "Choose the same platform.");
    check(game.meta["sha256"].toString() != rom.sha, "This ROM is already installed.");
    check(digest(rom.data) == rom.sha);
    auto next = game;
    next.meta["revision"] = uuid();
    next.meta["sha256"] = rom.sha;
    QTemporaryDir stage(game.dir.filePath("Game/.stage-XXXXXX"));
    check(stage.isValid());
    verified(stage.filePath(game.meta["rom"].toString()),rom.data);
    migrate(game,next,QDir(stage.path()),rom.capacity);
    return switchTo(game,next,stage);
}

Entry rollback(const Entry& game, const QString& backup) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    check(validId(backup));
    QJsonObject record;
    for (auto value : game.meta["history"].toArray())
        if (value.toObject()["backup"].toString() == backup) record = value.toObject();
    check(!record.isEmpty(), "Unknown backup.");
    plain(game.dir.filePath("Backups"));
    QDir folder(game.dir.filePath("Backups/"+backup));
    plain(folder.absolutePath());
    auto index = folder.filePath("checksums.json");
    check(fileHash(index) == record["checksum"].toString(), "Backup inventory damaged.");
    auto actual = inventory(folder);
    actual.remove("checksums.json");
    check(actual == json(index), "Backup is incomplete or damaged.");
    auto saved = json(folder.filePath("game.json"));
    check(saved["id"] == game.meta["id"] && saved["sha256"] == record["sha256"]);
    auto next = game;
    next.meta["revision"] = uuid();
    next.meta["sha256"] = saved["sha256"];
    QTemporaryDir stage(game.dir.filePath("Game/.stage-XXXXXX"));
    check(stage.isValid());
    QDir destination(stage.path());
    auto copied = inventory(QDir(folder.filePath("version")),&destination);
    check(copied == inventory(destination) &&
          copied.value(game.meta["rom"].toString()) == saved["sha256"]);
    for (auto it = copied.begin(); it != copied.end(); ++it)
        check(actual.value("version/"+it.key()) == it.value());
    return switchTo(game,next,stage);
}

void changeArt(const Entry& game, const QString& key, const QString& source) {
    check(key == "icon" || key == "cover");
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    auto next = game;
    if (source.isEmpty()) next.meta.remove(key);
    else copyArtwork(next,source,key);
    publish(next);
}

void renameGame(const Entry& game, const QString& title) {
    GameLock lock(game.dir.filesystemAbsolutePath(),true);
    current(game);
    auto next = game;
    check(!title.trimmed().isEmpty(), "Enter a title.");
    next.meta["title"] = title.trimmed();
    publish(next);
}
}
