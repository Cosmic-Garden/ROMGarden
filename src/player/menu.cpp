#include "menu_canvas.hpp"
#include "menu.hpp"
#include <algorithm>
#include <cctype>

namespace {
constexpr const char* pages[] = {"Playback", "Keyboard", "Gamepad", "Saves"};
constexpr const char* saveRows[] = {"Save state", "Load state",
    "Back up in-game save", "Restore backup", "Switch profile", "Take screenshot", "Open screenshots folder",
    "Create desktop shortcut",
    "Cheat codes", "Import in-game save", "Export in-game save", "Restart game", "Exit game", "Save and exit"};
constexpr const char* options[] = {
    "Fast-forward", "Volume", "Mute", "Display", "Integer scaling", "Pause unfocused",
    "Mute unfocused", "Pause minimized", "Pause on disconnect", "Left stick", "Stick deadzone",
    "Show startup hints","DS layout","Screen gap","Swap screens"};
constexpr const char* layouts[] = {"Vertical","Horizontal","Hybrid 2:1","Hybrid 3:1","Single"};
int optionCount(const Settings& s) { return int(std::size(options)) - (s.isDS() ? 0 : 3); }
constexpr const char* speedRows[] = {"Speed", "Activation", "Audio", "Show indicator",
    "Keyboard", "Gamepad", "Back"};
constexpr const char* actions[] = {"B", "Select", "Start", "Up", "Down", "Left", "Right", "A", "L", "R", "X", "Y"};
constexpr Button order[] = {Up, Down, Left, Right, A, B, Select, Start, L, R, DsX, DsY};
constexpr const char* modes[] = {"Windowed", "Borderless fullscreen"};
static_assert(std::size(order) == DsCount);

template<class T> void bind(std::vector<T>& values, int row, T value) {
    auto found = std::find(values.begin(), values.end(), value);
    if (found != values.end()) *found = values[row];
    values[row] = value;
}

void change(Settings& s, int row, int direction) {
    switch (row) {
    case 1: s.volume = std::clamp(s.volume + direction * 5, 0, 100); break;
    case 2: s.muted = !s.muted; break;
    case 3: s.display = !s.display; break;
    case 4: s.integerScale = !s.integerScale; break;
    case 5: s.pauseBackground = !s.pauseBackground; break;
    case 6: s.muteBackground = !s.muteBackground; break;
    case 7: s.pauseMinimized = !s.pauseMinimized; break;
    case 8: s.pauseDisconnect = !s.pauseDisconnect; break;
    case 9: s.stick = !s.stick; break;
    case 10: s.deadzone = std::clamp(s.deadzone + direction * 5, 5, 95); break;
    case 11: s.startupHints = !s.startupHints; break;
    case 12: s.screens.layout = (s.screens.layout + direction + 5) % 5; break;
    case 13: s.screens.gap = std::clamp(s.screens.gap + direction * 4,0,32); break;
    case 14: s.screens.swap = !s.screens.swap; break;
    }
}

std::string option(const Settings& s, int row) {
    auto flag = [](bool v) { return v ? "On" : "Off"; };
    switch (row) {
    case 1: return std::to_string(s.volume) + "%";
    case 2: return flag(s.muted);
    case 3: return modes[s.display];
    case 4: return flag(s.integerScale);
    case 5: return flag(s.pauseBackground);
    case 6: return flag(s.muteBackground);
    case 7: return flag(s.pauseMinimized);
    case 8: return flag(s.pauseDisconnect);
    case 9: return flag(s.stick);
    case 10: return std::to_string(s.deadzone) + "%";
    case 11: return flag(s.startupHints);
    case 12: return layouts[s.screens.layout];
    case 13: return s.screens.layout == 4 ? "Hidden" : std::to_string(s.screens.gap) + " px";
    case 14: return flag(s.screens.swap);
    default: return s.speedLabel() + "  >";
    }
}
}

void Menu::open(const Settings& settings, bool lostPad) {
    if (!active) {
        draft = settings;
        page = Home;
        homeRow = 0;
        row = 0;
        notice.clear();
    }
    active = true;
    pending = action = SaveAction::None;
    renaming = false;
    cheats = editingCodes = false;
    speedMenu = false;
    target = profile;
    exitSelected = screenPreview = cancelPreview = false;
    confirmExit = false;
    confirmRestart = confirmShortcut = false;
    importPath.clear();
    profilePrompt = SaveAction::None;
    confirmSwitch = confirmState = confirmDelete = false;
    exitFromGame = false;
    waitForCenter = true;
    capturing = false;
    disconnected = lostPad;
}

void Menu::requestExit(const Settings& settings, bool controller) {
    open(settings);
    gamepad = controller;
    confirmExit = exitFromGame = true;
}

