#pragma once
#include "save.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

// The core accepts groups of lines but does not report parsing errors.
// Validate every line before replacing the currently active group.
inline std::vector<std::string> cheatLines(std::string_view input, bool gba, bool ds = false) {
    std::vector<std::string> lines;
    if (input.size() > 4096) throw std::runtime_error("Code group is too long.");
    while (!input.empty()) {
        auto split = input.find_first_of("\r\n+");
        std::string line;
        for (char c : input.substr(0,split)) {
            if (c == ' ' || c == '\t') continue;
            if (c >= 'a' && c <= 'f') c -= 'a'-'A';
            line += c;
        }
        input.remove_prefix(split == input.npos ? input.size() : split+1);
        if (line.empty()) continue;
        auto n = line.size();
        if (!ds && !gba && (n == 7 || n == 11) && line[3] == '-' && (n == 7 || line[7] == '-')) {
            if (n == 11) line.erase(7,1);
            line.erase(3,1);
        }
        if (line.find_first_not_of("0123456789ABCDEF") != line.npos)
            throw std::runtime_error("Enter hex codes only, without labels.");
        if (ds) {
            if (n != 16) throw std::runtime_error("DS needs 16 hex digits per Action Replay line.");
            line.insert(8," ");
        } else if (gba) {
            if (n != 12 && n != 16) throw std::runtime_error("GBA needs 12 or 16 hex digits per line.");
            line.insert(8," ");
        } else if (line.size() == 6 || line.size() == 9) {
            if (line.size() == 9) line.insert(6,"-");
            line.insert(3,"-");
        } else if (line.size() != 8) throw std::runtime_error("GB/GBC needs 6, 8 or 9 hex digits per line.");
        if (lines.size() == 64) throw std::runtime_error("Limit: 64 code lines per group.");
        lines.push_back(line);
    }
    if (lines.empty()) throw std::runtime_error("Enter at least one code.");
    return lines;
}

// Keep each DS Action Replay program together when rebuilding the core list.
inline std::vector<std::string> activeCodes(const CheatGroups& groups, bool gba, bool ds) {
    std::vector<std::string> result;
    size_t total = 0;
    for (const auto& group : groups) {
        if (!group.enabled) continue;
        auto lines = cheatLines(group.codes,gba,ds);
        total += lines.size();
        if (total > 64) throw std::runtime_error("Limit: 64 enabled lines across all groups.");
        if (ds) {
            for (size_t i=1; i<lines.size(); ++i) lines.front() += "+" + lines[i];
            lines.resize(1);
        }
        result.insert(result.end(),lines.begin(),lines.end());
    }
    return result;
}
