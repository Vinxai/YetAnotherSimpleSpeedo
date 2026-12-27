// The settings. PengVIn shows them in the title's own menu (Settings > PengVIn > Mods), saves them and tells us about changes.
#pragma once
#include <windows.h>
#include <atomic>
#include "colour.hpp"
#include "vise.h"

namespace speedo {

struct Option {
    const char* key;        // name in PengVIn's file
    const char* label;
    const char* help;       // at most 75 letters: what needs a second line overlaps on PengVIn's Mods page
    const char* values[6];  // the first empty one ends the list; none at all = on/off switch
    int fallback;
    std::atomic<int> value;
};

enum { Enabled, Kph, Knots, Size, Style, Gear, Fuel, Nitrous, Slip, Engine, Headlights, Indicators, Special, Popup, Races, Placement, OptionCount };

inline Option g_options[OptionCount] = {
    {"on", "Speedo", "Shows the dial while you drive.", {}, 1, 1},
    {"kph", "Units", "The speed unit on the dial. Auto follows the title's settings.", {"MPH", "KPH", "Auto"}, 2, 2},
    {"knots", "Aircraft and Boats", "The speed unit in planes, helicopters and boats.", {"Same", "Knots"}, 1, 1},
    {"dial_size", "Size", "Beside the rest of the HUD, whose size the dial follows by itself.", {"0.75x", "1.0x", "1.25x", "1.5x", "1.75x", "2.0x"}, 1, 1},
    {"style", "Style", "Rounded looks like the title's map, Square like its compass.", {"Rounded", "Square"}, 1, 1},
    {"gear", "Gear", "The gear you are in, R is reverse. Boats only show R.", {}, 1, 1},
    {"fuel", "Fuel Gauge", "The right bar: fuel or battery charge. It turns red when nearly empty.", {}, 1, 1},
    {"nitrous", "Nitrous Gauge", "The left bar. It only shows in cars that have nitrous.", {}, 1, 1},
    {"slip_lamp", "Wheel Slip Lamp", "Yellow while the driven wheels spin faster than the road.", {}, 1, 1},
    {"engine_lamp", "Check Engine Lamp", "Yellow when the engine is damaged, red when it is badly damaged.", {}, 1, 1},
    {"headlights", "Headlight Lamp", "Green for low beams, blue for high beams. In boats: the underglow.", {}, 1, 1},
    {"indicators", "Indicator Lamps", "Arrows that flash with the car's own left and right indicators.", {}, 1, 1},
    {"special_lamps", "Anchor and Landing Gear", "Anchor down: yellow. Landing gear: green when down, yellow when moving.", {}, 1, 1},
    {"popup", "On Messages and Prompts", "What the dial does when a message, a call or button prompts appear.", {"Move Away", "Hide", "Do Nothing"}, 0, 0},
    {"races", "In Races", "Where the dial goes for lap, place and time: above or to their left.", {"Above", "Left"}, 0, 0},
    {"placement", "Position", "For ultrawide screens. Auto puts the dial opposite the minimap.", {"Auto", "Centered", "Screen Edge"}, 0, 0},
};

inline int value_count(const Option& option)
{
    int count = 0;
    while (count < 6 && option.values[count]) ++count;
    return count ? count : 2;
}

inline std::atomic<bool> g_show_popup{false}; // that setting was changed: show what the dial does, once the title goes on

inline void changed(Option& option, int value)
{
    if (value < 0 || value >= value_count(option)) return;
    option.value = value;
    if (&option == &g_options[Popup]) g_show_popup = true;
}

// Only possible while PengVIn starts the mod. A row it does not take keeps its usual value
inline void add_settings()
{
    const auto& config = port::host->config;
    for (Option& option : g_options) {
        const auto self = reinterpret_cast<uintptr_t>(&option);
        const auto key = port::utf8(option.key), label = port::utf8(option.label), help = port::utf8(option.help);
        if (!option.values[0]) {
            const auto id = config.register_bool(config.ctx, key, label, help, option.fallback != 0,
                                                 [](uintptr_t o, pengvin_config_id_t, bool on) { changed(*reinterpret_cast<Option*>(o), on); }, self);
            if (id) option.value = config.get_bool(config.ctx, id);
            continue;
        }
        pengvin_utf8_t names[6];
        const int count = value_count(option);
        for (int i = 0; i < count; ++i) names[i] = port::utf8(option.values[i]);
        const auto id = config.register_choice(config.ctx, key, label, help, names, count, option.fallback,
                                               [](uintptr_t o, pengvin_config_id_t, uint32_t at) { changed(*reinterpret_cast<Option*>(o), static_cast<int>(at)); }, self);
        if (id) changed(option, static_cast<int>(config.get_choice(config.ctx, id)));
    }
    g_show_popup = false;
}

inline std::atomic<bool> g_map_at_edge{false}; // what Auto found
inline std::atomic<bool> g_wide_layout{false}; // the title's interface is laid out for the whole wide screen, not for 16:9 in its middle

inline std::atomic<float> g_hud_scale{1.f};    // how large the title draws its interface: 1 = 3840 units across the 16:9 area
inline std::atomic<float> g_hud_aspect{0.f};   // the shape of the title's picture, width / height; 0: not known yet

inline bool hdr_colours()
{
    return false; // PengVIn lays what mods draw over the finished picture and makes it HDR itself, at its "Menu and HUD brightness"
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

} // namespace speedo
