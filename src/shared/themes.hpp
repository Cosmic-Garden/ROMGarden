// SPDX-License-Identifier: GPL-3.0-only OR LicenseRef-ROMGarden-Noncommercial-1.0
#pragma once
#include <array>
#include <filesystem>
#include <fstream>
#include <string>

namespace themes {
struct Color {
    unsigned char r, g, b;
    constexpr Color(unsigned rgb) : r(rgb >> 16), g((rgb >> 8) & 255), b(rgb & 255) {}
};
struct Palette {
    const char* id;
    const char* name;
    Color background, panel, selection, accent, highlight, info, text, muted, danger, edge;
};
inline constexpr std::array<Palette,3> palettes{{
    {"dusk", "Greenhouse at Dusk",
     0x111C29, 0x203447, 0x234C4B, 0x8EE8C2, 0xFFC780, 0xAFBCFF, 0xF7F4E9, 0xB6C7D6, 0xFF9599, 0x486579},
    {"orchard", "Moonlit Orchard",
     0x17192D, 0x2A2D49, 0x3F4067, 0xB9B2FF, 0xFFD18C, 0x89DFCE, 0xF6F4FF, 0xC1C2DE, 0xFFA3AB, 0x575B82},
    {"lanterns", "Autumn Lanterns",
     0x221E22, 0x393035, 0x584036, 0xFFBD85, 0xFFDB83, 0x9CDAC3, 0xFFF4E2, 0xD8C4BC, 0xFF9FAD, 0x775E54}
}};

inline int load(const std::filesystem::path& config) {
    std::ifstream file(config / "theme.txt",std::ios::binary);
    char id[32]{};
    file.read(id,sizeof(id));
    std::string value(id,static_cast<size_t>(file.gcount()));
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r')) value.pop_back();
    for (int i = 0; i < int(palettes.size()); ++i)
        if (value == palettes[i].id) return i;
    return 0;
}
}
