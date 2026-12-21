// YASS (Yet Another Simple Speedo), a VISE plugin. Three threads, all VISE's or its own:
//   worker()   its own, every 10 ms: reads the title and the keys, and leaves what it found in g_live
//   on_tick()  VISE's script tick, the only place where the title's functions may be called
//   on_hud()   VISE's render thread, every drawn frame: draws the dial (dial.hpp) and the menu (menu.hpp)
// Nothing here hooks anything or writes title memory. Of the title's functions it calls three questions about the screen, and
// DISABLE_CONTROL_ACTION while the menu is open, so the arrow keys do nothing else.
#include <string>
#include "dial.hpp"
#include "hdr.hpp"
#include "reader.hpp"

namespace {

// Engine damage, 0 to 1, where the title says "Engine damaged" (yellow) and "Critical engine damage" (red).
// Measured from the title's own gauge over the map
constexpr float kEngineWarn = .30f, kEngineBad = .80f;

HANDLE g_thread = nullptr, g_stop = nullptr;
uint64_t g_base = 0;
const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{}, g_hud{};
bool g_has_tick = false, g_has_hud = false;
std::atomic<bool> g_vise_menu{false};
std::atomic<uint32_t> g_screen{0}; // from the script tick: flag::PhoneOut, flag::BusyScreen
SRWLOCK g_lock = SRWLOCK_INIT;     // for g_live
speedo::Telemetry g_live;
speedo::Dial g_dial;               // only on the render thread

vise_str_view_t view(const char* text) { return {text, strlen(text)}; }

void log(const char* text) { g_host->log(g_host->ctx, VISE_LOG_INFO, view(text)); }

double seconds()
{
    static const LONGLONG frequency = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart; }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) / frequency;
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
    uint32_t vehicle = 0, popups_shown = 0;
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
            const bool edge = placement.at_edge();
            if (edge != speedo::g_map_at_edge) {
                speedo::g_map_at_edge = edge;
                log(edge ? "[yass] HUD placement: screen edges" : "[yass] HUD placement: centered");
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
                log(line.c_str());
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
        const uint32_t popups = s.popups_valid ? s.popups : 0;
        for (int type = 0; type < 32; ++type)
            if (popups & ~popups_shown & 1u << type) log(("[yass] title popup, type " + std::to_string(type) + (type == 14 ? "" : " (ignored)")).c_str());
        popups_shown = popups;
        using speedo::LandingGear;
        namespace flag = speedo::flag;
        speedo::Telemetry next;
        const auto set = [&next](bool on, uint32_t bit) { if (on) next.flags |= bit; };
        next.ready = true;
        next.cards = reader.card_height(now, next.prompts);
        next.activity = reader.activity_left();
        next.flags = g_screen;
        set(riding, flag::Vehicle);
        set(trip.electric, flag::Electric);
        set(s.revs_valid, flag::Revs);
        set(s.paused, flag::Paused);
        set(s.popups_valid, flag::PopupsKnown);
        set(slip_lit, flag::SlipLit);
        set(s.engine_damage >= kEngineWarn, flag::EngineWarn);
        set(s.engine_damage >= kEngineBad, flag::EngineBad);
        set(s.nitrous_active, flag::NitrousOn);
        set(hud_hidden, flag::HudHidden);
        set(reader.card_stacked(), flag::CardShown);
        set(reader.layer_hidden(), flag::PhoneInView);
        set(reader.panel_shown(), flag::PanelShown);
        set(reader.activity_shown(), flag::ActivityShown);
        set(s.left, flag::Left);
        set(s.right, flag::Right);
        set(s.low_beam, flag::LowBeam);
        set(s.high_beam, flag::HighBeam);
        set(now < preview_until, flag::PopupPreview);
        if (s.kind == speedo::Kind::Boat) {
            set(true, flag::Boat);
            set(s.anchored, flag::Anchored);
            set(s.has_underglow, flag::HasUnderglow);
            set(s.underglow, flag::Underglow);
        }
        set(s.kind == speedo::Kind::Aircraft, flag::Aircraft);
        set(s.landing_gear != LandingGear::None, flag::HasLandingGear);
        set(s.landing_gear == LandingGear::Down, flag::LandingGearDown);
        set(s.landing_gear == LandingGear::Moving, flag::LandingGearMoving);
        set(s.landing_gear == LandingGear::Broken, flag::LandingGearBroken);
        next.vehicle = s.handle;
        next.speed = s.speed;
        next.revs = s.revs;
        next.popups = popups;
        next.fuel = s.fuel;
        next.nitrous = s.nitrous;
        next.gear = s.gear;
        AcquireSRWLockExclusive(&g_lock);
        g_live = next;
        ReleaseSRWLockExclusive(&g_lock);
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

// Whether the phone is out. VISE knows, but its plugin interface does not have it: this is what it gives its own Luau plugin.
bool phone_out()
{
    using GetTable = int(VISE_CALL*)(void* table, uint32_t size);
    using IsOpen = vise_status_t(VISE_CALL*)(void* ctx, int32_t* open);
    struct Table { uint32_t size, rest[3]; void* ctx; void* before[39]; IsOpen phone_is_open; }; // only ever gets longer at its end
    static_assert(offsetof(Table, phone_is_open) == 336);
    static const GetTable get = [] {
        const HMODULE core = GetModuleHandleW(L"vise_core.dll");
        return core ? reinterpret_cast<GetTable>(GetProcAddress(core, "vise_core_get_gameui_api")) : nullptr;
    }();
    static Table table{};
    if (get && !table.size && (!get(&table, sizeof(table)) || table.size < sizeof(table))) table = {}; // not ready yet
    int32_t open = 0;
    return table.size && table.phone_is_open && table.phone_is_open(table.ctx, &open) == VISE_OK && open;
}

// Asks the title a question without arguments. False if VISE does not know it.
struct Question {
    const char* name;
    uint64_t hash = 0;
    bool ask()
    {
        if (!hash && g_host->resolve_native_name(g_host->ctx, view(name), &hash) != VISE_OK) hash = 0;
        vise_native_ctx_v1 call{};
        call.size = sizeof(call);
        return hash && g_host->invoke_native(g_host->ctx, hash, &call) == VISE_OK && call.return_count && (call.returns[0] & 0xFF);
    }
};

// Ten times a second: these answers change slowly
void look_at_screen()
{
    static double next = 0;
    const double now = seconds();
    if (now < next) return;
    next = now + .1;
    static Question questions[] = {{"CAMERA::IS_SCREEN_FADED_OUT"}, {"ANIMSCENE::_IS_CUTSCENE_PLAYING"}, {"DLC::GET_IS_LOADING_SCREEN_ACTIVE"}};
    bool busy = false;
    for (Question& question : questions) busy = busy || question.ask();
    g_screen = (busy ? speedo::flag::BusyScreen : 0u) | (phone_out() ? speedo::flag::PhoneOut : 0u);
}

// While the menu is open the title ignores what the arrow keys (and the D-pad) would do: phone,
// radio, its own menus. Driving and looking around stay on. VISE's own menus do it the same way.
void VISE_CALL on_tick(void*, double)
{
    int32_t open = 0;
    g_vise_menu = g_host->is_menu_open(g_host->ctx, &open) == VISE_OK && open;
    look_at_screen();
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
    if (!draw || draw->size < offsetof(vise_draw_api_v1, destroy_canvas) + sizeof(draw->destroy_canvas)) return;
    AcquireSRWLockShared(&g_lock);
    const speedo::Telemetry live = g_live;
    ReleaseSRWLockShared(&g_lock);
    const double started = seconds();
    const bool drawn = g_dial.draw(draw, live, started);
    // Once per session, after some driving, write what the dial really costs to vise.log. Without the first frames.
    static int frames = 0;
    static double cost = 0;
    if (drawn && frames < 1260 && ++frames > 60) {
        cost += seconds() - started;
        if (frames == 1260) {
            char line[64];
            sprintf_s(line, "[yass] average cost %.3f ms per frame", cost / 1.2);
            log(line);
        }
    }
    speedo::draw_menu(draw);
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
    g_thread = g_stop = nullptr;
    g_live = {};
    speedo::g_menu_open = false;
}


} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    if (!host || !info || host->abi_major != VISE_ABI_MAJOR ||
        host->size < offsetof(vise_host_api_v1, unregister_hud) + sizeof(host->unregister_hud))
        return VISE_ERR_ABI_MISMATCH;
    if (host->abi_minor < 10) { // pictures drawn by plugins
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] needs VISE 0.9.0 or newer: the speedo is off"));
        return VISE_ERR_ABI_MISMATCH;
    }
    if (g_thread) return VISE_ERR_ALREADY_REGISTERED;
    info->size = sizeof(*info);
    info->abi_major = VISE_ABI_MAJOR;
    info->abi_minor = 10;
    info->name = view("yass");
    info->version = view("5.0.1");
    info->author = view("Vinxai");

    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (host->target_image(host->ctx, &image) != VISE_OK || image.coff_timestamp != 0x6AF783D4) {
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] not title build 1.0.2.1: the speedo is off"));
        return VISE_ERR_UNAVAILABLE;
    }
    g_host = host;
    g_base = image.base_address;
    speedo::load_settings();
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stop) g_thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    if (!g_thread) {
        stop();
        return VISE_ERR_INTERNAL;
    }
    g_has_hud = host->register_hud(host->ctx, on_hud, nullptr, &g_hud) == VISE_OK;
    g_has_tick = host->register_tick(host->ctx, on_tick, nullptr, &g_tick) == VISE_OK;
    if (!g_has_hud || !g_has_tick)
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] VISE did not let it draw or ask the title: not everything will work"));
    log("[yass] plugin 5.0.1 started");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    stop();
}
