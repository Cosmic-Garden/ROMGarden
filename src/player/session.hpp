#pragma once
#include "player.hpp"
#include "save.hpp"
#include "shortcut.hpp"
#include "cheats.hpp"
#include <memory>
#include <utility>
#include <chrono>
#include "../shared/game_lock.hpp"
#include <commdlg.h>

// Windows dialogs run on the Player thread while emulation is paused.
inline fs::path nativeDialog(SDL_Window* window, bool importing) {
    std::vector<wchar_t> buffer(32768);
    OPENFILENAMEW dlg{};
    dlg.lStructSize = sizeof(dlg);
    dlg.hwndOwner = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
    dlg.lpstrFilter = importing ? L"Raw saves (*.sav, *.srm)\0*.sav;*.srm\0" : L"Raw save (*.sav)\0*.sav\0";
    dlg.lpstrTitle = importing ? L"Import in-game save" : L"Export to a new save file";
    dlg.lpstrFile = buffer.data();
    dlg.nMaxFile = DWORD(buffer.size());
    dlg.lpstrDefExt = L"sav";
    dlg.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_DONTADDTORECENT |
        (importing ? OFN_FILEMUSTEXIST : 0);
    if (importing ? GetOpenFileNameW(&dlg) : GetSaveFileNameW(&dlg)) return buffer.data();
    if (CommDlgExtendedError()) throw std::runtime_error("Cannot open file picker.");
    return {};
}

// Accumulate elapsed wall time only while the core is advancing. Keep the
// unrounded counter so frequent pauses do not lose fractions of a second.
struct PlayClock {
    uint64_t started{}, elapsed{}, recorded{};
    bool running{};
    void update(uint64_t now, bool playing) {
        if (running && now >= started) elapsed += now - started;
        started = now;
        running = playing;
    }
    uint64_t milliseconds() const { return elapsed / 1000000; }
    void persist(Save& save) {
        const auto total = milliseconds();
        if (total > recorded) {
            save.recordPlay(total - recorded);
            recorded = total;
        }
    }
};

inline std::string durationText(uint64_t ms) {
    return std::to_string(ms/3600000) + "h " + std::to_string(ms/60000%60) + "m";
}

// The emulator stops advancing while the menu holds the current profile lock.
struct Session {
    Player& player;
    fs::path dll, game;
    std::span<char> rom;
    size_t capacity;
    std::unique_ptr<Core> core;
    std::unique_ptr<Save> save;
    fs::path romPath;
    bool refresh = true;
    PlayClock clock;
    void checkpoint() {
        save->flush(core->saveRam());
        try { clock.persist(*save); }
        catch (const std::exception&) { player.notify("Playtime could not be saved"); }
    }

    bool gbaCodes() const {
        if (!romPath.empty()) return _wcsicmp(romPath.extension().c_str(),L".gba") == 0;
        return rom.size() > 0xb2 && uint8_t(rom[0xb2]) == 0x96;
    }