void Menu::moveStick(int x, int y, Uint64 now) {
    // The import prompt tracks real axis events, not held navigation repeats.
    if (pending == SaveAction::ImportSave) return;
    if (capturing || profilePrompt != SaveAction::None || confirmSwitch || confirmDelete || confirmRestart || confirmShortcut) {
        waitForCenter = true;
        return;
    }
    int strength = std::max(std::abs(x), std::abs(y));
    if (strength < 10000) {
        held = SDL_GAMEPAD_BUTTON_INVALID;
        waitForCenter = false;
        return;
    }
    if (waitForCenter || strength < 17000) return;
    auto direction = std::abs(x) > std::abs(y)
        ? (x < 0 ? SDL_GAMEPAD_BUTTON_DPAD_LEFT : SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
        : (y < 0 ? SDL_GAMEPAD_BUTTON_DPAD_UP : SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    bool repeat = held == direction;
    bool vertical = direction == SDL_GAMEPAD_BUTTON_DPAD_UP || direction == SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    // Holding sideways should never toggle an option back and forth.
    bool adjustable = (speedMenu ? speedRow == 0 : page==Home ? (row==2 || row==4) : !page && (row == 1 || row == 10)) || pending != SaveAction::None;
    if (repeat && (now < repeatAt || (!vertical && !adjustable))) return;
    held = direction;
    repeatAt = now + (repeat ? 125 : 380);
    SDL_Event e{};
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    e.gbutton.button = static_cast<Uint8>(direction);
    handle(e);
}

bool Menu::bindExit(int button) {
    if (button == draft.shotPad) {
        notice = "Assigned to screenshot. Choose another button.";
        return false;
    }
    if (speedMenu && capturing && speedRow == 5) {
        if (button == draft.exitPad || std::ranges::find(draft.buttons,button) != draft.buttons.end()) {
            notice = "Already assigned. Choose another button.";
            return false;
        }
        draft.speedPad = button;
        notice.clear();
        capturing = false;
        return true;
    }
    if (!capturing || page != 2 || row != int(draft.buttons.size())) return false;
    if (std::ranges::find(draft.buttons, button) != draft.buttons.end()) {
        notice = "Already assigned. Choose an unused button.";
        return false;
    }
    if (button == draft.speedPad && draft.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
        notice = "Assigned to fast-forward. Choose another button.";
        return false;
    }
    if (button == draft.speedPad) draft.speedPad = draft.exitPad;
    draft.exitPad = button;
    notice.clear();
    capturing = false;
    return true;
}

bool Menu::handleSaves(bool select, bool up, bool down) {
    if (action != SaveAction::None) return false;
    constexpr int count = int(std::size(saveRows));
    if (up || down) row = (row + count + (up ? -1 : 1)) % count;
    if (!select) return false;
    notice.clear();
    waitForCenter = true;
    switch (row) {
    case 0: pending = SaveAction::Store; break;
    case 1: pending = SaveAction::Load; break;
    case 2: action = SaveAction::Backup; break;
    case 3:
        if (backups.empty()) notice = "No backups for this profile.";
        else { backupIndex = 0; pending = SaveAction::Recover; }
        break;
    case 4: target = profile; pending = SaveAction::Switch; break;
    case 5: action = SaveAction::Screenshot; break;
    case 6: action = SaveAction::OpenScreenshots; break;
    case 7: confirmShortcut = true; break;
    case 8:
        action = SaveAction::ReadCodes;
        break;
    case 9: action = SaveAction::ImportSave; break;
    case 10: action = SaveAction::ExportSave; break;
    case 11: confirmRestart = true; break;
    case 12: confirmExit = true; break;
    case 13: return true;
    }
    return false;
}

void Menu::typeCode(std::string_view input) {
    std::string next;
    for (unsigned char c : input) {
        if (c == '\r') c = '\n';
        if (c == '\n' || c == '+') {
            if ((!next.empty() && next.back() == '+') || (next.empty() && codeDraft.ends_with('+'))) continue;
            c = '+';
        }
        if (!std::isxdigit(c) && c != '+' && c != '-' && c != ' ' && c != '\t') {
            notice = "Use hex digits, spaces, hyphens and + only.";
            return;
        }
        if (next.size()+codeDraft.size() >= 4096) { notice = "Code group too long."; return; }
        next += c == '\t' ? ' ' : char(std::toupper(c));
    }
    codeDraft += next;
    notice.clear();
}

void Menu::typeName(std::string_view input) {
    for (unsigned char c : input)
        if (c >= 32 && c <= 126 && editName.size() < 22) editName += char(c);
    notice.clear();
}

namespace {
constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -_.";
char characterAt(int index, bool lower) {
    char c = letters[index];
    return lower ? char(std::tolower(static_cast<unsigned char>(c))) : c;
}
}

void Menu::clickImport(float x, float y) {
    if (pending != SaveAction::ImportSave || panelBounds.w <= 0 || panelBounds.h <= 0) return;
    x = (x-panelBounds.x)*480/panelBounds.w;
    y = (y-panelBounds.y)*344/panelBounds.h;
    if (y < 260 || y >= 302) return;
    const bool accept = x >= 32 && x < 268;
    const bool cancel = x >= 284 && x < 448;
    if (accept || cancel) handlePicker(SDL_Event{},accept,cancel);
}

void Menu::handlePicker(const SDL_Event& e, bool select, bool cancel) {
    auto key = e.type == SDL_EVENT_KEY_DOWN ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    int pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? e.gbutton.button : -1;
    bool up = key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP;
    bool down = key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN;
    bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
    bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
    int delta = (up || left) ? -1 : (down || right) ? 1 : 0;
    if (action != SaveAction::None) return;
    notice.clear();
    if (pending == SaveAction::ImportSave) {
        if (cancel || select) {
            pending = SaveAction::None;
            waitForCenter = true;
            if (cancel) importPath.clear();
            else action = SaveAction::ApplyImport;
        }
        return;
    }
    if (confirmDelete) {
        if (select) {
            action = SaveAction::DeleteBackup;
            pending = SaveAction::None;
        }
        if (select || cancel) { confirmDelete = false; waitForCenter = true; }
        return;
    }
    if (pending == SaveAction::Recover && (key == SDL_SCANCODE_DELETE || pad == SDL_GAMEPAD_BUTTON_WEST)) {
        confirmDelete = true;
        waitForCenter = true;
        return;
    }
    if (confirmState) {
        if (select) {
            action = pending;
            pending = SaveAction::None;
        }
        if (select || cancel) { confirmState = false; waitForCenter = true; }
        return;
    }
    if (profilePrompt != SaveAction::None) {
        if (select || cancel) {
            if (select && !cancel) action = profilePrompt;
            profilePrompt = SaveAction::None;
            waitForCenter = true;
        }
        return;
    }
    if (confirmSwitch) {
        if (select) {
            action = SaveAction::Switch;
            pending = SaveAction::None;
        }
        if (select || cancel) {
            confirmSwitch = false;
            waitForCenter = true;
        }
        return;
    }
    if (cancel) {
        if (renaming) {
            renaming = false;
            if (cheats) pending = SaveAction::None;
        }
        else pending = SaveAction::None;
        waitForCenter = true;
        return;
    }
    if (renaming) {
        if (key == SDL_SCANCODE_RETURN || pad == SDL_GAMEPAD_BUTTON_START) {
            if (editName.find_first_not_of(' ') == std::string::npos) {
                notice = "Enter a name first.";
                return;
            }
            editName = editName.substr(0, editName.find_last_not_of(' ') + 1);
            editName.erase(0, editName.find_first_not_of(' '));
            action = cheats ? SaveAction::RenameGroup : SaveAction::Rename;
            if (cheats) pending = SaveAction::None;
            renaming = false;
        } else if (key == SDL_SCANCODE_BACKSPACE || pad == SDL_GAMEPAD_BUTTON_NORTH) {
            if (!editName.empty()) editName.pop_back();
        } else if (pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) lowercase = !lowercase;
        else if (pad == SDL_GAMEPAD_BUTTON_SOUTH) typeName(std::string(1,characterAt(character, lowercase)));
        else if (delta) character = (character + 40 + delta * ((up || down) ? 10 : 1)) % 40;
        return;
    }
    if (pending == SaveAction::Switch) {
        target = 1 + (target - 1 + delta + 9) % 9;
        if (deletedProfiles[target]) {
            if (key == SDL_SCANCODE_DELETE || pad == SDL_GAMEPAD_BUTTON_NORTH)
                profilePrompt = SaveAction::PurgeProfile;
            else if (select) profilePrompt = SaveAction::RestoreProfile;
            return;
        }
        if (target != profile) {
            const bool empty = names[target].empty();
            if (pad == SDL_GAMEPAD_BUTTON_NORTH ||
                key == (empty ? SDL_SCANCODE_D : SDL_SCANCODE_DELETE)) {
                profilePrompt = empty ? SaveAction::DuplicateProfile : SaveAction::DeleteProfile;
                return;
            }
        }
        if (key == SDL_SCANCODE_F2 || pad == SDL_GAMEPAD_BUTTON_WEST) {
            renaming = true;
            editName = names[target];
            character = 0;
            lowercase = false;
            waitForCenter = true;
            return;
        }
        if (select) {
            if (target == profile) notice = "This profile is already active.";
            else confirmSwitch = true;
        }
        return;
    } else if (pending == SaveAction::Recover) {
        int count = int(backups.size());
        backupIndex = (backupIndex + delta + count) % count;
    } else {
        slot = (slot + delta + 10) % 10;
        if (select && pending == SaveAction::Load && stateTimes[slot] == "Empty") {
            notice = "Empty slot. Choose a saved state.";
            return;
        }
        if (select) { confirmState = true; waitForCenter = true; }
        return;
    }
    if (select) {
        action = pending;
        pending = SaveAction::None;
        waitForCenter = true;
    }
}

void Menu::handleSpeed(SDL_Scancode key, SDL_GamepadButton pad, bool select, bool back) {
    notice.clear();
    if (capturing) {
        if (back) capturing = false;
        else if (speedRow == 4 && key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key)) {
            if (key == draft.shotKey || key == draft.exitKey || std::ranges::find(draft.keys,key) != draft.keys.end())
                notice = "Already assigned. Choose another key.";
            else {
                draft.speedKey = key;
                capturing = false;
            }
        } else if (speedRow == 5 && pad != SDL_GAMEPAD_BUTTON_INVALID) bindExit(pad);
        return;
    }
    if (back || pad == SDL_GAMEPAD_BUTTON_EAST || (speedRow == 6 && select)) {
        speedMenu = false;
        waitForCenter = true;
        return;
    }
    if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) speedRow = (speedRow+6)%7;
    if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) speedRow = (speedRow+1)%7;
    bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
    bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
    if (!left && !right && !select) return;
    switch (speedRow) {
    case 0:
        if (left) draft.speedSteps = !draft.speedSteps ? 16 : std::max(3, draft.speedSteps-1);
        else if (draft.speedSteps) draft.speedSteps = draft.speedSteps == 16 ? 0 : draft.speedSteps+1;
        break;
    case 1: draft.toggleSpeed = !draft.toggleSpeed; break;
    case 2: if (draft.speedSteps) {
        int mode = !draft.speedAudio ? 2 : draft.keepPitch ? 0 : 1;
        mode = (mode + (left ? 2 : 1)) % 3;
        draft.speedAudio = mode != 2;
        draft.keepPitch = mode == 0;
    } break;
    case 3: draft.speedIndicator = !draft.speedIndicator; break;
    case 4: case 5: capturing = select; break;
    }
}

