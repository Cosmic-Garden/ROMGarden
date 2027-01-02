#pragma once
#include <cctype>
#include "menu.hpp"
#define NOMINMAX
#include <windows.h>
#include <gdiplus.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace ui {
struct GraphicsRuntime {
    ULONG_PTR token{};
    GraphicsRuntime() {
        Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
    }
    ~GraphicsRuntime() { if (token) Gdiplus::GdiplusShutdown(token); }
};

// Read SDL's original 8x8 lettering once. Keep the masks independent of
// the renderer so rebuilding a panel never requires another font install.
struct PixelFont {
    static constexpr int first = 32, count = 95;
    struct Run { int left, right, y; };
    std::array<std::vector<Run>, count> glyphs;
    bool ready = false;

    PixelFont() {
        auto surface = SDL_CreateSurface(count * 8, 8, SDL_PIXELFORMAT_ARGB8888);
        if (!surface) return;
        auto renderer = SDL_CreateSoftwareRenderer(surface);
        if (renderer) {
            std::string chars;
            for (int i = 0; i < count; ++i) chars += char(first + i);
            ready = SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) && SDL_RenderClear(renderer) &&
                SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255) &&
                SDL_RenderDebugText(renderer, 0, 0, chars.c_str()) && SDL_RenderPresent(renderer);
            for (int y = 0; y < 8; ++y) {
                auto pixels = reinterpret_cast<Uint32*>(static_cast<BYTE*>(surface->pixels) + y * surface->pitch);
                for (int c = 0; c < count; ++c) {
                    int x = 0;
                    while (x < 8) {
                        if (!(pixels[c*8+x] & 255)) { ++x; continue; }
                        int left = x++;
                        while (x < 8 && (pixels[c*8+x] & 255)) ++x;
                        glyphs[c].push_back({left, x, y});
                    }
                }
            }
            SDL_DestroyRenderer(renderer);
        }
        SDL_DestroySurface(surface);
    }
};

