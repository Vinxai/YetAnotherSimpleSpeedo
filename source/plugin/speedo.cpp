// YASS (Yet Another Simple Speedo) plugin: reads the telemetry, owns the settings and their menu. The dial itself is
// drawn by yass.luau, which reads one small page that this plugin keeps up to date.
// Nothing here hooks anything or writes title memory. The one title call is DISABLE_CONTROL_ACTION,
// on VISE's script tick and only while the menu is open, so the arrow keys do nothing else.
#include "menu.hpp"
#include "hdr.hpp"
#include <string>
#include "reader.hpp"

namespace {

#pragma pack(push, 4)
struct Shared {
    char magic[8];      // 0  "YASSDATA"
    uint32_t begin;     // 8  equals `end` when the block is complete
    uint32_t state;     // 12 0 = waiting for the title, 1 = ready
    uint32_t flags;     // 16 see Flags
    uint32_t vehicle;   // 20
    float speed;        // 24 metres per second
    float revs;         // 28 fraction of the redline
    uint32_t popups;    // 32 one bit per HUD message type, bit 14 = a phone card
    uint32_t settings;  // 36 size step, popup mode << 8, switches << 16: see packed_settings
    float fuel;         // 40 share of the tank, -1 unknown
    float nitrous;      // 44 share of the bottle, -1 = none fitted
    int32_t gear;       // 48 -1 unknown, 0 reverse
    uint32_t end;       // 52
    float cards;        // 56 screen height taken by the cards at the bottom right, 0 = not known
    float prompts;      // 60 left edge of the button prompts or a panel, share of the 16:9 HUD width, 0 = none
    float white;        // 64 how bright the title's HUD is in HDR, nits
    float activity;     // 68 left edge of the display of a race, share of the 16:9 HUD width, 0 = none (these four are written on their own)
};
#pragma pack(pop)
static_assert(sizeof(Shared) == 72);

enum Flags : uint32_t {
    Vehicle = 1, Revs = 2, Paused = 4, PopupsKnown = 8, SlipLit = 16, EngineWarn = 32, Left = 64, Right = 128, PopupPreview = 256,
    LowBeam = 512, HighBeam = 1024, EngineBad = 2048, NitrousOn = 4096, Electric = 8192, HudHidden = 16384,
    CardShown = 32768, PhoneInView = 65536, PanelShown = 131072, ActivityShown = 262144,
    Boat = 524288, Aircraft = 1048576, Anchored = 2097152,
    HasLandingGear = 4194304, LandingGearDown = 8388608, LandingGearMoving = 16777216, LandingGearBroken = 33554432,
    HasUnderglow = 67108864, Underglow = 134217728
};

// Engine damage, 0 to 1, where the title says "Engine damaged" (yellow) and "Critical engine damage" (red).
// Measured from the title's own gauge over the map
constexpr float kEngineWarn = .30f, kEngineBad = .80f;

// The script looks at these addresses in the same order. Far below where Windows loads modules.
constexpr uint64_t kAddresses[] = {0x510000000000, 0x520000000000, 0x530000000000, 0x540000000000};

Shared* g_shared = nullptr;
HANDLE g_thread = nullptr, g_stop = nullptr;
uint64_t g_base = 0;
const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{}, g_hud{};
bool g_has_tick = false, g_has_hud = false;
std::atomic<bool> g_vise_menu{false};

vise_str_view_t view(const char* text) { return {text, strlen(text)}; }

void publish(Shared next, uint32_t sequence)
{
    auto* begin = reinterpret_cast<volatile LONG*>(&g_shared->begin);
    auto* end = reinterpret_cast<volatile LONG*>(&g_shared->end);
    InterlockedExchange(begin, static_cast<LONG>(sequence));
    g_shared->state = next.state;
    g_shared->flags = next.flags;
    g_shared->vehicle = next.vehicle;
    g_shared->speed = next.speed;
    g_shared->revs = next.revs;
    g_shared->popups = next.popups;
    g_shared->settings = next.settings;
    g_shared->fuel = next.fuel;
    g_shared->nitrous = next.nitrous;
    g_shared->gear = next.gear;
    InterlockedExchange(end, static_cast<LONG>(sequence));
}

uint32_t packed_settings()
{
    using namespace speedo;
    const auto on = [](int option) { return static_cast<uint32_t>(g_options[option].value.load()); };
    return on(Size) | on(Popup) << 8 |
           (on(Enabled) | on(Kph) << 1 | (hdr_colours() ? 4u : 0u) | on(Slip) << 3 | on(Engine) << 4 | on(Indicators) << 5 |
            on(Headlights) << 6 | on(Fuel) << 7 | on(Nitrous) << 8 | on(Gear) << 9 | (at_screen_edge() ? 1024u : 0u) | on(Style) << 11 | on(Races) << 12 | on(Knots) << 13 | on(Special) << 14) << 16;
}

// A lamp comes on after 30 ms of slip and stays at least 200 ms, so it does not flicker.
struct Lamp {
    ULONGLONG since = 0, until = 0;
    bool update(bool slipping, ULONGLONG now)
    {
        if (!slipping) since = 0;
        else if (!since) since = now;
        else if (now - since >= 30) until = now + 200;
        return now < until;
    }
};

// Asks once per ride whether the vehicle is electric, and keeps the answer until the player gets out.
// The vehicle is only reported once this is known, so the dial never starts with the wrong symbol.
struct Trip {
    uint32_t handle = 0;
    bool known = false, electric = false;
    ULONGLONG entered = 0, seen = 0;
    bool update(speedo::Reader& reader, uint32_t now_in, ULONGLONG now)
    {
        if (!now_in) return false;
        if (now_in != handle || now - seen > 250) { // a shorter gap is a failed read, not getting out
            handle = now_in;
            known = electric = false;
            entered = now;
        }
        seen = now;
        if (!known) known = reader.electric(electric) || now - entered > 500; // give up: fuel
        return known;
    }
};

DWORD WINAPI worker(void*)
{
    speedo::Reader reader(GetCurrentProcess(), g_base);
    speedo::Keys keys;
    Lamp slip;
    Trip trip;
    ULONGLONG preview_until = 0;
    uint32_t sequence = 0, vehicle = 0;
    bool hdr_known = false; // decided once at the start, like the title's picture
    ULONGLONG next_hdr_check = 0, next_white_check = 0;
    speedo::HudWhite white;
    speedo::MapPlacement placement;
    while (!reader.bind())
        if (WaitForSingleObject(g_stop, 1000) != WAIT_TIMEOUT) return 0;
    while (WaitForSingleObject(g_stop, 10) == WAIT_TIMEOUT) {
        const speedo::Sample s = reader.sample();
        const ULONGLONG now = GetTickCount64();
        if (now >= next_white_check) { // it can change while playing
            next_white_check = now + 1000;
            speedo::g_hud_white = white.now();
            g_shared->white = speedo::g_hud_white;
            const bool edge = placement.at_edge();
            if (edge != speedo::g_map_at_edge) {
                speedo::g_map_at_edge = edge;
                g_host->log(g_host->ctx, VISE_LOG_INFO, view(edge ? "[yass] HUD placement: screen edges" : "[yass] HUD placement: centered"));
            }
        }
        if (!hdr_known && now >= next_hdr_check) {
            next_hdr_check = now + 500;
            if (const HWND window = speedo::game_window()) {
                const bool asked = speedo::hdr_asked();
                const bool display = speedo::display_in_hdr(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST));
                speedo::g_game_hdr = asked && display;
                hdr_known = true;
                const std::string line = std::string("[yass] title picture: ") + (asked && display ? "HDR" : "SDR") + " (HDR asked for: " +
                                         (asked ? "yes" : "no") + ", display in HDR mode: " + (display ? "yes" : "no") + "), HUD white " + std::to_string(static_cast<int>(speedo::g_hud_white + .5f)) + " nits";
                g_host->log(g_host->ctx, VISE_LOG_INFO, view(line.c_str()));
            }
        }
        if (keys.poll(!s.paused && !g_vise_menu) == speedo::Popup) preview_until = now + 2000; // show what it does
        if (s.handle != vehicle) {
            vehicle = s.handle;
            slip = Lamp{};
        }
        const bool riding = trip.update(reader, s.handle, now);
        const bool slip_lit = slip.update(s.wheelspin, now);
        const bool hud_hidden = reader.hud_hidden(now) || reader.cinematic();
        float prompts;
        g_shared->cards = reader.card_height(now, prompts);
        g_shared->prompts = prompts;
        g_shared->activity = reader.activity_left();
        Shared next{};
        next.state = 1;
        next.flags = (riding ? Vehicle : 0u) | (trip.electric ? Electric : 0u) | (s.revs_valid ? Revs : 0u) | (s.paused ? Paused : 0u) |
                     (s.popups_valid ? PopupsKnown : 0u) | (slip_lit ? SlipLit : 0u) |
                     (s.engine_damage >= kEngineWarn ? EngineWarn : 0u) | (s.engine_damage >= kEngineBad ? EngineBad : 0u) |
                     (s.nitrous_active ? NitrousOn : 0u) | (hud_hidden ? HudHidden : 0u) | (reader.card_stacked() ? CardShown : 0u) |
                     (reader.layer_hidden() ? PhoneInView : 0u) | (reader.panel_shown() ? PanelShown : 0u) | (reader.activity_shown() ? ActivityShown : 0u) |
                     (s.left ? Left : 0u) | (s.right ? Right : 0u) | (s.low_beam ? LowBeam : 0u) | (s.high_beam ? HighBeam : 0u) | (now < preview_until ? PopupPreview : 0u);
        if (s.kind == speedo::Kind::Boat) next.flags |= Boat | (s.anchored ? Anchored : 0u) | (s.has_underglow ? HasUnderglow : 0u) | (s.underglow ? Underglow : 0u);
        if (s.kind == speedo::Kind::Aircraft) next.flags |= Aircraft;
        if (s.landing_gear != speedo::LandingGear::None)
            next.flags |= HasLandingGear | (s.landing_gear == speedo::LandingGear::Down ? LandingGearDown : 0u) |
                          (s.landing_gear == speedo::LandingGear::Moving ? LandingGearMoving : 0u) | (s.landing_gear == speedo::LandingGear::Broken ? LandingGearBroken : 0u);
        next.vehicle = s.handle;
        next.speed = s.speed;
        next.revs = s.revs;
        next.popups = s.popups;
        next.settings = packed_settings();
        next.fuel = s.fuel;
        next.nitrous = s.nitrous;
        next.gear = s.gear;
        publish(next, ++sequence);
    }
    return 0;
}

