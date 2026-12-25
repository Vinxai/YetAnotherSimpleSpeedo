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
#include <string>
#include "colour.hpp"
#include "gamefont.hpp"
#include "pad.hpp"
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
    {L"kph", nullptr, "Units", {"The speed unit on the dial. Auto follows the units in the", "title's settings."}, {"MPH", "KPH", "Auto"}, 2, 2},
    {L"knots", nullptr, "Aircraft and Boats", {"The speed unit in planes, helicopters and boats:", "knots, or the same as in cars."}, {"Same", "Knots"}, 1, 1},
    {L"dial_size", nullptr, "Size", {"1.0x is made for a 1440p screen. The same size on others:", "0.75x at 1080p, 1.5x at 4K."}, {"0.75x", "1.0x", "1.25x", "1.5x", "1.75x", "2.0x"}, 1, 1},
    {L"style", nullptr, "Style", {"Rounded has round ends and the thin light outline of the", "title's map. Square looks more like the compass."}, {"Rounded", "Square"}, 0, 0},
    {L"gear", "GAUGES", "Gear", {"The gear you are in, below the speed. R is reverse.", "Boats only show R, aircraft and bicycles nothing."}, {}, 1, 1},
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

// The settings file for a plugin loaded from `path`: the same name with .ini. Empty if there is none, or it is too long for Windows.
// When VISE can reload plugins it loads a copy, .vise-hot\<name>.<number>.<process id>.asi. The settings stay with the original,
// in the folder above.
inline std::wstring settings_file(std::wstring path)
{
    const size_t dot = path.rfind(L'.');
    if (dot == std::wstring::npos) return {};
    path.resize(dot);
    static constexpr wchar_t kCopies[] = L".vise-hot";
    constexpr size_t kLength = std::size(kCopies) - 1;
    const size_t name = path.find_last_of(L"\\/") + 1; // 0 if there is no folder
    if (name > kLength + 1 && wcschr(L"\\/", path[name - kLength - 2]) && !_wcsnicmp(path.c_str() + name - kLength - 1, kCopies, kLength)) {
        size_t end = path.size();
        int numbers = 0;
        for (; numbers < 2; ++numbers) {
            size_t digit = end;
            while (digit > name && path[digit - 1] >= L'0' && path[digit - 1] <= L'9') --digit;
            if (digit == end || digit < name + 2 || path[digit - 1] != L'.') break;
            end = digit - 1;
        }
        if (numbers == 2) path = path.substr(0, name - kLength - 1) + path.substr(name, end - name);
    }
    path += L".ini";
    return path.size() < MAX_PATH ? path : std::wstring();
}

inline void load_settings()
{
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<const wchar_t*>(&g_options), &self);
    std::wstring path(32768, L'\0'); // the path of a copy can be longer than MAX_PATH when that of the original is not
    const DWORD length = GetModuleFileNameW(self, path.data(), static_cast<DWORD>(path.size()));
    path.resize(length < path.size() ? length : 0);
    path = settings_file(path);
    wcscpy_s(g_ini, path.c_str());
    if (path.empty()) return; // the settings last until the title closes
    for (Option& option : g_options) {
        const int value = static_cast<int>(GetPrivateProfileIntW(L"speedo", option.key, option.fallback, g_ini));
        option.value = value >= 0 && value < value_count(option) ? value : option.fallback;
    }
}

inline std::atomic<bool> g_game_hdr{false};   // what Auto found
inline std::atomic<bool> g_map_at_edge{false}; // what Auto found

inline bool hdr_colours()
{
    const int mode = g_options[Hdr].value;
    return mode == 1 || (mode == 0 && g_game_hdr);
}

inline std::atomic<bool> g_game_metric{true};  // what Auto found

