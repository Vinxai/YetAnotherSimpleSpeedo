// YASS (Yet Another Simple Speedo), a VISE plugin for PengVIn. Three threads, all VISE's or its own:
//   worker()   its own, every 10 ms: reads the title and leaves what it found in g_live
//   on_tick()  VISE's script tick, the only place where the title's functions may be called
//   on_hud()   VISE's render thread, every drawn frame: draws the dial (dial.hpp)
// Nothing here hooks anything or writes title memory. Of the title's functions it only calls a few questions (screen, units).
#include <string>
#include "dial.hpp"
#include "placement.hpp"
#include "reader.hpp"
#include "mod_entry.hpp"
#include <dlfcn.h>
#include <exception>

PENGVIN_VISE_MOD("yass", speedo::add_settings)

namespace {

HANDLE g_thread = nullptr, g_stop = nullptr;
uint64_t g_base = 0;
const vise_host_api_v1* g_host = nullptr;
vise_handle_t g_tick{}, g_hud{};
bool g_has_tick = false, g_has_hud = false;
std::atomic<uint32_t> g_screen{0}; // from the script tick: flag::PhoneOut, flag::BusyScreen
SRWLOCK g_lock = SRWLOCK_INIT;     // for g_live
speedo::Telemetry g_live;
speedo::Dial g_dial;               // only on the render thread

vise_str_view_t view(const char* text) { return {text, strlen(text)}; }

void log(const char* text, vise_log_level_t level = VISE_LOG_INFO) { g_host->log(g_host->ctx, level, view(text)); }

// Everything VISE or the system calls goes through this: an exception that leaves the library ends the title.
// The first one of each place is logged. False if there was one.
template <class F> bool guarded(const char* where, F&& run)
{
    static std::atomic<bool> told{false};
    char line[200];
    try {
        run();
        return true;
    } catch (const std::exception& e) {
        snprintf(line, sizeof(line), "[yass] error in %s: %s", where, e.what());
    } catch (...) {
        snprintf(line, sizeof(line), "[yass] error in %s", where);
    }
    if (g_host && !told.exchange(true)) log(line, VISE_LOG_ERROR);
    return false;
}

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

// Until the title's code is what it should be. Says once if that takes long, and once if it works later. False = shut down
bool wait_for_title(speedo::Reader& reader)
{
    constexpr int kPatience = 10; // seconds
    int waited = 0;
    for (; !reader.bind(); ++waited) {
        if (waited == kPatience) {
            std::string line = "[yass] no dial yet, still trying. Not found in the title: ";
            log((line += reader.missing()).c_str(), VISE_LOG_WARN);
        }
        if (WaitForSingleObject(g_stop, 1000) != WAIT_TIMEOUT) return false;
    }
    if (waited > kPatience) {
        char line[80];
        sprintf_s(line, "[yass] found everything in the title after %d seconds", waited);
        log(line);
    }
    return true;
}

void work()
{
    speedo::Reader reader(GetCurrentProcess(), g_base);
    Lamp slip;
    Trip trip;
    ULONGLONG preview_until = 0;
    uint32_t vehicle = 0, popups_shown = 0;
    ULONGLONG next_check = 0;
    speedo::MapPlacement placement;
    std::string placement_told;
    if (!wait_for_title(reader)) return;
    while (WaitForSingleObject(g_stop, 10) == WAIT_TIMEOUT) {
        const speedo::Sample s = reader.sample();
        const ULONGLONG now = GetTickCount64();
        if (now >= next_check) { // it can change while playing
            next_check = now + 1000;
            const float width_before = reader.layout_width(), height_before = reader.layout_height();
            static bool layout_told = false;
            if (reader.read_layout() && (!layout_told || width_before != reader.layout_width() || height_before != reader.layout_height())) {
                layout_told = true;
                speedo::g_hud_scale = reader.hud_scale();
                speedo::g_hud_aspect = reader.layout_width() / reader.layout_height();
                speedo::g_wide_layout = reader.layout_width() / reader.layout_height() > 1.79f;
                char line[100];
                sprintf_s(line, "[yass] interface layout: %.0f x %.0f, HUD scale %.2f", reader.layout_width(), reader.layout_height(), reader.hud_scale());
                log(line);
            }
            speedo::g_map_at_edge = placement.at_edge();
            if (placement.note() != placement_told) {
                placement_told = placement.note();
                log(("[yass] HUD placement: " + placement_told).c_str(), placement.assumed() ? VISE_LOG_WARN : VISE_LOG_INFO);
            }
        }
        if (!s.paused && speedo::g_show_popup.exchange(false)) preview_until = now + 2000;
        if (s.handle != vehicle) {
            vehicle = s.handle;
            slip = Lamp{};
        }
        const bool riding = trip.update(reader, s.handle, now);
        const bool slip_lit = slip.update(s.wheelspin, now);
        const bool hud_hidden = reader.hud_hidden(now) || reader.cinematic();
        const uint32_t popups = s.popups_valid ? s.popups : 0;
        for (int type = 0; type < 32; ++type)
            if (popups & ~popups_shown & 1u << type) log(("[yass] popup, type " + std::to_string(type) + (type == 14 ? "" : " (ignored)")).c_str());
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
}

DWORD WINAPI worker(void*)
{
    if (guarded("the reading thread", [] { work(); })) return 0;
    AcquireSRWLockExclusive(&g_lock);
    g_live = {}; // no dial, rather than one that stands still
    ReleaseSRWLockExclusive(&g_lock);
    return 1;
}

// Something VISE knows but does not have in its plugin interface. This is the table it gives its own Luau plugin.
struct ViseTable { // only ever gets longer at its end
    uint32_t size, rest[3];
    void* ctx;
    void* before[39];
    vise_status_t(VISE_CALL* phone_is_open)(void* ctx, int32_t* open);
};
static_assert(offsetof(ViseTable, phone_is_open) == 336);

using GetTable = int(VISE_CALL*)(void* table, uint32_t size);
GetTable vise_export(const char* name)
{
    static void* const core = [] { // the library VISE's own functions are in
        Dl_info info{};
        return dladdr(reinterpret_cast<void*>(g_host->log), &info) && info.dli_fname ? dlopen(info.dli_fname, RTLD_NOW | RTLD_NOLOAD) : nullptr;
    }();
    return core ? reinterpret_cast<GetTable>(dlsym(core, name)) : nullptr;
}

// Null while it is not ready
const ViseTable* vise_table()
{
    static const GetTable get = vise_export("vise_core_get_gameui_api");
    static ViseTable table{};
    if (get && !table.size && (!get(&table, sizeof(table)) || table.size < sizeof(table))) table = {};
    return table.size ? &table : nullptr;
}

bool phone_out()
{
    const ViseTable* const table = vise_table();
    int32_t open = 0;
    return table && table->phone_is_open && table->phone_is_open(table->ctx, &open) == VISE_OK && open;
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

void VISE_CALL on_tick(void*, double)
{
    guarded("the script tick", [] { look_at_screen(); });
}

void draw_dial(const vise_draw_api_v1* draw)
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
}

void VISE_CALL on_hud(void*, const vise_draw_api_v1* draw)
{
    guarded("drawing", [draw] { draw_dial(draw); });
}

void stop()
{
    if (g_has_hud) g_host->unregister_hud(g_host->ctx, g_hud);
    if (g_has_tick) g_host->unregister_tick(g_host->ctx, g_tick);
    g_has_hud = g_has_tick = false;
    g_dial.forget_pictures(); // VISE waits for on_hud() to return before it shuts a plugin down
    if (g_thread) {
        SetEvent(g_stop);
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
    }
    if (g_stop) CloseHandle(g_stop);
    g_thread = g_stop = nullptr;
    g_live = {};
}

vise_status_t start(const vise_host_api_v1* host, vise_plugin_info_v1* info)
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
    info->version = view("5.1.4-pengvin.2");
    info->author = view("Vinxai");

    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (host->target_image(host->ctx, &image) != VISE_OK || image.coff_timestamp != 0x6AF783D4) {
        host->log(host->ctx, VISE_LOG_WARN, view("[yass] not title build 1.0.2.1: the speedo is off"));
        return VISE_ERR_UNAVAILABLE;
    }
    g_host = host;
    g_base = image.base_address;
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
    log("[yass] plugin 5.1.4-pengvin.2 started");
    return VISE_OK;
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    vise_status_t status = VISE_ERR_INTERNAL;
    if (!guarded("the start", [&] { status = start(host, info); })) {
        guarded("the start", [] { stop(); });
        return VISE_ERR_INTERNAL;
    }
    return status;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1*)
{
    guarded("the shutdown", [] { stop(); });
}
