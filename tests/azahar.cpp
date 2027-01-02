// SPDX-License-Identifier: GPL-3.0-only
#include "core.hpp"
#include "settings.hpp"
#include "azahar_menu.hpp"
#include "azahar_gl.hpp"
#include "save.hpp"
#include <nlohmann/json.hpp>
#include <optional>
#include "../src/shared/game_lock.hpp"
#include <commdlg.h>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>
#include <source_location>

namespace fs = std::filesystem;

// Azahar reads overlays relative to the active profile. Populate a new
// profile once, without sharing NAND or overwriting existing mod folders.
static void prepareMod(const fs::path& entry, const fs::path& profile, const std::string& id) {
    if (id.size()!=16 || id.find_first_not_of("0123456789ABCDEF")!=std::string::npos)
        throw std::runtime_error("Invalid mod title ID.");
    auto checked = [](const fs::path& path) {
        auto flags = GetFileAttributesW(path.c_str());
        if (flags==INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT))
            throw std::runtime_error("Missing or linked 3DS mod files.");
    };
    auto source = storagePath(entry);
    auto dest = storagePath(profile);
    for (auto part : {"Azahar","load","mods",id.c_str()}) {
        source /= part;
        checked(source);
    }
    if (profile==entry) return;
    fs::create_directory(dest);
    checked(dest);
    for (auto part : {"Azahar","load","mods"}) {
        dest /= part;
        fs::create_directory(dest);
        checked(dest);
    }
    if (fs::exists(dest/id)) { checked(dest/id); return; }
    const auto stage = dest / ("install-"+std::to_string(GetCurrentProcessId()));
    if (!fs::create_directory(stage)) throw std::runtime_error("Cannot stage profile mod files.");
    try {
        for (const auto& file : fs::recursive_directory_iterator(source)) {
            checked(file.path());
            const auto target = stage / file.path().lexically_relative(source);
            if (file.is_directory()) fs::create_directory(target);
            else if (!file.is_regular_file() || !fs::copy_file(file.path(),target))
                throw std::runtime_error("Cannot copy 3DS mod files for this profile.");
        }
        fs::rename(stage,dest/id);
    } catch (...) {
        std::error_code ignored;
        fs::remove_all(stage,ignored);
        throw;
    }
}

