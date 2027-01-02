// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <vector>

inline std::vector<int16_t> volumeClip(const std::vector<int16_t>& recent, size_t cursor) {
    auto clip = recent;
    std::rotate(clip.begin(), clip.begin() + cursor, clip.end());
    // Silent scenes still need audible feedback. Fade the edges to avoid clicks.
    bool silent = std::ranges::none_of(clip, [](int sample) { return SDL_abs(sample) > 64; });
    int frames = int(clip.size() / 2);
    int fade = std::max(1, frames / 40);
    for (int i = 0; i < frames; ++i) {
        float envelope = float(std::min({i, frames - i - 1, fade})) / fade;
        if (silent) {
            float t = 0.5f * i / frames;
            clip[2*i] = clip[2*i+1] = int16_t(5500 * SDL_sinf(2.f * SDL_PI_F * 440 * t)
                * std::max(0.f, 1.f - 5.f * t));
        }
        clip[2*i] = int16_t(clip[2*i] * envelope);
        clip[2*i+1] = int16_t(clip[2*i+1] * envelope);
    }
    return clip;
}