// Coordinates are layout units. Rasterize directly into the output pixels.
class Canvas {
    Gdiplus::Bitmap bitmap;
    Gdiplus::Graphics graphics;
    float scale;
    std::vector<Gdiplus::Rect> spans;
    Gdiplus::Font fallback{Gdiplus::FontFamily::GenericSansSerif(), 11.f,
                           Gdiplus::FontStyleRegular, Gdiplus::UnitPixel};
    Gdiplus::Color ink{255,palette.text.r,palette.text.g,palette.text.b};
public:
    Canvas(int width, int height, int pitch, void* pixels, float scale)
        : bitmap(width, height, pitch, PixelFormat32bppPARGB, static_cast<BYTE*>(pixels)),
          graphics(&bitmap), scale(scale) {
        graphics.SetPageUnit(Gdiplus::UnitPixel);
        graphics.ScaleTransform(scale, scale);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        clear();
    }
    void clear() { graphics.Clear(Gdiplus::Color(255,palette.background.r,palette.background.g,palette.background.b)); }
    void color(themes::Color c) { color(c.r,c.g,c.b); }
    void color(BYTE r, BYTE g, BYTE b) { ink = Gdiplus::Color(255,r,g,b); }
    void fill(SDL_FRect rect) {
        Gdiplus::SolidBrush brush(ink);
        graphics.FillRectangle(&brush, rect.x, rect.y, rect.w, rect.h);
    }
    void outline(SDL_FRect rect) {
        Gdiplus::Pen pen(ink, 0.8f);
        graphics.DrawRectangle(&pen, rect.x, rect.y, rect.w, rect.h);
    }
    void line(float x, float y, float endX, float endY) {
        Gdiplus::Pen pen(ink, 1.25f);
        graphics.DrawLine(&pen, x, y, endX, endY);
    }
    void circle(float x, float y) {
        Gdiplus::Pen pen(ink, 1.25f);
        graphics.DrawEllipse(&pen, x, y, 12.f, 12.f);
    }
    void preview(const std::vector<uint16_t>& pixels, int w, int h, int x, int y) {
        if (w <= 0 || h <= 0 || pixels.size() != size_t(w*h)) return;
        std::vector<Uint32> argb(pixels.size());
        if (!SDL_ConvertPixels(w,h,SDL_PIXELFORMAT_RGB565,pixels.data(),w*2,
                               SDL_PIXELFORMAT_ARGB8888,argb.data(),w*4)) return;
        Gdiplus::Bitmap image(w,h,w*4,PixelFormat32bppARGB,reinterpret_cast<BYTE*>(argb.data()));
        const auto saved = graphics.Save();
        const float fit = std::min(164.f/w,192.f/h);
        const float dw = w*fit, dh = h*fit;
        graphics.SetInterpolationMode(fit*scale < 1.f ? Gdiplus::InterpolationModeHighQualityBilinear
                                                     : Gdiplus::InterpolationModeNearestNeighbor);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        graphics.DrawImage(&image,x-dw/2,y-dh/2,dw,dh);
        graphics.Restore(saved);
    }
    void text(float x, float y, const std::string& value) {
        if (value.empty()) return;
        static const PixelFont font;
        if (font.ready && std::all_of(value.begin(), value.end(), [](unsigned char c) {
                return c >= PixelFont::first && c < PixelFont::first + PixelFont::count;
            })) {
            spans.clear();
            // Round stroke boundaries once in output space, including at fractional scales.
            auto snap = [&](float v) { return int(SDL_roundf(v * scale)); };
            for (char c : value) {
                for (auto run : font.glyphs[c - PixelFont::first]) {
                    int left = snap(x + run.left), top = snap(y + run.y);
                    spans.emplace_back(left, top, snap(x + run.right) - left,
                                       snap(y + run.y + 1) - top);
                }
                x += 8;
            }
            if (!spans.empty()) {
                auto state = graphics.Save();
                graphics.ResetTransform();
                graphics.SetSmoothingMode(Gdiplus::SmoothingModeNone);
                Gdiplus::SolidBrush brush(ink);
                graphics.FillRectangles(&brush, spans.data(), int(spans.size()));
                graphics.Restore(state);
            }
            return;
        }
        std::wstring wide(value.size(), L'\0');
        int count = MultiByteToWideChar(CP_UTF8, 0, value.data(), int(value.size()),
                                        wide.data(), int(wide.size()));
        Gdiplus::SolidBrush brush(ink);
        graphics.DrawString(wide.data(), count, &fallback, Gdiplus::PointF(x,y-3.5f),
                            Gdiplus::StringFormat::GenericTypographic(), &brush);
    }
    bool ok() {
        graphics.Flush(Gdiplus::FlushIntentionSync);
        return graphics.GetLastStatus() == Gdiplus::Ok;
    }
};

