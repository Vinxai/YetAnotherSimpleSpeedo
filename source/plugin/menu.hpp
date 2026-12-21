// The settings and the menu that changes them. Keys are handled on the plugin's worker thread,
// drawing on VISE's render thread; they only share the atomics below.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <iterator>
#include "vise.h"

namespace speedo {

struct Option {
    const wchar_t* key;     // name in yass.ini
    const char* section;    // heading above this row, or null
    const char* label;
    const char* help[2];
    const char* values[6];  // the first empty one ends the list; none at all = on/off switch
    int fallback;
    std::atomic<int> value;
};

enum { Enabled, Kph, Knots, Size, Style, Gear, Fuel, Nitrous, Slip, Engine, Headlights, Indicators, Special, Popup, Races, Placement, Hdr, OptionCount };

inline Option g_options[OptionCount] = {
    {L"enabled", nullptr, "Speedo", {"Shows the dial while you drive.", ""}, {}, 1, 1},
    {L"kph", nullptr, "Units", {"The speed unit on the dial.", ""}, {"MPH", "KPH"}, 1, 1},
    {L"knots", nullptr, "Aircraft and Boats", {"The speed unit in planes, helicopters and boats:", "knots, or the same as in cars."}, {"Same", "Knots"}, 1, 1},
    {L"dial_size", nullptr, "Size", {"1.0x is made for a 1440p screen. The same size on others:", "0.75x at 1080p, 1.5x at 4K."}, {"0.75x", "1.0x", "1.25x", "1.5x", "1.75x", "2.0x"}, 1, 1},
    {L"style", nullptr, "Style", {"Rounded has round ends and the thin light outline of the", "title's map. Square looks more like the compass."}, {"Rounded", "Square"}, 0, 0},
    {L"gear", "GAUGES", "Gear", {"The gear you are in, below the speed.", "R is reverse. Boats only show R, aircraft nothing."}, {}, 1, 1},
    {L"fuel", nullptr, "Fuel Gauge", {"The bar on the right of the dial: fuel, or battery charge in", "electric vehicles. It turns red when nearly empty."}, {}, 1, 1},
    {L"nitrous", nullptr, "Nitrous Gauge", {"The bar on the left of the dial. It only shows in", "cars that have nitrous."}, {}, 1, 1},
    {L"slip_lamp", "LAMPS", "Wheel Slip Lamp", {"Yellow while the driven wheels spin faster than", "the road."}, {}, 1, 1},
    {L"engine_lamp", nullptr, "Check Engine Lamp", {"Yellow when the engine is damaged, red when it is", "badly damaged."}, {}, 1, 1},
    {L"headlights", nullptr, "Headlight Lamp", {"Green with the low beams on, blue with the high beams", "on. In boats that have it: the underglow."}, {}, 1, 1},
    {L"indicators", nullptr, "Indicator Lamps", {"Arrows above the dial that flash with the car's", "own left and right indicators."}, {}, 1, 1},
    {L"special_lamps", nullptr, "Anchor and Landing Gear", {"Boats: yellow with the anchor down. Aircraft: green with", "the landing gear down, yellow while it moves."}, {}, 1, 1},
    {L"popup", "TITLE", "On Messages and Prompts", {"What the dial does while the title shows a message, a", "call or button prompts there. Prompts move it left."}, {"Move Away", "Hide", "Do Nothing"}, 0, 0},
    {L"races", nullptr, "In Races", {"Where the dial goes while a race shows your lap, place", "and time: above them, or to their left."}, {"Above", "Left"}, 0, 0},
    {L"placement", nullptr, "Position", {"For screens wider than 16:9. Auto goes to the edge when", "the HUD placement setting moves the minimap there."}, {"Auto", "Centered", "Screen Edge"}, 0, 0},
    {L"hdr_mode", nullptr, "HDR Colours", {"Auto follows the title. Switch it if the colours", "look too bright or too dull."}, {"Auto", "On", "Off"}, 0, 0},
};

inline std::atomic<bool> g_menu_open{false};
inline std::atomic<int> g_menu_row{0};

inline int value_count(const Option& option)
{
    int count = 0;
    while (count < 6 && option.values[count]) ++count;
    return count ? count : 2;
}

// ---------------------------------------------------------------------------------------------
// yass.ini, next to the .asi

inline wchar_t g_ini[MAX_PATH];

inline void load_settings()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const wchar_t*>(&g_options), &self);
    const DWORD length = GetModuleFileNameW(self, g_ini, MAX_PATH);
    wchar_t* dot = length && length < MAX_PATH ? wcsrchr(g_ini, L'.') : nullptr;
    if (!dot || dot + 5 > g_ini + MAX_PATH) {
        g_ini[0] = 0; // no path: the settings last until the title closes
        return;
    }
    wcscpy_s(dot, 5, L".ini");
    for (Option& option : g_options) {
        const int value = static_cast<int>(GetPrivateProfileIntW(L"speedo", option.key, option.fallback, g_ini));
        option.value = value >= 0 && value < value_count(option) ? value : option.fallback;
    }
}