struct Probe final : Host {
    unsigned frames{}, width{}, height{};
    size_t samples{};
    SDL_Window* window{};
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SDL_AudioStream* stream{};
    SDL_Gamepad* pad{};
    Settings bindings{true};
    PreviewMenu menu{bindings};
    bool focused{};
    std::string title = "ROMGarden 3DS";
    bool failed{};
    PreviewGL gl;
    ~Probe() {
        if (pad) SDL_CloseGamepad(pad);
        if (stream) SDL_DestroyAudioStream(stream);
        SDL_DestroyTexture(menu.hintPanel);
        SDL_DestroyTexture(menu.pausedFrame);
        SDL_DestroyTexture(menu.panel);
        gl.close();
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
    void open(bool test, bool software) {
        if (test) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD) ||
            !SDL_CreateWindowAndRenderer(title.c_str(),600,720,
                SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE,&window,&renderer) ||
            !SDL_SetRenderLogicalPresentation(renderer,400,480,SDL_LOGICAL_PRESENTATION_LETTERBOX))
            throw std::runtime_error(SDL_GetError());
        texture = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_XRGB8888,SDL_TEXTUREACCESS_STREAMING,400,480);
        if (!texture) throw std::runtime_error(SDL_GetError());
        if (!software && gl.open()) {
            framebuffer = gl.target;
            std::cout << "OpenGL " << glGetString(GL_RENDERER) << std::endl;
        } else {
            gl.close();
            std::cout << "Software renderer" << std::endl;
        }
    }
    void sound(int rate) {
        SDL_AudioSpec spec{SDL_AUDIO_S16,2,rate};
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
        if (stream) {
            SDL_SetAudioStreamGain(stream,0.5f);
            SDL_ResumeAudioStreamDevice(stream);
        } else std::cerr << "Audio unavailable\n";
    }
    bool poll() {
        bool wasActive=menu.active;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                    event.window.windowID == SDL_GetWindowID(window))) menu.open(true);
            if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST && event.window.windowID == SDL_GetWindowID(window)) {
                menu.resetAudio();
                menu.held = false;
                menu.centre = {};
            }
            if (SDL_GetKeyboardFocus() == window) {
                if (event.type==SDL_EVENT_MOUSE_MOTION && menu.pinned) {
                    float x,y;
                    SDL_GetGlobalMouseState(&x,&y);
                    if (!menu.movedPointer(x,y)) continue;
                }
                menu.trackInput(event,pad);
                if (event.type==SDL_EVENT_TEXT_INPUT) menu.inputText(event.text.text);
                if (event.type==SDL_EVENT_MOUSE_WHEEL && menu.active && !menu.capture && !menu.renaming && !menu.confirming)
                    menu.action(event.wheel.y>0 ? SDL_SCANCODE_UP : SDL_SCANCODE_DOWN);
                if (event.type==SDL_EVENT_GAMEPAD_AXIS_MOTION && menu.capture==2 && pad &&
                    event.gaxis.which==SDL_GetGamepadID(pad) && event.gaxis.value>20000) {
                    if (event.gaxis.axis==SDL_GAMEPAD_AXIS_LEFT_TRIGGER) menu.bindPad(DsCount);
                    if (event.gaxis.axis==SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) menu.bindPad(DsCount+1);
                }
                if (menu.active && (event.type == SDL_EVENT_MOUSE_MOTION ||
                    (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT))) {
                    if (SDL_ConvertEventToRenderCoordinates(renderer,&event)) {
                        if (event.type == SDL_EVENT_MOUSE_MOTION) menu.pointer(event.motion.x,event.motion.y,false);
                        else menu.pointer(event.button.x,event.button.y,true);
                    }
                }
                if (event.type == SDL_EVENT_KEY_DOWN && (!event.key.repeat ||
                    (menu.active && (event.key.scancode == SDL_SCANCODE_LEFT || event.key.scancode == SDL_SCANCODE_RIGHT)))) {
                    menu.gamepad = false;
                    menu.action(event.key.scancode);
                }
                if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && pad && event.gbutton.which == SDL_GetGamepadID(pad))
                    menu.button(SDL_GamepadButton(event.gbutton.button));
            }
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && !pad) {
                pad = SDL_OpenGamepad(event.gdevice.which);
                if (pad) bindings.useLayout(controls::detect(SDL_GetGamepadType(pad)));
            }
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pad && event.gdevice.which == SDL_GetGamepadID(pad)) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
                menu.gamepad = false;
                if (!menu.active) menu.open();
            }
        }
        focused = SDL_GetKeyboardFocus() == window;
        menu.poll(pad,focused);
        if (!wasActive && menu.active) cachePreview();
        if (menu.quit) return false;
        if (menu.suppressed) {
            auto keys = SDL_GetKeyboardState(nullptr);
            menu.suppressed = (SDL_GetMouseState(nullptr,nullptr) & SDL_BUTTON_LMASK) ||
                keys[SDL_SCANCODE_RETURN] || keys[SDL_SCANCODE_ESCAPE] ||
                (pad && (SDL_GetGamepadButton(pad,controls::confirm(bindings.family)) ||
                         SDL_GetGamepadButton(pad,controls::cancel(bindings.family))));
        }
        return readInput(focused && !menu.active && !menu.suppressed);
    }
    bool readInput(bool focused) {
        std::fill_n(pressed,DsCount,false);
        circle[0] = circle[1] = cStick[0] = cStick[1] = 0;
        zl = zr = false;
        penDown = false;
        if (!focused) return true;
        auto keys = SDL_GetKeyboardState(nullptr);
        auto key = [&](int i) { return keys[bindings.key3ds(i)]; };
        auto gameButton = [&](int i) {
            if (key(i)) return true;
            if (!pad) return false;
            const int p=bindings.padMap[i];
            if (p>=DsCount) return SDL_GetGamepadAxis(pad,p==DsCount ?
                SDL_GAMEPAD_AXIS_LEFT_TRIGGER : SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)>16384;
            if (!menu.hasTouch && (p==Start || p==Select))
                return (menu.centre.single & (p==Start ? controls::CentreButtons::Start : controls::CentreButtons::Back))!=0;
            return SDL_GetGamepadButton(pad,bindings.buttons[p]);
        };
        for (int i=0;i<DsCount;++i) pressed[i]=gameButton(i);
        auto axis = [&](SDL_GamepadAxis a, int negative, int positive) -> int16_t {
            if (positive != negative) return (positive-negative)*32767;
            int value = pad ? SDL_GetGamepadAxis(pad,a) : 0;
            return std::abs(value) > 6500 ? value : 0;
        };
        circle[0] = axis(SDL_GAMEPAD_AXIS_LEFTX,key(DsCount+4),key(DsCount+5));
        circle[1] = axis(SDL_GAMEPAD_AXIS_LEFTY,key(DsCount+2),key(DsCount+3));
        cStick[0] = axis(SDL_GAMEPAD_AXIS_RIGHTX,key(DsCount+8),key(DsCount+9));
        cStick[1] = axis(SDL_GAMEPAD_AXIS_RIGHTY,key(DsCount+6),key(DsCount+7));
        zl=gameButton(DsCount);
        zr=gameButton(DsCount+1);
        float mx,my,x,y;
        bool click = (SDL_GetMouseState(&mx,&my) & SDL_BUTTON_LMASK) != 0;
        if (SDL_GetMouseFocus() == window && SDL_RenderCoordinatesFromWindow(renderer,mx,my,&x,&y))
            touch(x,y,click);
        return true;
    }
    void touch(float x, float y, bool click) {
        penDown = false;
        if (menu.screens().map(x,y)) {
            // Azahar truncates to integer pixels. Aim at the centre of the
            // requested pixel so the first column and row stay inside the screen.
            penX = int16_t(((int(x)+0.5f)/200-1)*32767);
            penY = int16_t(((int(y)+0.5f)/240-1)*32767);
            penDown = click;
        }
    }
    void checkInput() {
        auto check = [](bool ok, std::source_location at = std::source_location::current()) {
            if (!ok) throw std::runtime_error("3DS input check failed at line " + std::to_string(at.line()));
        };
        for (int y : {240,360,479}) for (int x : {40,200,359}) {
            touch(float(x),float(y),true);
            check(penDown && (penX+32767)*400/65534 == x && (penY+32767)*480/65534 == y);
        }
        touch(200,239,true);
        check(!penDown);
        touch(360,350,true);
        check(!penDown);
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.name = "ROMGarden 3DS input test";
        desc.vendor_id = 0x1209;
        desc.product_id = 1;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_TOUCHPAD; // Model a controller without a touchpad.
        const auto id = SDL_AttachVirtualJoystick(&desc);
        check(id != 0);
        pad = SDL_OpenGamepad(id);
        check(pad != nullptr);
        auto joystick = SDL_GetGamepadJoystick(pad);
        check(SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFTX,23000));
        check(SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHTY,-25000));
        check(SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_LEFT_TRIGGER,32767));
        check(SDL_SetJoystickVirtualAxis(joystick,SDL_GAMEPAD_AXIS_RIGHT_TRIGGER,32767));
        check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_SOUTH,true));
        SDL_UpdateJoysticks();
        for (auto family : {controls::Layout::Nintendo,controls::Layout::Xbox,controls::Layout::PlayStation}) {
            bindings.useLayout(family);
            readInput(true);
            check(pressed[family == controls::Layout::Nintendo ? B : A]);
            check(circle[0] > 20000 && cStick[1] < -20000 && zl && zr);
        }
        readInput(false);
        check(!pressed[A] && !pressed[B] && !circle[0] && !cStick[1] && !zl && !zr && !penDown);
        check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_BACK,true));
        check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_START,true));
        SDL_UpdateJoysticks();
        menu.centre.update(false,false,0);
        menu.poll(pad,true);
        check(menu.held);
        check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_BACK,false));
        check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_START,false));
        SDL_UpdateJoysticks();
        menu.poll(pad,true);
        check(menu.active);
        menu.action(SDL_SCANCODE_F1);
        check(!menu.active);
        SDL_CloseGamepad(pad);
        pad = nullptr;
        check(SDL_DetachVirtualJoystick(id));
        desc.name = "ROMGarden 3DS touchpad test";
        desc.product_id = 2;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        auto touchId = SDL_AttachVirtualJoystick(&desc);
        check(touchId != 0);
        pad = SDL_OpenGamepad(touchId);
        check(pad != nullptr);
        joystick = SDL_GetGamepadJoystick(pad);
        auto touchpad = [&](bool down) {
            check(SDL_SetJoystickVirtualButton(joystick,SDL_GAMEPAD_BUTTON_TOUCHPAD,down));
            SDL_UpdateJoysticks();
            menu.poll(pad,true);
        };
        SDL_Event input{};
        input.type=SDL_EVENT_GAMEPAD_AXIS_MOTION;
        input.gaxis.which=SDL_GetGamepadID(pad);
        input.gaxis.value=22000;
        menu.trackInput(input,pad);
        check(menu.gamepad);
        SDL_Event mouse{};
        mouse.type=SDL_EVENT_MOUSE_MOTION;
        mouse.motion.xrel=3;
        menu.trackInput(mouse,pad);
        input.gaxis.value=500;
        menu.trackInput(input,pad);
        check(!menu.gamepad);
        menu.startupHint();
        check(menu.hintKind==0);
        touchpad(true);
        menu.startupHint();
        check(menu.hintKind>0);
        check(menu.hasTouch);
        check(menu.held);
        touchpad(false);
        check(menu.active);
        menu.action(SDL_SCANCODE_F1);
        check(!menu.active);
        menu.action(SDL_SCANCODE_F1);
        check(menu.active && !menu.confirming && menu.draw());
        menu.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        check(menu.row==1);
        menu.button(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        menu.action(SDL_SCANCODE_LEFT);
        check(bindings.volume == 45);
        if (stream) {
            check(SDL_GetAudioStreamQueued(stream)>0 && SDL_GetAudioStreamGain(stream)==.45f);
            menu.action(SDL_SCANCODE_RETURN);
            check(bindings.muted && SDL_GetAudioStreamQueued(stream)==0);
            menu.action(SDL_SCANCODE_RETURN);
            check(!bindings.muted && SDL_GetAudioStreamQueued(stream)>0);
        }
        menu.action(SDL_SCANCODE_RIGHT);
        menu.button(controls::cancel(bindings.family));
        check(!menu.active && bindings.volume == 50);
        if (stream) check(SDL_GetAudioStreamQueued(stream)==0);
        menu.action(SDL_SCANCODE_ESCAPE);
        check(menu.confirming && menu.row == 0 && menu.draw());
        menu.action(SDL_SCANCODE_RETURN);
        check(!menu.quit && menu.active && !menu.confirming);
        menu.action(SDL_SCANCODE_F1);
        menu.action(SDL_SCANCODE_SPACE);
        check(!menu.active && menu.fast);
        menu.action(SDL_SCANCODE_SPACE);
        menu.hasTouch = false;
        menu.open(true);
        menu.pointer(280,260,true);
        check(menu.quit && !menu.active);
        menu.quit = false;
        menu.suppressed = false;
        SDL_CloseGamepad(pad);
        pad = nullptr;
        check(SDL_DetachVirtualJoystick(touchId));
        std::cout << "Virtual controls, focus loss, menu, exit and touch coordinates passed\n";
    }
    void checkControls() {
        auto check = [](bool pass) {
            if (!pass) throw std::runtime_error("3DS layout or binding check failed");
        };
        for (int mode=0; mode<4; ++mode) for (bool swap : {false,true}) {
            bindings.screens={mode,0,swap};
            auto lower=menu.screens().lower;
            touch(lower.x+lower.w/2,lower.y+lower.h/2,true);
            check(penDown==bool(lower.w));
            if (lower.w) check(std::abs(int(penX))<100 && penY>16380 && penY<16500);
            touch(lower.x+lower.w,lower.y,true);
            check(!penDown);
        }
        bindings.screens={};
        menu.open();
        menu.updateHold(true,100);
        menu.updateHold(true,2099);
        check(!menu.confirming);
        menu.updateHold(false,2100);
        check(menu.confirming && menu.request==PreviewMenu::Exit);
        menu.answer(false);
        menu.lastFrame={400,480,std::vector<uint16_t>(400*480,0xf800)};
        std::fill_n(menu.lastFrame.pixels.begin()+400*240,400*240,0x07e0);
        auto verifyPreview=[&] {
            check(menu.drawPreview(false));
            auto img=SDL_RenderReadPixels(renderer,nullptr);
            check(img!=nullptr);
            auto sample=[&](SDL_FRect rect,bool upper) {
                if (!rect.w) return;
                float x,y;
                check(SDL_RenderCoordinatesToWindow(renderer,rect.x+rect.w/2,rect.y+rect.h/3,&x,&y));
                Uint8 r,g,b,a;
                check(SDL_ReadSurfacePixel(img,int(x),int(y),&r,&g,&b,&a));
                check(upper ? r>200 && g<20 : g>200 && r<20);
            };
            sample(menu.screens().upper,true);
            sample(menu.screens().lower,false);
            SDL_DestroySurface(img);
            check(SDL_RenderPresent(renderer));
        };
        menu.row=6;
        menu.button(controls::confirm(bindings.family));
        verifyPreview();
        menu.button(controls::cancel(bindings.family));
        check(menu.row==6 && !menu.movedPointer(menu.mouseX,menu.mouseY));
        check(menu.movedPointer(menu.mouseX+2,menu.mouseY));
        menu.row=5;
        menu.action(SDL_SCANCODE_RIGHT);
        check(!menu.preview && bindings.screens.layout==0);
        menu.button(controls::confirm(bindings.family));
        menu.action(SDL_SCANCODE_RIGHT);
        menu.button(controls::cancel(bindings.family));
        check(!menu.preview && bindings.screens.layout==0);
        menu.action(SDL_SCANCODE_RETURN);
        for (int i=1;i<=4;++i) {
            menu.action(SDL_SCANCODE_RIGHT);
            check(menu.preview && bindings.screens.layout==i%4);
            verifyPreview();
            menu.action(SDL_SCANCODE_DOWN);
            check(bindings.screens.swap);
            verifyPreview();
            menu.action(SDL_SCANCODE_UP);
        }
        menu.action(SDL_SCANCODE_RIGHT);
        menu.action(SDL_SCANCODE_RETURN);
        check(menu.active && !menu.preview && bindings.screens.layout==1);
        menu.action(SDL_SCANCODE_RETURN);
        menu.action(SDL_SCANCODE_LEFT);
        menu.action(SDL_SCANCODE_RETURN);
        check(bindings.screens.layout==0);
        menu.go(PreviewMenu::Controls,4);
        menu.column=0;
        menu.action(SDL_SCANCODE_RETURN);
        menu.action(SDL_SCANCODE_X);
        check(bindings.keys[A]==SDL_SCANCODE_X && bindings.keys[B]==SDL_SCANCODE_Z);
        menu.action(SDL_SCANCODE_RIGHT);
        menu.action(SDL_SCANCODE_RETURN);
        menu.button(bindings.buttons[B]);
        check(bindings.padMap[A]==B && bindings.padMap[B]==A && menu.draw());
        menu.ask(PreviewMenu::Reset);
        menu.answer(true);
        menu.column=0;
        menu.ask(PreviewMenu::Reset);
        menu.answer(true);
        check(bindings.keys[A]==SDL_SCANCODE_Z && bindings.padMap[A]==A);
        menu.resume();
    }
    void checkProfiles(int step, const fs::path& root) {
        auto check = [](bool ok,std::source_location loc=std::source_location::current()) {
            if (!ok) throw std::runtime_error("3DS profile check failed at "+std::to_string(loc.line()));
        };
        menu.open();
        cachePreview();
        menu.row=1;
        menu.action(SDL_SCANCODE_RETURN);
        check(menu.page==PreviewMenu::Saves);
        menu.action(SDL_SCANCODE_RETURN);
        check(menu.slot==(step==2 ? 2 : 1) && menu.save->profile==(step==1 ? 2 : 1));
        if (step==0) {
            menu.action(SDL_SCANCODE_LEFT);
            check(menu.slot==0);
            menu.action(SDL_SCANCODE_LEFT);
            check(menu.slot==9);
            menu.action(SDL_SCANCODE_RIGHT);
            menu.action(SDL_SCANCODE_RIGHT);
            menu.action(SDL_SCANCODE_RIGHT);
            check(menu.slot==2);
        }
        if (step==0) {
            bindings.screens={1,0,true};
            menu.config=root/"settings.json";
            menu.dirty=true;
            menu.save->renameProfile(1,"Original");
            menu.row=1;
            menu.action(SDL_SCANCODE_RETURN);
            check(menu.confirming && !menu.row);
            menu.action(SDL_SCANCODE_RIGHT);
            menu.action(SDL_SCANCODE_RETURN);
            if (menu.thumbnail.pixels.empty()) std::cerr << menu.error << std::endl;
            check(menu.thumbnail.pixels.size()==400*480 && menu.draw());
        } else if (step==1) {
            check(menu.stamp=="Empty" && menu.save->profileName(1)=="Original");
            check(Settings::load(root/"settings.json",true).screens==DsDisplay{1,0,true});
        } else {
            check(menu.thumbnail.pixels.size()==400*480);
            menu.row=2;
            menu.action(SDL_SCANCODE_RETURN);
            menu.action(SDL_SCANCODE_RIGHT);
            menu.action(SDL_SCANCODE_RETURN);
            check(!menu.active && menu.notice=="Slot 2 loaded" && menu.save->lastSlot()==2);
            return;
        }
        menu.row=3;
        menu.action(step==0 ? SDL_SCANCODE_RIGHT : SDL_SCANCODE_LEFT);
        menu.action(SDL_SCANCODE_RETURN);
        check(menu.confirming && !menu.row);
        menu.action(SDL_SCANCODE_RIGHT);
        menu.action(SDL_SCANCODE_RETURN);
        check(menu.restart==(step==0 ? 2 : 1));
    }
    std::vector<uint32_t> latest;
    bool inverted{};
    void cachePreview() {
        auto& frame = menu.lastFrame;
        if (latest.empty()) return;
        frame.width=400;
        frame.height=480;
        frame.pixels.resize(400*480);
        for (int y=0;y<480;++y) for(int x=0;x<400;++x) {
            auto p=latest[(inverted ? 479-y : y)*400+x];
            frame.pixels[y*400+x]=uint16_t(((p>>8)&0xf800)|((p>>5)&0x7e0)|((p>>3)&31));
        }
    }
    Uint64 lastPaint{};
    void video(const void* data, unsigned w, unsigned h, size_t pitch) override {
        if (!texture || !data) return;
        // Keep emulation and sound running between display refreshes.
        const auto now=SDL_GetTicksNS();
        if (menu.fast && now-lastPaint<15000000) { ++frames; return; }
        lastPaint=now;
        if (hardwareFrame) {
            if (!framebuffer) { failed = true; return; }
            data = gl.read();
            pitch = 400*4;
        }
        if (w != 400 || h != 480 || pitch < w*4 ||
            !SDL_UpdateTexture(texture,nullptr,data,int(pitch)) ||
            !menu.screens().present(renderer,texture,hardwareFrame)) {
            failed = true;
            return;
        }
        {
            inverted = hardwareFrame;
            latest.resize(400*480);
            for (unsigned y=0;y<480;++y)
                std::memcpy(latest.data()+y*400,static_cast<const char*>(data)+y*pitch,1600);
        }
        menu.hints();
        if (!SDL_RenderPresent(renderer)) failed = true;
        width = w;
        height = h;
        ++frames;
    }
    void audio(const int16_t* data, size_t count) override {
        samples += count;
        menu.feedAudio(data,count);
    }
};