bool Menu::pointHome(float x, float y, bool click) {
    if ((page!=Home && !confirmExit) || speedMenu || panelBounds.w<=0 || panelBounds.h<=0) return false;
    if (screenPreview) {
        const SDL_FPoint point{x,y};
        if (!click || !SDL_PointInRectFloat(&point,&panelBounds)) return false;
        SDL_Event e{};
        e.type=SDL_EVENT_KEY_DOWN;
        bool left=x<panelBounds.x+panelBounds.w/2;
        e.key.scancode=y<panelBounds.y+panelBounds.h/2 ?
            (left ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT) :
            (left ? SDL_SCANCODE_RETURN : SDL_SCANCODE_ESCAPE);
        return handle(e);
    }
    x = (x-panelBounds.x)*480/panelBounds.w;
    y = (y-panelBounds.y)*344/panelBounds.h;
    if (confirmExit) {
        if (x<32 || x>=448 || (x>=232 && x<248) || y<200 || y>=242) return false;
        gamepad=false;
        exitSelected=x>=248;
        if (click) {
            SDL_Event e{};
            e.type=SDL_EVENT_KEY_DOWN;
            e.key.scancode=SDL_SCANCODE_RETURN;
            return handle(e);
        }
        return false;
    }
    const int step = draft.isDS() ? 24 : 29;
    if (x<18 || x>=462 || y<36 || y>=36+homeCount()*step) return false;
    row = int(y-36)/step;
    gamepad = false;
    if (!click) return false;
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_RETURN;
    if ((row==2 || row==4) && x>=300)
        event.key.scancode = x<428 ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT;
    return handle(event);
}