inline bool in_kph()
{
    const int mode = g_options[Kph].value;
    return mode == 1 || (mode == 2 && g_game_metric);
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
// Keys and controller buttons, polled on the worker thread.
// The menu opens in two ways: with End while playing, and from its entry in the title's pause menu. There it is a "page": the title
// stays paused, and VISE gives us the pause menu's commands instead of the title until the page is left.

inline std::atomic<bool> g_page_asked{false}; // the entry was picked; set on the title's thread
inline std::atomic<bool> g_page{false};       // the menu belongs to the pause menu
inline std::atomic<bool> g_hold_back{false};  // closed while playing: the button that did it is still down, and not for the title
enum class Hint { Keys, Pad, PlayStation };
inline std::atomic<Hint> g_hint{Hint::Keys};  // what was used last

class Keys {
public:
    bool page_left = false; // in this poll the pause menu got its commands back

    static bool wants_pad() { return g_menu_open || g_page || g_page_asked || g_hold_back; }

    // Returns the option that was changed, or -1. `held` is what Pads::read found
    int poll(bool paused, bool vise_menu = false, uint32_t held = 0)
    {
        const ULONGLONG now = GetTickCount64();
        DWORD process = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &process);
        const bool front = process == GetCurrentProcessId();
        page_left = false;
        if (!(held & pad::NotRead) && g_page_asked.exchange(false)) { // only with the button that picked it in `held`
            g_hint = hint_for((GetAsyncKeyState(VK_RETURN) & 0x8000) != 0 || !held, held);
            g_page = true;
            g_menu_open = true;
            paused_at_ = busy_at_ = now;
        }
        const bool page = g_page, usable = front && !vise_menu && (page || !paused);
        // What was already held when the menu opened, like the button that opened it, does nothing until it is let go
        const bool just_opened = g_menu_open && !was_open_;
        was_open_ = g_menu_open;
        bool hit[Count];
        for (int i = 0; i < Count; ++i) hit[i] = pressed(i, usable && !just_opened, held, now);

        if (g_hold_back) {
            if (down_[Back]) busy_at_ = now;
            else if (now - busy_at_ > 150) g_hold_back = false;
        }
        if (page) {
            if (paused) paused_at_ = now;
            else if (now - paused_at_ > 100) return leave(); // the title goes on; a shorter gap is a failed read
            if (down_[Accept] || down_[Back] || down_[Toggle]) busy_at_ = now;
            // Closed, but the title must not see the button that closed it: it would close the whole pause menu
            if (!g_menu_open) return now - busy_at_ > 150 ? leave() : -1;
            if (hit[Toggle] || hit[Back]) {
                g_menu_open = false;
                return -1;
            }
        } else {
            if (!usable) g_menu_open = false; // another window, the title's own menu, or VISE's menu
            if (hit[Back] && g_menu_open) {
                busy_at_ = now;
                g_hold_back = true; // first, so the title never sees it
                g_menu_open = false;
            }
            if (hit[Toggle]) g_menu_open = !g_menu_open;
            hit[Accept] = false; // may drive the car
        }
        if (!g_menu_open) return -1;
        int row = g_menu_row;
        if (hit[Up]) row = (row + OptionCount - 1) % OptionCount;
        if (hit[Down]) row = (row + 1) % OptionCount;
        g_menu_row = row;
        const bool forward = hit[Right] || hit[Accept];
        if (hit[Left] == forward) return -1;
        change(g_options[row], forward ? 1 : -1);
        return row;
    }

private:
    enum { Toggle, Up, Down, Left, Right, Accept, Back, Count };
    bool down_[Count] = {}, was_open_ = false;
    ULONGLONG repeat_[Count] = {}, paused_at_ = 0, busy_at_ = 0;

    static Hint hint_for(bool key, uint32_t held)
    {
        return key || (held & pad::FromKeys) ? Hint::Keys : held & pad::PlayStation ? Hint::PlayStation : Hint::Pad;
    }

    int leave()
    {
        g_menu_open = g_page = false;
        page_left = true;
        return -1;
    }

    // A key and a button for the same thing count as one: VISE can turn keys into buttons, and then both come
    bool pressed(int index, bool usable, uint32_t held, ULONGLONG now)
    {
        static constexpr struct { int key, other; uint32_t button; } inputs[Count] = {
            {VK_END, 0, 0}, {VK_UP, 0, pad::Up}, {VK_DOWN, 0, pad::Down}, {VK_LEFT, 0, pad::Left}, {VK_RIGHT, 0, pad::Right},
            {VK_RETURN, 0, pad::Accept}, {VK_BACK, VK_ESCAPE, pad::Back}};
        const auto& input = inputs[index];
        const auto key_down = [](int key) { return key && (GetAsyncKeyState(key) & 0x8000) != 0; };
        const bool key = key_down(input.key) || key_down(input.other), button = (held & input.button) != 0;
        const bool down = key || button, was = down_[index];
        down_[index] = down;
        if (!down || !usable) return false;
        if (!was) {
            repeat_[index] = now + 400;
            g_hint = hint_for(key, held);
            return true;
        }
        if ((index != Up && index != Down) || now < repeat_[index]) return false; // only up and down repeat
        repeat_[index] = now + 110;
        return true;
    }
};

