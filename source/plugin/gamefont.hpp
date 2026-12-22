// The title's own lettering and button icons for the menu. VISE draws them into one picture (its "title atlas") from the player's title;
// nothing of the title is in this plugin. learn() runs on the title's thread, everything else on VISE's render thread.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "vise.h"

namespace speedo::gamefont {

// As VISE lays them out. The same from VISE 0.9.0 to 0.9.7
struct AtlasGlyph { uint32_t code; uint16_t x, y, w, h; int16_t offset, advance; };
struct AtlasFont { const char* face; uint32_t size; int32_t line, ascent, descent, pad, cap_top, cap; uint32_t glyph_count; const AtlasGlyph* glyphs; };
struct AtlasRect { const char* name; uint16_t x, y, w, h; };
struct Atlas {
    uint64_t key;
    uint32_t texture_hash, width, height, font_count;
    const AtlasFont* fonts;
    uint32_t shape_count;
    const AtlasRect* shapes;
    uint32_t icon_count;
    const AtlasRect* icons;
};
static_assert(sizeof(AtlasGlyph) == 16 && sizeof(AtlasFont) == 48 && sizeof(AtlasRect) == 16 && offsetof(Atlas, fonts) == 24 && offsetof(Atlas, icons) == 56);

using DrawPart = int(VISE_CALL*)(void* ctx, float x, float y, float w, float h, float u0, float v0, float u1, float v1, float r, float g, float b, float a);

enum Face { Plain, Bold, Condensed, FaceCount };

struct Sheet { // one face at one size
    float cap_top = 0, cap = 0; // of a capital, in pixels
    AtlasGlyph glyphs[128]{};   // by character; advance 0 = not there
    const AtlasGlyph& of(char c) const
    {
        const AtlasGlyph& found = glyphs[static_cast<unsigned char>(c) & 127];
        return found.advance ? found : glyphs['?'];
    }
};

struct Font {
    void* ctx = nullptr;
    DrawPart draw = nullptr;
    float width = 0, height = 0;
    Sheet sheets[FaceCount][2]; // the smaller size first
    AtlasRect b{}, dpad{};      // Xbox buttons; w 0 = not there

    const Sheet& sheet(Face face, float cap) const { return sheets[face][cap > sheets[face][0].cap * 1.05f]; }
    bool part(float x, float y, float w, float h, float px, float py, float pw, float ph, float r, float g, float b_, float a) const
    {
        return draw(ctx, x, y, w, h, px / width, py / height, (px + pw) / width, (py + ph) / height, r, g, b_, a) != 0;
    }
};

inline Font g_font;
inline std::atomic<bool> g_ready{false};

// Takes over what is needed of VISE's atlas. False: something is missing, so the menu keeps VISE's lettering
inline bool learn(const Atlas& atlas, DrawPart draw, void* ctx)
{
    if (g_ready) return true;
    if (!draw || !atlas.width || !atlas.height || !atlas.fonts) return false;
    const auto inside = [&](const auto& r) { return r.w && r.h && uint32_t{r.x} + r.w <= atlas.width && uint32_t{r.y} + r.h <= atlas.height; };
    static Font font;
    font = {};
    font.ctx = ctx;
    font.draw = draw;
    font.width = static_cast<float>(atlas.width);
    font.height = static_cast<float>(atlas.height);
    static const char* const names[FaceCount] = {"plain", "bold", "condensed"};
    for (int face = 0; face < FaceCount; ++face) {
        const AtlasFont *least = nullptr, *most = nullptr;
        for (uint32_t i = 0; i < atlas.font_count; ++i) {
            const AtlasFont& one = atlas.fonts[i];
            if (!one.face || strcmp(one.face, names[face]) || !one.glyphs || one.cap < 1) continue;
            if (!least || one.cap < least->cap) least = &one;
            if (!most || one.cap > most->cap) most = &one;
        }
        if (!least) return false;
        const AtlasFont* const both[2] = {least, most};
        for (int size = 0; size < 2; ++size) {
            Sheet& sheet = font.sheets[face][size];
            sheet.cap_top = static_cast<float>(both[size]->cap_top);
            sheet.cap = static_cast<float>(both[size]->cap);
            for (uint32_t i = 0; i < both[size]->glyph_count; ++i) {
                const AtlasGlyph& glyph = both[size]->glyphs[i];
                if (glyph.code < 128 && glyph.advance > 0 && inside(glyph)) sheet.glyphs[glyph.code] = glyph;
            }
            for (const char* c = "?AZaz09"; *c; ++c)
                if (!sheet.glyphs[static_cast<int>(*c)].advance) return false;
        }
    }
    for (uint32_t i = 0; atlas.icons && i < atlas.icon_count; ++i) {
        const AtlasRect& icon = atlas.icons[i];
        if (!icon.name || !inside(icon)) continue;
        if (!strcmp(icon.name, "btn_b")) font.b = icon;
        if (!strcmp(icon.name, "btn_dpad")) font.dpad = icon;
    }
    g_font = font;
    g_ready = true;
    return true;
}

// The font if its picture can be drawn in this frame, else null: an invisible letter is the test
// VISE keeps no copy of the picture once it is in use. If the title's picture output is made anew after that, drawing with it could crash
// inside VISE. `screen` is what is known of the output (size, HDR): once it is not as at the first use, the font is not touched again.
inline std::atomic<int> g_state{0}; // for the log: 1 drawn, 2 VISE did not draw it, 3 given up because the output changed
inline const Font* usable(uint64_t screen)
{
    static uint64_t first = 0;
    if (!g_ready || g_state == 3) return nullptr;
    if (g_state == 1 && screen != first) {
        g_state = 3;
        return nullptr;
    }
    const AtlasGlyph& h = g_font.sheets[Plain][0].of('A');
    if (!g_font.part(0, 0, 1, 1, h.x, h.y, h.w, h.h, 1, 1, 1, 0)) {
        if (!g_state) g_state = 2;
        return nullptr;
    }
    if (g_state != 1) first = screen;
    g_state = 1;
    return &g_font;
}

} // namespace speedo::gamefont