static int preview(int argc, wchar_t** argv) {
    const bool benchmark = argc == 3 && std::wstring_view(argv[2]) == L"--benchmark";
    const bool speedTest = argc==3 && std::wstring_view(argv[2])==L"--check-speed";
    const bool exercise = argc == 3 && std::wstring_view(argv[2]) == L"--check-profiles";
    if (argc > 3 || (argc == 3 && !benchmark && !exercise && !speedTest && std::wstring_view(argv[2]) != L"--smoke")) return 2;
    auto dir = fs::canonical(argv[0]).parent_path();
    const bool generated = argc == 2 && std::wstring_view(argv[1]) == L"--smoke";
    const bool test = generated || argc == 3;
    wchar_t selected[32768]{};
    if (argc == 1) {
        OPENFILENAMEW dialog{sizeof(OPENFILENAMEW)};
        dialog.lpstrFile = selected;
        dialog.nMaxFile = DWORD(std::size(selected));
        dialog.lpstrTitle = L"ROMGarden 3DS - choose a local game";
        dialog.lpstrFilter = L"3DS homebrew or decrypted cartridge image\0*.3dsx;*.cci;*.3ds\0";
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (!GetOpenFileNameW(&dialog)) return CommDlgExtendedError() ? 2 : 0;
    }
    auto fixture = dir / "idle.3dsx";
    // 3DSX header, three empty relocation tables, ARM branch to self.
    constexpr uint32_t words[]{0x58534433,0x00080020,0,0,4,0,0,0,0,0,0,0,0,0,0xeafffffe};
    if (generated) {
        if (fs::exists(fixture)) {
            if (fs::file_size(fixture) != sizeof(words)) return 3;
            std::ifstream in(fixture,std::ios::binary);
            uint32_t existing[std::size(words)]{};
            if (!in.read(reinterpret_cast<char*>(existing),sizeof(existing)) ||
                !std::equal(std::begin(words),std::end(words),existing)) return 3;
        } else {
            std::ofstream out(fixture,std::ios::binary);
            out.write(reinterpret_cast<const char*>(words),sizeof(words));
            out.close();
            if (!out) return 4;
        }
    } else {
        fixture = fs::canonical(argc == 1 ? selected : argv[1]);
        auto ext = fixture.extension().wstring();
        if (_wcsicmp(ext.c_str(),L".3dsx") && _wcsicmp(ext.c_str(),L".cci") &&
            _wcsicmp(ext.c_str(),L".3ds")) throw std::runtime_error("Choose .3dsx, .cci or .3ds content.");
    }
    if (!test && _wcsicmp(fixture.extension().c_str(),L".3dsx")) {
        for (auto file : {"shared_font.romfs","country_list.romfs","bad_word_list.romfs"}) {
            if (!fs::is_regular_file(dir/"Local3DS"/file))
                throw std::runtime_error("3DS resources missing. Follow 3DS_SETUP.txt in the ROMGarden folder, then reopen the game.");
        }
    }
    const auto revision = fixture.parent_path();
    auto entry = revision.parent_path().parent_path();
    // Never exercise saves or profile changes in a real library.
    if (exercise) {
        entry = dir / ("check-"+std::to_string(GetCurrentProcessId()));
        if (!fs::create_directory(entry)) throw std::runtime_error("Cannot create disposable profile folder");
    }
    const bool managed = revision.parent_path().filename() == L"Game" &&
        fs::is_regular_file(entry / "game.json");
    GameLock lock(managed || exercise ? entry : dir,true);
    int step=0;
    int requested = 0;
    const auto source = _wgetenv(L"ROMGARDEN_3DS_PAD");
    bool controller = source && std::wstring_view(source)==L"1";
    auto playSession = [&]() -> int {
    Probe host;
    host.menu.gamepad = controller;
    std::optional<Save> progress;
    fs::path data;
    int profile=1;
    if (exercise) {
        profile=requested ? requested : 1;
        data=entry/"Data"/"test";
        host.azaharRoot=profile==1 ? entry : entry/"P2";
    } else if (managed) {
        const auto metadata = entry / "game.json";
        if (fs::file_size(metadata) > 1024*1024) throw std::runtime_error("Invalid game metadata.");
        const auto game = nlohmann::json::parse(std::ifstream(metadata));
        const auto hash = game.at("sha256").get<std::string>();
        if (hash.size() != 64 || hash.find_first_not_of("0123456789abcdef") != std::string::npos ||
            fs::u8path(game.at("revision").get<std::string>()) != revision.filename() ||
            fs::u8path(game.at("rom").get<std::string>()) != fixture.filename())
            throw std::runtime_error("Game changed. Refresh your library.");
        auto variantRoot = entry;
        const auto variant = game.value("variant",std::string{});
        if (!variant.empty()) {
            if (variant.size()!=8 || variant.find_first_not_of("0123456789abcdef")!=std::string::npos ||
                !game.contains("modTitleId"))
                throw std::runtime_error("Invalid mod storage key.");
            variantRoot = entry / "M" / variant;
            for (const auto& path : {entry/"M",variantRoot}) {
                const auto flags=GetFileAttributesW(storagePath(path).c_str());
                if (flags==INVALID_FILE_ATTRIBUTES || (flags & FILE_ATTRIBUTE_REPARSE_POINT))
                    throw std::runtime_error("Missing or linked mod storage.");
            }
        }
        data = storagePath((variant.empty() ? revision : variantRoot) / "Data" / hash);
        profile = requested ? requested : Save::selected(data);
        host.title = game.at("title").get<std::string>() + " - 3DS";
        if (profile!=1) host.title += " - Profile "+std::to_string(profile);
        // Keep the deep NAND hierarchy close to the managed entry root.
        // The entire entry moves together on removal and restore.
        host.azaharRoot = profile==1 ? variantRoot : variantRoot / ("P"+std::to_string(profile));
        for (const auto& path : {host.azaharRoot,host.azaharRoot / "Azahar"}) {
            const auto attributes = GetFileAttributesW(storagePath(path).c_str());
            if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
                throw std::runtime_error("Unsupported linked Azahar folder.");
        }
        if (game.contains("modTitleId"))
            prepareMod(variantRoot,host.azaharRoot,game.at("modTitleId").get<std::string>());
    } else if (_wgetenv(L"ROMGARDEN_READY")) {
        throw std::runtime_error("Import a managed 3DS game first.");
    }
    host.open(test,fs::exists(dir / "software.txt"));
    Core core(dir / "azahar_libretro.dll",host);
    if (core.version() != "Azahar 2127.1.1-rg-offline1")
        throw std::runtime_error("This preview requires the ROMGarden offline Azahar core.");
    std::cout << core.version() << std::endl;
    if (managed || exercise) {
        progress.emplace(data,profile,core.version());
        host.menu.save=&*progress;
    }
    host.menu.core=&core;
    auto timing = core.load3ds(fixture);
    std::cout << timing.fps << " fps, " << timing.sampleRate << " Hz" << std::endl;
    if (timing.fps <= 0 || timing.sampleRate <= 0) return 5;
    host.sound(int(timing.sampleRate));
    host.menu.sampleRate=int(timing.sampleRate);
    host.menu.init(host.window,host.renderer,host.stream,host.framebuffer != 0,dir,test);
    const bool checkFocus=test && managed && _wgetenv(L"ROMGARDEN_CHECK_FOCUS");
    const auto hwnd=static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(host.window),
        SDL_PROP_WINDOW_WIN32_HWND_POINTER,nullptr));
    if (!test || checkFocus) {
        host.menu.hintUntil = SDL_GetTicks()+5000;
        const auto parent=_wgetenv(L"ROMGARDEN_LIBRARY_HWND");
        const auto library=parent ? reinterpret_cast<HWND>(wcstoull(parent,nullptr,10)) : nullptr;
        if (!SDL_ShowWindow(host.window)) throw std::runtime_error(SDL_GetError());
        // Windows may revoke the child's activation grant on the next input.
        // Let the foreground launcher complete the handoff in that case.
        if (library && GetForegroundWindow()==library)
            PostMessageW(library,WM_APP+72,0,reinterpret_cast<LPARAM>(hwnd));
        if (!library || GetForegroundWindow()==library || !GetForegroundWindow())
            SetForegroundWindow(hwnd);
        if (GetForegroundWindow()==hwnd) SetFocus(hwnd);
        SDL_PumpEvents();
    }
    if (test && !checkFocus) { host.checkInput(); host.checkControls(); }
    using namespace std::chrono;
    auto next = steady_clock::now();
    auto started = next;
    auto sampleStart=next;
    bool playing = false;
    steady_clock::duration paused{};
    std::vector<char> roundTrip;
    const int target = speedTest ? 3600 : benchmark ? 3600 : exercise ? 240 : 30;
    for (int i=0; !host.shutdown && !host.failed && (test ? i<target : host.poll()); ++i) {
        if (checkFocus) {
            SDL_PumpEvents();
            if (i==target-1) {
                if (GetForegroundWindow()!=hwnd || GetFocus()!=hwnd ||
                    SDL_GetKeyboardFocus()!=host.window) return 7;
                std::cout << "Player foreground and keyboard focus verified" << std::endl;
            }
        }
        if (!test && (host.menu.active || (playing && !host.focused))) {
            auto before = steady_clock::now();
            if (host.menu.active && !host.menu.draw()) throw std::runtime_error(SDL_GetError());
            SDL_Delay(16);
            next = steady_clock::now();
            if (playing) paused += next-before;
            continue;
        }
        if (speedTest && (i==120 || i==1080 || i==2160)) {
            if (host.menu.fast) host.menu.action(SDL_SCANCODE_SPACE);
            host.bindings.speedSteps=i==120 ? 4 : i==1080 ? 6 : 8;
            host.menu.action(SDL_SCANCODE_SPACE);
        }
        core.run();
        if (speedTest && (i+1)%360==0) {
            auto tick=steady_clock::now();
            std::cout << i+1 << " frames, " << host.bindings.speedLabel()
                      << " actual " << 360/(timing.fps*duration<double>(tick-sampleStart).count())
                      << " audio ratio " << host.menu.ratio << " underflows " << host.menu.underruns
                      << " dropped " << host.menu.drops << std::endl;
            sampleStart=tick;
        }
        if (exercise && i==target-12) {
            host.checkProfiles(step++,entry);
            std::cout << "Profile check " << step << " passed" << std::endl;
        }
        if (benchmark && i==359) {
            roundTrip = core.snapshot();
            std::cout << "Snapshot bytes " << roundTrip.size() << std::endl;
        }
        if (benchmark && i==479) {
            if (!core.loadState(roundTrip)) throw std::runtime_error("State reload failed");
            std::cout << "State loaded" << std::endl;
        }
        if (!playing && host.frames && !host.failed) {
            if (checkFocus) {
                const auto until=SDL_GetTicks()+1500;
                while (SDL_GetTicks()<until && (GetForegroundWindow()!=hwnd ||
                       GetFocus()!=hwnd || SDL_GetKeyboardFocus()!=host.window)) {
                    SDL_Delay(10);
                    SDL_PumpEvents();
                }
                if (GetForegroundWindow()!=hwnd || GetFocus()!=hwnd ||
                    SDL_GetKeyboardFocus()!=host.window) return 7;
            }
            if (progress && !benchmark) progress->remember();
            started = steady_clock::now();
            playing = true;
            const auto key = _wgetenv(L"ROMGARDEN_READY");
            if (key && std::wstring_view(key).starts_with(L"Local\\ROMGarden.Ready.")) {
                if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE,FALSE,key)) {
                    SetEvent(event);
                    CloseHandle(event);
                }
            }
        }
        const double factor = host.menu.fast ? host.bindings.speedSteps / 2.0 : 1.0;
        auto interval = nanoseconds(int64_t(1e9/(timing.fps*factor)));
        // Absorb a late presentation over the next few frames without
        // replaying a long backlog after a stall.
        const auto now=steady_clock::now();
        next=std::max(next+interval,now-2*interval);
        if (!benchmark && !exercise && next>now)
            SDL_DelayPrecise(Uint64(duration_cast<nanoseconds>(next-now).count()));
        if (benchmark && (i+1)%60 == 0)
            std::cout << host.frames << " frames in " << duration<double>(steady_clock::now()-started).count()
                      << " s" << std::endl;
    }
    if (playing && progress && !benchmark)
        progress->recordPlay(duration_cast<milliseconds>(steady_clock::now()-started-paused).count());
    std::cout << host.frames << " frames " << host.width << "x" << host.height
              << ", " << host.samples << " stereo samples" << std::endl;
    controller=host.menu.gamepad;
    requested=host.menu.restart;
    if (!test && !requested && GetForegroundWindow()==hwnd && _wgetenv(L"ROMGARDEN_READY")) {
        if (const auto parent=_wgetenv(L"ROMGARDEN_LIBRARY_HWND")) {
            DWORD pid{};
            GetWindowThreadProcessId(reinterpret_cast<HWND>(wcstoull(parent,nullptr,10)),&pid);
            if (pid && pid!=ASFW_ANY) AllowSetForegroundWindow(pid);
        }
    }
    if (speedTest && !host.samples) { std::cerr << "No game audio was produced. Check local system data.\n"; return 7; }
    return !host.failed && host.frames >= (test ? unsigned(target) : 1u) ? 0 : 5;
    };
    // Tear down the core and its private filesystem before mounting another profile.
    // Keep the entry locked and the process alive throughout the switch.
    do {
        int result=playSession();
        if (result) return result;
    } while (requested);
    if (exercise && (step!=3 || Save::selected(entry/"Data"/"test")!=1 ||
        !fs::exists(entry/"Azahar"/"nand") || !fs::exists(entry/"P2"/"Azahar"/"nand"))) return 6;
    return 0;
}

int wmain(int argc, wchar_t** argv) try {
    return preview(argc,argv);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    if (argc == 1 || (argc == 2 && _wgetenv(L"ROMGARDEN_READY"))) MessageBoxA(nullptr,error.what(),"ROMGarden 3DS",MB_OK | MB_ICONERROR);
    return 1;
}