// ---------------------------------------------------------------------------------------------
// Drawing: flat, with the colours of the dial (yass.luau) and the straight edges of its Square style

// The menu's kinds of text: size and weight in VISE's lettering; face, height of a capital and space between letters in the title's.
// All sizes in the menu's units.
struct Lettering { float size; int weight; gamefont::Face face; float cap, spacing; bool capitals; };
constexpr Lettering kTitle{26, VISE_TEXT_WEIGHT_BOLD, gamefont::Condensed, 20.7f, .9f, false};
constexpr Lettering kSubtitle{11, VISE_TEXT_WEIGHT_REGULAR, gamefont::Condensed, 8.6f, .55f, true};
constexpr Lettering kSection{10, VISE_TEXT_WEIGHT_BOLD, gamefont::Condensed, 7.8f, .55f, true};
constexpr Lettering kRow{13, VISE_TEXT_WEIGHT_REGULAR, gamefont::Plain, 8.7f, .33f, false};
constexpr Lettering kRowHere{13, VISE_TEXT_WEIGHT_SEMIBOLD, gamefont::Bold, 8.7f, .33f, false};
constexpr Lettering kHelp{11, VISE_TEXT_WEIGHT_REGULAR, gamefont::Plain, 6.7f, .11f, false};
constexpr Lettering kKeys{10, VISE_TEXT_WEIGHT_REGULAR, gamefont::Condensed, 7.9f, .45f, true};
constexpr Lettering kKeyCap{10, VISE_TEXT_WEIGHT_REGULAR, gamefont::Condensed, 6.2f, .3f, true};

class Painter {
public:
    // `font`: the title's, or null for VISE's
    Painter(const vise_draw_api_v1* draw, const Frame& frame, float unit, const gamefont::Font* font) : d_(draw), frame_(frame), u_(unit), font_(font) {}