inline std::atomic<bool> g_game_hdr{false};   // what Auto found
inline std::atomic<bool> g_map_at_edge{false}; // what Auto found
inline std::atomic<float> g_hud_white{203.f}; // how bright the title's HUD is in HDR, nits

inline bool hdr_colours()
{
    const int mode = g_options[Hdr].value;
    return mode == 1 || (mode == 0 && g_game_hdr);
}

inline bool at_screen_edge()
{
    const int place = g_options[Placement].value;
    return place == 2 || (place == 0 && g_map_at_edge);
}

inline void change(Option& option, int step)
{
    const int count = value_count(option);
    option.value = (option.value + step + count) % count;
    wchar_t text[8];
    swprintf_s(text, L"%d", option.value.load());
    if (g_ini[0]) WritePrivateProfileStringW(L"speedo", option.key, text, g_ini);
}

// ---------------------------------------------------------------------------------------------
// Keys, polled on the worker thread

class Keys {
public:
    // Returns the option that was changed, or -1
    int poll(bool usable)
    {
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        usable = usable && process == GetCurrentProcessId();
        bool hit[5];
        for (int i = 0; i < 5; ++i) hit[i] = pressed(i, usable);
        if (!usable) g_menu_open = false; // another window, the title's own menu, or VISE's menu
        if (hit[0]) g_menu_open = !g_menu_open;
        if (!g_menu_open) return -1;
        int row = g_menu_row;
        if (hit[1]) row = (row + OptionCount - 1) % OptionCount;
        if (hit[2]) row = (row + 1) % OptionCount;
        g_menu_row = row;
        if (hit[3] == hit[4]) return -1;
        change(g_options[row], hit[4] ? 1 : -1);
        return row;
    }

private:
    bool down_[5] = {};
    ULONGLONG repeat_[5] = {};

    bool pressed(int index, bool usable)
    {
        static const int keys[5] = {VK_END, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
        const bool down = (GetAsyncKeyState(keys[index]) & 0x8000) != 0, was = down_[index];
        const ULONGLONG now = GetTickCount64();
        down_[index] = down;
        if (!down || !usable) return false;
        if (!was) {
            repeat_[index] = now + 400;
            return true;
        }
        if ((index != 1 && index != 2) || now < repeat_[index]) return false; // only up and down repeat
        repeat_[index] = now + 110;
        return true;
    }
};

// ---------------------------------------------------------------------------------------------
// Drawing: flat, with the colours of the dial (yass.luau) and the straight edges of its Square style

class Painter {
public:
    Painter(const vise_draw_api_v1* draw, bool hdr, float white) : d_(draw), hdr_(hdr), white_(white) {}

    struct Colour { float r, g, b, a; };
    // VISE draws straight into the title's final frame. In HDR that frame holds HDR10 code values.
    Colour colour(int rgb, float alpha = 1) const
    {
        float r = ((rgb >> 16) & 255) / 255.f, g = ((rgb >> 8) & 255) / 255.f, b = (rgb & 255) / 255.f;
        if (!hdr_) return {r, g, b, alpha};
        r = linear(r), g = linear(g), b = linear(b);
        return {pq(.627404f * r + .329282f * g + .0433136f * b), pq(.069097f * r + .91954f * g + .0113612f * b),
                pq(.0163916f * r + .0880132f * g + .895595f * b), alpha};
    }
    void rect(float x, float y, float w, float h, int rgb, float alpha = 1, float rounding = 0) const
    {
        const Colour c = colour(rgb, alpha);
        d_->draw_rect(d_->ctx, x, y, w, h, c.r, c.g, c.b, c.a, rounding);
    }
    void line(float x1, float y1, float x2, float y2, int rgb, float alpha, float thickness) const
    {
        const Colour c = colour(rgb, alpha);
        d_->draw_line(d_->ctx, x1, y1, x2, y2, c.r, c.g, c.b, c.a, thickness);
    }
    // `middle` is the height of the text's centre line
    void text(float x, float middle, const char* words, float size, int weight, int rgb, float alpha = 1,
              int align = VISE_TEXT_ALIGN_LEFT) const
    {
        const Colour c = colour(rgb, alpha);
        d_->draw_text_px(d_->ctx, std::round(x), std::round(middle - size * .5f), {words, strlen(words)}, size, weight,
                         c.r, c.g, c.b, c.a, align);
    }
    float width(const char* words, float size, int weight) const
    {
        float w = 0, h = 0;
        d_->measure_text_px(d_->ctx, {words, strlen(words)}, size, weight, &w, &h);
        return w;
    }

private:
    const vise_draw_api_v1* d_;
    bool hdr_;
    float white_;
    static float linear(float s) { return s <= .04045f ? s / 12.92f : std::pow((s + .055f) / 1.055f, 2.4f); }
    float pq(float value) const
    {
        const float y = std::pow(std::max(0.f, value) * white_ / 10000, .1593017578125f);
        return std::pow((.8359375f + 18.8515625f * y) / (1 + 18.6875f * y), 78.84375f);
    }
};

inline void draw_menu(const vise_draw_api_v1* draw)
{
    if (!g_menu_open || draw->size < offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*) ||
        draw->viewport_height < 240)
        return;
    const int white = 0xFBFBFF, dark = 0x1A1A26, blue = 0x73CFE8, grey = 0xB4B4C0, dim = 0x80808B;
    const Painter p(draw, hdr_colours(), g_hud_white);
    const float u = draw->viewport_height / 720 * .9f;
    const auto px = [&](float units) { return std::round(units * u); };
    const float x = px(31), w = px(288), pad = px(14), row = px(26), section = px(27), header = px(56), gap = px(8), help = px(72), line = std::max(1.f, px(1));
    const float left = x + pad, right = x + w - pad;
    float y = px(26), height = header + gap + row * OptionCount + gap + help;
    for (const Option& option : g_options) height += option.section ? section : 0;

