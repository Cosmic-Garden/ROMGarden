// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "menu_canvas.hpp"
#include "volume_preview.hpp"

#include "azahar_layout.hpp"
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
    enum Page { Main, Saves, Controls } page = Main;
    enum Request { None, Exit, Store, Load, Switch, Reset } request = None;
    Core* core{};
    Save* save{};
    int slot{1}, targetProfile{1}, restart{}, column{}, capture{}, returnRow{};
    bool renaming{};
    std::string name, stamp;
    StatePreview thumbnail, lastFrame;
    static constexpr int actions[] = {Up,Down,Left,Right,A,B,DsX,DsY,Select,Start,L,R,
        DsCount,DsCount+1,DsCount+2,DsCount+3,DsCount+4,DsCount+5,DsCount+6,DsCount+7,DsCount+8,DsCount+9};
    static constexpr const char* labels[] = {"Up","Down","Left","Right","A","B","X","Y","Select","Start","L","R",
        "ZL","ZR","Circle up","Circle down","Circle left","Circle right","C up","C down","C left","C right"};
    static constexpr int count = int(std::size(actions));
    static constexpr const char* layouts[] = {"Stacked","Side by side","Large + small","Single"};
    ScreenPair screens() const { return ScreenPair::arrange(settings.screens.layout,settings.screens.swap); }
    bool preview{};
    DsDisplay original{};
    SDL_Rect originalWindow{};
    float mouseX{}, mouseY{};
    bool pinned{};
    void pinPointer() {
        SDL_GetGlobalMouseState(&mouseX,&mouseY);
        pinned=true;
    }
    bool movedPointer(float x,float y) {
        if (pinned && x==mouseX && y==mouseY) return false;
        pinned=false;
        return true;
    }
    void beginPreview() {
        if (lastFrame.pixels.size()!=400*480) {
            error="Resume until a game frame is available";
            return;
        }
        pinPointer();
        original=settings.screens;
        SDL_GetWindowPosition(window,&originalWindow.x,&originalWindow.y);
        SDL_GetWindowSize(window,&originalWindow.w,&originalWindow.h);
        preview=true;
        if (row==6) changeLayout(0);
        viewport();
    }
    void endPreview(bool apply) {
        if (!preview) return;
        pinPointer();
        preview=false;
        if (apply) dirty |= !(settings.screens==original);
        else {
            settings.screens=original;
            if (!fullscreen && !(SDL_GetWindowFlags(window)&(SDL_WINDOW_MAXIMIZED|SDL_WINDOW_FULLSCREEN))) {
                SDL_SetWindowSize(window,originalWindow.w,originalWindow.h);
                SDL_SetWindowPosition(window,originalWindow.x,originalWindow.y);
            }
        }
        viewport();
    }
    SDL_Texture* pausedFrame{};
    void fitWindow() {
        if (fullscreen || (SDL_GetWindowFlags(window)&(SDL_WINDOW_MAXIMIZED|SDL_WINDOW_FULLSCREEN))) return;
        SDL_Rect area{};
        if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window),&area)) return;
        const auto pair=screens();
        int x,y,w,h;
        SDL_GetWindowPosition(window,&x,&y);
        SDL_GetWindowSize(window,&w,&h);
        const float scale=std::min({pair.height==240 ? 2.f : 1.5f,
            (area.w-36.f)/pair.width,(area.h-80.f)/pair.height});
        if (scale<=0) return;
        int nw=int(pair.width*scale+.5f), nh=int(pair.height*scale+.5f);
        SDL_SetWindowSize(window,nw,nh);
        SDL_SetWindowPosition(window,std::clamp(x+(w-nw)/2,area.x+10,area.x+area.w-nw-10),
            std::clamp(y+(h-nh)/2,area.y+40,area.y+area.h-nh-10));
    }
    void changeLayout(int delta) {
        if (!preview) return;
        pinPointer();
        if (delta) settings.screens.layout=(settings.screens.layout+delta+4)%4;
        else settings.screens.swap=!settings.screens.swap;
        fitWindow();
        viewport();
    }
    bool drawPreview(bool present=true) {
        auto pair=screens();
        if (!pausedFrame) pausedFrame=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_RGB565,
                                                       SDL_TEXTUREACCESS_STREAMING,400,480);
        // A resize can invalidate the streaming texture used for gameplay.
        // Recreate both screens from the upright CPU snapshot while paused.
        if (!pausedFrame || lastFrame.pixels.size()!=400*480 ||
            !SDL_UpdateTexture(pausedFrame,nullptr,lastFrame.pixels.data(),400*sizeof(uint16_t)) ||
            !pair.present(renderer,pausedFrame,false)) return false;
        if (!ui::paint(panel,2.f,[&](ui::Canvas& c) {
            c.color(ui::palette.accent);
            c.text(8,8,"<");
            c.text(148,8,">");
            c.text(175,8,"Swap");
            if (gamepad) {
                auto type=controls::glyphType(settings.family);
                ui::glyph(c,type,controls::confirm(settings.family),20,31);
                ui::glyph(c,type,controls::cancel(settings.family),158,31);
            } else {
                ui::badge(c,12,31,"Enter");
                ui::badge(c,150,31,"Esc");
            }
            c.text(75,31,"Apply");
            c.text(202,31,"Cancel");
            c.color(ui::palette.text);
            c.text(26,8,layouts[settings.screens.layout]);
        })) return false;
        SDL_FRect src{0,0,600,96}, dst{(pair.width-300.f)/2,pair.height-50.f,300,48};
        return SDL_RenderTexture(renderer,panel,&src,&dst) && (!present || SDL_RenderPresent(renderer));
    }
    void viewport() {
        auto pair = screens();
        SDL_SetRenderLogicalPresentation(renderer,active && !preview ? 400 : pair.width,active && !preview ? 480 : pair.height,
                                         SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }
    void refreshSlot() {
        thumbnail = {};
        stamp = "Empty";
        if (!save) return;
        try {
            stamp = save->stateTime(slot);
            thumbnail = save->preview(slot);
        } catch (...) { stamp = "Unreadable"; }
    }
    void stopEntry() {
        if (renaming) SDL_StopTextInput(window);
        renaming = false;
        capture = 0;
    }
    void go(Page p,int at=0) {
        stopEntry();
        page = p;
        row = at;
        error.clear();
        confirming = false;
        request = None;
        if (p==Saves && save) {
            slot=save->lastSlot();
            targetProfile = save->profile;
            refreshSlot();
        }
    }
    void ask(Request next) {
        stopEntry();
        returnRow = row;
        request = next;
        confirming = true;
        row = 0;
        error.clear();
    }
    std::string slotName() const { return slot ? "Slot "+std::to_string(slot) : "Quick"; }
    void rememberSlot() {
        try { save->rememberSlot(slot); }
        catch (const std::exception&) { error+=" (slot preference not saved)"; }
    }
    void answer(bool yes) {
        const auto op = request;
        confirming = false;
        request = None;
        row = returnRow;
        if (!yes) return;
        if (op==Exit || op==Switch) {
            resume();
            if (!active) {
                if (op==Switch) restart = targetProfile;
                quit = true;
            }
            return;
        }
        if (op==Reset) {
            Settings defaults(true,settings.family);
            if (!column) { settings.keys = defaults.keys; settings.extraKeys = defaults.extraKeys; }
            else settings.padMap = defaults.padMap;
            dirty = true;
            error = "Default bindings restored";
            return;
        }
        if (!save || !core) return;
        try {
            if (op==Store) {
                auto bytes = core->snapshot();
                save->writeState(slot,bytes,lastFrame.pixels,lastFrame.width,lastFrame.height);
                error = slotName()+" saved";
                rememberSlot();
            } else if (op==Load) {
                auto bytes = save->readState(slot);
                if (!core->loadState(bytes)) throw std::runtime_error("Core rejected state");
                resetAudio();
                error = slotName()+" loaded";
                rememberSlot();
                notice=error;
                lastFrame = thumbnail;
                resume();
                if (!active) {
                    noticeUntil=SDL_GetTicks()+1800;
                }
            }
        } catch (const std::exception& e) {
            error = std::string(e.what()).substr(0,44);
        }
        refreshSlot();
    }
    void bindKey(SDL_Scancode k) {
        if (k==SDL_SCANCODE_ESCAPE) { capture=0; return; }
        if (reserved(k) || k==SDL_SCANCODE_SPACE || !*SDL_GetScancodeName(k)) {
            error = "Reserved key. Choose another."; return;
        }
        auto& dest=settings.key3ds(actions[row]);
        for (int i=0;i<count;++i)
            if (settings.key3ds(i)==k) { settings.key3ds(i)=dest; break; }
        dest=k;
        capture=0; dirty=true; error.clear();
    }
    void bindPad(int physical) {
        auto& order = settings.padMap;
        auto other = std::ranges::find(order,physical);
        if (other == order.end()) { error="Choose a game button or trigger"; return; }
        std::swap(order[actions[row]],*other);
        capture=0; dirty=true; error.clear();
    }
    void inputText(const char* text) {
        if (!renaming) return;
        for (; *text && name.size()<22; ++text)
            if (*text>=32 && *text<=126) name.push_back(*text);
    }
    int rows() const { return page==Controls ? count+2 : page==Saves ? 6 : 9; }
    int scroll() const { return page==Controls ? std::clamp(row-8,0,rows()-15) : 0; }
    Uint64 holdStart{}, hintUntil{}, noticeUntil{};
    std::string notice;
    std::string backend, error;

    void init(SDL_Window* w, SDL_Renderer* r, SDL_AudioStream* stream, bool gpu,
              const std::filesystem::path& dir, bool test) {
        window = w;
        renderer = r;
        audio = stream;
        recent.resize((sampleRate / 2) * 2);
        backend = gpu ? "OpenGL" : "Software";
        if (!test) {
            config = dir / "Config" / "3ds.json";
            settings = Settings::load(config,true);
            if (!settings.speedSteps) settings.speedSteps = 6;
            ui::palette = themes::palettes[themes::load(dir / "Config")];
            if (settings.display) fullscreen = SDL_SetWindowFullscreen(window,true);
        }
        fitWindow();
        viewport();
        volume();
        panel = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,800,960);
        if (!panel) throw std::runtime_error(SDL_GetError());
    }
    int sampleRate{};
    std::vector<int16_t> recent;
    size_t cursor{};
    void previewVolume() {
        resetAudio();
        volume();
        if (!audio || settings.muted || !settings.volume || recent.empty()) return;
        const auto clip = volumeClip(recent,cursor);
        if (!SDL_PutAudioStreamData(audio,clip.data(),int(clip.size()*sizeof(int16_t))) ||
            !SDL_FlushAudioStream(audio) || !SDL_ResumeAudioStreamDevice(audio))
            error = "Audio preview unavailable";
    }
    bool priming{};
    float ratio{1.f};
    unsigned underruns{}, drops{};
    void resetAudio() {
        if (!audio) return;
        SDL_PauseAudioStreamDevice(audio);
        SDL_ClearAudioStream(audio);
        priming=true;
        ratio=1.f;
        SDL_SetAudioStreamFrequencyRatio(audio,ratio);
    }
    void feedAudio(const int16_t* data,size_t count) {
        if (!audio || !count || recent.empty()) return;
        for (size_t i=0; i<count*2; ++i) {
            recent[cursor++] = data[i];
            if (cursor == recent.size()) cursor = 0;
        }
        int queued=SDL_GetAudioStreamQueued(audio);
        if (fast) {
            // Aim for ~90 ms of playable audio at the speed the core actually
            // sustains. A fixed requested ratio drains the queue on slow frames.
            if (!priming && queued==0) { ++underruns; resetAudio(); }
            const float seconds=float(queued)/(4*sampleRate);
            if (!priming) {
                const float target=std::clamp(seconds/.09f,1.f,settings.speedSteps*.5f);
                ratio+=(target<ratio*.65f ? .18f : .045f)*(target-ratio);
                SDL_SetAudioStreamFrequencyRatio(audio,ratio);
            }
        }
        // Bound latency if the output device stalls.
        if (queued<sampleRate*4*ratio*.35f)
            SDL_PutAudioStreamData(audio,data,int(count*4));
        else ++drops;
        if (priming && (!fast || queued+count*4>=sampleRate*4*.09f)) {
            SDL_ResumeAudioStreamDevice(audio);
            priming=false;
        }
    }
    void volume() {
        if (audio) {
            SDL_SetAudioStreamGain(audio,settings.muted ? 0.f : settings.volume/100.f);
            if (!fast) SDL_SetAudioStreamFrequencyRatio(audio,1.f);
        }
    }
    void open(bool exit = false) {
        endPreview(false);
        active = true;
        go(Main);
        viewport();
        if (exit) ask(Exit);
        waitNeutral = true;
        hintUntil = 0;
        resetAudio();
    }
    void resume() {
        endPreview(false);
        stopEntry();
        if (dirty && !config.empty()) {
            try { settings.save(config); dirty = false; error.clear(); }
            catch (...) { error = "Settings could not be saved"; return; }
        }
        resetAudio();
        preview=active=confirming=false;
        suppressed = true;
        viewport();
    }
    void action(SDL_Scancode key) {
        const bool select = key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER;
        const bool back = key == SDL_SCANCODE_ESCAPE;
        if (renaming) {
            if (back) stopEntry();
            else if (key == SDL_SCANCODE_BACKSPACE && !name.empty()) name.pop_back();
            else if (select) {
                try { save->renameProfile(save->profile,name); stopEntry(); error="Profile renamed"; }
                catch (...) { error="Use 1 to 22 printable characters"; }
            }
            return;
        }
        if (capture) {
            if (back) { capture=0; error.clear(); }
            else if (capture==1) bindKey(key);
            return;
        }
        if (key == SDL_SCANCODE_F1) {
            if (active) resume(); else open();
            return;
        }
        if (preview) {
            if (key==SDL_SCANCODE_LEFT || key==SDL_SCANCODE_RIGHT) changeLayout(key==SDL_SCANCODE_LEFT ? -1 : 1);
            else if (key==SDL_SCANCODE_UP || key==SDL_SCANCODE_DOWN) changeLayout(0);
            else if (select || back) endPreview(select);
            return;
        }
        if (back) {
            if (!active) open(true);
            else if (confirming) answer(false);
            else if (page!=Main) go(Main,page==Saves ? 1 : 7);
            else resume();
            return;
        }
        if (!active) {
            if (key == SDL_SCANCODE_SPACE) { fast = !fast; resetAudio(); volume(); }
            return;
        }
        const int dx = (key == SDL_SCANCODE_RIGHT) - (key == SDL_SCANCODE_LEFT);
        const int dy = (key == SDL_SCANCODE_DOWN) - (key == SDL_SCANCODE_UP);
        if (confirming) {
            if (dx || dy) row ^= 1;
            if (select) answer(row==1);
            return;
        }
        if (dy || dx || select) error.clear();
        if (dy) row = (row+dy+rows())%rows();
        if (!dx && !select) return;
        if (page==Controls) {
            if (dx) column ^= 1;
            if (!select) return;
            if (row==count+1) go(Main,7);
            else if (row==count) ask(Reset);
            else if (column && row>=14) error="Sticks use their native axes";
            else capture=column+1;
            return;
        }
        if (page==Saves) {
            if (row==0) {
                if (!dx) return;
                slot=(slot+dx+10)%10;
                refreshSlot();
            } else if (row==1 && select) ask(Store);
            else if (row==2 && select) {
                if (stamp=="Empty") error="Empty state slot"; else ask(Load);
            } else if (row==3) {
                if (dx) targetProfile=(targetProfile-1+dx+9)%9+1;
                else if (targetProfile!=save->profile) ask(Switch);
                else error="Use Left or Right to choose a profile";
            } else if (row==4 && select) {
                name=save->profileName(save->profile);
                if (SDL_StartTextInput(window)) renaming=true;
                else error="Keyboard unavailable";
            } else if (row==5 && select) go(Main,1);
            return;
        }
        if (row==0 && select) resume();
        if (row==2) {
            settings.volume = std::clamp(settings.volume+dx*5,0,100);
            settings.muted = dx ? false : !settings.muted;
            previewVolume();
            dirty=true;
        }
        if (row==3) {
            if (SDL_SetWindowFullscreen(window,!fullscreen)) {
                fullscreen = !fullscreen;
                if (!fullscreen) fitWindow();
                settings.display = fullscreen;
                dirty = true;
            } else error = "Display mode unavailable";
        }
        if (row==4) {
            settings.speedSteps = std::clamp(settings.speedSteps+(dx ? dx : 1),3,16);
            volume();
            dirty = true;
        }
        if ((row==5 || row==6) && select) beginPreview();
        if (row==1 && select) {
            if (save) go(Saves); else error="Import into the library to use profiles";
        } else if (row==7 && select) { column=gamepad; go(Controls); }
        else if (row==8 && select) ask(Exit);
    }
    void button(SDL_GamepadButton b) {
        gamepad = true;
        if (capture) {
            if (capture==2) {
                const auto found=std::ranges::find(settings.buttons,b);
                if (found!=settings.buttons.end()) bindPad(int(found-settings.buttons.begin()));
                else error="Use a game button or trigger";
            }
            else if (b==controls::cancel(settings.family)) capture=0;
            return;
        }
        if (b == SDL_GAMEPAD_BUTTON_LEFT_STICK && !active) action(SDL_SCANCODE_SPACE);
        if (!active) return;
        if (b == controls::confirm(settings.family)) action(SDL_SCANCODE_RETURN);
        else if (b == controls::cancel(settings.family)) action(SDL_SCANCODE_ESCAPE);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) action(SDL_SCANCODE_UP);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) action(SDL_SCANCODE_DOWN);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) action(SDL_SCANCODE_LEFT);
        else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) action(SDL_SCANCODE_RIGHT);
    }
    static constexpr Uint64 exitHoldMs=2000;
    bool holdHandled{};
    void updateHold(bool pressed,Uint64 now) {
        if (pressed && !held) {
            held=true;
            holdHandled=false;
            holdStart=now;
            gamepad=true;
        }
        if (!held) return;
        if (!holdHandled && now>=holdStart && now-holdStart>=exitHoldMs) {
            holdHandled=true;
            if (!confirming) open(true);
        }
        if (!pressed) {
            held=false;
            if (!holdHandled) action(SDL_SCANCODE_F1);
        }
    }
    void poll(SDL_Gamepad* pad, bool focused) {
        const auto now = SDL_GetTicks();
        hasTouch = pad && SDL_GamepadHasButton(pad,SDL_GAMEPAD_BUTTON_TOUCHPAD);
        if (!focused || !pad) { held = false; centre = {}; return; }
        auto down = [&](SDL_GamepadButton b) { return SDL_GetGamepadButton(pad,b); };
        centre.update(down(SDL_GAMEPAD_BUTTON_BACK),down(SDL_GAMEPAD_BUTTON_START),now);
        bool pressed = hasTouch ? down(SDL_GAMEPAD_BUTTON_TOUCHPAD) : centre.paired;
        updateHold(pressed,now);
        if (!active || capture || renaming) return;
        int x = SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTX);
        int y = SDL_GetGamepadAxis(pad,SDL_GAMEPAD_AXIS_LEFTY);
        if (std::abs(x)<14000 && std::abs(y)<14000) waitNeutral = false;
        if (waitNeutral || std::max(std::abs(x),std::abs(y))<20000) return;
        waitNeutral = true;
        if (std::abs(y)>std::abs(x)) button(y>0 ? SDL_GAMEPAD_BUTTON_DPAD_DOWN : SDL_GAMEPAD_BUTTON_DPAD_UP);
        else button(x>0 ? SDL_GAMEPAD_BUTTON_DPAD_RIGHT : SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    }
    std::string profileLabel() const {
        auto target=save->profileName(targetProfile);
        if (target.empty()) target="New";
        return "< "+std::to_string(targetProfile)+"  "+target.substr(0,17)+" >";
    }
    void pointer(float x,float y,bool click) {
        if (preview) {
            const auto pair=screens();
            x-=(pair.width-300.f)/2;
            if (!click || y<pair.height-50 || y>=pair.height-2 || x<0 || x>=300) return;
            if (y>=pair.height-26) endPreview(x<144);
            else if (x<164) changeLayout(x<82 ? -1 : 1);
            else if (x<232) changeLayout(0);
            return;
        }
        if (!active || capture || renaming || x < 20 || x >= 380) return;
        if (confirming) {
            if (y < 246 || y >= 286 || (x >= 196 && x < 204)) return;
            row = x >= 204;
        } else {
            if (page==Controls) {
                if (y<65 || y>=425) return;
                if (!click) return;
                row=scroll()+int(y-65)/24;
                column=x>=253;
            } else {
                if (y < 40 || y >= 40+rows()*29 || int(y-40)%29 >= 26) return;
                row = int(y-40)/29;
            }
        }
        gamepad = false;
        if (click) {
            if (!confirming && page==Main && (row==2 || row==4) && x>=240)
                action(x<325 ? SDL_SCANCODE_LEFT : SDL_SCANCODE_RIGHT);
            else if (!confirming && page==Saves && (row==0 || row==3) && x>=156) {
                const int left=368-8*int((row==0 ? slotName().size()+4 : profileLabel().size()));
                if (x>=344) action(SDL_SCANCODE_RIGHT);
                else if (x>=left-12 && x<left+20) action(SDL_SCANCODE_LEFT);
                else if (row==3) action(SDL_SCANCODE_RETURN);
            }
            else action(SDL_SCANCODE_RETURN);
        }
    }
    bool draw() {
        if (preview) return drawPreview();
        using namespace ui;
        auto type = controls::glyphType(settings.family);
        if (!paint(panel,2.f,[&](Canvas& c) {
            auto rect = [&](int x,int y,int w,int h,themes::Color color) {
                c.color(color); c.fill({float(x),float(y),float(w),float(h)});
            };
            auto text = [&](int x,int y,const std::string& s,themes::Color color) {
                c.color(color); c.text(float(x),float(y),s);
            };
            text(20,19,page==Main ? "3DS  /  PAUSED" : page==Saves ? "SAVES  /  PROFILE "+std::to_string(save->profile) : "CONTROLS",palette.accent);
            text(302,19,backend,palette.muted);
            if (confirming) {
                const std::string label = request==Store ? "Save" : request==Load ? "Load" :
                    request==Switch ? "Switch" : request==Reset ? "Reset" : "Exit";
                const std::string target = request==Store || request==Load ? "  /  "+slotName() :
                    request==Switch ? " to profile "+std::to_string(targetProfile) :
                    request==Reset ? (column ? " controller" : " keyboard") : " game";
                text(20,177,label+target+"?",palette.text);
                text(20,207,request==Store ? (stamp=="Empty" ? "Save the current game state." : "This replaces the existing state.") :
                    request==Reset ? "Restore the default button assignments." : "Unsaved progress will be lost.",palette.highlight);
                for (int i=0;i<2;++i) {
                    rect(20+i*184,246,176,40,row==i ? (i && request==Exit ? palette.danger : palette.selection) : palette.panel);
                    std::string caption=i ? label : "Cancel";
                    text(108+i*184-int(caption.size())*4,262,caption,i && request==Exit ? (row==i ? palette.background : palette.danger) : palette.text);
                }
                return;
            }
            auto item = [&](int i,int y,std::string title,std::string value) {
                const bool exit=i==8 && page==Main;
                rect(20,y,360,26,i==row ? (exit ? palette.danger : palette.selection) : palette.panel);
                if (i==row && !exit) rect(20,y,3,26,palette.accent);
                text(31,y+9,title,exit ? (i==row ? palette.background : palette.danger) : palette.text);
                text(368-int(value.size())*8,y+9,value,palette.accent);
            };
            if (page==Controls) {
                text(26,45,"ACTION",palette.muted);
                text(154,45,"KEYBOARD",!column ? palette.accent : palette.muted);
                text(268,45,controls::names[int(settings.family)],column ? palette.accent : palette.muted);
                for (int i=scroll();i<scroll()+15;++i) {
                    int y=65+(i-scroll())*24;
                    rect(20,y,360,22,i==row ? palette.selection : palette.panel);
                    if (i==row) rect(i>=count ? 20 : column ? 253 : 144,y,3,22,palette.accent);
                    if (i>=count) {
                        text(30,y+7,i==count ? "Restore defaults" : "Back",palette.text);
                        continue;
                    }
                    text(30,y+7,labels[i],palette.text);
                    int a=actions[i];
                    text(154,y+7,std::string(SDL_GetScancodeName(settings.key3ds(a))).substr(0,12),palette.accent);
                    if (i>=14) text(268,y+7,i<18 ? "Left stick" : "Right stick",palette.muted);
                    else {
                        int p=settings.padMap[a];
                        if (p<DsCount) glyph(c,type,settings.buttons[p],268,y+7);
                        else badge(c,268,y+7,settings.triggerName(p==DsCount ? Settings::leftTrigger : Settings::rightTrigger));
                    }
                }
                text(20,436,capture ? (column ? "Press a button or trigger. Esc cancels." : "Press a key. Esc cancels.") :
                    "Left / Right   Choose keyboard or gamepad",palette.muted);
            } else if (page==Saves) {
                item(0,40,"State slot","< "+slotName()+" >");
                item(1,69,"Save state","");
                item(2,98,"Load state","");
                item(3,127,"Switch profile",profileLabel());
                item(4,156,"Rename current",renaming ? name+"_" : save->profileName(save->profile));
                item(5,185,"Back","");
                text(20,229,"STATE  /  "+slotName(),palette.accent);
                text(205,229,stamp,palette.muted);
                if (thumbnail.pixels.empty()) text(132,333,"No state preview",palette.muted);
                else c.preview(thumbnail.pixels,thumbnail.width,thumbnail.height,200,344);
            } else {
                item(0,40,"Resume","");
                item(1,69,"Saves and profiles",save ? "Profile "+std::to_string(save->profile) : "Library only");
                item(2,98,"Volume",settings.muted ? "Muted" : "< "+std::to_string(settings.volume)+"% >");
                item(3,127,"Display",fullscreen ? "Fullscreen" : "Windowed");
                item(4,156,"Fast-forward speed","< "+settings.speedLabel()+" >");
                item(5,185,"Layout",layouts[settings.screens.layout]);
                item(6,214,settings.screens.layout==3 ? "Visible screen" : "Swap screens",
                    settings.screens.layout==3 ? (settings.screens.swap ? "Lower" : "Upper") : (settings.screens.swap ? "On" : "Off"));
                item(7,243,"Controls","Remap");
                item(8,272,"Exit game","");
                text(20,320,"3DS",palette.accent);
                text(154,320,"KEYBOARD",palette.accent);
                text(268,320,controls::names[int(settings.family)],palette.accent);
                for (int i=0;i<4;++i) {
                    int y=344+i*25;
                    int a=actions[i+4];
                    text(26,y,labels[i+4],palette.text);
                    text(154,y,std::string(SDL_GetScancodeName(settings.key3ds(a))).substr(0,12),palette.muted);
                    int p=settings.padMap[a];
                    if (p<DsCount) glyph(c,type,settings.buttons[p],268,y);
                    else badge(c,268,y,settings.triggerName(p==DsCount ? Settings::leftTrigger : Settings::rightTrigger));
                }
            }
            if (renaming) text(20,455,"Enter saves the name. Esc cancels.",palette.accent);
            else if (!error.empty()) text(20,455,error,palette.highlight);
            else if (gamepad) {
                glyph(c,type,controls::confirm(settings.family),20,455);
                text(54,455,"Select",palette.text);
                glyph(c,type,controls::cancel(settings.family),160,455);
                text(198,455,page==Main ? "Resume" : "Back",palette.text);
            } else text(20,455,"Arrows  Adjust    Enter  Select    Esc  Back",palette.muted);
        })) return false;
        if (!SDL_RenderClear(renderer) || !SDL_RenderTexture(renderer,panel,nullptr,nullptr)) return false;
        return SDL_RenderPresent(renderer);
    }
    SDL_Texture* hintPanel{};
    int hintKind{-1};
    void trackInput(const SDL_Event& e, SDL_Gamepad* pad) {
        if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN) pinned=false;
        if (e.type==SDL_EVENT_MOUSE_BUTTON_DOWN || e.type==SDL_EVENT_MOUSE_WHEEL ||
            (e.type==SDL_EVENT_MOUSE_MOTION && (e.motion.xrel || e.motion.yrel)))
            gamepad=false;
        if (pad && (e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type==SDL_EVENT_GAMEPAD_BUTTON_UP) &&
            e.gbutton.which==SDL_GetGamepadID(pad) && e.gbutton.button==SDL_GAMEPAD_BUTTON_TOUCHPAD)
            updateHold(e.type==SDL_EVENT_GAMEPAD_BUTTON_DOWN,e.gbutton.timestamp/1000000);
        if (pad && e.type==SDL_EVENT_GAMEPAD_AXIS_MOTION &&
            e.gaxis.which==SDL_GetGamepadID(pad) && std::abs(int(e.gaxis.value))>16000)
            gamepad=true;
    }
    void startupHint() {
        const int kind = gamepad ? 1+2*int(settings.family)+int(hasTouch) : 0;
        const int x=gamepad && !hasTouch ? 124 : 66;
        const int width=x+114;
        if (!hintPanel)
            hintPanel=SDL_CreateTexture(renderer,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,480,132);
        if (!hintPanel) return;
        if (kind!=hintKind) {
            if (!ui::paint(hintPanel,2.f,[&](ui::Canvas& c) {
                auto type=controls::glyphType(settings.family);
                for (int y : {9,29}) {
                    if (gamepad && hasTouch) ui::glyph(c,SDL_GAMEPAD_TYPE_PS5,SDL_GAMEPAD_BUTTON_TOUCHPAD,8,y);
                    else ui::badge(c,8,y,gamepad ? controls::pairName(settings.family) : (y==9 ? "F1" : "Esc"));
                }
                if (gamepad) ui::glyph(c,type,SDL_GAMEPAD_BUTTON_LEFT_STICK,8,49);
                else ui::badge(c,8,49,"Space");
                c.color(ui::palette.text);
                c.text(float(x),9,"Settings");
                c.text(float(x),29,gamepad ? "(Hold) Exit" : "Exit");
                c.text(float(x),49,"Fast-forward");
            })) return;
            hintKind=kind;
        }
        SDL_FRect src{0,0,float(width*2),132}, dst{6,6,float(width),66};
        SDL_RenderTexture(renderer,hintPanel,&src,&dst);
    }
    void hints() {
        const auto now = SDL_GetTicks();
        if (now<noticeUntil && !held) {
            SDL_FRect box{6,6,float(notice.size()*8+12),20};
            const auto& p=ui::palette;
            SDL_SetRenderDrawColor(renderer,p.background.r,p.background.g,p.background.b,255);
            SDL_RenderFillRect(renderer,&box);
            SDL_SetRenderDrawColor(renderer,p.accent.r,p.accent.g,p.accent.b,255);
            SDL_RenderDebugText(renderer,12,12,notice.c_str());
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            return;
        }
        if (now>=hintUntil && !fast && !held) return;
        if (!fast && !held) { startupHint(); return; }
        auto label = held ? std::string("Hold to exit") : settings.speedLabel();
        SDL_FRect bar{6,6,float(label.size()*8+12),20};
        const auto& p = ui::palette;
        SDL_SetRenderDrawColor(renderer,p.background.r,p.background.g,p.background.b,255);
        SDL_RenderFillRect(renderer,&bar);
        SDL_SetRenderDrawColor(renderer,p.accent.r,p.accent.g,p.accent.b,255);
        SDL_RenderDebugText(renderer,12,12,label.c_str());
        if (held) {
            bar.y += 18; bar.h=2;
            bar.w *= std::min(1.f,float(now-holdStart)/exitHoldMs);
            SDL_RenderFillRect(renderer,&bar);
        }
        SDL_SetRenderDrawColor(renderer,0,0,0,255);
    }
};