constexpr uint32_t joaat(const char* text)
{
    uint32_t hash = 0;
    for (; *text; ++text) {
        hash += static_cast<uint8_t>(*text >= 'A' && *text <= 'Z' ? *text + 32 : *text);
        hash += hash << 10;
        hash ^= hash >> 6;
    }
    hash += hash << 3;
    hash ^= hash >> 11;
    return hash + (hash << 15);
}

// While the menu is open the title ignores what the arrow keys (and the D-pad) would do: phone,
// radio, its own menus. Driving and looking around stay on. VISE's own menus do it the same way.
void VISE_CALL on_tick(void*, double)
{
    int32_t open = 0;
    g_vise_menu = g_host->is_menu_open(g_host->ctx, &open) == VISE_OK && open;
    if (!speedo::g_menu_open) return;
    static constexpr uint32_t controls[] = {
        joaat("INPUT_GAME_MENU_UP"), joaat("INPUT_GAME_MENU_DOWN"), joaat("INPUT_GAME_MENU_LEFT"), joaat("INPUT_GAME_MENU_RIGHT"),
        joaat("INPUT_GAME_MENU_TAB_LEFT"), joaat("INPUT_GAME_MENU_TAB_RIGHT"),
        joaat("INPUT_FRONTEND_UP"), joaat("INPUT_FRONTEND_DOWN"), joaat("INPUT_FRONTEND_LEFT"), joaat("INPUT_FRONTEND_RIGHT"),
        joaat("INPUT_PHONE"), joaat("INPUT_HUD_SPECIAL"), joaat("INPUT_OPEN_WHEEL_MENU"),
        0x22E0F7E7, 0x9785CE13, // radio
        0x0F39B3D4,             // radar mode
        0x972F8D1E,             // character wheel
        0xF1301666,             // headlights
        0x7F8D09B8,             // next camera
    };
    for (const uint64_t group : {0, 2})
        for (const uint32_t control : controls) {
            vise_native_ctx_v1 call{};
            call.size = sizeof(call);
            call.arg_count = 3;
            call.args[0] = group;
            call.args[1] = control;
            call.args[2] = 1;
            if (g_host->invoke_native(g_host->ctx, 0xF863094301664992, &call) != VISE_OK) return;
        }
}

