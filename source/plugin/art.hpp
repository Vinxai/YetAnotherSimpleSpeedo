// The digits and symbols inside the library: art.bin, made by source\artwork\MakeAssets.cs. Its layout is described there.
#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

extern "C" const uint8_t yass_art_begin[], yass_art_end[]; // art.S

namespace speedo {

constexpr int kSizes = 6;

struct Sheet { int width, height, columns, rows; const uint8_t *data, *end; };
struct Spacing { float left, right, next; }; // of a digit, in units: where its ink starts and ends, how far the next digit is
struct Art {
    Spacing spacing[10];
    double scales[kSizes]; // pixels per unit
    std::array<Sheet, kSizes> symbols, digits;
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
        const uint8_t* p = yass_art_begin;
        const uint8_t* const end = yass_art_end;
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
