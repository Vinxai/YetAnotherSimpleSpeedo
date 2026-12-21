// Reading the title's memory. Reads go through ReadProcessMemory: a wrong address fails instead of crashing the title.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <cstring>

namespace speedo {

class Memory {
public:
    Memory(HANDLE process, uint64_t base) : process_(process), base_(base) {}

    uint64_t base() const { return base_; }
    HANDLE process() const { return process_; }

    bool copy(uint64_t address, void* out, size_t size) const
    {
        SIZE_T done = 0;
        return address >= 0x10000 && address < 0x7FFFFFFF0000ull &&
               ReadProcessMemory(process_, reinterpret_cast<const void*>(address), out, size, &done) && done == size;
    }
    template <class T> bool get(uint64_t address, T& out) const { return copy(address, &out, sizeof(T)); }

    // Whether the title's code at `rva` is what it was when the offsets were read from it
    template <size_t N> bool code(uint32_t rva, const char (&bytes)[N]) const
    {
        char now[N - 1];
        return copy(base_ + rva, now, N - 1) && memcmp(now, bytes, N - 1) == 0;
    }

    // The address an instruction refers to: `offset` is where its 32-bit distance is, `length` where it ends
    uint64_t target(uint32_t rva, uint32_t offset, uint32_t length) const
    {
        int32_t distance;
        return get(base_ + rva + offset, distance) ? base_ + rva + length + static_cast<int64_t>(distance) : 0;
    }

private:
    HANDLE process_;
    uint64_t base_;
};

template <class T> T at(const uint8_t* bytes, size_t offset)
{
    T value;
    memcpy(&value, bytes + offset, sizeof(T));
    return value;
}

} // namespace speedo