bool Menu::handle(SDL_Event e) {
    if (pending == SaveAction::ImportSave) {
        if (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.motion.xrel || e.motion.yrel)
                gamepad = false;
            return false;
        }
        if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && e.gaxis.axis < importAxes.size()) {
            auto& moved = importAxes[e.gaxis.axis];
            const int strength = std::abs(int(e.gaxis.value));
            if (strength < 10000) moved = false;
            if (!moved && strength >= 17000) moved = gamepad = true;
            return false;
        }
    }
    // Menu actions use the printed A/B. Binding capture keeps physical buttons.
    if (!capturing && e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && draft.family == controls::Layout::Nintendo) {
        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST) e.gbutton.button = SDL_GAMEPAD_BUTTON_SOUTH;
        else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH) e.gbutton.button = SDL_GAMEPAD_BUTTON_EAST;
    }
    const int rows = page ? int(draft.keys.size()) : optionCount(draft);
    const int resetRow = rows + (page ? 2 : 1);
    auto key = e.type == SDL_EVENT_KEY_DOWN ? e.key.scancode : SDL_SCANCODE_UNKNOWN;
    auto pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ?
        static_cast<SDL_GamepadButton>(e.gbutton.button) : SDL_GAMEPAD_BUTTON_INVALID;
    if (e.type == SDL_EVENT_KEY_DOWN && e.key.repeat) return false;
    gamepad = pad != SDL_GAMEPAD_BUTTON_INVALID;
    bool back = key == SDL_SCANCODE_ESCAPE || reserved(pad) || key == SDL_SCANCODE_F1 ||
        (pad == SDL_GAMEPAD_BUTTON_LEFT_STICK && draft.leftStickFree());
    bool select = key == SDL_SCANCODE_RETURN || pad == SDL_GAMEPAD_BUTTON_SOUTH;
    if (cheats && renaming) {
        handlePicker(e,select,back || pad == SDL_GAMEPAD_BUTTON_EAST);
        return false;
    }
    if (cheats) {
        if (action != SaveAction::None) return false;
        notice.clear();
        if (back || pad == SDL_GAMEPAD_BUTTON_EAST) {
            if (editingCodes) editingCodes = false;
            else cheats = false;
        } else if (editingCodes) {
            if (select) action = SaveAction::WriteCodes;
            else if (key == SDL_SCANCODE_DELETE || pad == SDL_GAMEPAD_BUTTON_WEST) codeDraft.clear();
            else if (key == SDL_SCANCODE_BACKSPACE && !codeDraft.empty()) codeDraft.pop_back();
            else if ((key == SDL_SCANCODE_V && (e.key.mod & SDL_KMOD_CTRL)) || pad == SDL_GAMEPAD_BUTTON_NORTH) {
                if (auto text = SDL_GetClipboardText()) {
                    typeCode(text);
                    SDL_free(text);
                }
            }
        } else if (key == SDL_SCANCODE_F2 || pad == SDL_GAMEPAD_BUTTON_WEST) {
            pending = SaveAction::RenameGroup;
            renaming = waitForCenter = true;
            editName = group().name;
            character = 0;
            lowercase = false;
        } else if (key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT)
            groupIndex = (groupIndex+int(groups.size())-1)%int(groups.size());
        else if (key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
            groupIndex = (groupIndex+1)%int(groups.size());
        else if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) cheatRow = (cheatRow+2)%3;
        else if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) cheatRow = (cheatRow+1)%3;
        else if (select && cheatRow == 0) {
            editingCodes = true;
            codeDraft = group().codes;
        } else if (select && cheatRow == 1) action = SaveAction::ToggleCodes;
        else if (select) cheats = false;
        return false;
    }
    if (speedMenu) {
        handleSpeed(key,pad,select,back);
        return false;
    }
    if (pending != SaveAction::None) {
        handlePicker(e, select, back || pad == SDL_GAMEPAD_BUTTON_EAST);
        return false;
    }
    if (confirmRestart || confirmShortcut) {
        if (select) action = confirmRestart ? SaveAction::Restart : SaveAction::Shortcut;
        if (select || back || pad == SDL_GAMEPAD_BUTTON_EAST)
            confirmRestart = confirmShortcut = false;
        return false;
    }
    if (screenPreview) {
        const int dx=int(key==SDL_SCANCODE_RIGHT || pad==SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
                    -int(key==SDL_SCANCODE_LEFT || pad==SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        if (dx) change(draft,row==5 ? 12 : 14,dx);
        if (key==SDL_SCANCODE_UP || key==SDL_SCANCODE_DOWN ||
            pad==SDL_GAMEPAD_BUTTON_DPAD_UP || pad==SDL_GAMEPAD_BUTTON_DPAD_DOWN)
            change(draft,14,1);
        if (select || back || pad==SDL_GAMEPAD_BUTTON_EAST) {
            cancelPreview=!select;
            if (cancelPreview) draft.screens=beforePreview;
            screenPreview=false;
            waitForCenter=true;
        }
        return false;
    }
    if (confirmExit) {
        if (key==SDL_SCANCODE_LEFT || key==SDL_SCANCODE_RIGHT ||
            pad==SDL_GAMEPAD_BUTTON_DPAD_LEFT || pad==SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
            exitSelected=!exitSelected;
        if (select && exitSelected) quit=true;
        if ((select && !exitSelected) || back || pad == SDL_GAMEPAD_BUTTON_EAST) {
            exitSelected=false;
            confirmExit = false;
            return exitFromGame;
        }
        return false;
    }
    if (capturing) {
        notice.clear();
        if (back) capturing = false;
        else if (page == 1 && key != SDL_SCANCODE_UNKNOWN && *SDL_GetScancodeName(key)) {
            if (key == draft.speedKey) {
                notice = "Assigned to fast-forward. Choose another key.";
                return false;
            }
            if (row == rows + 1 && key != draft.exitKey && std::ranges::find(draft.keys,key) == draft.keys.end())
                draft.shotKey = key;
            else if (key == draft.shotKey) {
                notice = "Assigned to screenshot. Choose another key.";
                return false;
            }
            else if (row == rows && std::ranges::find(draft.keys, key) == draft.keys.end())
                draft.exitKey = key;
            else if (row < rows && key != draft.exitKey) bind(draft.keys, order[row], key);
            else {
                notice = "Already assigned. Choose an unused key.";
                return false;
            }
            capturing = false;
        } else if (page == 2 && pad != SDL_GAMEPAD_BUTTON_INVALID) {
            if (row == rows) {
                bindExit(pad);
                return false;
            }
            if (pad == draft.exitPad || pad == draft.speedPad) {
                notice = "Assigned to a shortcut. Choose another button.";
                return false;
            }
            if (row == rows + 1 && std::ranges::find(draft.buttons,pad) == draft.buttons.end())
                draft.shotPad = pad;
            else if (row >= rows || pad == draft.shotPad) {
                notice = "Already assigned. Choose another button.";
                return false;
            }
            else bind(draft.buttons, order[row], pad);
            capturing = false;
        }
        return false;
    }
    if (page!=Home && (key==SDL_SCANCODE_ESCAPE || pad==SDL_GAMEPAD_BUTTON_EAST) &&
        !notice.starts_with("Save failed.")) {
        page=Home;
        row=homeRow;
        notice.clear();
        return false;
    }
    if (back || pad == SDL_GAMEPAD_BUTTON_EAST || (page != 3 && select && row == resetRow + 1)) return true;
    if (key == SDL_SCANCODE_TAB || pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
        pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) {
        bool previous = pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
            (key == SDL_SCANCODE_TAB && (e.key.mod & SDL_KMOD_SHIFT));
        if (page==Home) { homeRow=row; page=3; }
        page = (page + (previous ? 3 : 1)) % 4;
        notice.clear();
        row = 0;
    } else if (page==Home) {
        const int count=homeCount();
        if (key==SDL_SCANCODE_UP || pad==SDL_GAMEPAD_BUTTON_DPAD_UP) row=(row+count-1)%count;
        if (key==SDL_SCANCODE_DOWN || pad==SDL_GAMEPAD_BUTTON_DPAD_DOWN) row=(row+1)%count;
        const int dx=int(key==SDL_SCANCODE_RIGHT || pad==SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
                   -int(key==SDL_SCANCODE_LEFT || pad==SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        if (!select && !dx) return false;
        homeRow=row;
        if (row==0) return select;
        if (row==2) {
            if (dx) { change(draft,1,dx); draft.muted=false; }
            else draft.muted=!draft.muted;
        } else if (row==3) change(draft,3,1);
        else if (row==4) {
            if (select) { speedMenu=true; speedRow=0; waitForCenter=true; }
            else { speedRow=0; handleSpeed(key,pad,false,false); }
        } else if (draft.isDS() && (row==5 || row==6)) {
            if (select) {
                beforePreview=draft.screens;
                screenPreview=true;
                cancelPreview=false;
                waitForCenter=true;
            }
        }
        else if (select && row==count-1) confirmExit=true;
        else if (select) {
            page=row==1 ? 3 : row==count-3 ? (gamepad ? 2 : 1) : 0;
            row=0;
            notice.clear();
        }
    } else if (page == 3) {
        return handleSaves(select,
            key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP,
            key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    } else if (key == SDL_SCANCODE_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) {
        row = (row + resetRow + 1) % (resetRow + 2);
    } else if (key == SDL_SCANCODE_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) {
        row = (row + 1) % (resetRow + 2);
    } else if (select && row >= rows && row < resetRow) {
        if (page) capturing = true;
        else confirmExit = true;
    } else if (select && row == resetRow) {
        Settings defaults(draft.isDS(),draft.family);
        if (page == 1) {
            draft.keys = defaults.keys;
            draft.exitKey = defaults.exitKey;
            draft.speedKey = defaults.speedKey;
            draft.shotKey = defaults.shotKey;
        } else if (page == 2) {
            draft.buttons = defaults.buttons;
            draft.exitPad = defaults.exitPad;
            draft.speedPad = defaults.speedPad;
            draft.shotPad = defaults.shotPad;
        }
        else {
            defaults.keys = draft.keys;
            defaults.buttons = draft.buttons;
            defaults.exitKey = draft.exitKey;
            defaults.exitPad = draft.exitPad;
            defaults.speedKey = draft.speedKey;
            defaults.speedPad = draft.speedPad;
            defaults.shotKey = draft.shotKey;
            defaults.shotPad = draft.shotPad;
            defaults.inactive = draft.inactive;
            draft = defaults;
        }
    } else if (row < rows) {
        bool left = key == SDL_SCANCODE_LEFT || pad == SDL_GAMEPAD_BUTTON_DPAD_LEFT;
        bool right = key == SDL_SCANCODE_RIGHT || pad == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
        if (!page && row == 0 && select) {
            speedMenu = true;
            speedRow = 0;
            waitForCenter = true;
            notice.clear();
        } else if (!page && (left || right || select)) change(draft, row, left ? -1 : 1);
        else if (page && select) capturing = true;
    }
    return false;
}

using ui::badge;
using ui::glyph;

bool StartupHint::draw(SDL_Renderer* r, const Settings& settings, SDL_Gamepad* pad, Uint64 now) {
    if (!settings.startupHints || dismissed) return true;
    if (!started) started = now;
    float fade = opacity(now);
    if (!fade) {
        dismissed = true;
        return true;
    }
    SDL_FRect area;
    if (!SDL_GetRenderLogicalPresentationRect(r, &area)) return false;
    bool controller = gamepad && pad;
    const auto type = controls::glyphType(settings.family);
    const bool touch = controller && SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD);
    const auto pair = controls::pairName(settings.family);
    std::string open = controller ? (touch ? "Touchpad" : pair) : "F1";
    std::string exit;
    if (!controller) exit = settings.exitKey == SDL_SCANCODE_ESCAPE ? "Esc" : SDL_GetScancodeName(settings.exitKey);
    else if (!touch && settings.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD) exit = pair;
    else if (settings.exitPad < 0) exit = settings.triggerName(settings.exitPad);
    // Draw at output resolution so tiny GB frames don't enlarge the hint text.
    bool showSpeed = controller ? settings.speedPad != SDL_GAMEPAD_BUTTON_INVALID :
        settings.speedKey != SDL_SCANCODE_UNKNOWN;
    std::string speed;
    if (!controller) speed = SDL_GetScancodeName(settings.speedKey);
    else if (settings.speedPad < 0) speed = settings.triggerName(settings.speedPad);
    int label = 30 + 8 * int(std::max({open.size(), exit.empty() ? size_t(14) : exit.size(),
        speed.empty() && showSpeed ? size_t(14) : speed.size()}));
    int width = label + (showSpeed ? 108 : controller ? 102 : 78);
    int height = showSpeed ? 66 : 46;
    float scale = std::min({std::max(1.f, SDL_floorf(area.h / 300.f)), area.w / (width + 16), area.h / (height + 16)});
    if (scale <= 0) return true;
    const int pixelWidth = std::max(1, int(SDL_roundf(width * scale)));
    const int pixelHeight = std::max(1, int(SDL_roundf(height * scale)));
    if (!panel || controller != cachedPad || type != cachedType ||
        panel->w != pixelWidth || panel->h != pixelHeight) {
        SDL_DestroyTexture(panel);
        panel = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, pixelWidth, pixelHeight);
        if (!panel) return false;
        cachedPad = controller;
        cachedType = type;
        if (!ui::paint(panel, scale, [&](ui::Canvas& canvas) {
            if (touch) glyph(canvas,type,SDL_GAMEPAD_BUTTON_TOUCHPAD,8,9);
            else badge(canvas, 8, 9, open);
            if (exit.empty()) glyph(canvas, type, static_cast<SDL_GamepadButton>(settings.exitPad), 8, 29);
            else badge(canvas, 8, 29, exit);
            canvas.color(ui::palette.text);
            canvas.text(float(label), 9, "Settings");
            canvas.text(float(label), 29, controller ? "(Hold) Exit" : "Exit");
            if (showSpeed) {
                if (speed.empty()) glyph(canvas,type,static_cast<SDL_GamepadButton>(settings.speedPad),8,49);
                else badge(canvas,8,49,speed);
                canvas.color(ui::palette.text);
                canvas.text(float(label),49,"Fast-forward");
            }
        })) return false;
    }
    SDL_FRect dest{SDL_roundf(area.x + area.w - 8 * scale) - pixelWidth,
                   SDL_roundf(area.y + area.h - 8 * scale) - pixelHeight,
                   float(pixelWidth), float(pixelHeight)};
    int w, h;
    SDL_RendererLogicalPresentation mode;
    if (!SDL_GetRenderLogicalPresentation(r, &w, &h, &mode)) return false;
    bool ok = SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) &&
        SDL_SetTextureBlendMode(panel, SDL_BLENDMODE_BLEND) &&
        SDL_SetTextureScaleMode(panel, SDL_SCALEMODE_NEAREST) &&
        SDL_SetTextureAlphaModFloat(panel, 0.90f * fade) &&
        SDL_RenderTexture(r, panel, nullptr, &dest);
    return SDL_SetRenderLogicalPresentation(r, w, h, mode) && ok;
}

bool Menu::draw(SDL_Renderer* r, SDL_Gamepad* pad, SDL_Texture** cache) const {
    int w, h;
    if (!SDL_SetRenderLogicalPresentation(r, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED) ||
        !SDL_GetCurrentRenderOutputSize(r, &w, &h)) return false;
    if (w <= 0 || h <= 0) return true;
    float scale = cache ? std::min(w/510.f,h/370.f) : std::min(w/480.f,h/344.f);
    if (screenPreview) scale=std::min(w/326.f,h/215.f);
    int width = std::max(1, int(SDL_roundf((screenPreview ? 300 : 480)*scale)));
    int height = std::max(1, int(SDL_roundf((screenPreview ? 52 : 344)*scale)));
    SDL_Texture* local = nullptr;
    auto& panel = cache ? *cache : local;
    if (!panel || panel->w != width || panel->h != height) {
        SDL_DestroyTexture(panel);
        panel = SDL_CreateTexture(r, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
        if (!panel) return false;
    }
    SDL_FRect dest{float((w-width)/2),float((h-height)/2),float(width),float(height)};
    if (screenPreview) dest.y=float(h-height-4);
    panelBounds = dest;
    bool ok = ui::paint(panel, scale, [&](ui::Canvas& canvas) {
        paint(canvas, pad);
    });
    if (!cache) ok = ok && SDL_SetRenderDrawColor(r,ui::palette.background.r,ui::palette.background.g,ui::palette.background.b,255) && SDL_RenderClear(r);
    ok = ok && SDL_SetTextureBlendMode(panel, SDL_BLENDMODE_BLEND) &&
        SDL_SetTextureAlphaMod(panel, cache ? 244 : 255) &&
        SDL_RenderTexture(r, panel, nullptr, &dest) && SDL_RenderPresent(r);
    if (local) SDL_DestroyTexture(local);
    return ok;
}

void Menu::paint(ui::Canvas& r, SDL_Gamepad* pad) const {
    const auto type = controls::glyphType(draft.family);
    const auto acceptButton = controls::confirm(draft.family);
    const auto cancelButton = controls::cancel(draft.family);
    const int rows = page ? int(draft.keys.size()) : optionCount(draft);
    const int resetRow = rows + (page ? 2 : 1);
    auto text = [&r](int x, int y, std::string line, bool mint = false) {
        if (mint) r.color(ui::palette.accent);
        else r.color(ui::palette.text);
        r.text(float(x), float(y), line);
    };
    if (screenPreview) {
        auto value=row==5 ? option(draft,12) : draft.screens.layout==4 ?
            std::string(draft.screens.swap ? "Lower" : "Upper") : "Swap: "+option(draft,14);
        text(10,8,"<",true);
        text(150-int(value.size())*4,8,value);
        text(282,8,">",true);
        if (gamepad) { glyph(r,type,acceptButton,32,33); glyph(r,type,cancelButton,182,33); }
        else { badge(r,15,33,"Enter"); badge(r,170,33,"Esc"); }
        text(76,33,"Apply");
        text(220,33,"Cancel");
        return;
    }
    auto confirmButtons = [&](const char* label, bool destructive) {
        constexpr int width = 200, gap = 16;
        auto actionButton = [&](int x, SDL_GamepadButton button, const char* key, const char* title) {
            r.fill({float(x),260,width,42});
            const int iconWidth = gamepad ? 20 : int(std::string_view(key).size())*8+12;
            const int left = x+(width-iconWidth-10-int(std::string_view(title).size())*8)/2;
            if (gamepad) glyph(r,type,button,left,277);
            else badge(r,left,277,key);
            text(left+iconWidth+10,277,title);
        };
        if (destructive) r.color(100,37,49);
        else r.color(ui::palette.selection);
        actionButton(32,acceptButton,"Enter",label);
        r.color(ui::palette.panel);
        actionButton(32+width+gap,cancelButton,"Esc","Cancel");
    };
    auto frame = [&] {
        r.color(ui::palette.panel);
        r.fill({0,0,480,44});
        r.fill({0,298,480,46});
        r.color(ui::palette.edge);
        r.fill({0,43,480,1});
        r.fill({0,298,480,1});
    };
    auto confirmation = [&](const char* title, bool danger) {
        r.color(ui::palette.panel);
        r.fill({24,32,432,28});
        r.fill({24,110,432,60});
        r.color(danger ? ui::palette.danger : ui::palette.accent);
        r.fill({24,32,3,28});
        r.text(36,42,title);
    };
    if (cheats && !renaming) {
        frame();
        const auto& current = group();
        text(24,18,"Cheats   /   Profile " + std::to_string(profile),true);
        text(380,18,current.enabled ? "Enabled" : "Off",current.enabled);
        const auto id = std::to_string(groupIndex+1);
        text(24,46,"< "+id+" / "+std::to_string(groups.size())+" >   "+
            (current.name.empty() ? "Group "+id : current.name),true);
        const auto& buffer = editingCodes ? codeDraft : current.codes;
        auto tail = buffer.size() > 180 ? "..."+buffer.substr(buffer.size()-177) : buffer;
        if (editingCodes) tail += "_";
        if (tail.empty()) tail = "No saved codes";
        for (int i=0; i*48<int(tail.size()); ++i) text(24,73+i*16,tail.substr(i*48,48));
        if (editingCodes) {
            text(24,154,draft.isDS() ? "DS Action Replay: 16 hex digits per line." :
                "Type or paste codes. Use + between lines.");
            text(24,180,"Save an empty field to clear this group.");
            text(24,205,"Saving switches off only this group.");
            if (gamepad) {
                glyph(r,type,SDL_GAMEPAD_BUTTON_NORTH,24,232);
                text(54,232,"Paste");
                glyph(r,type,SDL_GAMEPAD_BUTTON_WEST,184,232);
                text(214,232,"Clear");
            } else text(24,232,"Ctrl+V   Paste     Del   Clear     Backspace   Erase");
        } else {
            const char* rows[]{"Edit codes",current.enabled ? "Disable group" : "Enable for this session","Back"};
            for (int i=0;i<3;++i) text(24,148+i*23,std::string(cheatRow == i ? "> " : "  ")+rows[i],i == cheatRow);
            if (gamepad) {
                glyph(r,type,SDL_GAMEPAD_BUTTON_DPAD_LEFT,24,226);
                glyph(r,type,SDL_GAMEPAD_BUTTON_DPAD_RIGHT,50,226);
                glyph(r,type,SDL_GAMEPAD_BUTTON_WEST,260,226);
            } else {
                badge(r,24,226,"Left");
                badge(r,76,226,"Right");
                badge(r,260,226,"F2");
            }
            text(gamepad ? 82 : 138,226,"Group");
            text(300,226,"Rename");
            text(24,253,"Back up first. Disabling cannot undo changes.");
        }
        text(24,278,notice.substr(0,53),true);
        if (gamepad) {
            glyph(r,type,acceptButton,24,313);
            glyph(r,type,cancelButton,314,313);
        } else { badge(r,24,313,"Enter"); badge(r,314,313,"Esc"); }
        text(86,313,editingCodes ? "Save" : "Select");
        text(364,313,editingCodes ? "Cancel" : "Back");
        return;
    }
    if (speedMenu) {
        text(24,20,"Playback   /   Fast-forward",true);
        for (int i = 0; i < 7; ++i) {
            int y = 62 + i * 28;
            if (i == speedRow) {
                SDL_FRect bar{18.f,float(y-5),444.f,18.f};
                r.color(ui::palette.selection);
                r.fill(bar);
                r.color(ui::palette.accent);
                r.fill({bar.x,bar.y,2,bar.h});
                text(24,y,">",true);
            }
            text(44,y,speedRows[i],i == speedRow);
            std::string value;
            if (capturing && i == speedRow) value = "Press a binding...";
            else if (i == 0) value = draft.speedLabel();
            else if (i == 1) value = draft.toggleSpeed ? "Toggle" : "Hold";
            else if (i == 2) value = !draft.speedAudio || !draft.speedSteps ? "Muted" :
                                    draft.keepPitch ? "Keep pitch" : "Accelerated";
            else if (i == 3) value = draft.speedIndicator ? "On" : "Off";
            else if (i == 4) value = draft.speedKey ? SDL_GetScancodeName(draft.speedKey) : "Unassigned";
            else if (i == 5) {
                if (draft.speedPad <= Settings::leftTrigger) badge(r,280,y,draft.triggerName(draft.speedPad));
                else if (draft.speedPad >= 0) glyph(r,type,static_cast<SDL_GamepadButton>(draft.speedPad),280,y);
                else value = "Unassigned";
            }
            text(280,y,value.substr(0,22),i == speedRow);
        }
        text(24,270,!notice.empty() ? notice : "1.5x to 8x in 0.5x steps. Unlimited mutes audio.",true);
        if (gamepad) {
            glyph(r,type,acceptButton,24,313);
            if (capturing) badge(r,342,313,draft.leftStickFree() ? (draft.family == controls::Layout::PlayStation ? "L3" : "LS") : "Esc");
            else glyph(r,type,cancelButton,342,313);
        } else {
            badge(r,24,313,"Enter");
            badge(r,342,313,"Esc");
        }
        text(88,313,"Select");
        text(392,313,"Back");
        return;
    }
    if (confirmExit) {
        confirmation("PLAYBACK",true);
        text(32,96,"Exit game?",true);
        text(32,136,"Unsaved game progress will be lost.");
        for (int i=0;i<2;++i) {
            int x=32+i*216;
            bool selected=exitSelected==bool(i);
            r.color(selected ? (i ? ui::palette.danger : ui::palette.selection) : ui::palette.panel);
            r.fill({float(x),200,200,42});
            r.color(i ? (selected ? ui::palette.background : ui::palette.danger) : ui::palette.text);
            r.text(float(x+(i ? 84 : 76)),217,i ? "Exit" : "Cancel");
        }
        if (gamepad) { glyph(r,type,acceptButton,32,286); glyph(r,type,cancelButton,328,286); }
        else { badge(r,32,286,"Enter"); badge(r,328,286,"Esc"); }
        text(98,286,"Select");
        text(380,286,"Back");
        return;
    }
    if (page==Home) {
        text(24,15,"ROMGARDEN   /   PAUSED",true);
        const int step=draft.isDS() ? 24 : 29;
        auto item=[&](int i, std::string label, std::string value) {
            int y=36+i*step;
            bool focus=row==i, danger=i==homeCount()-1;
            if (focus && danger) r.color(100,37,49);
            else r.color(focus ? ui::palette.selection : ui::palette.panel);
            r.fill({18,float(y),444,float(step-3)});
            if (focus) {
                r.color(danger ? ui::palette.danger : ui::palette.accent);
                r.fill({18,float(y),3,float(step-3)});
            }
            int line=y+(step-11)/2;
            text(32,line,label,focus && !danger);
            text(448-int(value.size())*8,line,value,focus && !danger);
        };
        item(0,"Resume","");
        item(1,"Saves and profiles","Profile "+std::to_string(profile)+"  >");
        item(2,"Volume",draft.muted ? "Muted" : "< "+option(draft,1)+" >");
        item(3,"Display",draft.display ? "Fullscreen" : "Windowed");
        item(4,"Fast-forward speed","< "+draft.speedLabel()+" >");
        if (draft.isDS()) {
            item(5,"Layout","< "+option(draft,12)+" >");
            item(6,draft.screens.layout==4 ? "Visible screen" : "Swap screens",
                draft.screens.layout==4 ? (draft.screens.swap ? "Lower" : "Upper") : option(draft,14));
        }
        item(homeCount()-3,"Controls","Remap  >");
        item(homeCount()-2,"More settings",">");
        item(homeCount()-1,"Exit game","");
        if (!notice.empty()) text(24,284,notice.substr(0,53),true);
        else if (disconnected) text(24,284,pad ? "Reconnected" : "Controller disconnected",true);
        else text(24,284,row==2 ? "Select to mute or unmute" : row==4 ? "Select for fast-forward options" : "Changes apply on resume");
        if (gamepad) { glyph(r,type,acceptButton,24,314); glyph(r,type,cancelButton,338,314); }
        else { badge(r,24,314,"Enter"); badge(r,338,314,"Esc"); }
        text(90,314,"Select");
        text(388,314,"Resume");
        return;
    }
    // Frame the navigation and prompts without changing row hit areas.
    r.color(ui::palette.panel);
    r.fill({0,0,480,32});
    r.fill({0,304,480,40});
    r.color(ui::palette.edge);
    r.fill({0,31,480,1});
    r.fill({0,304,480,1});
    r.color(ui::palette.accent);
    r.fill({18,14,3,12});
    text(28, 16, "ROMGARDEN    /    PAUSED", true);
    text(392, 16, gamepad ? "Gamepad" : "Keyboard");
    if (gamepad) {
        glyph(r, type, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, 24, 42);
        glyph(r, type, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, 428, 42);
    } else {
        badge(r, 20, 42, "Shift+Tab");
        badge(r, 424, 42, "Tab");
    }
    int tabX = 119;
    for (int position = 0; position < 4; ++position) {
        int i = (position + 3) % 4; // Saves, Playback, Keyboard, Gamepad
        int width = int(SDL_strlen(pages[i])) * 8;
        if (page == i) {
            r.color(ui::palette.selection);
            r.fill({float(tabX-6),36,float(width+12),18});
        }
        text(tabX, 42, pages[i], page == i);
        if (page == i) r.line(float(tabX), 53, float(tabX + width), 53);
        tabX += width + 20;
    }
    if (page == 3) {
        r.color(ui::palette.panel);
        r.fill({18,63,444,23});
        r.color(ui::palette.info);
        r.text(248,16,"Session " + sessionTime);
        text(24, 72, "Playing   " + std::to_string(profile) + " / " + names[profile], true);
        r.color(ui::palette.highlight);
        r.text(370,72,times[profile]);
        for (int i = 0; i < int(std::size(saveRows)); ++i) {
            int y = 92 + i * 13;
            if (row == i) {
                SDL_FRect bar{18.f, float(y - 3), 444.f, 13.f};
                r.color(ui::palette.selection);
                r.fill(bar);
                r.color(ui::palette.accent);
                r.fill({bar.x,bar.y,2,bar.h});
                text(24, y, ">", true);
            }
            text(42, y, saveRows[i], row == i);
            if (i == 0 || i == 1 || i == 3 || i == 4 || i == 8) text(434, y, ">", row == i);
        }
    }
    for (int i = 0; page != 3 && i < resetRow + 2; ++i) {
        int y = 64 + i * (page ? (draft.isDS() ? 13 : 15) : draft.isDS() ? 12 : 14);
        if (row == i) {
            SDL_FRect bar{18.f, float(y - 4), 444.f, 16.f};
            r.color(ui::palette.selection);
            r.fill(bar);
            r.color(ui::palette.accent);
            r.fill({bar.x,bar.y,2,bar.h});
            text(24, y, ">", true);
        }
        if (page && i == rows + 1) {
            text(42,y,"Take screenshot",row == i);
            if (capturing && row == i) text(280,y,"Press input",true);
            else if (page == 1) text(280,y,draft.shotKey ? SDL_GetScancodeName(draft.shotKey) : "Unassigned",row == i);
            else if (draft.shotPad >= 0) glyph(r,type,draft.shotPad,280,y);
            else text(280,y,"Unassigned",row == i);
            continue;
        }
        text(42, y, i == rows ? (page == 2 ? "Exit game (hold)" : "Exit game") : i == resetRow ? "Reset this page" : i == resetRow + 1 ?
            "Save and exit" : page ? actions[order[i]] : options[i], row == i);
        if (i == rows && page) {
            if (row == i && capturing) text(280,y,"Press a binding...",true);
            else if (page == 1) text(280,y,SDL_GetScancodeName(draft.exitKey),row == i);
            else if (pad && !SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD) &&
                     draft.exitPad == SDL_GAMEPAD_BUTTON_TOUCHPAD) badge(r,280,y,controls::pairName(draft.family));
            else if (draft.exitPad < 0)
                badge(r,280,y,draft.triggerName(draft.exitPad));
            else glyph(r,type,static_cast<SDL_GamepadButton>(draft.exitPad),280,y);
        }
        if (i >= rows) continue;
        std::string value;
        if (capturing && row == i) value = "Press a binding...";
        else if (page == 1) value = SDL_GetScancodeName(draft.keys[order[i]]);
        else if (page == 2) {
            glyph(r, type, draft.buttons[order[i]], 280, y);
            continue;
        } else value = option(draft, i);
        if (!page && i == 1) {
            float level = 120.f * draft.volume / 100.f;
            SDL_FRect track{280, float(y + 2), 120, 4};
            r.color(ui::palette.edge);
            r.fill(track);
            track.w = level;
            if (draft.muted) r.color(ui::palette.muted);
            else r.color(ui::palette.accent);
            r.fill(track);
            SDL_FRect thumb{278 + level, float(y - 1), 4, 10};
            r.color(ui::palette.text);
            r.fill(thumb);
            text(448 - int(value.size()) * 8, y, value, row == i);
        } else text(280, y, value.substr(0, 22), row == i);
    }
    if (pending != SaveAction::None) {
        r.color(ui::palette.background);
        r.clear();
        auto prompt = [&](int x, int y, SDL_GamepadButton button, const char* key, const char* label) {
            if (gamepad) glyph(r,type,button,x,y);
            else badge(r,x,y,key);
            text(x + (gamepad ? 30 : 62),y,label);
        };
        if (pending == SaveAction::ImportSave) {
            text(32,32,"SAVES  /  IMPORT",true);
            text(32,62,"Import save and restart?");
            r.color(ui::palette.panel);
            r.fill({32,88,416,66});
            r.color(ui::palette.accent);
            r.fill({32,88,3,66});
            text(48,103,"Profile " + std::to_string(profile) + "  /  " + names[profile],true);
            auto name = importPath.filename().u8string();
            if (name.size() > 40) {
                size_t head = 22, tail = name.size()-15;
                while ((name[head] & 0xc0) == 0x80) --head;
                while ((name[tail] & 0xc0) == 0x80) ++tail;
                name = name.substr(0,head) + u8"..." + name.substr(tail);
            }
            text(48,128,std::string(name.begin(),name.end()));
            text(32,178,"Use a raw save from this game only.");
            text(32,201,"Your current save will be backed up first.");
            r.color(ui::palette.highlight);
            r.text(32,224,"Unsaved progress will be lost.");
            r.color(ui::palette.selection);
            r.fill({32,260,236,42});
            r.color(ui::palette.panel);
            r.fill({284,260,164,42});
            prompt(48,277,acceptButton,"Enter","Import and restart");
            prompt(300,277,cancelButton,"Esc","Cancel");
            return;
        }
        if (confirmDelete) {
            confirmation("SAVES  /  BACKUPS",true);
            text(32,86,"Permanently delete this backup?",true);
            text(32,124,"Profile " + std::to_string(profile) + " / " + names[profile]);
            text(32,148,backups.at(backupIndex).substr(0,42),true);
            text(32,190,"This cannot be undone. Your current save stays.");
            confirmButtons("Delete",true);
            return;
        }
        if (confirmState) {
            const bool store = pending == SaveAction::Store;
            const bool empty = stateTimes[slot] == "Empty";
            confirmation("SAVES  /  STATES",store && !empty);
            text(32,86,store ? (empty ? "Save state?" : "Overwrite save state?") : "Load state?",true);
            text(32,124,"Profile " + std::to_string(profile) + " / " + names[profile]);
            text(32,148,(slot ? "Slot " + std::to_string(slot) : "Quick") + " / " + stateTimes[slot],true);
            text(32,190,store ? (empty ? "Capture this moment in the selected slot." :
                "The previous state in this slot will be lost.") : "Current unsaved progress will be lost.");
            confirmButtons(store ? "Save" : "Load",false);
            return;
        }
        if (profilePrompt == SaveAction::PurgeProfile) {
            r.color(ui::palette.danger);
            r.text(32,42,"PERMANENTLY DELETE PROFILE?");
            r.color(56,32,42);
            r.fill({32,76,416,50});
            text(46,97,"Profile " + std::to_string(target) + " / " + names[target]);
            text(32,152,"This permanently erases in-game saves,");
            text(32,173,"save states, backups, cheats and playtime.");
            r.color(ui::palette.danger);
            r.text(32,212,"This cannot be undone.");
            confirmButtons("Delete forever",true);
            return;
        }
        if (profilePrompt != SaveAction::None) {
            const bool copy = profilePrompt == SaveAction::DuplicateProfile;
            const bool remove = profilePrompt == SaveAction::DeleteProfile;
            text(32,42,"SAVES  /  PROFILES",true);
            text(32,82,copy ? "Duplicate current save?" : remove ? "Delete profile?" : "Restore profile?");
            r.color(ui::palette.panel);
            r.fill({32,108,416,62});
            text(46,121,copy ? "From " + std::to_string(profile) + " / " + names[profile] :
                "Profile " + std::to_string(target) + " / " + names[target],true);
            text(46,146,copy ? "To empty profile " + std::to_string(target) :
                remove ? "You can restore this slot later." : "Restore to the original slot.");
            text(32,194,copy ? "Copies only your last in-game save." :
                "Includes saves, states, backups and cheats.");
            text(32,216,copy ? "Playtime starts at zero." : "Your current game stays open.");
            confirmButtons(copy ? "Duplicate" : remove ? "Delete" : "Restore",remove);
            return;
        }
        if (confirmSwitch) {
            confirmation("SAVES  /  PROFILES",false);
            text(32, 86, "Switch profile?", true);
            text(32, 124, "Current   " + std::to_string(profile) + " / " + names[profile]);
            text(32, 148, "Switch to " + std::to_string(target) + " / " +
                (names[target].empty() ? "New profile" : names[target]), true);
            text(32, 190, "The game will restart.");
            text(32, 208, "Unsaved progress will be lost.");
            confirmButtons("Confirm",false);
            return;
        }
        if (renaming) {
            frame();
            r.color(ui::palette.panel);
            r.fill({18,48,444,21});
            r.color(ui::palette.accent);
            r.fill({18,48,2,21});
            text(24,22,cheats ? "Rename group " + std::to_string(groupIndex+1) : "Rename profile " + std::to_string(target),true);
            text(24, 54, editName + (editName.size() < 22 ? "_" : ""));
            text(375,54,std::to_string(editName.size()) + " / 22");
            for (int i = 0; i < 40; ++i) {
                int x = 44 + (i % 10) * 43, y = 100 + (i / 10) * 32;
                if (i == character) {
                    SDL_FRect box{float(x - 12),float(y - 8),32,24};
                    r.color(ui::palette.selection);
                    r.fill(box);
                }
                if (i == 36) text(x - 8,y,"SPC",i == character);
                else text(x,y,std::string(1,characterAt(i,lowercase)),i == character);
            }
            if (gamepad) {
                prompt(24,244,acceptButton,"","Add");
                prompt(158,244,SDL_GAMEPAD_BUTTON_NORTH,"","Delete");
                glyph(r,type,SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,310,244);
                text(352,244,"Case");
                glyph(r,type,SDL_GAMEPAD_BUTTON_START,24,314);
                text(106,314,"Save name");
            } else {
                text(24,244,"Type a name. Backspace deletes a character.");
                prompt(24,314,SDL_GAMEPAD_BUTTON_START,"Enter","Save name");
            }
            text(24,278,notice.empty() ? "Use up to 22 characters." : notice,true);
            prompt(316,314,cancelButton,"Esc","Cancel");
            return;
        }
        frame();
        bool profiles = pending == SaveAction::Switch;
        bool restore = pending == SaveAction::Recover;
        bool store = pending == SaveAction::Store;
        text(24, 19, profiles ? "Switch profile" : restore ? "Restore backup" :
            store ? "Save state" : "Load state", true);
        if (profiles) {
            if (deletedProfiles[target]) {
                prompt(24,241,SDL_GAMEPAD_BUTTON_NORTH,"Del","Permanently delete");
            } else {
                prompt(315,19,SDL_GAMEPAD_BUTTON_WEST,"F2","Rename");
                if (target != profile) {
                    const bool empty = names[target].empty();
                    prompt(24,241,SDL_GAMEPAD_BUTTON_NORTH,empty ? "D" : "Del",
                           empty ? "Duplicate current save here" : "Delete profile");
                }
            }
        }
        else if (restore) prompt(310,19,SDL_GAMEPAD_BUTTON_WEST,"Del","Delete");
        else text(226,19,names[profile]);
        const bool slots = !profiles && !restore;
        if (slots) {
            const auto& image = previews[slot];
            r.color(ui::palette.panel);
            r.fill({286,48,176,200});
            if (!image.pixels.empty())
                r.preview(image.pixels,image.width,image.height,374,148);
            else text(330,144,stateTimes[slot] == "Empty" ? "Empty slot" : "No preview");
        }
        int count = profiles ? 9 : restore ? int(backups.size()) : 10;
        int selected = profiles ? target - 1 : restore ? backupIndex : slot;
        int first = std::clamp(selected - 4, 0, std::max(0, count - 10));
        for (int i = first; i < std::min(count, first + 10); ++i) {
            int y = 54 + (i - first) * 20;
            bool highlight = selected == i;
            if (highlight) {
                SDL_FRect bar{18.f,float(y-5),slots ? 258.f : 444.f,18.f};
                r.color(ui::palette.selection);
                r.fill(bar);
                r.color(ui::palette.accent);
                r.fill({bar.x,bar.y,2,bar.h});
                text(24,y,">",true);
            }
            if (profiles) {
                text(44,y,std::to_string(i+1),highlight);
                text(80,y,names[i+1].empty() ? "New profile" : names[i+1],highlight);
                text(275,y,times[i+1],highlight);
                if (deletedProfiles[i+1]) {
                    r.color(ui::palette.danger);
                    r.text(376,float(y),"Deleted");
                } else if (profile == i+1) text(376,y,"Playing",true);
            } else if (restore) {
                text(44,y,backups[i].substr(0,28),highlight);
                if (highlight) text(333,y,std::to_string(i+1)+" / "+std::to_string(count));
            } else {
                text(44,y,i ? "Slot " + std::to_string(i) : "Quick",highlight);
                text(115,y,stateTimes[i],highlight);
            }
        }
        std::string help;
        if (profiles) help = deletedProfiles[target] ? "Restore or permanently delete to free the slot." : target == profile ? "Choose an empty slot to duplicate this save." : "Switching restarts the game. Save in-game first.";
        else if (restore) help = "Back up current progress, restore and restart.";
        else if (store) help = stateTimes[slot] == "Empty" ? "Save this moment in the selected slot." :
            "Confirm to overwrite the selected state.";
        else help = stateTimes[slot] == "Empty" ? "Choose a slot with a saved state." : "Loading replaces the current session.";
        text(24,267,notice.empty() ? help : notice.substr(0,53),true);
        prompt(24,313,acceptButton,"Enter",restore ? "Confirm" : profiles && deletedProfiles[target] ? "Restore" : "Select");
        prompt(315,313,cancelButton,"Esc","Cancel");
        return;
    }
    if (confirmRestart || confirmShortcut) {
        r.color(ui::palette.background);
        r.clear();
        confirmation(confirmShortcut ? "DESKTOP SHORTCUT" : "PLAYBACK",false);
        text(32,86,confirmRestart ? "Restart this game?" :
            confirmShortcut ? "Create a desktop shortcut?" : "Exit game?",true);
        text(32,136,confirmShortcut ? "Launch this game with profile " + std::to_string(profile) + "." :
            confirmRestart ? "Unsaved game progress will be lost." : "Unsaved progress and settings will be lost.");
        confirmButtons(confirmShortcut ? "Create" : confirmRestart ? "Restart" : "Exit game",false);
        return;
    }
    if (notice.starts_with("State saved to ")) {
        r.color(ui::palette.selection);
        SDL_FRect banner{18,273,444,26};
        r.fill(banner);
        r.color(ui::palette.accent);
        SDL_FRect edge{18,273,3,26};
        r.fill(edge);
        text(28,282,notice.substr(0,53),true);
    }
    else if (!notice.empty()) text(24, 282, notice.substr(0,53), true);
    else if (disconnected) text(24, 282, pad ? "Reconnected. Resume when ready." :
        "Controller lost. Resume with keyboard or reconnect.", true);
    else if (page == 3) {
        constexpr const char* help[] = {
            "Capture this exact moment in a state slot.", "Return to a moment saved in a state slot.",
            "Copy the progress saved through the game menu.", "Restart from an earlier in-game save.",
            "Choose a playthrough or rename a profile.",
            "Save the game image without menu graphics.", "View this game's screenshots in File Explorer.",
            "Open this game and profile directly from Windows.",
            "Edit or enable codes for this profile.",
            "Import a raw .sav or .srm and restart this game.",
            "Copy this profile's progress to a new .sav file.",
            "Reboot with the current in-game save.", "Close the Player.",
            "Return to gameplay."};
        text(24,282,draft.isDS() && row == 8 ? "Edit DS Action Replay codes for this profile." : help[row],true);
    }
    else if (!page && draft.isDS() && row >= 12 && row <= 14)
        text(24,282,"This game only. F2 swaps screens during play.",true);
    else if (page && row == rows + 1) text(24,282,"Capture the game image without pausing.",true);
    else if (page && row == rows) text(24,282,page == 2 ? "Hold for 2 seconds to open the exit prompt." :
        "Press during gameplay to open the exit prompt.",true);
    else if (page && draft.isDS()) text(24,282,page == 2 ?
        std::string("Stylus: Right stick + unassigned ") + draft.triggerName(Settings::leftTrigger) + "." : "F2: Swap screens    F3: Hold to blow into mic",true);
    else if (page) text(24, 282, "Assigning a used button swaps the two bindings.", true);
    if (capturing) {
        badge(r, 24, 317, gamepad && draft.leftStickFree() ? (draft.family == controls::Layout::PlayStation ? "L3" : "LS") : "Esc");
        text(72, 317, "Cancel binding");
    } else if (gamepad) {
        glyph(r, type, acceptButton, 24, 317);
        text(54, 317, "Select");
        glyph(r, type, cancelButton, 320, 317);
        text(350, 317, "Back");
    } else {
        badge(r, 24, 317, "Enter");
        text(88, 317, "Select");
        badge(r, 306, 317, "Esc");
        text(350, 317, "Back");
    }
    return;
}