template<class Paint>
bool paint(SDL_Texture* texture, float scale, Paint draw) {
    static GraphicsRuntime runtime;
    if (!runtime.token) return SDL_SetError("Could not initialize Windows graphics");
    void* pixels;
    int pitch;
    if (!SDL_LockTexture(texture, nullptr, &pixels, &pitch)) return false;
    bool ok;
    {
        Canvas canvas(int(texture->w), int(texture->h), pitch, pixels, scale);
        draw(canvas);
        ok = canvas.ok();
    }
    SDL_UnlockTexture(texture);
    return ok || SDL_SetError("Could not draw menu");
}
}
namespace ui {
inline void badge(ui::Canvas& r, int x, int y, std::string label) {
    SDL_FRect box{float(x), float(y - 2), float(label.size() * 8 + 12), 12};
    r.color(ui::palette.accent);
    r.outline(box);
    r.text(float(x + 6), float(y), label);
}

inline void glyph(ui::Canvas& r, SDL_GamepadType type, SDL_GamepadButton button, int x, int y) {
    const auto family = controls::detect(type);
    const bool nintendo = family == controls::Layout::Nintendo;
    auto label = SDL_GetGamepadButtonLabelForType(type, button);
    r.color(ui::palette.text);
    auto line = [&](int a, int b, int c, int d) {
        r.line(float(x + a), float(y + b), float(x + c), float(y + d));
    };
    switch (label) {
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
        line(1,-2,13,10); line(13,-2,1,10); return;
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
        r.circle(float(x+1),float(y-2));
        return;
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
        line(7,-2,0,9); line(0,9,14,9); line(14,9,7,-2); return;
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
        line(2,-1,12,-1); line(2,9,12,9); line(2,-1,2,9); line(12,-1,12,9); return;
    case SDL_GAMEPAD_BUTTON_LABEL_A: badge(r,x,y,"A"); return;
    case SDL_GAMEPAD_BUTTON_LABEL_B: badge(r,x,y,"B"); return;
    case SDL_GAMEPAD_BUTTON_LABEL_X: badge(r,x,y,"X"); return;
    case SDL_GAMEPAD_BUTTON_LABEL_Y: badge(r,x,y,"Y"); return;
    default: break;
    }
    if (button >= SDL_GAMEPAD_BUTTON_DPAD_UP && button <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) {
        auto arm = [&](SDL_GamepadButton direction, int dx, int dy) {
            SDL_FRect rect{float(x + 5 + dx * 4), float(y + 2 + dy * 4), 5, 5};
            if (button == direction) {
                r.color(ui::palette.accent);
                r.fill(rect);
            } else {
                r.color(ui::palette.muted);
                r.fill(rect);
            }
        };
        arm(SDL_GAMEPAD_BUTTON_DPAD_UP, 0, -1);
        arm(SDL_GAMEPAD_BUTTON_DPAD_DOWN, 0, 1);
        arm(SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1, 0);
        arm(SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1, 0);
        SDL_FRect center{float(x + 5), float(y + 2), 5, 5};
        r.color(ui::palette.edge);
        r.fill(center);
        return;
    }
    bool ps = SDL_GetGamepadButtonLabelForType(type, SDL_GAMEPAD_BUTTON_SOUTH) == SDL_GAMEPAD_BUTTON_LABEL_CROSS;
    if (button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) return badge(r,x,y,ps ? "L1" : nintendo ? "L" : "LB");
    if (button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) return badge(r,x,y,ps ? "R1" : nintendo ? "R" : "RB");
    if (ps && button == SDL_GAMEPAD_BUTTON_START) {
        for (int offset : {0,4,8}) line(0,offset,14,offset);
        return;
    }
    if (ps && button == SDL_GAMEPAD_BUTTON_BACK) {
        line(0,1,4,8); line(7,-2,7,6); line(14,1,10,8);
        return;
    }
    if (ps && button == SDL_GAMEPAD_BUTTON_TOUCHPAD) {
        line(0,-2,20,-2); line(0,-2,2,10); line(20,-2,18,10); line(2,10,18,10);
        line(10,0,10,6); line(7,3,10,6); line(13,3,10,6);
        return;
    }
    if (button == SDL_GAMEPAD_BUTTON_LEFT_STICK) return badge(r,x,y,ps ? "L3" : "LS");
    if (button == SDL_GAMEPAD_BUTTON_RIGHT_STICK) return badge(r,x,y,ps ? "R3" : "RS");
    if (button == SDL_GAMEPAD_BUTTON_START)
        return badge(r,x,y,nintendo ? "+" : family == controls::Layout::Xbox ? "MENU" : "START");
    if (button == SDL_GAMEPAD_BUTTON_BACK)
        return badge(r,x,y,nintendo ? "-" : family == controls::Layout::Xbox ? "VIEW" : "BACK");
    auto name = SDL_GetGamepadStringForButton(button);
    std::string upper = name ? name : "UNKNOWN";
    for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
    badge(r,x,y,upper);
}
}
