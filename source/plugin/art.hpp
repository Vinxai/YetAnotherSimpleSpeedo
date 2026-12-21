// The digits and symbols inside yass.asi: build\art.bin, made by source\artwork\MakeAssets.cs. Its layout is described there.
#pragma once
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <vector>

namespace speedo {

constexpr int kSizes = 6;

struct Sheet { int width, height, columns, rows; const uint8_t *data, *end; };
struct Spacing { float left, right, next; }; // of a digit, in units: where its ink starts and ends, how far the next digit is
struct Art {
    Spacing spacing[10];
    double scales[kSizes]; // pixels per unit
    Sheet symbols[kSizes], digits[kSizes];
};

// Puts the pixels of a sheet into cleared ones. Two bytes each: opacity and brightness, or 0 and a number of clear pixels.
inline void unpack(const Sheet& sheet, std::vector<uint8_t>& pixels)
{
    size_t at = 0;
    for (const uint8_t* p = sheet.data; p + 1 < sheet.end; p += 2) {
        if (!p[0]) {
            at += p[1] * size_t{4};
            continue;
        }
        if (at + 4 > pixels.size()) return;
        pixels[at] = pixels[at + 1] = pixels[at + 2] = p[1];
        pixels[at + 3] = p[0];
        at += 4;
    }
}

// Null if the plugin was built without the artwork
inline const Art* art()
{
    static Art found{};
    static const bool good = [] {
        HMODULE self = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<const wchar_t*>(&found), &self);
        const HRSRC place = FindResourceW(self, L"ART", MAKEINTRESOURCEW(10)); // 10 = raw data
        const HGLOBAL loaded = place ? LoadResource(self, place) : nullptr;
        const uint8_t* p = loaded ? static_cast<const uint8_t*>(LockResource(loaded)) : nullptr;
        if (!p) return false;
        const uint8_t* const end = p + SizeofResource(self, place);
        const auto take = [&](void* to, size_t size) {
            if (static_cast<size_t>(end - p) < size) return false;
            memcpy(to, p, size);
            p += size;
            return true;
        };
        if (!take(found.spacing, sizeof(found.spacing))) return false;
        for (int size = 0; size < kSizes; ++size) {
            int32_t tenths;
            if (!take(&tenths, sizeof(tenths))) return false;
            found.scales[size] = tenths / 10.;
            for (Sheet* sheet : {&found.symbols[size], &found.digits[size]}) {
                int32_t head[5]; // width, height, columns, rows, bytes that follow
                if (!take(head, sizeof(head)) || head[2] < 1 || head[3] < 1 || head[4] < 0 || end - p < head[4]) return false;
                *sheet = {head[0], head[1], head[2], head[3], p, p + head[4]};
                p += head[4];
            }
        }
        return true;
    }();
    return good ? &found : nullptr;
}

} // namespace speedo
