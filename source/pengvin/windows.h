// The few Windows calls the mod uses, on Linux and PengVIn. Not a general replacement: only what is needed, behaving as the mod expects.
#pragma once
#include "pengvin_mod.h"
#include <cerrno>
#include <condition_variable>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <fstream>
#include <mutex>
#include <string>
#include <vector>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>

// The older one of two versions of it, so that systems with a glibc before 2.38 can load the library too
__asm__(".symver fmod,fmod@GLIBC_2.2.5");

namespace port {
inline const pengvin_host_api_t* host = nullptr; // set by the entry point, see mod_entry.hpp
inline pengvin_utf8_t utf8(const char* text) { return {reinterpret_cast<const uint8_t*>(text), strlen(text)}; }

// Reads this process's memory. A wrong address fails instead of crashing the title.
// Through PengVIn: process_vm_readv refuses the graphics driver's mappings, and the title's memory can be one.
inline bool read(uint64_t address, void* out, size_t size)
{
    if (host && host->memory.read) return host->memory.read(static_cast<uintptr_t>(address), static_cast<uint8_t*>(out), size);
    iovec to{out, size}, from{reinterpret_cast<void*>(address), size};
    return process_vm_readv(getpid(), &to, 1, &from, 1, 0) == static_cast<ssize_t>(size);
}
inline std::string trimmed(const std::string& s)
{
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

} // namespace port

using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using BOOL = int;
using LONGLONG = long long;
using ULONGLONG = unsigned long long;
using SIZE_T = size_t;
#define WINAPI
#define TRUE 1
#define FALSE 0

// ---- Time
union LARGE_INTEGER { LONGLONG QuadPart; };
inline void QueryPerformanceFrequency(LARGE_INTEGER* f) { f->QuadPart = 1000000000; }
inline void QueryPerformanceCounter(LARGE_INTEGER* c)
{
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = t.tv_sec * 1000000000ll + t.tv_nsec;
}
inline ULONGLONG GetTickCount64()
{
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<ULONGLONG>(now.QuadPart / 1000000);
}
struct SYSTEMTIME { WORD wYear, wMonth, wDay, wHour, wMinute, wSecond, wMilliseconds; };
inline void GetLocalTime(SYSTEMTIME* s)
{
    timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    tm l;
    localtime_r(&t.tv_sec, &l);
    *s = {WORD(l.tm_year + 1900), WORD(l.tm_mon + 1), WORD(l.tm_mday), WORD(l.tm_hour), WORD(l.tm_min), WORD(l.tm_sec), WORD(t.tv_nsec / 1000000)};
}

// ---- Locks, threads and events
struct SRWLOCK { pthread_rwlock_t lock; };
#define SRWLOCK_INIT {PTHREAD_RWLOCK_INITIALIZER}
inline void AcquireSRWLockExclusive(SRWLOCK* l) { pthread_rwlock_wrlock(&l->lock); }
inline void ReleaseSRWLockExclusive(SRWLOCK* l) { pthread_rwlock_unlock(&l->lock); }
inline void AcquireSRWLockShared(SRWLOCK* l) { pthread_rwlock_rdlock(&l->lock); }
inline void ReleaseSRWLockShared(SRWLOCK* l) { pthread_rwlock_unlock(&l->lock); }
inline DWORD GetCurrentThreadId() { return static_cast<DWORD>(syscall(SYS_gettid)); }

struct Waitable { // set once, for good: an event that stays set, or a thread that has ended
    std::mutex lock;
    std::condition_variable changed;
    bool set = false, thread = false;
    pthread_t id{};
    DWORD (*run)(void*) = nullptr;
    void* argument = nullptr;
    void signal()
    {
        std::lock_guard<std::mutex> hold(lock);
        set = true;
        changed.notify_all();
    }
};
using HANDLE = Waitable*;
constexpr DWORD WAIT_OBJECT_0 = 0, WAIT_TIMEOUT = 258, INFINITE = 0xFFFFFFFF;
inline HANDLE CreateEventW(void*, BOOL, BOOL, const wchar_t*) { return new Waitable; }
inline void SetEvent(HANDLE event) { event->signal(); }
inline HANDLE CreateThread(void*, size_t, DWORD (*run)(void*), void* argument, DWORD, DWORD*)
{
    HANDLE one = new Waitable;
    one->thread = true;
    one->run = run;
    one->argument = argument;
    const int failed = pthread_create(&one->id, nullptr, [](void* p) -> void* {
        auto* const self = static_cast<Waitable*>(p);
        self->run(self->argument);
        self->signal();
        return nullptr;
    }, one);
    if (!failed) return one;
    delete one;
    return nullptr;
}
inline DWORD WaitForSingleObject(HANDLE one, DWORD ms)
{
    std::unique_lock<std::mutex> hold(one->lock);
    if (ms == INFINITE) one->changed.wait(hold, [&] { return one->set; });
    else if (!one->changed.wait_for(hold, std::chrono::milliseconds(ms), [&] { return one->set; })) return WAIT_TIMEOUT;
    return WAIT_OBJECT_0;
}
inline void CloseHandle(HANDLE one) // of a thread: only after waiting for it
{
    if (one->thread) pthread_join(one->id, nullptr);
    delete one;
}
inline HANDLE GetCurrentProcess() { return nullptr; }

// ---- Memory
inline BOOL ReadProcessMemory(HANDLE, const void* address, void* out, SIZE_T size, SIZE_T* done)
{
    const bool good = port::read(reinterpret_cast<uint64_t>(address), out, size);
    *done = good ? size : 0;
    return good;
}
struct MEMORY_BASIC_INFORMATION { void *BaseAddress, *AllocationBase; SIZE_T RegionSize; DWORD State, Protect; };
constexpr DWORD MEM_COMMIT = 0x1000, PAGE_READWRITE = 4;
inline SIZE_T VirtualQueryEx(HANDLE, const void* address, MEMORY_BASIC_INFORMATION* out, SIZE_T)
{
    pengvin_memory_region_t r{};
    r.size = sizeof(r);
    if (!port::host || !port::host->regions.query || !port::host->regions.query(port::host->regions.ctx, reinterpret_cast<uintptr_t>(address), &r)) return 0;
    *out = {reinterpret_cast<void*>(r.base), reinterpret_cast<void*>(r.allocation_base), r.region_size, r.state, r.protect};
    return sizeof(*out);
}

// ---- Text
template <size_t N, class... A> int sprintf_s(char (&to)[N], const char* format, A... a) { return snprintf(to, N, format, a...); }