    void processMenu() {
        auto& menu = player.menu;
        auto action = std::exchange(menu.action, SaveAction::None);
        if (action == SaveAction::Store || action == SaveAction::Load)
            player.notificationUntil = 0;
        bool screenshotSaved = false;
        bool restart = false;
        try {
            if (action == SaveAction::ReadCodes) {
                if (!menu.groupsLoaded) {
                    menu.groups = save->cheatGroups();
                    menu.groupsLoaded = true;
                }
                menu.cheatRow = 0;
                menu.cheats = true;
            } else if (action == SaveAction::RenameGroup || action == SaveAction::WriteCodes ||
                       action == SaveAction::ToggleCodes) {
                auto updated = menu.groups;
                auto& group = updated[menu.groupIndex];
                const bool wasEnabled = group.enabled;
                if (action == SaveAction::RenameGroup) {
                    group.name = menu.editName;
                } else if (action == SaveAction::WriteCodes) {
                    group.codes.clear();
                    if (!menu.codeDraft.empty()) {
                        for (const auto& line : cheatLines(menu.codeDraft,gbaCodes(),player.ds)) {
                            if (!group.codes.empty()) group.codes += '+';
                            group.codes += line;
                        }
                    }
                    group.enabled = false;
                } else group.enabled = !group.enabled;

                if (action != SaveAction::ToggleCodes) save->saveCheats(updated);
                if (wasEnabled != group.enabled)
                    core->setCheats(activeCodes(updated,gbaCodes(),player.ds));
                menu.groups = std::move(updated);
                menu.editingCodes = false;
                if (action == SaveAction::RenameGroup) menu.notice = "Group renamed.";
                else if (action == SaveAction::WriteCodes)
                    menu.notice = menu.group().codes.empty() ? "Group cleared." : "Saved. Enable this group to apply it.";
                else menu.notice = menu.group().enabled ? "Sent to core. Check the effect in-game." : "Group disabled.";
            } else if (action == SaveAction::Shortcut) {
                shortcuts::create(shortcuts::desktop(), romPath, game, save->profile);
                menu.notice = "Desktop shortcut created for this profile.";
            } else if (action == SaveAction::Restart) {
                restart = true;
            } else if (action == SaveAction::OpenScreenshots) {
                shortcuts::openFolder(game / "Screenshots");
            } else if (action == SaveAction::Screenshot) {
                if (player.frame.empty()) throw std::runtime_error("Wait for the first game frame.");
                auto dir = game / "Screenshots";
                fs::create_directories(dir);
                auto path = dir / ("P" + std::to_string(save->profile) + "-" +
                    std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".bmp");
                if (fs::exists(path)) throw std::runtime_error("Screenshot already exists. Try again.");
                auto image = SDL_CreateSurfaceFrom(player.width, player.height, SDL_PIXELFORMAT_RGB565,
                    player.frame.data(), int(player.width * 2));
                check(image != nullptr);
                bool ok = SDL_SaveBMP(image, reinterpret_cast<const char*>(path.u8string().c_str()));
                SDL_DestroySurface(image);
                check(ok);
                screenshotSaved = true;
                menu.notice = "Saved. Choose Open screenshots folder to view.";
            } else if (action == SaveAction::DuplicateProfile) {
                save->duplicateTo(menu.target,capacity);
                menu.notice = "In-game save copied. Select to switch.";
            } else if (action == SaveAction::DeleteProfile) {
                save->deleteProfile(menu.target);
                menu.notice = "Profile deleted. Select to restore.";
            } else if (action == SaveAction::PurgeProfile) {
                save->purgeProfile(menu.target,menu.deletedIds[menu.target]);
                menu.notice = "Profile permanently deleted. Slot available.";
            } else if (action == SaveAction::RestoreProfile) {
                save->restoreProfile(menu.target);
                menu.notice = "Profile restored. Select to switch.";
            } else if (action == SaveAction::Rename) {
                save->renameProfile(menu.target, menu.editName);
                menu.notice = "Profile name saved.";
            } else if (action == SaveAction::Switch) {
                // Lock and validate the destination while the original session is still intact.
                auto target = std::make_unique<Save>(game, menu.target, core->version());
                std::vector<char> scratch(capacity);
                target->restore(scratch);
                target->remember();
                save = std::move(target);
                clock = {};
                restart = true;
            } else if (action == SaveAction::Recover) {
                save->recover(menu.backups.at(menu.backupIndex), capacity);
                restart = true;
            } else if (action == SaveAction::ImportSave || action == SaveAction::ExportSave) {
                const bool importing = action == SaveAction::ImportSave;
                const auto path = nativeDialog(player.window,importing);
                if (path.empty()) menu.notice = "Cancelled.";
                else if (!importing) {
                    save->exportNative(storagePath(path));
                    menu.notice = "In-game save exported and verified.";
                } else {
                    menu.importPath = path;
                    menu.importAxes.fill(false);
                    menu.gamepad = false;
                    menu.pending = SaveAction::ImportSave;
                    menu.waitForCenter = true;
                }
            } else if (action == SaveAction::ApplyImport) {
                auto path = std::exchange(menu.importPath,fs::path{});
                if (path.empty()) throw std::runtime_error("Choose a save first.");
                save->importNative(storagePath(path),capacity);
                restart = true;
            } else if (action == SaveAction::DeleteBackup) {
                save->deleteBackup(menu.backups.at(menu.backupIndex));
                menu.notice = "Backup deleted.";
            } else if (action == SaveAction::Backup) {
                save->backup();
                menu.notice = "In-game save backed up and verified.";
            } else if (action == SaveAction::Store) {
                save->writeState(menu.slot, core->snapshot(), player.frame, player.width, player.height);
                menu.notice = "State saved to " + (menu.slot ? "Slot " + std::to_string(menu.slot) : "Quick") + ".";
            } else if (action == SaveAction::Load) {
                auto state = save->readState(menu.slot);
                auto before = core->snapshot();
                save->protect();
                if (!core->loadState(state)) {
                    if (!core->loadState(before)) {
                        core.reset();
                        throw std::runtime_error("Cannot restore session. Restart the Player.");
                    }
                    throw std::runtime_error("Core rejected this state.");
                }
                player.resume();
                if (!menu.active)
                    player.notify(menu.slot ? "Loaded Slot " + std::to_string(menu.slot) : "Loaded Quick");
            }
            if (!restart && menu.active && menu.page == 3 &&
                (refresh || action != SaveAction::None)) {
                refresh = false;
                menu.sessionTime = durationText(clock.milliseconds());
                for (int i = 0; i < 10; ++i) {
                    menu.previews[i] = save->preview(i);
                    if (i) menu.times[i] = durationText(save->playtime(i));
                    menu.stateTimes[i] = save->stateTime(i);
                    if (i) {
                        menu.deletedProfiles[i] = save->deleted(i);
                        menu.deletedIds[i] = menu.deletedProfiles[i] ? save->deletedIdentity(i) : 0;
                        menu.names[i] = save->profileName(i);
                    }
                }
                menu.backups = save->backups();
                menu.backupIndex = 0;
            }
        } catch (const std::exception& e) {
            if (!core) throw;
            menu.notice = e.what();
        }
        if (!menu.active && action == SaveAction::Screenshot)
            player.notify(screenshotSaved ? "Screenshot saved" : "Screenshot failed");
        if (restart) {
            // Unload all mGBA globals before opening another profile.
            core.reset();
            core = std::make_unique<Core>(dll, player);
            core->load(rom);
            menu.groupsLoaded = false;
            menu.groupIndex = 0;
            menu.groups = {};
            save->restore(core->saveRam());
            menu.profile = menu.target = save->profile;
            menu.backups.clear();
            menu.backupIndex = 0;
            refresh = true;
            std::ranges::fill(player.recent, 0);
            player.resume();
            if (action == SaveAction::ApplyImport) player.notify("In-game save imported");
        }
    }
};
