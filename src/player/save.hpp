#pragma once
#include <filesystem>
#include <array>
#include <span>
#include <cstdint>
#include <string>
#include <vector>

struct CheatGroup {
    std::string name, codes;
    bool enabled{}; // Session only.
};
using CheatGroups = std::array<CheatGroup,10>;

struct StatePreview {
    int width{}, height{};
    std::vector<uint16_t> pixels;
};

class Save {
public:
    static std::filesystem::path gameFolder(const std::filesystem::path& root, std::span<char> rom);
    static int selected(const std::filesystem::path& game);
    Save(const std::filesystem::path& game, int profile, std::string coreVersion);
    const int profile;
    void remember() const;
    CheatGroups cheatGroups() const;
    void saveCheats(const CheatGroups& groups) const;
    std::string profileName(int id) const;
    bool deleted(int id) const;
    void duplicateTo(int id, size_t capacity) const;
    void deleteProfile(int id) const;
    void restoreProfile(int id) const;
    uint64_t deletedIdentity(int id) const;
    void purgeProfile(int id, uint64_t expected) const;
    void renameProfile(int id, const std::string& name) const;
    Save(const Save&) = delete;
    Save& operator=(const Save&) = delete;
    ~Save();
    void restore(std::span<char> ram);
    void flush(std::span<char> ram);
    void recordPlay(uint64_t milliseconds);
    uint64_t playtime(int id) const;
    void writeState(int slot, std::span<const char> bytes,
                    std::span<const uint16_t> frame = {}, unsigned width = 0, unsigned height = 0);
    StatePreview preview(int slot) const;
    std::vector<char> readState(int slot) const;
    std::string stateTime(int slot) const;
#ifdef ROMGARDEN_AZAHAR_PROBE
    int lastSlot() const;
    void rememberSlot(int slot) const;
#endif
    std::vector<std::string> backups() const;
    void exportNative(const std::filesystem::path& destination) const;
    void importNative(const std::filesystem::path& source, size_t capacity);
    void deleteBackup(const std::string& name);
    void backup() const;
    void protect();
    void recover(const std::string& name, size_t capacity);
    std::string latestUsable(size_t capacity) const;
private:
    std::filesystem::path game, folder;
    std::string version;
    std::filesystem::path statePath(int slot) const;
    void pack(const std::filesystem::path& path, std::span<const char> bytes, bool state,
              const std::string& previewId = {}) const;
    std::vector<char> unpack(const std::filesystem::path& path, bool state) const;
    std::filesystem::path file;
    void* lock;
    uint64_t sessionMs{};
    std::vector<char> previous;
};
