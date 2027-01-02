// YASS (Yet Another Simple Speedo), a VISE plugin. Three threads, all VISE's or its own:
//   worker()   its own, every 10 ms: reads the title and the keys, and leaves what it found in g_live
//   on_tick()  VISE's script tick, the only place where the title's functions may be called
//   on_hud()   VISE's render thread, every drawn frame: draws the dial (dial.hpp) and the menu (menu.hpp)
// Nothing here hooks anything or writes title memory. Of the title's functions it calls a few questions (screen, units), and
// DISABLE_CONTROL_ACTION while the menu is open, so the arrow keys do nothing else.
#include <string>
#include "dial.hpp"
#include "hdr.hpp"
#include "reader.hpp"

namespace {

HANDLE g_thread = nullptr, g_stop = nullptr;
uint64_t g_base = 0;
const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{}, g_hud{}, g_entry{}; // g_entry: in the pause menu
bool g_has_tick = false, g_has_hud = false, g_has_entry = false;
std::atomic<bool> g_vise_menu{false};
std::atomic<bool> g_paused{false}, g_drawing{false}; // g_drawing: VISE has drawn a frame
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

bool vise_menu_open()
{
    int32_t open = 0;
    return g_host->is_menu_open(g_host->ctx, &open) == VISE_OK && open;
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

void leave_page(bool paused);

DWORD WINAPI worker(void*)
{
    speedo::Reader reader(GetCurrentProcess(), g_base);
    speedo::Keys keys;
    speedo::Pads pads;
    bool told_native_hid = false;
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
                const float vise = speedo::g_vise_white, hud = speedo::g_hud_white;
                if (speedo::g_game_hdr && vise > 0) {
                    const std::string own = std::to_string(static_cast<int>(vise + .5f)), wanted = std::to_string(static_cast<int>(hud + .5f));
                    log(("[yass] VISE converts to HDR itself, with white at " + own + " nits" +
                         (hud > vise + 5 ? ": less than the HUD. For the same brightness set the variable VISE_OVERLAY_HDR_NITS to " + wanted : "")).c_str());
                }
            }
        }
        g_paused = s.paused;
        const bool page = speedo::g_page || speedo::g_page_asked;
        uint32_t held = speedo::pad::NotRead;
        if (keys.wants_pad()) held = pads.read(page); // while driving the stick steers
        else pads.idle(); // close the native HID handle when leaving the menu
        if ((held & speedo::pad::NativeHid) && !told_native_hid) {
            told_native_hid = true;
            log("[yass] native PlayStation HID menu input");
        }
        if (keys.poll(s.paused, page ? vise_menu_open() : g_vise_menu.load(), held) == speedo::Popup) preview_until = now + 2000; // show what it does
        if (keys.page_left) leave_page(s.paused);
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
        set(speedo::engine_warns(s.engine_damage), flag::EngineWarn);
        set(speedo::engine_critical(s.engine_damage), flag::EngineBad);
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

// Two things VISE knows but does not have in its plugin interface. This is the table it gives its own Luau plugin.
struct ViseTable { // only ever gets longer at its end
    uint32_t size, rest[3];
    void* ctx;
    void* before[36];
    vise_status_t(VISE_CALL* game_atlas)(void* ctx, const speedo::gamefont::Atlas** atlas, const char** reason);
    void* between[2];
    vise_status_t(VISE_CALL* phone_is_open)(void* ctx, int32_t* open);
};
static_assert(offsetof(ViseTable, game_atlas) == 312 && offsetof(ViseTable, phone_is_open) == 336);

using GetTable = int(VISE_CALL*)(void* table, uint32_t size);
GetTable vise_export(const char* name)
{
    const HMODULE core = GetModuleHandleW(L"vise_core.dll");
    return core ? reinterpret_cast<GetTable>(GetProcAddress(core, name)) : nullptr;
}

// Null while it is not ready
const ViseTable* vise_table()
{
    static const GetTable get = vise_export("vise_core_get_gameui_api");
    static ViseTable table{};
    if (get && !table.size && (!get(&table, sizeof(table)) || table.size < sizeof(table))) table = {};
    return table.size ? &table : nullptr;
}

// VISE 0.9.8 made that table longer, and is known by it: its interface version is the same as before
bool vise_lists_plugins()
{
    constexpr uint32_t kSize098 = 768;
    static const GetTable get = vise_export("vise_core_get_gameui_api");
    static uint64_t table[kSize098 / 8]{};
    return get && get(table, kSize098) && static_cast<uint32_t>(table[0]) >= kSize098;
}

// Our menu was closed, on worker(). VISE 0.9.8 goes back to its list of plugins, unless the title goes on already. Before 0.9.8
// return_to_pause_entry must not be used: the entry could then not be picked again until another one was selected, because the
// button opened the title's own Settings, which VISE makes the entry from.
void leave_page(bool paused)
{
    if (paused && vise_lists_plugins() && g_host->return_to_pause_entry(g_host->ctx, g_entry) == VISE_OK) return;
    g_host->set_pause_page_active(g_host->ctx, g_entry, 0);
}

bool phone_out()
{
    const ViseTable* const table = vise_table();
    int32_t open = 0;
    return table && table->phone_is_open && table->phone_is_open(table->ctx, &open) == VISE_OK && open;
}

// Gets the title's lettering for the menu, see gamefont.hpp. VISE makes it when first asked, and that can take a while.
void look_for_font()
{
    static double next = 0;
    static bool over = false, told = false;
    const double now = seconds();
    if (over || now < next || !g_drawing) return; // earlier VISE has nowhere to keep the picture, and loses it
    next = now + 1;
    struct Bridge { uint32_t size; void* ctx; void* before[28]; speedo::gamefont::DrawPart draw; }; // drawing it came with VISE 0.9.1
    static_assert(offsetof(Bridge, draw) == 240);
    static Bridge bridge{};
    if (!bridge.size) {
        const GetTable get = vise_export("vise_core_get_ui_bridge");
        if (!get || !get(&bridge, sizeof(bridge)) || bridge.size < sizeof(bridge) || !bridge.draw) {
            over = true;
            return log("[yass] menu: this VISE cannot draw the title's lettering, using VISE's");
        }
    }
    const ViseTable* const table = vise_table();
    if (!table || !table->game_atlas) return;
    const speedo::gamefont::Atlas* atlas = nullptr;
    const char* reason = nullptr;
    const vise_status_t status = table->game_atlas(table->ctx, &atlas, &reason);
    if (status == VISE_OK && !atlas) return; // being made
    if (status == VISE_OK) {
        over = true;
        return log(speedo::gamefont::learn(*atlas, bridge.draw, bridge.ctx) ? "[yass] menu: got the title's lettering" : "[yass] menu: the title's lettering is not complete, using VISE's");
    }
    if (status == VISE_ERR_UNAVAILABLE) return;
    if (status != VISE_ERR_NOT_FOUND) over = true; // VISE itself tries again when the title has not opened the file yet
    if (!told) log(("[yass] menu: no title lettering " + std::string(over ? "" : "yet ") + "(" + (reason ? reason : "no reason given") + "), using VISE's").c_str());
    told = true;
}

// Asks the title a question without arguments. False if VISE does not know it.
struct Question {
    const char* name;
    uint64_t hash = 0;
    bool known = false; // whether the last answer is one
    bool ask()
    {
        known = false;
        if (!hash && g_host->resolve_native_name(g_host->ctx, view(name), &hash) != VISE_OK) hash = 0;
        vise_native_ctx_v1 call{};
        call.size = sizeof(call);
        known = hash && g_host->invoke_native(g_host->ctx, hash, &call) == VISE_OK && call.return_count;
        return known && (call.returns[0] & 0xFF);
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
    const bool out = phone_out();
    g_screen = (busy ? speedo::flag::BusyScreen : 0u) | (out ? speedo::flag::PhoneOut : 0u);

    static Question metric{"MISC::SHOULD_USE_METRIC_MEASUREMENTS"};
    static int metric_before = -1;
    const int in_metric = metric.ask();
    if (metric.known && metric_before != in_metric) {
        metric_before = in_metric;
        speedo::g_game_metric = in_metric != 0;
        log(in_metric ? "[yass] the title's units: metric" : "[yass] the title's units: imperial");
    }
}

// The entry in the title's pause menu. Both only pass it on to worker(). They are called on the title's thread; since VISE 0.9.8,
// which lists the entries of all mods under "VISE Plugins", on_entry on the thread that draws
int32_t VISE_CALL on_entry(void*, vise_handle_t entry)
{
    if (!g_paused) return 0; // the button was meant for another menu of the title
    if (g_host->set_pause_page_active(g_host->ctx, entry, 1) == VISE_OK) speedo::g_page_asked = true;
    return 1;
}

// While our page is open: the pause menu does nothing. The first few kinds of command go to the log, once each.
int32_t VISE_CALL on_command(void*, vise_handle_t, const vise_pause_command_v1* command)
{
    static uint64_t seen[12];
    for (uint64_t& one : seen) {
        if (!command || one == command->event_rva) break;
        if (one) continue;
        one = command->event_rva;
        char line[80];
        sprintf_s(line, "[yass] pause menu command held back: kind %u, event %llX", command->kind, static_cast<unsigned long long>(one));
        log(line);
        break;
    }
    return 1;
}

// VISE may not be ready for it at the start: then from the tick, every 5 s for a minute.
int g_entry_tries = 0;
double g_next_try = 0;
void add_entry()
{
    const double now = seconds();
    if (g_has_entry || g_entry_tries >= 12 || (g_entry_tries && now < g_next_try)) return;
    g_next_try = now + 5;
    ++g_entry_tries;
    vise_pause_entry_desc_v1 entry{};
    entry.size = sizeof(entry);
    entry.label = view("YASS");
    entry.on_select = on_entry;
    entry.on_command = on_command;
    const vise_status_t status = g_host->register_pause_entry(g_host->ctx, &entry, &g_entry);
    g_has_entry = status == VISE_OK;
    if (g_has_entry) log("[yass] pause menu entry ready");
    else if (g_entry_tries == 12) log(("[yass] no pause menu entry: " + std::string(vise_status_name(status)) + ". The menu still opens with End").c_str());
}

// While the menu is open the title ignores what the arrow keys, the D-pad and B / Circle would do: phone,
// radio, its own menus, melee, reload, cover. Driving and looking around stay on. VISE's own menus do it the same way.
void VISE_CALL on_tick(void*, double)
{
    g_vise_menu = vise_menu_open();
    add_entry();
    look_at_screen();
    look_for_font();
    if (!speedo::g_menu_open && !speedo::g_hold_back) return;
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
        // B / Circle
        joaat("INPUT_GAME_MENU_CANCEL"), joaat("INPUT_FRONTEND_CANCEL"), joaat("INPUT_CELLPHONE_CANCEL"), 0x22A3B800,
        joaat("INPUT_MELEE_ATTACK_LIGHT"), joaat("INPUT_MELEE_ATTACK_HEAVY"), 0xB2F377E8, joaat("INPUT_RELOAD"),
        joaat("INPUT_COVER"), joaat("INPUT_DUCK"), 0x06052D11, // the last: dive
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
    g_drawing = true;
    static int told = 0;
    const int state = speedo::gamefont::g_state;
    if (state != told) {
        told = state;
        log(state == 1 ? "[yass] menu: drawn in the title's lettering" : state == 2 ? "[yass] menu: VISE does not draw the title's lettering, using VISE's"
                       : "[yass] menu: the screen or HDR changed, using VISE's lettering until the title is started again");
    }
}

void stop()
{
    if (g_has_hud) g_host->unregister_hud(g_host->ctx, g_hud);
    if (g_has_tick) g_host->unregister_tick(g_host->ctx, g_tick);
    if (g_has_entry) g_host->unregister_pause_entry(g_host->ctx, g_entry);
    g_has_hud = g_has_tick = g_has_entry = false;
    g_entry_tries = 0;
    g_dial.release_pictures(); // VISE waits for on_hud() to return before it shuts a plugin down
    if (g_thread) {
        SetEvent(g_stop);
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
    }
    if (g_stop) CloseHandle(g_stop);
    g_thread = g_stop = nullptr;
    g_live = {};
    speedo::g_menu_open = speedo::g_page = speedo::g_page_asked = speedo::g_hold_back = false;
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
    info->version = view("5.1.4");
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
    speedo::g_vise_white = speedo::vise_white(speedo::vise_converts(GetModuleHandleW(L"vise_core.dll")));
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stop) g_thread = CreateThread(nullptr, 0, worker, nullptr, 0, nullptr);
    if (!g_thread) {
        stop();
        return VISE_ERR_INTERNAL;
    }
    g_has_hud = host->register_hud(host->ctx, on_hud, nullptr, &g_hud) == VISE_OK;
    g_has_tick = host->register_tick(host->ctx, on_tick, nullptr, &g_tick) == VISE_OK;
    add_entry();
    if (!g_has_hud || !g_has_tick)
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] VISE did not let it draw or ask the title: not everything will work"));
    log("[yass] plugin 5.1.4 started");
    return VISE_OK;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    stop();
}
