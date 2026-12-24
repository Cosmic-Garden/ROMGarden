// SPDX-License-Identifier: GPL-3.0-only
#include "core.hpp"
#include "settings.hpp"
#include "../src/shared/game_lock.hpp"
#include <commdlg.h>
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <thread>

namespace fs = std::filesystem;

struct Probe final : Host {
    unsigned frames{}, width{}, height{};
    size_t samples{};
    SDL_Window* window{};
    SDL_Renderer* renderer{};
    SDL_Texture* texture{};
    SDL_AudioStream* stream{};
    SDL_Gamepad* pad{};
    Settings bindings{true};
    bool failed{};
    ~Probe() {
        if (pad) SDL_CloseGamepad(pad);
        if (stream) SDL_DestroyAudioStream(stream);
        SDL_DestroyTexture(texture);
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
    }
    void open(bool test, int rate) {
        if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD) ||
            !SDL_CreateWindowAndRenderer("ROMGarden 3DS preview",600,720,
                test ? SDL_WINDOW_HIDDEN : SDL_WINDOW_RESIZABLE,&window,&renderer) ||
            !SDL_SetRenderLogicalPresentation(renderer,400,480,SDL_LOGICAL_PRESENTATION_LETTERBOX))
            throw std::runtime_error(SDL_GetError());
        texture = SDL_CreateTexture(renderer,SDL_PIXELFORMAT_XRGB8888,SDL_TEXTUREACCESS_STREAMING,400,480);
        if (!texture) throw std::runtime_error(SDL_GetError());
        SDL_AudioSpec spec{SDL_AUDIO_S16,2,rate};
        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,&spec,nullptr,nullptr);
        if (stream) {
            SDL_SetAudioStreamGain(stream,0.5f);
            SDL_ResumeAudioStreamDevice(stream);
        } else std::cerr << "Audio unavailable\n";
    }
    bool poll() {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return false;
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && !pad) pad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pad && event.gdevice.which == SDL_GetGamepadID(pad)) {
                SDL_CloseGamepad(pad);
                pad = nullptr;
            }
        }
        std::fill_n(pressed,DsCount,false);
        circle[0] = circle[1] = 0;
        penDown = false;
        if (SDL_GetKeyboardFocus() != window) return true;
        auto keys = SDL_GetKeyboardState(nullptr);
        if (keys[SDL_SCANCODE_ESCAPE]) return false;
        for (int i=0;i<DsCount;++i)
            pressed[i] = keys[bindings.keys[i]] || (pad && SDL_GetGamepadButton(pad,bindings.buttons[i]));
        auto axis = [&](SDL_GamepadAxis a, int negative, int positive) -> int16_t {
            if (positive != negative) return (positive-negative)*32767;
            int value = pad ? SDL_GetGamepadAxis(pad,a) : 0;
            return std::abs(value) > 6500 ? value : 0;
        };
        circle[0] = axis(SDL_GAMEPAD_AXIS_LEFTX,keys[SDL_SCANCODE_J],keys[SDL_SCANCODE_L]);
        circle[1] = axis(SDL_GAMEPAD_AXIS_LEFTY,keys[SDL_SCANCODE_I],keys[SDL_SCANCODE_K]);
        float mx,my,x,y;
        bool click = (SDL_GetMouseState(&mx,&my) & SDL_BUTTON_LMASK) != 0;
        if (SDL_GetMouseFocus() == window && SDL_RenderCoordinatesFromWindow(renderer,mx,my,&x,&y) &&
            x >= 40 && x < 360 && y >= 240 && y < 480) {
            penX = int16_t((x/200-1)*32767);
            penY = int16_t((y/240-1)*32767);
            penDown = click;
        }
        return true;
    }
    void video(const void* data, unsigned w, unsigned h, size_t pitch) override {
        if (!texture || !data) return;
        if (w != 400 || h != 480 || pitch < w*4 ||
            !SDL_UpdateTexture(texture,nullptr,data,int(pitch)) || !SDL_RenderClear(renderer) ||
            !SDL_RenderTexture(renderer,texture,nullptr,nullptr) || !SDL_RenderPresent(renderer)) {
            failed = true;
            return;
        }
        width = w;
        height = h;
        ++frames;
    }
    void audio(const int16_t* data, size_t count) override {
        samples += count;
        if (stream && SDL_GetAudioStreamQueued(stream) < 16384)
            SDL_PutAudioStreamData(stream,data,int(count*4));
    }
};

static int preview(int argc, wchar_t** argv) {
    if (argc > 2) return 2;
    auto dir = fs::canonical(argv[0]).parent_path();
    const bool test = argc == 2 && std::wstring_view(argv[1]) == L"--smoke";
    wchar_t selected[32768]{};
    if (argc == 1) {
        OPENFILENAMEW dialog{sizeof(OPENFILENAMEW)};
        dialog.lpstrFile = selected;
        dialog.nMaxFile = DWORD(std::size(selected));
        dialog.lpstrTitle = L"ROMGarden 3DS preview - choose a local game";
        dialog.lpstrFilter = L"3DS homebrew or decrypted cartridge image\0*.3dsx;*.cci;*.3ds\0";
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        if (!GetOpenFileNameW(&dialog)) return CommDlgExtendedError() ? 2 : 0;
    }
    GameLock lock(dir,true);
    auto fixture = dir / "idle.3dsx";
    // 3DSX header, three empty relocation tables, ARM branch to self.
    constexpr uint32_t words[]{0x58534433,0x00080020,0,0,4,0,0,0,0,0,0,0,0,0,0xeafffffe};
    if (test) {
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
    Probe host;
    Core core(dir / "azahar_libretro.dll",host);
    std::cout << core.version() << std::endl;
    auto timing = core.load3ds(fixture);
    std::cout << timing.fps << " fps, " << timing.sampleRate << " Hz" << std::endl;
    if (timing.fps <= 0 || timing.sampleRate <= 0) return 5;
    host.open(test,int(timing.sampleRate));
    using namespace std::chrono;
    auto next = steady_clock::now();
    auto interval = nanoseconds(int64_t(1e9/timing.fps));
    for (int i=0; !host.shutdown && !host.failed && (test ? i<30 : host.poll()); ++i) {
        core.run();
        next = std::max(next+interval,steady_clock::now());
        std::this_thread::sleep_until(next);
    }
    std::cout << host.frames << " frames " << host.width << "x" << host.height
              << ", " << host.samples << " stereo samples" << std::endl;
    return !host.failed && host.frames >= (test ? 30u : 1u) ? 0 : 5;
}

int wmain(int argc, wchar_t** argv) try {
    return preview(argc,argv);
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    if (argc == 1) MessageBoxA(nullptr,error.what(),"ROMGarden 3DS preview",MB_OK | MB_ICONERROR);
    return 1;
}
