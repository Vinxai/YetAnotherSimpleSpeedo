// Controllers, for the menu. While the title is paused VISE's script tick stands still, so the title cannot be asked what is pressed.
// Read the controllers the title has open through SDL3, XInput, or the native Sony HID
// fallback where neither supplies navigation. Only read while the menu is open.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include "sony_hid.hpp"

namespace speedo {

namespace pad {
enum : uint32_t { Up = 1, Down = 2, Left = 4, Right = 8, Accept = 16, Back = 32, PlayStation = 64, // which kind is used
                NotRead = 128,
                FromKeys = 256, // VISE's keyboard plugin, which shows up as a controller
                NativeHid = 512 }; // read-only native Sony fallback
}

class Pads {
public:
    // What is held on any controller. `stick`: the left stick counts as the D-pad
    uint32_t read(bool stick) {
        const uint32_t primary = sdl(stick) | xinput(stick);
        sony::State state{};
        if (!hid_.read(state)) { gate_.reset(); return primary; }
        const uint32_t held = from_stick(state.lx, state.ly, stick) | buttons_from_xinput(state.buttons);
        // Prefer live primary navigation; avoid a second press from the same
        // physical controller if a runner also exposes it through XInput.
        if (primary & (pad::Up | pad::Down | pad::Left | pad::Right | pad::Accept | pad::Back)) {
            gate_.reset();
            return primary;
        }
        const uint32_t fallback = gate_.filter(held);
        return primary | (fallback ? fallback | pad::PlayStation | pad::NativeHid : 0);
    }

    void idle() { hid_.idle(); gate_.reset(); }

private:
    sony::Hid hid_;
    sony::Gate gate_;

    static uint32_t from_stick(int x, int y, bool stick) // y grows downwards
    {
        constexpr int far_enough = 18000;
        const int across = x < 0 ? -x : x, along = y < 0 ? -y : y;
        if (!stick || (across < far_enough && along < far_enough)) return 0;
        return along >= across ? (y < 0 ? pad::Up : pad::Down) : (x < 0 ? pad::Left : pad::Right);
    }

    struct Module { // keeps it loaded while we are in it
        HMODULE handle = nullptr;
        explicit Module(const wchar_t* name) { if (!GetModuleHandleExW(0, name, &handle)) handle = nullptr; }
        ~Module() { if (handle) FreeLibrary(handle); }
        Module(const Module&) = delete;
        Module& operator=(const Module&) = delete;
        template <typename F> bool find(F& function, const char* name) const
        {
            function = reinterpret_cast<F>(GetProcAddress(handle, name));
            return function != nullptr;
        }
    };

    static uint32_t sdl(bool stick)
    {
        const Module module(L"SDL3.dll");
        if (!module.handle) return 0;
        uint32_t(__cdecl* was_init)(uint32_t);
        void(__cdecl* lock)();
        void(__cdecl* unlock)();
        uint32_t*(__cdecl* list)(int*);
        void(__cdecl* release)(void*);
        void*(__cdecl* opened)(uint32_t);
        bool(__cdecl* button)(void*, int);
        int16_t(__cdecl* axis)(void*, int);
        int(__cdecl* type)(void*);
        const char*(__cdecl* name)(void*);
        if (!module.find(was_init, "SDL_WasInit") || !module.find(lock, "SDL_LockJoysticks") || !module.find(unlock, "SDL_UnlockJoysticks") ||
            !module.find(list, "SDL_GetGamepads") || !module.find(release, "SDL_free") || !module.find(opened, "SDL_GetGamepadFromID") ||
            !module.find(button, "SDL_GetGamepadButton") || !module.find(axis, "SDL_GetGamepadAxis") || !module.find(type, "SDL_GetGamepadType") ||
            !module.find(name, "SDL_GetGamepadName"))
            return 0;
        constexpr uint32_t gamepads = 0x2000;
        if (!(was_init(gamepads) & gamepads)) return 0;
        static constexpr struct { int button; uint32_t bit; } buttons[] = {
            {11, pad::Up}, {12, pad::Down}, {13, pad::Left}, {14, pad::Right}, {0, pad::Accept}, {1, pad::Back}};
        uint32_t all = 0;
        lock();
        int count = 0;
        uint32_t* ids = list(&count);
        for (int i = 0; ids && i < count; ++i) {
            void* const one = opened(ids[i]); // null: nobody opened it
            if (!one) continue;
            uint32_t held = from_stick(axis(one, 0), axis(one, 1), stick);
            for (const auto& b : buttons)
                if (button(one, b.button)) held |= b.bit;
            const int kind = type(one);
            if (held && kind >= 4 && kind <= 6) held |= pad::PlayStation; // PS3, PS4, PS5
            const char* const called = held ? name(one) : nullptr;
            if (called && !strcmp(called, "VISE Virtual Controller")) held |= pad::FromKeys;
            all |= held;
        }
        if (ids) release(ids);
        unlock();
        return all;
    }

    struct State { uint32_t packet; uint16_t buttons; uint8_t triggers[2]; int16_t lx, ly, rx, ry; }; // XINPUT_STATE
    static_assert(sizeof(State) == 16);
    ULONGLONG look_again_[4] = {};

    static uint32_t buttons_from_xinput(uint16_t buttons)
    {
        uint32_t held = 0;
        if (buttons & 0x0001) held |= pad::Up;
        if (buttons & 0x0002) held |= pad::Down;
        if (buttons & 0x0004) held |= pad::Left;
        if (buttons & 0x0008) held |= pad::Right;
        if (buttons & 0x1000) held |= pad::Accept;
        if (buttons & 0x2000) held |= pad::Back;
        return held;
    }

    uint32_t xinput(bool stick)
    {
        const Module module(L"xinput1_4.dll");
        if (!module.handle) return 0;
        // VISE's own file, with the controller as it is: without the buttons VISE makes from keys or hides from the title
        DWORD(WINAPI* state)(DWORD, void*);
        if (!module.find(state, "vise_xinput_get_raw_state") && !module.find(state, "XInputGetState")) return 0;
        uint32_t all = 0;
        const ULONGLONG now = GetTickCount64();
        for (DWORD i = 0; i < 4; ++i) {
            if (now < look_again_[i]) continue;
            State s{};
            if (state(i, &s) != ERROR_SUCCESS) {
                look_again_[i] = now + 2000; // asking for one that is not there is slow
                continue;
            }
            all |= from_stick(s.lx, -s.ly, stick);
            all |= buttons_from_xinput(s.buttons);
        }
        return all;
    }
};

} // namespace speedo
