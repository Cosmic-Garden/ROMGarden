#pragma once
#include "../shared/themes.hpp"

// The Player runs one game per process. Load the library choice at startup.
namespace ui {
inline themes::Palette palette = themes::palettes.front();
}
#include "settings.hpp"
#include "save.hpp"
#include <string>
#include <vector>

enum class SaveAction { None, Switch, DuplicateProfile, DeleteProfile, PurgeProfile, RestoreProfile, Store, Load, Backup, Recover, ImportSave, ApplyImport, ExportSave, DeleteBackup, Rename, Screenshot, OpenScreenshots, Restart, Shortcut,
                        ReadCodes, WriteCodes, ToggleCodes, RenameGroup };

struct StartupHint {
    bool dismissed{}, gamepad{};
    SDL_Texture* panel{};
    bool cachedPad{};
    SDL_GamepadType cachedType{};
    Uint64 started{};
    float opacity(Uint64 now) const {
        if (dismissed || now - started >= 4000) return 0.f;
        if (now - started <= 3400) return 1.f;
        return float(4000 - (now - started)) / 600.f;
    }
    bool draw(SDL_Renderer* renderer, const Settings& settings, SDL_Gamepad* pad, Uint64 now);
};

namespace ui { class Canvas; }

struct Menu {
    bool cheats{}, editingCodes{}, groupsLoaded{};
    int cheatRow{}, groupIndex{};
    CheatGroups groups{};
    const CheatGroup& group() const { return groups[groupIndex]; }
    std::string codeDraft;
    void typeCode(std::string_view input);
    int profile = 1, target = 1, slot = 0, backupIndex = 0;
    std::vector<std::string> backups;
    std::array<std::string, 10> stateTimes{}, names{}, times{};
    std::array<StatePreview,10> previews;
    std::string sessionTime;
    bool renaming{}, lowercase{}, confirmSwitch{}, confirmState{}, confirmDelete{};
    bool speedMenu{};
    int speedRow{};
    void handleSpeed(SDL_Scancode key, SDL_GamepadButton pad, bool select, bool back);
    int character{};
    std::string editName;
    void typeName(std::string_view input);
    void handlePicker(const SDL_Event& e, bool select, bool cancel);
    std::filesystem::path importPath;
    std::array<bool, SDL_GAMEPAD_AXIS_COUNT> importAxes{};
    mutable SDL_FRect panelBounds{};
    void clickImport(float x, float y);
    std::array<bool,10> deletedProfiles{};
    std::array<uint64_t,10> deletedIds{};
    SaveAction pending{}, action{}, profilePrompt{};
    bool handleSaves(bool select, bool up, bool down);
    bool active{}, disconnected{}, capturing{}, gamepad{};
    static constexpr int Home = 4;
    int page{}, row{}, homeRow{};
    int homeCount() const { return draft.isDS() ? 10 : 8; }
    bool pointHome(float x, float y, bool click);
    Settings draft;
    std::string notice;
    bool exitSelected{}, screenPreview{}, cancelPreview{};
    DsDisplay beforePreview{};
    bool confirmExit{}, exitFromGame{}, quit{}, confirmRestart{}, confirmShortcut{};
    void requestExit(const Settings& settings, bool controller);
    bool bindExit(int button);
    bool waitForCenter = true;
    SDL_GamepadButton held = SDL_GAMEPAD_BUTTON_INVALID;
    Uint64 repeatAt{};
    void moveStick(int x, int y, Uint64 now);

    void open(const Settings& settings, bool lostPad = false);
    // Returns true when the user chooses Save and resume.
    bool handle(SDL_Event event);
    void paint(ui::Canvas& canvas, SDL_Gamepad* pad) const;
    bool draw(SDL_Renderer* renderer, SDL_Gamepad* pad, SDL_Texture** cache = nullptr) const;
};
