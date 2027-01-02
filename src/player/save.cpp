#include "../shared/save_size.hpp"
#include "save.hpp"
#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
using Json = nlohmann::json;

namespace {
constexpr size_t maxPreviewPixels = 1024*1024;
std::string hash(std::span<const char> bytes) {
    unsigned char digest[32];
    if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
            reinterpret_cast<unsigned char*>(const_cast<char*>(bytes.data())),
            static_cast<ULONG>(bytes.size()), digest, sizeof digest) != 0)
        throw std::runtime_error("Could not calculate checksum");
    std::string key;
    constexpr char hex[] = "0123456789abcdef";
    for (auto byte : digest) {
        key += hex[byte >> 4];
        key += hex[byte & 15];
    }
    return key;
}

std::vector<char> readBytes(const fs::path& path, size_t limit) {
    auto size = fs::file_size(path);
    if (!size || size > limit) throw std::runtime_error("Incompatible save size. Original preserved.");
    std::vector<char> data(size);
    std::ifstream input(path, std::ios::binary);
    if (!input.read(data.data(), size)) throw std::runtime_error("Could not read save file");
    return data;
}

void atomicWrite(const fs::path& path, std::span<const char> bytes, bool replace = true) {
    fs::create_directories(path.parent_path());
    auto temp = path;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(bytes.data(), bytes.size());
    out.close();
    if (!out || !std::ranges::equal(readBytes(temp, bytes.size()), bytes) ||
        !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH |
            (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
        throw std::runtime_error("Write failed. Check space and permissions.");
}

std::string stamp() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char text[32];
    std::snprintf(text, sizeof text, "%04d-%02d-%02d %02d-%02d-%02d-%03d",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    return text;
}

void validateSize(size_t size, size_t capacity) {
    if (compatibleSave(size,capacity)) return;
    throw std::runtime_error("Incompatible save size. Original preserved.");
}
}

namespace {
fs::path slotPath(const fs::path& game, int id, bool deleted = false) {
    if (id < 1 || id > 9) throw std::runtime_error("Invalid profile");
    return game / (deleted ? "DeletedProfiles" : "Profiles") / (id == 1 ? "default" : std::to_string(id));
}

// Keep the short-lived directory lock outside the folder being moved. The
// regular profile.lock continues to protect gameplay, including older Players.
struct SlotGuard {
    HANDLE handle;
    SlotGuard(const fs::path& game, int id) {
        const auto path = slotPath(game,id);
        fs::create_directories(game);
        for (const auto& p : {path.parent_path(),path,game/"DeletedProfiles",slotPath(game,id,true)}) {
            const auto attributes = GetFileAttributesW(p.c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
                throw std::runtime_error("Cannot manage linked profiles.");
        }
        handle = CreateFileW((game/("profile-"+std::to_string(id)+".lock")).c_str(),
            GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if (handle == INVALID_HANDLE_VALUE) throw std::runtime_error("Profile busy or unavailable.");
    }
    SlotGuard(const SlotGuard&) = delete;
    ~SlotGuard() { CloseHandle(handle); }
};

void moveSlot(const fs::path& from,const fs::path& to) {
    fs::create_directories(to.parent_path());
    if (!MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Profile busy or destination unavailable.");
}
}

fs::path Save::gameFolder(const fs::path& root, std::span<char> rom) {
    return root / "Data" / hash(rom);
}

int Save::selected(const fs::path& game) {
    auto path = game / "active.json";
    if (!fs::exists(path)) return 1;
    auto config = Json::parse(readBytes(path, 4096));
    auto id = config.at("profile").get<int>();
    if (id < 1 || id > 9) throw std::runtime_error("Invalid active profile");
    return id;
}

Save::Save(const fs::path& game, int id, std::string coreVersion)
    : profile(id), game(game), version(std::move(coreVersion)) {
    if (id < 1 || id > 9) throw std::runtime_error("Invalid profile");
    SlotGuard guard(game,id);
    if (deleted(id)) throw std::runtime_error("Restore this profile from Switch profile first.");
    folder = slotPath(game,id);
    file = folder / "Saves" / "game.sav";
    fs::create_directories(file.parent_path());
    lock = CreateFileW((file.parent_path() / "profile.lock").c_str(), GENERIC_WRITE, 0,
        nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE)
        throw std::runtime_error("Profile already open or not writable");
}

void Save::remember() const {
    auto metadata = folder / "profile.json";
    if (!fs::exists(metadata)) {
        // Preserve the original native save before the first profile-aware launch.
        if (fs::exists(file)) {
            auto data = readBytes(file, 8*1024*1024);
            validateSize(data.size(), previous.size());
            backup();
        }
        atomicWrite(metadata, Json{{"id",profile},{"rom",game.filename().string()}}.dump(2), false);
    }
    atomicWrite(game / "active.json", Json{{"profile",profile}}.dump(2));
}

Save::~Save() { CloseHandle(lock); }

CheatGroups Save::cheatGroups() const {
    CheatGroups groups{};
    const auto path = folder / "cheats.json";
    if (!fs::exists(path)) return groups;
    auto data = Json::parse(readBytes(path,128*1024));
    if (data.at("rom") != game.filename().string() || data.at("profile") != profile)
        throw std::runtime_error("Cheats belong to another ROM or profile.");
    if (!data.contains("groups")) {
        groups[0].codes = data.at("codes").get<std::string>();
    } else {
        const auto& list = data.at("groups");
        if (!list.is_array() || list.size() > groups.size())
            throw std::runtime_error("Unsupported cheat group list.");
        for (size_t i=0; i<list.size(); ++i) {
            groups[i].name = list[i].at("name").get<std::string>();
            groups[i].codes = list[i].at("codes").get<std::string>();
        }
    }
    for (const auto& g : groups)
        if (g.name.size() > 22 || g.codes.size() > 4096)
            throw std::runtime_error("Invalid cheat group.");
    return groups;
}

void Save::saveCheats(const CheatGroups& groups) const {
    auto list = Json::array();
    for (const auto& g : groups) list.push_back({{"name",g.name},{"codes",g.codes}});
    atomicWrite(folder/"cheats.json",Json{{"profile",profile},{"rom",game.filename().string()},
        {"groups",list}}.dump(2));
}

std::string Save::profileName(int id) const {
    if (id < 1 || id > 9) throw std::runtime_error("Invalid profile");
    auto dir = slotPath(game,id,deleted(id));
    auto path = dir / "profile.json";
    if (!fs::exists(path) && !fs::exists(dir / "Saves" / "game.sav")) return {};
    if (fs::exists(path)) {
        auto meta = Json::parse(readBytes(path, 16384), nullptr, false);
        if (meta.is_object() && meta.contains("name") && meta["name"].is_string())
            return meta["name"].get<std::string>().substr(0, 22);
    }
    return "Profile " + std::to_string(id);
}

bool Save::deleted(int id) const {
    return fs::exists(slotPath(game,id,true));
}

void Save::duplicateTo(int id, size_t capacity) const {
    SlotGuard guard(game,id);
    const auto dest = slotPath(game,id);
    if (id == profile || deleted(id) || fs::exists(dest))
        throw std::runtime_error("Choose an unused profile.");
    if (!fs::exists(file)) throw std::runtime_error("Save in-game before duplicating.");
    const auto bytes = readBytes(file,8*1024*1024);
    validateSize(bytes.size(),capacity);
    const auto name = "Copy of " + profileName(profile).substr(0,14);
    const auto stage = game / ("copy-" + std::to_string(id) + "-" + stamp());
    if (!fs::create_directory(stage)) throw std::runtime_error("Cannot stage this copy.");
    try {
        atomicWrite(stage/"Saves"/"game.sav",bytes,false);
        atomicWrite(stage/"profile.json",Json{{"id",id},{"name",name},{"rom",game.filename().string()}}.dump(2),false);
        moveSlot(stage,dest);
    } catch (...) {
        std::error_code error;
        fs::remove(stage/"Saves"/"game.sav",error);
        fs::remove(stage/"profile.json",error);
        fs::remove(stage/"Saves",error);
        fs::remove(stage,error);
        throw;
    }
}

void Save::deleteProfile(int id) const {
    if (id == profile) throw std::runtime_error("Switch profiles before deleting this one.");
    SlotGuard guard(game,id);
    const auto path = slotPath(game,id);
    if (deleted(id) || profileName(id).empty()) throw std::runtime_error("Profile unavailable.");
    if (fs::exists(path/"Saves"/"profile.lock")) throw std::runtime_error("Profile in use.");
    // A second Player may have remembered this slot before closing.
    if (selected(game) == id)
        atomicWrite(game/"active.json",Json{{"profile",profile}}.dump(2));
    moveSlot(path,slotPath(game,id,true));
}

// A different Player can restore and reuse a slot while this menu is open.
// Confirm the directory identity shown in the picker before erasing anything.
uint64_t Save::deletedIdentity(int id) const {
    const auto path = slotPath(game,id,true);
    HANDLE h = CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,
        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (h == INVALID_HANDLE_VALUE) return 0;
    BY_HANDLE_FILE_INFORMATION info{};
    const bool ok = GetFileInformationByHandle(h,&info);
    CloseHandle(h);
    if (!ok || !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return 0;
    return (uint64_t(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
}

void Save::purgeProfile(int id, uint64_t expected) const {
    if (id == profile) throw std::runtime_error("Cannot erase the playing profile.");
    SlotGuard guard(game,id);
    const auto path = slotPath(game,id,true);
    if (!expected || deletedIdentity(id) != expected || fs::exists(slotPath(game,id)))
        throw std::runtime_error("Profile changed. Reopen the profile list.");
    if (fs::exists(path/"Saves"/"profile.lock"))
        throw std::runtime_error("Profile in use.");

    // Refuse junctions, symlinks and read-only entries before removing any files.
    std::vector<fs::path> entries;
    for (const auto& entry : fs::recursive_directory_iterator(path)) {
        const auto flags = GetFileAttributesW(entry.path().c_str());
        if (flags == INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT) ||
            (!(flags & FILE_ATTRIBUTE_DIRECTORY) && (flags & FILE_ATTRIBUTE_READONLY)))
            throw std::runtime_error("Cannot erase linked or protected files.");
        entries.push_back(entry.path());
    }
    if (fs::exists(path/"profile.json")) {
        const auto meta = Json::parse(readBytes(path/"profile.json",16384));
        if (meta.at("id") != id || meta.at("rom") != game.filename().string())
            throw std::runtime_error("Profile metadata does not match.");
    } else if (!fs::exists(path/"Saves"/"game.sav")) {
        throw std::runtime_error("Cannot identify this deleted profile.");
    }
    // Leave the identity file available for a retry if another file is busy.
    const auto metadata = path/"profile.json";
    for (auto it = entries.rbegin(); it != entries.rend(); ++it)
        if (*it != metadata) fs::remove(*it);
    fs::remove(metadata);
    if (!fs::remove(path)) throw std::runtime_error("Profile could not be erased.");
}

void Save::restoreProfile(int id) const {
    SlotGuard guard(game,id);
    const auto dest = slotPath(game,id);
    if (id == profile || fs::exists(dest) || !deleted(id))
        throw std::runtime_error("Cannot restore over another profile.");
    moveSlot(slotPath(game,id,true),dest);
}

void Save::renameProfile(int id, const std::string& name) const {
    if (id != profile) {
        Save other(game, id, version);
        other.renameProfile(id, name);
        return;
    }
    auto path = folder / "profile.json";
    if (name.size() > 22 || name.find_first_not_of(' ') == std::string::npos ||
        !std::ranges::all_of(name, [](unsigned char c) { return c >= 32 && c <= 126; }))
        throw std::runtime_error("Enter a name using up to 22 printable characters.");
    Json meta = fs::exists(path) ? Json::parse(readBytes(path, 16384)) :
        Json{{"id",profile},{"rom",game.filename().string()}};
    if (meta.at("id") != profile || meta.at("rom") != game.filename().string())
        throw std::runtime_error("Profile metadata does not match");
    if (!fs::exists(path) && fs::exists(file)) backup();
    meta["name"] = name;
    atomicWrite(path, meta.dump(2));
}

void Save::restore(std::span<char> ram) {
    if (fs::exists(file)) {
        auto data = readBytes(file, ram.size());
        validateSize(data.size(), ram.size());
        std::ranges::copy(data, ram.begin());
    }
    previous.assign(ram.begin(), ram.end());
}

void Save::flush(std::span<char> ram) {
    if (ram.empty() || std::ranges::equal(previous, ram)) return;
    atomicWrite(file, ram);
    previous.assign(ram.begin(), ram.end());
}

// Keep metadata and payload in one atomic file. Only native game.sav stays raw.
void Save::pack(const fs::path& path, std::span<const char> bytes, bool state, const std::string& previewId) const {
    Json meta = {{"format",1},{"rom",game.filename().string()},{"profile",profile},
        {"kind",state ? "state" : "save"},{"core",version},{"time",stamp()},{"sha256",hash(bytes)}};
    if (!previewId.empty()) meta["preview"] = previewId;
    std::string data = meta.dump() + "\n";
    data.append(bytes.data(), bytes.size());
    atomicWrite(path, data, state);
}

std::vector<char> Save::unpack(const fs::path& path, bool state) const {
#ifdef ROMGARDEN_AZAHAR_PROBE
    constexpr int stateMiB = 512;
#else
    constexpr int stateMiB = 32;
#endif
    auto data = readBytes(path, (state ? stateMiB : 16) * 1024 * 1024 + 4096);
    auto end = std::ranges::find(data, '\n');
    if (end == data.end() || end - data.begin() > 4096) throw std::runtime_error("Invalid metadata");
    auto meta = Json::parse(data.begin(), end);
    data.erase(data.begin(), end + 1);
    if (meta.at("format") != 1 || meta.at("rom") != game.filename().string() ||
        meta.at("profile") != profile || meta.at("kind") != (state ? "state" : "save") ||
        (state && meta.at("core") != version))
        throw std::runtime_error("Wrong game, profile or core version");
    if (data.empty() || meta.at("sha256") != hash(data)) throw std::runtime_error("Checksum failed");
    return data;
}

#ifdef ROMGARDEN_AZAHAR_PROBE
int Save::lastSlot() const {
    try {
        const auto path=folder/"last-slot.json";
        if (!fs::exists(path)) return 1;
        auto slot=Json::parse(readBytes(path,256)).at("slot").get<int>();
        return slot>=0 && slot<=9 ? slot : 1;
    } catch (const std::exception&) { return 1; }
}
void Save::rememberSlot(int slot) const {
    if (slot<0 || slot>9) throw std::runtime_error("Invalid slot");
    atomicWrite(folder/"last-slot.json",Json{{"slot",slot}}.dump());
}
#endif

fs::path Save::statePath(int slot) const {
    if (slot < 0 || slot > 9) throw std::runtime_error("Invalid slot");
    return folder / "States" / (slot ? "slot-" + std::to_string(slot) + ".state" : "quick.state");
}

uint64_t Save::playtime(int id) const {
    if (id < 1 || id > 9) return 0;
    try {
        auto path = slotPath(game,id,deleted(id)) / "profile.json";
        if (!fs::exists(path)) return 0;
        auto meta = Json::parse(readBytes(path,16384));
        if (meta.at("id") == id && meta.at("rom") == game.filename().string() &&
            meta["playedMs"].is_number_unsigned()) return meta["playedMs"].get<uint64_t>();
    } catch (const std::exception&) {}
    return 0;
}

void Save::recordPlay(uint64_t milliseconds) {
    auto path = folder / "profile.json";
    auto meta = Json::parse(readBytes(path,16384));
    if (meta.at("id") != profile || meta.at("rom") != game.filename().string() ||
        (meta.contains("playedMs") && !meta["playedMs"].is_number_unsigned()))
        throw std::runtime_error("Invalid profile timer.");
    auto old = meta.value("playedMs",uint64_t{0});
    if (milliseconds > UINT64_MAX - old) throw std::runtime_error("Invalid playtime.");
    if (!milliseconds) return;
    auto count = meta.value("sessionCount",uint64_t{0});
    auto longest = meta.value("longestMs",uint64_t{0});
    if (!meta.contains("sessions")) meta["sessions"] = Json::array();
    auto& recent = meta["sessions"];
    if (!recent.is_array() || recent.size() > 10 || count > old || longest > old ||
        (sessionMs && recent.empty()) || sessionMs > old)
        throw std::runtime_error("Invalid session history.");

    // A Save owns the profile lock until exit or a profile switch. Checkpoints
    // replace its last entry, even after pausing or restarting the core.
    if (!sessionMs) {
        if (recent.size() == 10) recent.erase(recent.begin());
        recent.push_back(Json::object());
        meta["sessionCount"] = count + 1;
    }
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    const auto duration = sessionMs + milliseconds;
    recent.back() = {{"at",std::chrono::duration_cast<std::chrono::milliseconds>(now).count()},
                     {"ms",duration}};
    meta["longestMs"] = std::max(longest,duration);
    meta["playedMs"] = old + milliseconds;
    const auto encoded = meta.dump(2);
    if (encoded.size() > 16384) throw std::runtime_error("Profile metadata too large.");
    atomicWrite(path,encoded);
    sessionMs = duration;
}

// Keep the raw state payload compatible. A stale or missing image cannot
// replace a good preview or prevent a state from loading.
void Save::writeState(int slot, std::span<const char> bytes, std::span<const uint16_t> frame,
                      unsigned width, unsigned height) {
    auto path = statePath(slot);
    std::string image;
    if (width && height && width <= 4096 && height <= 4096 &&
        frame.size() == size_t(width)*height && frame.size() <= maxPreviewPixels) {
        // Keep the original two-byte header for small frames. A zero width
        // marks the extended header with little-endian 16-bit dimensions.
        image.reserve(6 + frame.size()*2);
        auto append16 = [&](unsigned value) {
            image += char(value & 255);
            image += char(value >> 8);
        };
        if (width <= 164 && height <= 192) {
            image += char(width);
            image += char(height);
        } else {
            image += char(0);
            image += char(1);
            append16(width);
            append16(height);
        }
        for (auto pixel : frame) append16(pixel);
    }
    pack(path,bytes,true,image.empty() ? std::string{} : hash(image));
    if (!image.empty()) {
        try { atomicWrite(path += ".preview",image); }
        catch (const std::exception&) { throw std::runtime_error("State saved. Preview unavailable."); }
    }
}

StatePreview Save::preview(int slot) const {
    try {
        auto path = statePath(slot);
        std::ifstream input(path,std::ios::binary);
        char header[4096];
        if (!input.getline(header,sizeof header)) return {};
        const auto meta = Json::parse(header);
        if (!meta.contains("preview") || meta.at("profile") != profile ||
            meta.at("rom") != game.filename().string()) return {};
        auto data = readBytes(path += ".preview",6 + maxPreviewPixels*2);
        if (data.size() < 4 || meta["preview"] != hash(data)) return {};
        auto read16 = [&](size_t i) { return uint8_t(data[i]) | (uint8_t(data[i+1]) << 8); };
        int w = uint8_t(data[0]), h = uint8_t(data[1]);
        size_t offset = 2;
        if (!w) {
            if (h != 1 || data.size() < 6) return {};
            w = read16(2);
            h = read16(4);
            offset = 6;
        } else if (w > 164 || h > 192) return {};
        if (!w || !h || w > 4096 || h > 4096 || data.size() != offset + size_t(w)*h*2) return {};
        StatePreview result{w,h};
        result.pixels.reserve(size_t(w)*h);
        for (; offset < data.size(); offset += 2)
            result.pixels.push_back(uint16_t(read16(offset)));
        return result;
    } catch (const std::exception&) { return {}; }
}

std::vector<char> Save::readState(int slot) const {
    if (!fs::exists(statePath(slot))) throw std::runtime_error("Empty state slot");
    return unpack(statePath(slot), true);
}

std::string Save::stateTime(int slot) const {
    auto path = statePath(slot);
    if (!fs::exists(path)) return "Empty";
    std::ifstream input(path, std::ios::binary);
    char header[4096];
    if (!input.getline(header, sizeof header)) return "Unreadable";
    auto meta = Json::parse(header, nullptr, false);
    if (!meta.is_object() || !meta.contains("time") || !meta.at("time").is_string()) return "Invalid";
    return meta.at("time").get<std::string>().substr(0, 19);
}

std::vector<std::string> Save::backups() const {
    std::vector<std::string> list;
    auto dir = folder / "Backups";
    if (fs::exists(dir)) {
        for (const auto& entry : fs::directory_iterator(dir))
            if (entry.is_regular_file() && entry.path().extension() == ".backup")
                list.push_back(entry.path().stem().string());
    }
    std::ranges::sort(list, std::greater{});
    return list;
}

void Save::exportNative(const fs::path& destination) const {
    if (!fs::exists(file)) throw std::runtime_error("Save in-game before exporting.");
    if (fs::exists(destination)) throw std::runtime_error("Choose a new export filename.");
    auto bytes = readBytes(file,8*1024*1024);
    if (!CopyFileW(file.c_str(),destination.c_str(),TRUE))
        throw std::runtime_error("Export failed. Choose a new filename.");
    if (readBytes(destination,8*1024*1024) != bytes)
        throw std::runtime_error("Could not verify the exported save.");
}

void Save::importNative(const fs::path& source, size_t capacity) {
    auto bytes = readBytes(source,8*1024*1024);
    validateSize(bytes.size(),capacity);
    if (fs::exists(file)) {
        if (fs::equivalent(source,file)) throw std::runtime_error("Already the current save.");
        backup();
    }
    atomicWrite(file,bytes);
}

void Save::deleteBackup(const std::string& name) {
    const auto list = backups();
    if (name.empty() || std::ranges::find(list,name) == list.end())
        throw std::runtime_error("Backup missing.");
    const auto path = folder / "Backups" / (name+".backup");
    if (fs::is_symlink(path.parent_path()) || fs::is_symlink(path) || !fs::remove(path))
        throw std::runtime_error("Unable to delete backup.");
}


void Save::protect() {
    if (fs::exists(file)) backup();
}

void Save::backup() const {
    if (!fs::exists(file)) throw std::runtime_error("Save in-game first");
    auto bytes = readBytes(file, 8*1024*1024);
    auto name = stamp();
    auto path = folder / "Backups" / (name + ".backup");
    for (int i = 1; fs::exists(path); ++i)
        path = folder / "Backups" / (name + "-" + std::to_string(i) + ".backup");
    pack(path, bytes, false);
    if (unpack(path, false) != bytes) throw std::runtime_error("Backup verification failed");
}

std::string Save::latestUsable(size_t capacity) const {
    for (const auto& name : backups()) {
        try {
            auto bytes = unpack(folder / "Backups" / (name + ".backup"), false);
            validateSize(bytes.size(), capacity);
            return name;
        } catch (const std::exception&) {
            // Skip incomplete or incompatible backups, preserving them on disk.
        }
    }
    return {};
}

void Save::recover(const std::string& name, size_t capacity) {
    auto list = backups();
    if (std::ranges::find(list, name) == list.end()) throw std::runtime_error("Backup missing");
    auto bytes = unpack(folder / "Backups" / (name + ".backup"), false);
    validateSize(bytes.size(), capacity);
    if (fs::exists(file)) {
        auto current = fs::file_size(file);
        bool damaged = false;
        try { validateSize(current, capacity); }
        catch (const std::runtime_error&) { damaged = true; }
        if (damaged) {
            auto copy = folder / "Backups" / (stamp() + ".damaged");
            if (!fs::copy_file(file, copy) || fs::file_size(copy) != current ||
                (current && readBytes(file, 16 * 1024 * 1024) != readBytes(copy, 16 * 1024 * 1024)))
                throw std::runtime_error("Original could not be preserved");
        } else backup();
    }
    atomicWrite(file, bytes);
}