    // One ground for everything, and the thin dark outline of the Square dial
    p.rect(x, y, w, height, dark, .9f);
    const float o = 2 * line;
    p.rect(x - o, y - o, w + 2 * o, o, dark, .35f);
    p.rect(x - o, y + height, w + 2 * o, o, dark, .35f);
    p.rect(x - o, y, o, height, dark, .35f);
    p.rect(x + w, y, o, height, dark, .35f);

    // Name, and a bar like the dial's that shows how far down the list the selected row is
    const int selected = std::clamp(g_menu_row.load(), 0, OptionCount - 1);
    p.text(left, y + header * .46f, "YASS", 26 * u, VISE_TEXT_WEIGHT_BOLD, white);
    p.text(right, y + header * .54f, "Yet Another Simple Speedo", 11 * u, VISE_TEXT_WEIGHT_REGULAR, grey, 1, VISE_TEXT_ALIGN_RIGHT);
    const float bar = px(4), done = std::round((right - left) * (selected + 1) / OptionCount);
    p.rect(left, y + header - bar, done, bar, white);
    p.rect(left + done, y + header - bar, right - left - done, bar, white, .25f);
    y += header + gap;

    for (int i = 0; i < OptionCount; ++i) {
        const Option& option = g_options[i];
        if (option.section) {
            p.text(left, y + section * .6f, option.section, 10 * u, VISE_TEXT_WEIGHT_BOLD, 0x9A9AA8);
            y += section;
        }
        const bool here = i == selected;
        const float middle = y + row / 2;
        const int value = option.value, weight = here ? VISE_TEXT_WEIGHT_SEMIBOLD : VISE_TEXT_WEIGHT_REGULAR;
        if (here) p.rect(x, y, w, row, white);
        p.text(left, middle, option.label, 13 * u, weight, here ? dark : white);
        if (option.values[0]) {
            // The arrows only show where the keys work
            const char* words = option.values[value];
            p.text(here ? right - px(13) : right, middle, words, 13 * u, weight, here ? dark : blue, 1, VISE_TEXT_ALIGN_RIGHT);
            if (here) {
                const float a = 3.5f * u;
                const auto arrow = [&](float at, float way) {
                    p.line(at - a / 2 * way, middle - a, at + a / 2 * way, middle, dark, 1, 1.8f * u);
                    p.line(at + a / 2 * way, middle, at - a / 2 * way, middle + a, dark, 1, 1.8f * u);
                };
                arrow(right - 3 * u, 1);
                arrow(right - px(13) - p.width(words, 13 * u, weight) - 10 * u, -1);
            }
        } else {
            // A flat switch: its block is on the right and coloured when on
            const float sw = px(26), sh = px(11), block = px(13), sx = right - sw, sy = std::round(middle - sh / 2);
            p.rect(sx, sy, sw, sh, here ? dark : white, here ? .3f : .2f);
            p.rect(value ? sx + sw - block : sx, sy, block, sh, here ? dark : value ? blue : dim);
        }
        y += row;
    }

    // Help for the selected row
    y += gap;
    p.rect(left, y, right - left, line, white, .25f);
    p.text(left, y + 16 * u, g_options[selected].help[0], 11 * u, VISE_TEXT_WEIGHT_REGULAR, white);
    p.text(left, y + 30 * u, g_options[selected].help[1], 11 * u, VISE_TEXT_WEIGHT_REGULAR, white);
    p.text(left, y + 54 * u, "Up/Down: Select     Left/Right: Change     End: Close", 10 * u, VISE_TEXT_WEIGHT_REGULAR, grey);
}

} // namespace speedo