    struct Colour { float r, g, b, a; };
    Colour colour(int rgb, float alpha = 1) const { return packed({frame_.colour(split(rgb)), alpha}); }
    void ground(float x, float y, float w, float h, int rgb, float alpha) const // straight on the title's picture
    {
        const Colour c = packed(frame_.over_game(split(rgb), alpha));
        d_->draw_rect(d_->ctx, x, y, w, h, c.r, c.g, c.b, c.a, 0);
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
    void ring(float x, float y, float radius, int rgb, float thickness) const
    {
        const Colour c = colour(rgb);
        d_->draw_rect_outline(d_->ctx, x - radius, y - radius, 2 * radius, 2 * radius, c.r, c.g, c.b, c.a, radius, thickness);
    }
    void icon(const gamefont::AtlasRect& part, float x, float y, float w, float h) const
    {
        const Colour c = colour(0xFFFFFF);
        font_->part(x, y, w, h, part.x, part.y, part.w, part.h, c.r, c.g, c.b, c.a);
    }
    // `middle` is the height of the text's centre line, `shrink` comes from fit()
    void text(float x, float middle, const char* words, const Lettering& how, int rgb, int align = VISE_TEXT_ALIGN_LEFT, float shrink = 1) const
    {
        const Colour c = colour(rgb);
        if (!font_) {
            const float size = how.size * u_;
            d_->draw_text_px(d_->ctx, std::round(x), std::round(middle - size * .5f), {words, strlen(words)}, size, how.weight, c.r, c.g, c.b, c.a, align);
            return;
        }
        const float cap = how.cap * u_ * shrink;
        const gamefont::Sheet& sheet = font_->sheet(how.face, cap);
        const float scale = cap / sheet.cap, top = std::round(middle - cap / 2) - sheet.cap_top * scale;
        const float all = align == VISE_TEXT_ALIGN_LEFT ? 0 : width(words, how, shrink);
        float pen = std::round(align == VISE_TEXT_ALIGN_RIGHT ? x - all : align == VISE_TEXT_ALIGN_CENTER ? x - all / 2 : x);
        for (; *words; ++words) {
            const gamefont::AtlasGlyph& glyph = sheet.of(letter(*words, how));
            if (*words != ' ') font_->part(pen + glyph.offset * scale, top, glyph.w * scale, glyph.h * scale, glyph.x, glyph.y, glyph.w, glyph.h, c.r, c.g, c.b, c.a);
            pen += glyph.advance * scale + how.spacing * u_ * shrink;
        }
    }
    float width(const char* words, const Lettering& how, float shrink = 1) const
    {
        float w = 0, h = 0;
        if (!font_) {
            d_->measure_text_px(d_->ctx, {words, strlen(words)}, how.size * u_, how.weight, &w, &h);
            return w;
        }
        if (!*words) return 0;
        const float cap = how.cap * u_ * shrink;
        const gamefont::Sheet& sheet = font_->sheet(how.face, cap);
        for (; *words; ++words) w += sheet.of(letter(*words, how)).advance * cap / sheet.cap + how.spacing * u_ * shrink;
        return w - how.spacing * u_ * shrink;
    }
    // How much smaller a text has to be for this room. VISE's lettering is known to fit
    float fit(const char* words, const Lettering& how, float room) const
    {
        const float w = font_ ? width(words, how) : 0;
        return w > room ? room / w * .99f : 1;
    }

private:
    const vise_draw_api_v1* d_;
    Frame frame_;
    float u_;
    const gamefont::Font* font_;
    static char letter(char c, const Lettering& how) { return how.capitals && c >= 'a' && c <= 'z' ? static_cast<char>(c - 32) : c; }
    static Rgb split(int rgb) { return {((rgb >> 16) & 255) / 255., ((rgb >> 8) & 255) / 255., (rgb & 255) / 255.}; }
    static Colour packed(const Rgba& c)
    {
        return {static_cast<float>(c.colour.r), static_cast<float>(c.colour.g), static_cast<float>(c.colour.b), static_cast<float>(c.alpha)};
    }
};

// The last line in the title's lettering, from the right as in the title: what a button does, then the button.
// The title only has Xbox buttons, so those of a PlayStation controller are drawn here.
inline void draw_keys(const Painter& p, const gamefont::Font& font, Hint used, float left, float right, float middle, float u)
{
    const int white = 0xFBFBFF, dark = 0x1A1A26;
    const float r = 7.2f * u;
    float x = right, all = 0;
    for (const char* text : {"Close", "Change", "Select"}) all += p.width(text, kKeys);
    if (used != Hint::Keys) all = p.width("Close", kKeys) + p.width("Select, Change", kKeys);
    const float room = right - left - (used == Hint::Keys ? 4 * 14 * u + p.width("End", kKeyCap) + 7 * u + 39 * u : 4 * r + 22 * u);
    const float shrink = all > room ? std::max(room / all * .99f, .3f) : 1;
    const auto words = [&](const char* text) {
        x -= 4.4f * u;
        p.text(x, middle, text, kKeys, white, VISE_TEXT_ALIGN_RIGHT, shrink);
        x -= p.width(text, kKeys, shrink) + 13 * u;
    };
    const auto game_icon = [&](const gamefont::AtlasRect& part) {
        const float w = 2 * r * part.w / part.h;
        x -= w;
        p.icon(part, x, middle - r, w, 2 * r);
    };
    if (used == Hint::Keys) {
        const float side = 12 * u, a = 2.4f * u, thick = 1.6f * u;
        const auto plate = [&](float w) {
            x -= w;
            p.rect(x, middle - side / 2, w, side, white, 1, 2 * u);
        };
        const auto arrow = [&](float dx, float dy) { // points to (dx, dy)
            plate(side);
            const float cx = x + side / 2, tip_x = cx + dx * a * .6f, tip_y = middle + dy * a * .6f, back_x = cx - dx * a * .6f, back_y = middle - dy * a * .6f;
            p.line(back_x + dy * a, back_y + dx * a, tip_x, tip_y, dark, 1, thick);
            p.line(tip_x, tip_y, back_x - dy * a, back_y - dx * a, dark, 1, thick);
            x -= 2 * u;
        };
        plate(p.width("End", kKeyCap) + 7 * u);
        p.text(x + 3.5f * u, middle, "End", kKeyCap, dark);
        words("Close");
        arrow(1, 0);
        arrow(-1, 0);
        words("Change");
        arrow(0, 1);
        arrow(0, -1);
        x += 2 * u;
        words("Select");
        return;
    }
    if (used == Hint::Pad && font.b.w) {
        game_icon(font.b);
    } else {
        x -= 2 * r;
        p.rect(x, middle - r, 2 * r, 2 * r, white, 1, r);
        if (used == Hint::Pad) p.text(x + r, middle, "B", kKeyCap, dark, VISE_TEXT_ALIGN_CENTER);
        else p.ring(x + r, middle, r * .5f, dark, 1.2f * u);
    }
    words("Close");
    if (used == Hint::Pad && font.dpad.w) {
        game_icon(font.dpad);
    } else {
        const float thin = .36f * r;
        x -= 2 * r;
        p.rect(x + r - thin, middle - r, 2 * thin, 2 * r, white, 1, 1.1f * u);
        p.rect(x, middle - thin, 2 * r, 2 * thin, white, 1, 1.1f * u);
    }
    words("Select, Change");
}

inline void draw_menu(const vise_draw_api_v1* draw)
{
    if (!g_menu_open || draw->size < offsetof(vise_draw_api_v1, measure_text_px) + sizeof(void*) ||
        draw->viewport_height < 240)
        return;
    const int white = 0xFBFBFF, dark = 0x1A1A26, blue = 0x73CFE8, grey = 0xB4B4C0, dim = 0x80808B;
    const float u = draw->viewport_height / 720 * .9f;
    const gamefont::Font* const font = gamefont::usable(static_cast<uint64_t>(draw->viewport_width) << 32 | static_cast<uint64_t>(draw->viewport_height) << 1 | (g_game_hdr ? 1 : 0));
    const Painter p(draw, Frame(hdr_colours(), g_hud_white, g_vise_white), u, font);
    const auto px = [&](float units) { return std::round(units * u); };
    const float w = px(288), pad = px(14), row = px(26), section = px(27), header = px(56), gap = px(8), help = px(72), line = std::max(1.f, px(1));
    float height = header + gap + row * OptionCount + gap + help;
    for (const Option& option : g_options) height += option.section ? section : 0;
    // From the pause menu: in the middle of the screen. While playing: at the top left, out of the way
    const float x = g_page ? std::round((draw->viewport_width - w) / 2) : px(31), left = x + pad, right = x + w - pad;
    float y = g_page ? std::max(0.f, std::round((draw->viewport_height - height) / 2)) : px(26);

    // One ground for everything, and the thin dark outline of the Square dial
    p.ground(x, y, w, height, dark, g_page ? 1 : .9f); // the pause menu's words would show through
    const float o = 2 * line;
    p.ground(x - o, y - o, w + 2 * o, o, dark, .35f);
    p.ground(x - o, y + height, w + 2 * o, o, dark, .35f);
    p.ground(x - o, y, o, height, dark, .35f);
    p.ground(x + w, y, o, height, dark, .35f);

    // Name, and a bar like the dial's that shows how far down the list the selected row is
    const int selected = std::clamp(g_menu_row.load(), 0, OptionCount - 1);
    p.text(left, y + header * .46f, "YASS", kTitle, white);
    const char* const name = "Yet Another Simple Speedo";
    p.text(right, y + header * .54f, name, kSubtitle, grey, VISE_TEXT_ALIGN_RIGHT, p.fit(name, kSubtitle, right - left - p.width("YASS", kTitle) - 16 * u));
    const float bar = px(4), done = std::round((right - left) * (selected + 1) / OptionCount);
    p.rect(left, y + header - bar, done, bar, white);
    p.rect(left + done, y + header - bar, right - left - done, bar, white, .25f);
    y += header + gap;

    // One size for all rows: every label must fit beside its longest value and the arrows
    float shrink = 1;
    for (const Option& option : g_options) {
        float widest = 26 * u;
        for (int i = 0; i < 6 && option.values[i]; ++i) widest = std::max(widest, font ? p.width(option.values[i], kRowHere) + 30 * u : 0);
        for (const Lettering& how : {kRow, kRowHere}) shrink = std::min(shrink, p.fit(option.label, how, right - left - widest));
    }
    for (int i = 0; i < OptionCount; ++i) {
        const Option& option = g_options[i];
        if (option.section) {
            p.text(left, y + section * .6f, option.section, kSection, 0x9A9AA8);
            y += section;
        }
        const bool here = i == selected;
        const float middle = y + row / 2;
        const int value = option.value;
        const Lettering& how = here ? kRowHere : kRow;
        if (here) p.rect(x, y, w, row, white);
        p.text(left, middle, option.label, how, here ? dark : white, VISE_TEXT_ALIGN_LEFT, shrink);
        if (option.values[0]) {
            // The arrows only show where the keys work
            const char* words = option.values[value];
            p.text(here ? right - px(13) : right, middle, words, how, here ? dark : blue, VISE_TEXT_ALIGN_RIGHT, shrink);
            if (here) {
                const float a = 3.5f * u;
                const auto arrow = [&](float at, float way) {
                    p.line(at - a / 2 * way, middle - a, at + a / 2 * way, middle, dark, 1, 1.8f * u);
                    p.line(at + a / 2 * way, middle, at - a / 2 * way, middle + a, dark, 1, 1.8f * u);
                };
                arrow(right - 3 * u, 1);
                arrow(right - px(13) - p.width(words, how, shrink) - 10 * u, -1);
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
    const char* const* const about = g_options[selected].help;
    const float smaller = std::min(p.fit(about[0], kHelp, right - left), p.fit(about[1], kHelp, right - left));
    p.text(left, y + 16 * u, about[0], kHelp, white, VISE_TEXT_ALIGN_LEFT, smaller);
    p.text(left, y + 30 * u, about[1], kHelp, white, VISE_TEXT_ALIGN_LEFT, smaller);
    const Hint used = g_hint;
    if (font) return draw_keys(p, *font, used, left, right, y + 54 * u, u);
    const char* const keys = used == Hint::Keys ? "Up/Down: Select     Left/Right: Change     End: Close"
                             : used == Hint::Pad ? "D-pad: Select and Change     B: Close"
                                                 : "D-pad: Select and Change     Circle: Close";
    p.text(left, y + 54 * u, keys, kKeys, grey);
}

} // namespace speedo
