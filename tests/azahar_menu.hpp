// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "menu_canvas.hpp"

// The preview has no state or profile controls. Only expose working actions.
struct PreviewMenu {
    Settings& settings;
    SDL_Renderer* renderer{};
    SDL_Window* window{};
    SDL_AudioStream* audio{};
    SDL_Texture* panel{};
    std::filesystem::path config;
    controls::CentreButtons centre;
    bool active{}, confirming{}, quit{}, gamepad{}, hasTouch{}, fullscreen{};
    bool waitNeutral{}, dirty{}, held{}, fast{}, suppressed{};
    int row{};
    Uint64 holdStart{}, hintUntil{};
    std::string backend, error;

    void init(SDL_Window* w, SDL_Renderer* r, SDL_AudioStream* stream, bool gpu,
              const std::filesystem::path& dir, bool test) {
        window = w;
        renderer = r;
        audio = stream;
        backend = gpu ? "OpenGL" : "Software";
        if (!test) {
            config = dir / "Config" / "3ds.json";
            settings = Settings::load(config,true);
            if (!settings.speedSteps) settings.speedSteps = 6;
            ui::palette = themes::palettes[themes::load(dir / "Config")];
            if (settings.display) fullscreen = SDL_SetWindowFullscreen(window,true);
        }
        volume();
        panel = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,800,960);
        if (!panel) throw std::runtime_error(SDL_GetError());
    }
    void volume() {
        if (audio) {
            SDL_SetAudioStreamGain(audio,settings.muted ? 0.f : settings.volume/100.f);
            SDL_SetAudioStreamFrequencyRatio(audio,fast ? settings.speedSteps / 2.f : 1.f);
        }
    }
    void open(bool exit = false) {
        active = true;
        confirming = exit;
        row = 0;
        waitNeutral = true;
        hintUntil = 0;
        if (audio) SDL_ClearAudioStream(audio);
    }
    void resume() {
        if (dirty && !config.empty()) {
            try { settings.save(config); dirty = false; error.clear(); }
            catch (...) { error = "Settings could not be saved"; dirty = false; return; }
        }
        active = confirming = false;
        suppressed = true;
    }
    void action(SDL_Scancode key) {
        if (key == SDL_SCANCODE_F1) {
            if (active) resume(); else open();
            return;
        }
        if (key == SDL_SCANCODE_ESCAPE) {
            if (!active) open(true);
            else if (confirming) open();
            else resume();
            return;
        }
        if (!active) {
            if (key == SDL_SCANCODE_SPACE) { fast = !fast; if (audio) SDL_ClearAudioStream(audio); volume(); }
            return;
        }
        const bool select = key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER;
        const int dx = (key == SDL_SCANCODE_RIGHT) - (key == SDL_SCANCODE_LEFT);
        const int dy = (key == SDL_SCANCODE_DOWN) - (key == SDL_SCANCODE_UP);
        if (confirming) {
            if (dx || dy) row ^= 1;
            if (select) {
                if (row) { resume(); quit = !active; }
                else open();
            }
            return;
        }
        if (dy) row = (row+dy+5)%5;
        if (!dx && !select) return;
        if (row == 0 && select) resume();
        if (row == 1) {
            settings.volume = std::clamp(settings.volume+dx*5,0,100);
            settings.muted = dx ? false : !settings.muted;
            volume();
            dirty = true;
        }
        if (row == 2) {
            if (SDL_SetWindowFullscreen(window,!fullscreen)) {
                fullscreen = !fullscreen;
                settings.display = fullscreen;
                dirty = true;
            } else error = "Display mode unavailable";
        }
        if (row == 3) {
            settings.speedSteps = std::clamp(settings.speedSteps+(dx ? dx : 1),3,16);
            volume();
            dirty = true;
        }
        if (row == 4 && select) open(true);
    }
    void button(SDL_GamepadButton b) {
        gamepad = true;
        if (b == SDL_GAMEPAD_BUTTON_LEFT_STICK && !active) action(SDL_SCANCODE_SPACE);
        if (!active) return;
        if (b == controls::confirm(settings.family)) action(SDL_SCANCODE_RETURN);
        else if (b == controls::cancel(settings.family)) action(SDL_SCANCODE_ESCAPE);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) action(SDL_SCANCODE_UP);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) action(SDL_SCANCODE_DOWN);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) action(SDL_SCANCODE_LEFT);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) action(SDL_SCANCODE_RIGHT);
    }
    void poll(SDL_Gamepad* pad, bool focused) {
        const auto now = SDL_GetTicks();
        hasTouch = pad && SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD);
        if (!focused || !pad) { held = false; centre = {}; return; }
        auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad,b); };
        centre.update(down(SDL_GAMEPAD_BUTTON_BACK),down(SDL_GAMEPAD_BUTTON_START),now);
        bool pressed = hasTouch ? down(SDL_GAMEPAD_BUTTON_TOUCHPAD) : centre.paired;
        if (pressed && !held) { held = true; holdStart = now; gamepad = true; }
        if (held && !pressed) {
            held = false;
            if (now-holdStart < 2000) action(SDL_SCANCODE_F1);
        }
        if (held && now-holdStart >= 2000 && !confirming) open(true);
        if (!active) return;
        int x = SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTX);
        int y = SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTY);
        if (std::abs(x)<14000 && std::abs(y)<14000) waitNeutral = false;
        if (waitNeutral || std::max(std::abs(x),std::abs(y))<20000) return;
        waitNeutral = true;
        if (std::abs(y)>std::abs(x)) button(y>0 ? SDL_GAMEPAD_BUTTON_DPAD_DOWN : SDL_GAMEPAD_BUTTON_DPAD_UP);
        else button(x>0 ? SDL_GAMEPAD_BUTTON_DPAD_RIGHT : SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    }
    void pointer(float x,float y,bool click) {
        if (!active || x < 20 || x >= 380) return;
        if (confirming) {
            if (y < 246 || y >= 286 || (x >= 196 && x < 204)) return;
            row = x >= 204;
        } else {
            if (y < 40 || y >= 182 || int(y-40)%29 >= 26) return;
            row = int(y-40)/29;
        }
        gamepad = false;
        if (click) {
            if (!confirming && (row == 1 || row == 3) && x >= 235)
                action(x < 279 ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT);
            else action(SDL_SCANCODE_RETURN);
        }
    }
    bool draw() {
        using namespace ui;
        auto type = controls::glyphType(settings.family);
        if (!paint(panel,2.f,[&](Canvas& c) {
            auto rect = [&](int x,int y,int w,int h,themes::Color color) {
                c.color(color); c.fill({float(x),float(y),float(w),float(h)});
            };
            auto text = [&](int x,int y,const std::string& s,themes::Color color) {
                c.color(color); c.text(float(x),float(y),s);
            };
            text(20,19,"3DS  /  PAUSED",palette.accent);
            text(302,19,backend,palette.muted);
            if (confirming) {
                text(20,177,"Exit game?",palette.text);
                text(20,207,"Unsaved progress will be lost.",palette.highlight);
                for (int i=0;i<2;++i) {
                    rect(20+i*184,246,176,40,row==i ? palette.selection : palette.panel);
                    text(80+i*184,262,i ? "Exit" : "Cancel",i ? palette.danger : palette.text);
                }
                return;
            }
            const std::string options[] = {"Resume","Volume","Display","Fast-forward speed","Exit game"};
            for (int i=0;i<5;++i) {
                int y = 40+i*29;
                rect(20,y,360,26,i==row ? palette.selection : palette.panel);
                if (i==row) rect(20,y,3,26,palette.accent);
                text(31,y+9,options[i],i==4 ? palette.danger : palette.text);
                if (i == 1) text(245,y+9,settings.muted ? "Muted" : "< "+std::to_string(settings.volume)+"% >",palette.accent);
                if (i == 2) text(245,y+9,fullscreen ? "Fullscreen" : "Windowed",palette.accent);
                if (i == 3) text(245,y+9,"< "+settings.speedLabel()+" >",palette.accent);
            }
            text(20,199,"CONTROL",palette.accent);
            text(154,199,"KEYBOARD",palette.accent);
            text(268,199,controls::names[int(settings.family)],palette.accent);
            const char* labels[] = {"A / B / X / Y","Circle Pad","C-stick","D-pad","L / R","ZL / ZR","Start / Select","Touch","Fast-forward","Settings"};
            const char* keys[] = {"Z X C V","I J K L","T F G H","Arrows","A / S","Q / W","Enter / Bksp","Mouse","Space","F1"};
            for (int i=0;i<10;++i) {
                int y = 222+i*22;
                if (!(i%2)) rect(20,y-6,360,21,palette.panel);
                text(26,y,labels[i],palette.text);
                text(154,y,keys[i],palette.muted);
                if (i == 0) {
                    int x=268;
                    for (int b : {int(A),int(B),int(DsX),int(DsY)}) {
                        glyph(c,type,settings.buttons[b],x,y);
                        x+=28;
                    }
                } else if (i==4 || i==6) {
                    glyph(c,type,settings.buttons[i==4 ? L : Start],268,y);
                    glyph(c,type,settings.buttons[i==4 ? R : Select],328,y);
                } else if (i==5) {
                    text(268,y,std::string(settings.triggerName(Settings::leftTrigger))+" / "+settings.triggerName(Settings::rightTrigger),palette.text);
                } else if (i==8) glyph(c,type,SDL_GAMEPAD_BUTTON_LEFT_STICK,268,y);
                else if (i==9 && hasTouch) glyph(c,type,SDL_GAMEPAD_BUTTON_TOUCHPAD,268,y);
                else text(268,y,i==1 ? "Left stick" : i==2 ? "Right stick" : i==3 ? "D-pad" :
                    i==7 ? "Mouse" : controls::pairName(settings.family),palette.text);
            }
            if (!error.empty()) text(20,455,error,palette.danger);
            else if (gamepad) {
                glyph(c,type,controls::confirm(settings.family),20,455);
                text(54,455,"Select",palette.text);
                glyph(c,type,controls::cancel(settings.family),160,455);
                text(198,455,"Resume",palette.text);
            } else text(20,455,"Arrows  Adjust    Enter  Select    Esc  Back",palette.muted);
        })) return false;
        if (!SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer,panel,nullptr,nullptr)) return false;
        return SDL_RenderPresent(renderer);
    }
    void hints() {
        const auto now = SDL_GetTicks();
        if (now>=hintUntil && !fast && !held) return;
        auto label = held ? std::string("Hold to exit") : fast ? settings.speedLabel() :
            std::string("F1 Settings   Esc Exit") + (hasTouch ? "   Touchpad Settings" : "");
        SDL_FRect bar{6,6,float(label.size()*8+12),20};
        const auto& p = ui::palette;
        SDL_SetRenderDrawColor(renderer,p.background.r,p.background.g,p.background.b,255);
        SDL_RenderFillRect(renderer,&bar);
        SDL_SetRenderDrawColor(renderer,p.accent.r,p.accent.g,p.accent.b,255);
        SDL_RenderDebugText(renderer,12,12,label.c_str());
        if (held) {
            bar.y += 18; bar.h=2;
            bar.w *= std::min(1.f,float(now-holdStart)/2000);
            SDL_RenderFillRect(renderer,&bar);
        }
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
    }
};
