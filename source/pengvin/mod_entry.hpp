// Makes a VISE plugin a mod of PengVIn: hands vise_plugin_init and vise_plugin_shutdown to the VISE mod, which runs them.
#pragma once
#include <windows.h>
#include "vise.h"

extern "C" VISE_PLUGIN_EXPORT vise_status_t VISE_CALL vise_plugin_init(const vise_host_api_v1*, vise_plugin_info_v1*);
extern "C" VISE_PLUGIN_EXPORT void VISE_CALL vise_plugin_shutdown(const vise_host_api_v1*);

namespace port {
inline const char* mod_name = "";
inline uint64_t ready_handle = 0;

inline void hand_over()
{
    char json[256];
    snprintf(json, sizeof(json), "{\"name\":\"%s\",\"init\":\"0x%llx\",\"shutdown\":\"0x%llx\"}", mod_name,
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(&vise_plugin_init)),
             static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(&vise_plugin_shutdown)));
    host->events.emit(host->events.ctx, utf8("vise:register_plugin"), utf8(json), PENGVIN_EVENT_EXCLUDE_SELF);
}
inline void on_vise_ready(uintptr_t, pengvin_utf8_t, pengvin_utf8_t) { hand_over(); } // VISE takes each name once

inline bool start(const char* name, void (*add_settings)(), const pengvin_host_api_t* table, pengvin_mod_callbacks_t* callbacks)
{
    if (!table || !callbacks || table->abi_version != PENGVIN_MOD_ABI_VERSION || callbacks->size < sizeof(pengvin_mod_callbacks_t) ||
        table->size < offsetof(pengvin_host_api_t, code)) // regions and detours: mod interface 1.6
        return false;
    host = table;
    mod_name = name;
    add_settings();
    callbacks->shutdown = [](uintptr_t) {
        if (ready_handle) host->events.unsubscribe(host->events.ctx, ready_handle);
        ready_handle = 0;
    };
    ready_handle = host->events.subscribe(host->events.ctx, utf8("vise:ready"), on_vise_ready, 0);
    hand_over();
    host->log(host->ctx, PENGVIN_LOG_INFO, utf8("handed over to VISE; what the mod says is in VISE's log"));
    return true;
}
} // namespace port

#define PENGVIN_VISE_MOD(name, add_settings)                                                                              \
    extern "C" VISE_PLUGIN_EXPORT bool pengvin_mod_entry(const pengvin_host_api_t* host, pengvin_mod_callbacks_t* callbacks) \
    {                                                                                                                      \
        try {                                                                                                              \
            return port::start(name, add_settings, host, callbacks);                                                       \
        } catch (...) { /* PengVIn cannot take an exception */                                                             \
            return false;                                                                                                  \
        }                                                                                                                  \
    }
