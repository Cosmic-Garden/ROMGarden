// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <SDL3/SDL.h>

// The core always renders 400x480. Compose the two native screen regions
// separately and invert exactly the same destination transform for touch.
struct ScreenPair {
    int width, height;
    SDL_FRect upper, lower;
    static ScreenPair arrange(int mode, bool swap) {
        switch (mode) {
        case 1:
            return {720,240,{swap ? 320.f : 0.f,0,400,240},{swap ? 0.f : 400.f,0,320,240}};
        case 2:
            if (swap) return {1040,480,{640,120,400,240},{0,0,640,480}};
            return {1120,480,{0,0,800,480},{800,120,320,240}};
        case 3:
            if (swap) return {320,240,{}, {0,0,320,240}};
            return {400,240,{0,0,400,240},{}};
        default:
            return {400,480,{0,swap ? 240.f : 0.f,400,240},{40,swap ? 0.f : 240.f,320,240}};
        }
    }
    bool map(float& x, float& y) const {
        if (x < lower.x || y < lower.y || x >= lower.x+lower.w || y >= lower.y+lower.h) return false;
        x = 40+(x-lower.x)*320/lower.w;
        y = 240+(y-lower.y)*240/lower.h;
        return true;
    }
    bool present(SDL_Renderer* renderer, SDL_Texture* texture, bool flipped) const {
        auto blit = [&](SDL_FRect src, const SDL_FRect& dest) {
            if (flipped) src.y = 480-src.y-src.h;
            return !dest.w || SDL_RenderTextureRotated(renderer,texture,&src,&dest,0,nullptr,
                flipped ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
        };
        return SDL_RenderClear(renderer) && blit({0,0,400,240},upper) && blit({40,240,320,240},lower);
    }
};