void VISE_CALL on_hud(void*, const vise_draw_api_v1* draw)
{
    if (draw) speedo::draw_menu(draw);
}

void stop()
{
    if (g_has_hud) g_host->unregister_hud(g_host->ctx, g_hud);
    if (g_has_tick) g_host->unregister_tick(g_host->ctx, g_tick);
    g_has_hud = g_has_tick = false;
    if (g_thread) {
        SetEvent(g_stop);
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
    }
    if (g_stop) CloseHandle(g_stop);
    if (g_shared) VirtualFree(g_shared, 0, MEM_RELEASE);
    g_thread = g_stop = nullptr;
    g_shared = nullptr;
    speedo::g_menu_open = false;
}


} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR ||
        host->size < offsetof(vise_host_api_v1, unregister_hud) + sizeof(host->unregister_hud))
        return VISE_ERR_ABI_MISMATCH;
    if (g_thread) return VISE_ERR_ALREADY_REGISTERED;
    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 8; // draw_text_px
    info->name = view("yass");
    info->version = view("4.10.1");
    info->author = view("personal build");

    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (host->target_image(host->ctx, &image) != VISE_OK || image.coff_timestamp != 0x6AF783D4) {
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] not title build 1.0.2.1: the speedo is off"));
        return VISE_ERR_UNAVAILABLE;
    }
    g_host = host;
    g_base = image.base_address;
    speedo::load_settings();
    for (uint64_t address : kAddresses) {
        g_shared = static_cast<Shared*>(VirtualAlloc(reinterpret_cast<void*>(address), 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (g_shared) break;
    }
    if (!g_shared) return VISE_ERR_OUT_OF_MEMORY;
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stop) {
        memcpy(g_shared->magic, "YASSDATA", 8);
        g_thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    }
    if (!g_thread) {
        stop();
        return VISE_ERR_INTERNAL;
    }
    g_has_hud = host->register_hud(host->ctx, on_hud, nullptr, &g_hud) == VISE_OK;
    g_has_tick = host->register_tick(host->ctx, on_tick, nullptr, &g_tick) == VISE_OK;
    if (!g_has_hud || !g_has_tick)
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] the End menu is not fully available in this VISE"));
    host->log(host->ctx, VISE_LOG_INFO, view("[yass] plugin 4.10.1 started"));
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    stop();
}
