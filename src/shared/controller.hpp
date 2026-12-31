// SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-ROMGarden-Noncommercial-1.0
#pragma once
#include <SDL3/SDL.h>
#include <filesystem>
#include <fstream>

namespace controls {
enum class Layout { Auto, PlayStation, Xbox, Nintendo, Generic };
inline constexpr const char* names[]{"Auto", "PlayStation", "Xbox", "Nintendo", "Generic"};

inline Layout preference(const std::filesystem::path& file) {
    std::ifstream in(file);
    std::string value;
    if (in >> value)
        for (int i = 1; i <= 4; ++i)
            if (value == names[i]) return Layout(i);
    return Layout::Auto;
}

inline Layout detect(SDL_GamepadType type, Layout overrideLayout = Layout::Auto) {
    if (overrideLayout != Layout::Auto) return overrideLayout;
    switch (type) {
    case SDL_GAMEPAD_TYPE_PS3:
    case SDL_GAMEPAD_TYPE_PS4:
    case SDL_GAMEPAD_TYPE_PS5: return Layout::PlayStation;
    case SDL_GAMEPAD_TYPE_XBOX360:
    case SDL_GAMEPAD_TYPE_XBOXONE: return Layout::Xbox;
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
    case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT: return Layout::Nintendo;
    default: return Layout::Generic;
    }
}

inline SDL_GamepadType glyphType(Layout layout) {
    if (layout == Layout::PlayStation) return SDL_GAMEPAD_TYPE_PS5;
    if (layout == Layout::Nintendo) return SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO;
    return layout == Layout::Xbox ? SDL_GAMEPAD_TYPE_XBOXONE : SDL_GAMEPAD_TYPE_STANDARD;
}

inline SDL_GamepadButton confirm(Layout l) {
    return l == Layout::Nintendo ? SDL_GAMEPAD_BUTTON_EAST : SDL_GAMEPAD_BUTTON_SOUTH;
}
inline SDL_GamepadButton cancel(Layout l) {
    return l == Layout::Nintendo ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST;
}
inline const char* pairName(Layout l) {
    switch (l) {
    case Layout::Xbox: return "View + Menu";
    case Layout::Nintendo: return "Minus + Plus";
    default: return "Back + Start";
    }
}

// Buffer only the two centre buttons. A short single tap still gets a frame.
// Once a chord starts, consume both releases even if one button lifts first.
struct CentreButtons {
    enum { Back = 1, Start = 2, Both = 3 };
    int pending{}, single{};
    bool blocked = true, paired{}, passthrough{};
    Uint64 since{};

    void update(bool back, bool start, Uint64 now) {
        const int mask = (back ? Back : 0) | (start ? Start : 0);
        single = 0;
        if (!mask) {
            single = pending;
            blocked = paired = passthrough = false;
            pending = 0;
        } else if (blocked || paired) {
            if (mask != Both) {
                paired = false;
                blocked = true;
            }
        } else if (passthrough) {
            single = mask;
        } else if (mask == Both && (!pending || now - since <= 120)) {
            pending = 0;
            paired = true;
        } else if (pending && (pending != mask || now - since >= 120)) {
            single = pending | mask;
            pending = 0;
            passthrough = true;
        } else if (!pending) {
            pending = mask;
            since = now;
        }
    }
};
}
