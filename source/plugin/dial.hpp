// The dial: where it goes and how it is drawn. Runs on VISE's render thread, once per drawn frame.
// Lengths are in units from the middle of the dial, times the scale (pixels per unit).
#pragma once
#include <array>
#include <cstdint>
#include <cstdio>
#include <tuple>
#include <utility>
#include <vector>
#include "art.hpp"
#include "menu.hpp"

namespace speedo {

namespace flag {
enum : uint32_t {
    Vehicle = 1, Revs = 2, Paused = 4, PopupsKnown = 8, SlipLit = 16, EngineWarn = 32, Left = 64, Right = 128, PopupPreview = 256,
    LowBeam = 512, HighBeam = 1024, EngineBad = 2048, NitrousOn = 4096, Electric = 8192, HudHidden = 16384,
    CardShown = 32768, PhoneInView = 65536, PanelShown = 131072, ActivityShown = 262144,
    Boat = 524288, Aircraft = 1048576, Anchored = 2097152,
    HasLandingGear = 4194304, LandingGearDown = 8388608, LandingGearMoving = 16777216, LandingGearBroken = 33554432,
    HasUnderglow = 67108864, Underglow = 134217728,
    PhoneOut = 268435456,  // also during a call, held to the ear
    BusyScreen = 536870912 // a loading screen, a cutscene or a black screen
};
}

// What the worker thread found out, see speedo.cpp
struct Telemetry {
    bool ready = false;     // the title's data was found
    uint32_t flags = 0;
    uint32_t vehicle = 0;
    float speed = 0;        // metres per second
    float revs = 0;         // fraction of the redline
    uint32_t popups = 0;    // one bit per HUD message type
    float fuel = -1;        // share of the tank, -1 unknown
    float nitrous = -1;     // share of the bottle, -1 = none fitted
    int32_t gear = -1;      // -1 unknown, 0 reverse
    float cards = 0;        // screen height taken by the cards at the bottom right, 0 = not known
    float prompts = 0;      // left edge of the button prompts or a panel, share of the 16:9 HUD width, 0 = none
    float activity = 0;     // left edge of the display of a race, the same way
};

class Dial {
public:
    // `now` in seconds. Returns whether the dial is on screen.
    bool draw(const vise_draw_api_v1* api, const Telemetry& live, double now);

    // Gives the pictures back to VISE, which does not do it by itself when it reloads a plugin, and has only 16 for all of them.
    // For the shutdown, when draw() is not called any more.
    void release_pictures()
    {
        for (Canvas* canvas : pictures()) release(*canvas);
        built_for_ = {-1., false, false, 0.};
        built_ = 0;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kShiftAt = .94;      // the white mark on the rev bar; from here on the bar and the gear are red
    static constexpr double kFlashHz = 3;        // how often the red bar flashes
    static constexpr double kIndicatorHz = 1.5;  // the title only says "signalling", so the flashing is done here
    // The dial rises to just above the title's cards, as high as they really reach. These two are for when that is not
    // known (or for the menu preview): a fixed share of the screen height, and how long to wait.
    static constexpr double kPopupStrip = .18, kCardWait = .3;
    static constexpr double kColumn = 2912. / 3840; // the left edge of the cards' column, share of the HUD width
    static constexpr double kCardGone = .03;     // more than `cards` is while there is none (0.026)
    static constexpr double kPopupHold = .6;     // seconds to wait after a popup ends before moving back
    static constexpr double kCardHold = .15;     // the same once the card itself was seen to disappear
    // The HUD message types that count as a popup in the dial's corner: only 14, a phone card. Left out: 11 = short notices
    // such as "Crime reported" and 12 = picture cards, which stay clear of the dial. Each popup's type goes to vise.log.
    static constexpr uint32_t kPopupTypes = 1u << 14;
    static constexpr double kPromptGap = 70;     // from the middle of the dial to the button prompts it moves left for
    static constexpr double kRaceGap = .85;      // beside the display of a race, from the side bars, in margins of the HUD
    static constexpr double kHalf = 65;          // from the middle to the outside of the side bars
    static constexpr double kBottom = 65;        // from the middle down to just below the lowest symbols: stays clear of the cards
    static constexpr double kFade = .08;         // getting in or out, and hiding for the phone: about 0.25 s in all
    static constexpr double kFuelLow = .25;      // yellow; the title's own light comes on at about this level
    static constexpr double kFuelEmpty = .15;    // red

    static double radians(double degrees) { return degrees * kPi / 180; }
    static double degrees(double radians) { return radians * 180 / kPi; }
    static double clamp(double value, double low, double high) { return std::min(std::max(value, low), high); }

    // -----------------------------------------------------------------------------------------
    // Colour, as bright as the title's own HUD. How it gets into the final frame: colour.hpp

    struct Colour { double r, g, b; }; // 0 to 255
    static constexpr Colour kWhite{251, 251, 255}, kUnitGrey{180, 180, 192}, kGrey{128, 128, 139}; // the last one: a lamp that is off
    static constexpr Colour kTrack{56, 56, 79};          // Rounded: the empty part of a bar, the ground of the title's signs
    static constexpr double kTrackAlpha = .85;
    static constexpr Colour kSquareTrack{204, 204, 210}; // Square: the empty part of a bar
    static constexpr Colour kDark{26, 26, 38};           // the disc, the plates and the outline of Square
    static constexpr Colour kBarBlue{115, 207, 232}, kYellow{255, 201, 77}, kRed{255, 91, 91}, kGreen{95, 220, 138}, kBlue{127, 180, 255};

    static Colour mixed(const Colour& from, const Colour& to, double share)
    {
        return {from.r + (to.r - from.r) * share, from.g + (to.g - from.g) * share, from.b + (to.b - from.b) * share};
    }

    Colour in_frame(const Colour& c) const // 0 to 1, for the final frame
    {
        const Rgb out = frame_.colour({c.r / 255, c.g / 255, c.b / 255});
        return {out.r, out.g, out.b};
    }

    // -----------------------------------------------------------------------------------------
    // Pictures: their pixels, of which VISE has a copy on the graphics card

    struct Canvas {
        uint32_t id = 0;
        int width = 0, height = 0;
        std::vector<uint8_t> pixels; // red, green, blue, opacity
    };

    static uint8_t to_byte(double share) { return static_cast<uint8_t>(share * 255 + .5); }

    void create(Canvas& canvas, int width, int height) const // white and clear
    {
        canvas.width = width;
        canvas.height = height;
        canvas.pixels.assign(static_cast<size_t>(width) * height * 4, 255);
        for (size_t i = 3; i < canvas.pixels.size(); i += 4) canvas.pixels[i] = 0;
        canvas.id = api_->create_canvas(api_->ctx, width, height);
    }

    void upload(const Canvas& canvas) const
    {
        if (canvas.id) api_->update_canvas(api_->ctx, canvas.id, canvas.pixels.data(), canvas.pixels.size(), canvas.width * 4);
    }

    void release(Canvas& canvas) const
    {
        if (canvas.id) destroy_(destroy_ctx_, canvas.id);
        canvas = {};
    }

    void show(const Canvas& canvas, double x, double y, const Colour& tint, double alpha) const // tint: from in_frame()
    {
        if (canvas.id)
            api_->draw_canvas(api_->ctx, canvas.id, static_cast<float>(x), static_cast<float>(y), static_cast<float>(canvas.width),
                              static_cast<float>(canvas.height), static_cast<float>(tint.r), static_cast<float>(tint.g),
                              static_cast<float>(tint.b), static_cast<float>(alpha));
    }

    // -----------------------------------------------------------------------------------------
    // Bars: pieces of a ring with round or straight ends, one for the revs and one on each side. The coloured part is a
    // white picture that is tinted when drawn, and only the pixels where its end moved are computed again.

    struct Shape { double radius, width; int start, span; }; // units, and degrees clockwise from the right
    static constexpr Shape kRev{51, 5.4, 135, 270};
    static constexpr Shape kSide{62, 3.9, 145, 70}; // the left one; the right one is its mirror image
    // Square: like the title's compass, a thin see-through dark outline around every bar, and a see-through light ground in it.
    static constexpr double kOutline = .85;
    // Rounded: like around the title's map, a thin, half see-through light line, with a little of the dark ground
    // between it and the bar. At 1.0x on a 1440p screen the line is as wide as the map's.
    static constexpr double kGap = .55, kLine = .8, kLineAlpha = .5;
    static constexpr double kDialSize = 124;                                   // picture of the dial and the rev bar
    static constexpr double kSideLeft = 66, kSideWidth = 24, kSideHeight = 76; // picture: from 66 units left of the middle

    struct Pixel { uint32_t at; double angle, distance, cover; };
    struct Bar {
        Canvas canvas;
        const Shape* shape = nullptr;
        std::vector<std::vector<Pixel>> pixels; // [degree + 10]
        double level = -1;                      // degrees filled
    };

    // Calls visit(offset of the pixel, dx, dy) for the pixels of a ring around (ox, oy)
    template <typename Visit>
    static void each_pixel(const Canvas& canvas, double ox, double oy, double from, double to, bool mirror, Visit visit)
    {
        for (int y = 0; y < canvas.height; ++y)
            for (int x = 0; x < canvas.width; ++x) {
                const double dx = x + .5 - ox, dy = y + .5 - oy, square = dx * dx + dy * dy;
                if (square >= from * from && square <= to * to) visit(static_cast<uint32_t>(y * canvas.width + (mirror ? canvas.width - 1 - x : x)) * 4, dx, dy);
            }
    }

    // How far a point is outside the round end of a bar, whose middle is `past` degrees away; in pixels, negative inside
    static double from_end(double past, double distance, double radius, double half)
    {
        return std::sqrt(distance * distance + radius * radius - 2 * distance * radius * std::cos(radians(past))) - half;
    }

    // How far a pixel is outside a bar, in pixels; negative inside
    double outside(const Shape& shape, double angle, double distance) const
    {
        const double radius = shape.radius * scale_, half = shape.width * scale_ / 2, side = std::abs(distance - radius) - half;
        if (square_)
            return std::max({side, angle <= 90 ? -distance * std::sin(radians(angle)) : side,
                             angle >= shape.span - 90 ? -distance * std::sin(radians(shape.span - angle)) : side});
        const double first = degrees(half / radius), past = std::max(first - angle, angle - (shape.span - first));
        return past <= 0 ? side : from_end(past, distance, radius, half);
    }

    // Degrees from the start of the bar, -45 to 315
    static double angle_in(const Shape& shape, double dx, double dy)
    {
        double angle = std::fmod(degrees(std::atan2(dy, dx)) - shape.start, 360);
        if (angle < 0) angle += 360;
        return angle >= 315 ? angle - 360 : angle;
    }

    // (ox, oy) is the middle of the dial inside the picture. `mirror` flips the picture left to right.
    void make_bar(Bar& bar, const Shape& shape, int width, int height, double ox, double oy, bool mirror) const
    {
        create(bar.canvas, width, height);
        bar.shape = &shape;
        bar.level = -1;
        bar.pixels.assign(shape.span + 21, {});
        const double radius = shape.radius * scale_, reach = shape.width * scale_ / 2 + 1;
        each_pixel(bar.canvas, ox, oy, radius - reach, radius + reach, mirror, [&](uint32_t at, double dx, double dy) {
            const double angle = angle_in(shape, dx, dy), distance = std::sqrt(dx * dx + dy * dy);
            const int place = static_cast<int>(std::floor(angle)) + 10;
            if (place < 0 || place >= static_cast<int>(bar.pixels.size())) return;
            const double cover = clamp(.5 - outside(shape, angle, distance), 0, 1);
            if (cover > 0) bar.pixels[place].push_back({at + 3, angle, distance, cover});
        });
    }

    void fill_bar(Bar& bar, double level) const // up to `level` degrees
    {
        // A tenth of a degree is about a tenth of a pixel here: skip uploads nobody can see
        if (bar.level >= 0 && std::abs(level - bar.level) < .1) return;
        const double radius = bar.shape->radius * scale_, half = bar.shape->width * scale_ / 2;
        const double cap = square_ ? 0 : degrees(half / radius); // from the end of the bar to the middle of its round end
        int first = 0, last = static_cast<int>(bar.pixels.size()) - 1;
        if (bar.level >= 0) {
            first = std::max(first, static_cast<int>(std::floor(std::min(bar.level, level) - cap)) + 8);
            last = std::min(last, static_cast<int>(std::ceil(std::max(bar.level, level))) + 12);
        }
        for (int place = first; place <= last; ++place)
            for (const Pixel& pixel : bar.pixels[place]) {
                const double past = pixel.angle - level + cap; // degrees beyond the end, or the middle of a round end
                double cover = pixel.cover;
                if (past > cap + 3) cover = 0;
                else if (square_ && past > -3) cover = std::min(cover, clamp(.5 - pixel.distance * radians(past), 0, 1));
                else if (!square_ && past > 0) cover = std::min(cover, clamp(.5 - from_end(past, pixel.distance, radius, half), 0, 1));
                bar.canvas.pixels[pixel.at] = to_byte(cover);
            }
        bar.level = level;
        upload(bar.canvas);
    }

    void draw_bar(Bar& bar, double x, double y, double level, const Colour& colour, double alpha) const
    {
        if (level <= .2) return;
        fill_bar(bar, level);
        show(bar.canvas, x, y, in_frame(colour), alpha);
    }

    // The empty bar with its outline. With `disc` (a radius in units) also the see-through
    // dark disc inside it, a little lighter towards its edge.
    void make_track(Canvas& canvas, const Shape& shape, int width, int height, double ox, double oy, bool mirror, double disc = 0) const
    {
        create(canvas, width, height);
        const double border = (square_ ? kOutline : kGap + kLine) * scale_;
        const double radius = shape.radius * scale_, reach = shape.width * scale_ / 2 + border + 1;
        const double disc_radius = disc * scale_;
        // How strong Square's outline and ground are. See-through things blend differently in HDR; these two look the same.
        const double line_share = hdr_ ? .2 : .3, ground_share = hdr_ ? .35 : .3;
        // Many pixels are the same: the last answer is kept, and the disc's for every opacity
        const auto over_game = [this](const Colour& c, double a) { return frame_.over_game({c.r / 255, c.g / 255, c.b / 255}, a); };
        std::vector<Rgba> disc_colours(1025);
        for (int i = 0; i <= 1024; ++i) disc_colours[i] = over_game(kDark, i / 1024.);
        Colour last{-1, -1, -1};
        double last_a = -1;
        Rgba last_out{};
        each_pixel(canvas, ox, oy, disc > 0 ? 0 : radius - reach, radius + reach, mirror, [&](uint32_t at, double dx, double dy) {
            const double distance = std::sqrt(dx * dx + dy * dy);
            Colour colour = kDark;
            bool plain = true; // only the disc
            double a = 0;
            if (disc > 0 && distance < disc_radius + 1) {
                const double edge = 1 - distance / disc_radius;
                a = (edge < .3 ? .6 + .6 * std::max(0., edge) : .78 + (edge - .3) * .03) * clamp(disc_radius - distance + .5, 0, 1);
            }
            if (distance > radius - reach) {
                const double out = outside(shape, angle_in(shape, dx, dy), distance), cover = clamp(.5 - out + border, 0, 1);
                if (cover > 0 && square_) {
                    const double inner = clamp(.5 - out, 0, 1), ground = inner * ground_share, line = (cover - inner) * line_share;
                    a = a * (1 - ground - line) + ground + line;
                    colour = mixed(kDark, kSquareTrack, ground / a);
                    plain = false;
                } else if (cover > 0) { // the ground over the disc, then the line over both
                    const double ground = cover * kTrackAlpha, line = cover * (1 - clamp(.5 - out + kGap * scale_, 0, 1)) * kLineAlpha;
                    const double under = a * (1 - ground) * (1 - line), middle = ground * (1 - line);
                    a = under + middle + line;
                    colour = {(kDark.r * under + kTrack.r * middle + kWhite.r * line) / a,
                              (kDark.g * under + kTrack.g * middle + kWhite.g * line) / a,
                              (kDark.b * under + kTrack.b * middle + kWhite.b * line) / a};
                    plain = false;
                }
            }
            if (a <= 0) return;
            if (!plain && (a != last_a || colour.r != last.r || colour.g != last.g || colour.b != last.b)) {
                last = colour;
                last_a = a;
                last_out = over_game(colour, a);
            }
            const Rgba& out = plain ? disc_colours[static_cast<size_t>(std::min(a, 1.) * 1024 + .5)] : last_out;
            uint8_t* const pixel = &canvas.pixels[at];
            pixel[0] = to_byte(out.colour.r);
            pixel[1] = to_byte(out.colour.g);
            pixel[2] = to_byte(out.colour.b);
            pixel[3] = to_byte(plain && !frame_.converted() ? a : out.alpha);
        });
        upload(canvas);
    }

    // -----------------------------------------------------------------------------------------
    // Symbols and digits: cells of two sheets, listed in source\artwork\MakeAssets.cs

    enum Symbol {
        LampLeft, LampRight, LampSlip, LampEngine, LampLow, LampHigh, Gears, // reverse, then 1 to 10
        FuelPump = 17, NitrousArrows, Battery, Plate, PlateOff, PlateLine, UnitMph, UnitKph, SquareOff, SquareInside,
        LampAnchor, LampLandingGear, LampUnderglow, UnitKts, ShiftMark // the last one is made here, not in the artwork
    };

    // The middle of the shift mark, for a dial with its middle at (mx, my)
    std::pair<double, double> mark_place(double mx, double my) const
    {
        const double angle = radians(kRev.start + kRev.span * kShiftAt);
        return {mx + kRev.radius * scale_ * std::cos(angle), my + kRev.radius * scale_ * std::sin(angle)};
    }

    // The shift mark: white, across the rev bar, in Square with a dark outline and in Rounded with round ends. It is a picture
    // because a slanted line drawn by VISE has jagged edges on PengVIn.
    void make_mark(Canvas& canvas, const Sheet& sheet) const
    {
        const int w = sheet.width / sheet.columns, h = sheet.height / sheet.rows;
        const int left = ShiftMark % sheet.columns * w, top = ShiftMark / sheet.columns * h;
        // draw_cell() puts cells on whole pixels. What that leaves over is the same everywhere, and is made up for here
        const double half = std::ceil(kDialSize * scale_) / 2;
        const auto [px, py] = mark_place(half, half);
        const double ox = px - std::round(px - w / 2.), oy = py - std::round(py - h / 2.);
        const double angle = radians(kRev.start + kRev.span * kShiftAt), cx = std::cos(angle), cy = std::sin(angle);
        const auto cover = [&](double along, double across, double length, double thick) { // of a rectangle, sizes in units
            return clamp(.5 + length * scale_ / 2 - std::abs(along), 0, 1) * clamp(.5 + thick * scale_ / 2 - std::abs(across), 0, 1);
        };
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const double dx = x + .5 - ox, dy = y + .5 - oy, along = dx * cx + dy * cy, across = dy * cx - dx * cy;
                double white, all;
                if (square_) {
                    white = cover(along, across, 7.4, 2.1);
                    all = std::max(white, cover(along, across, 9.1, 3.8));
                } else {
                    const double past = std::max(0., std::abs(along) - 3.1 * scale_);
                    white = all = clamp(.5 + 1.1 * scale_ - std::sqrt(past * past + across * across), 0, 1);
                }
                uint8_t* const pixel = &canvas.pixels[(static_cast<size_t>(top + y) * sheet.width + left + x) * 4];
                pixel[3] = to_byte(all);
                if (all <= 0) continue;
                const double share = white / all;
                pixel[0] = to_byte((kDark.r * (1 - share) / 255) + share);
                pixel[1] = to_byte((kDark.g * (1 - share) / 255) + share);
                pixel[2] = to_byte((kDark.b * (1 - share) / 255) + share);
            }
    }

    // The artwork is there in six sizes. For any other, the next larger one is made smaller, cell by cell.
    // `made` becomes the sheet as it is in the picture.
    void make_sheet(Canvas& canvas, const std::array<Sheet, kSizes>& sizes, Sheet& made) const
    {
        int size = 0;
        while (size < kSizes - 1 && art_->scales[size] < scale_ - .001) ++size;
        made = sizes[size];
        const double ratio = scale_ / art_->scales[size];
        if (std::abs(ratio - 1) < .001) {
            create(canvas, made.width, made.height);
            unpack(made, canvas.pixels);
        } else {
            std::vector<uint8_t> from(static_cast<size_t>(made.width) * made.height * 4);
            unpack(made, from);
            const int stride = made.width, w = made.width / made.columns, h = made.height / made.rows;
            const int to_w = static_cast<int>(std::ceil(w * ratio)), to_h = static_cast<int>(std::ceil(h * ratio));
            made.width = to_w * made.columns;
            made.height = to_h * made.rows;
            create(canvas, made.width, made.height);
            const double half = std::max(.5, .5 / ratio); // of the square that becomes one pixel
            for (int y = 0; y < made.height; ++y)
                for (int x = 0; x < made.width; ++x) {
                    const double mx = (x % to_w + .5 - to_w / 2.) / ratio + w / 2., my = (y % to_h + .5 - to_h / 2.) / ratio + h / 2.;
                    double opacity = 0, light = 0;
                    for (int v = std::max(0, static_cast<int>(std::floor(my - half))); v < std::min<double>(h, my + half); ++v)
                        for (int u = std::max(0, static_cast<int>(std::floor(mx - half))); u < std::min<double>(w, mx + half); ++u) {
                            const double part = (std::min(u + 1., mx + half) - std::max<double>(u, mx - half)) * (std::min(v + 1., my + half) - std::max<double>(v, my - half));
                            const uint8_t* const p = &from[(static_cast<size_t>(y / to_h * h + v) * stride + x / to_w * w + u) * 4];
                            opacity += part * p[3];
                            light += part * p[3] * p[0];
                        }
                    if (opacity <= 0) continue;
                    uint8_t* const pixel = &canvas.pixels[(static_cast<size_t>(y) * made.width + x) * 4];
                    pixel[0] = pixel[1] = pixel[2] = static_cast<uint8_t>(light / opacity + .5);
                    pixel[3] = static_cast<uint8_t>(opacity / (4 * half * half) + .5);
                }
        }
        const Sheet& sheet = made;
        if (&canvas == &symbols_) make_mark(canvas, sheet);
        // The plates of lamps that are off are the only see-through symbols on the title's picture, always in kDark
        if (&canvas == &symbols_ && frame_.converted()) {
            uint8_t opacity[256];
            for (int i = 0; i < 256; ++i) opacity[i] = to_byte(frame_.over_game({kDark.r / 255, kDark.g / 255, kDark.b / 255}, i / 255.).alpha);
            const int width = sheet.width / sheet.columns, height = sheet.height / sheet.rows;
            for (const int cell : {PlateOff, SquareOff})
                for (int y = cell / sheet.columns * height; y < (cell / sheet.columns + 1) * height; ++y)
                    for (int x = cell % sheet.columns * width; x < (cell % sheet.columns + 1) * width; ++x) {
                        uint8_t& a = canvas.pixels[(static_cast<size_t>(y) * sheet.width + x) * 4 + 3];
                        a = opacity[a];
                    }
        }
        upload(canvas);
    }

    // Draws one cell of a sheet with its middle at (cx, cy)
    void draw_cell(const Canvas& canvas, const Sheet& sheet, int cell, double cx, double cy, const Colour& colour) const
    {
        const int w = sheet.width / sheet.columns, h = sheet.height / sheet.rows;
        const double x = std::round(cx - w / 2.), y = std::round(cy - h / 2.);
        api_->push_clip_rect(api_->ctx, static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h));
        show(canvas, x - cell % sheet.columns * w, y - cell / sheet.columns * h, in_frame(colour), fade_);
        api_->pop_clip_rect(api_->ctx);
    }

    void draw_symbol(int symbol, double cx, double cy, const Colour& colour) const
    {
        draw_cell(symbols_, symbol_sheet_, symbol, cx, cy, colour);
    }

    // A whole number, 0 to 999, with the middle of its ink at (cx, cy)
    void draw_number(int number, double cx, double cy) const
    {
        char text[16];
        const int count = sprintf_s(text, "%d", number);
        const auto space = [&](int i) -> const Spacing& { return art_->spacing[text[i] - '0']; };
        double pen = 0, last = 0;
        for (int i = 0; i < count; ++i) {
            last = pen + space(i).right;
            pen += space(i).next;
        }
        pen = -(space(0).left + last) / 2;
        for (int i = 0; i < count; ++i) {
            draw_cell(digits_, digit_sheet_, text[i] - '0', cx + (pen + (space(i).left + space(i).right) / 2) * scale_, cy, kWhite);
            pen += space(i).next;
        }
    }

    enum class Look { Off, On, Full }; // grey on a see-through plate, coloured, or the plate itself is coloured

    // A symbol on its round plate, `reach` units from the middle of the dial at `angle` degrees clockwise from the right
    void draw_plate(int symbol, double mx, double my, double reach, double angle, Look look, const Colour& colour) const
    {
        const double cx = std::round(mx + reach * scale_ * std::cos(radians(angle)));
        const double cy = std::round(my + reach * scale_ * std::sin(radians(angle)));
        if (square_) {
            draw_symbol(look == Look::Off ? SquareOff : Plate, cx, cy, kDark);
            if (look == Look::Full) draw_symbol(SquareInside, cx, cy, colour);
        } else {
            draw_symbol(look == Look::Off ? PlateOff : Plate, cx, cy, look == Look::Full ? colour : kDark);
            draw_symbol(PlateLine, cx, cy, kWhite);
        }
        draw_symbol(symbol, cx, cy, look == Look::Off ? kGrey : look == Look::Full ? kDark : colour);
    }

    // Lamps in an arc above the dial: left arrow, headlights, slip, engine, right arrow. Lamps switched off in the menu leave no gap.
    void draw_lamps(double now, uint32_t flags, double mx, double my) const
    {
        const auto on = [flags](uint32_t bit) { return (flags & bit) != 0; };
        const auto lamp = [&](int symbol, double place, const Colour* colour) {
            draw_plate(symbol, mx, my, 67, 270 + place * 15.5, colour ? Look::On : Look::Off, colour ? *colour : kGrey);
        };
        const bool on_boat = on(flag::Boat), on_road = !on(flag::Boat | flag::Aircraft);
        if (g_options[Indicators].value && on_road) {
            const bool flash = std::fmod(now * kIndicatorHz, 1) < .5;
            lamp(LampLeft, -2, flash && on(flag::Left) ? &kGreen : nullptr);
            lamp(LampRight, 2, flash && on(flag::Right) ? &kGreen : nullptr);
        }
        // The others are centred at the top. The second one is what the kind of vehicle needs: wheel slip, anchor or landing gear.
        const bool first = g_options[Headlights].value && (!on_boat || on(flag::HasUnderglow));
        const bool second = on_road ? g_options[Slip].value != 0 : g_options[Special].value && (on_boat || on(flag::HasLandingGear));
        const bool third = g_options[Engine].value != 0;
        double place = (1 - first - second - third) / 2.;
        if (first) {
            if (on_boat) lamp(LampUnderglow, place, on(flag::Underglow) ? &kGreen : nullptr);
            else if (on(flag::HighBeam)) lamp(LampHigh, place, &kBlue);
            else lamp(LampLow, place, on(flag::LowBeam) ? &kGreen : nullptr);
            place += 1;
        }
        if (second) {
            if (on_road) lamp(LampSlip, place, on(flag::SlipLit) ? &kYellow : nullptr);
            else if (on_boat) lamp(LampAnchor, place, on(flag::Anchored) ? &kYellow : nullptr);
            else lamp(LampLandingGear, place, on(flag::LandingGearBroken) ? &kRed : on(flag::LandingGearMoving) ? &kYellow : on(flag::LandingGearDown) ? &kGreen : nullptr);
            place += 1;
        }
        if (third) lamp(LampEngine, place, on(flag::EngineBad) ? &kRed : on(flag::EngineWarn) ? &kYellow : nullptr);
    }

    // The bars at the sides, with their symbol below. `side` is -1 for the left one, 1 for the right one.
    void draw_side(int side, const Canvas& track, Bar& bar, double level, int symbol, const Colour& colour, bool active, double mx, double my) const
    {
        const double left = kSideLeft * scale_;
        const double x = std::round(side < 0 ? mx - left : mx + left - track.width), y = std::round(my - track.height / 2.);
        show(track, x, y, {1, 1, 1}, fade_);
        draw_bar(bar, x, y, kSide.span * std::min(level, 1.), colour, fade_);
        draw_plate(symbol, mx, my, 67.5, side < 0 ? 133 : 47, active ? Look::Full : Look::On, colour);
    }

    // -----------------------------------------------------------------------------------------
    // The pictures are made again when the size, the style, the HDR setting or the HUD's brightness changes: one per frame

    static constexpr int kPictures = 8;
    std::array<Canvas*, kPictures> pictures()
    {
        return {&dial_, &symbols_, &digits_, &rev_bar_.canvas, &fuel_track_, &fuel_bar_.canvas, &nitrous_track_, &nitrous_bar_.canvas};
    }

    void build()
    {
        const auto wanted = std::make_tuple(scale_, square_, hdr_, white_);
        if (wanted != built_for_) {
            for (Canvas* canvas : pictures()) release(*canvas);
            built_for_ = wanted;
            built_ = 0;
        }
        if (built_ == kPictures) return;
        const int size = static_cast<int>(std::ceil(kDialSize * scale_));
        const int width = static_cast<int>(std::ceil(kSideWidth * scale_)), height = static_cast<int>(std::ceil(kSideHeight * scale_));
        const double middle = size / 2., left = kSideLeft * scale_, half = height / 2.;
        switch (built_++) {
        case 0: make_track(dial_, kRev, size, size, middle, middle, false, square_ ? kRev.radius - kRev.width / 2 : 47.7); break; // up to the bar, or under its line
        case 1: make_sheet(symbols_, art_->symbols, symbol_sheet_); break;
        case 2: make_sheet(digits_, art_->digits, digit_sheet_); break;
        case 3: make_bar(rev_bar_, kRev, size, size, middle, middle, false); break;
        case 4: make_track(fuel_track_, kSide, width, height, left, half, true); break;
        case 5: make_bar(fuel_bar_, kSide, width, height, left, half, true); break;
        case 6: make_track(nitrous_track_, kSide, width, height, left, half, false); break;
        case 7: make_bar(nitrous_bar_, kSide, width, height, left, half, false); break;
        }
    }

    // -----------------------------------------------------------------------------------------
    // Motion: `value` follows `lead`, which follows the target. Both close the same share of their gap per second, so the value
    // starts softly, never overshoots, and moves the same at any frame rate. After `response` seconds 90% is done.

    struct Motion {
        double value = 0, lead = 0;
        void jump(double to) { value = lead = to; }
        double step(double target, double elapsed, double response)
        {
            const double passed = 3.89 * elapsed / response, left = std::exp(-passed), gap = lead - target;
            value = target + (value - target + gap * passed) * left;
            lead = target + gap * left;
            return value;
        }
    };

    bool gone() // hidden at once: fades in the next time
    {
        has_ride_ = false;
        drawn_vehicle_ = 0;
        fade_ = 0;
        return false;
    }

    const vise_draw_api_v1* api_ = nullptr; // only valid in draw()
    decltype(vise_draw_api_v1::destroy_canvas) destroy_ = nullptr; // kept from it, for release_pictures()
    void* destroy_ctx_ = nullptr;
    const Art* art_ = nullptr;
    Sheet symbol_sheet_{}, digit_sheet_{};
    double scale_ = 2.4, white_ = 203;
    Frame frame_;
    bool square_ = false, hdr_ = false;
    std::tuple<double, bool, bool, double> built_for_{-1., false, false, 0.};
    int built_ = 0;
    Canvas dial_, symbols_, digits_, fuel_track_, nitrous_track_;
    Bar rev_bar_, fuel_bar_, nitrous_bar_;

    double last_frame_ = 0, fade_ = 0; // the opacity of everything
    bool has_ride_ = false;
    Telemetry ride_;                   // the last values from a vehicle: what the dial shows while it fades out after getting out
    uint32_t drawn_vehicle_ = 0;
    Motion speed_, revs_, fuel_, nitrous_, lift_, aside_;
    double last_revs_ = 0, last_revs_at_ = -1;
    double warning_ = 0, warning_started_ = 0; // red at the shift point
    bool was_warning_ = false;
    double popup_until_ = 0, popup_started_ = 0, phone_until_ = 0, prompts_until_ = 0, activity_until_ = 0, panel_until_ = 0;
    double activity_left_ = kColumn;
    double side_ = 1, side_at_ = 0, side_until_ = 0; // the furthest left that something beside the dial reached lately, share of the HUD width
    double strip_ = 0, strip_at_ = 0;                // the highest the cards reached lately
};

inline bool Dial::draw(const vise_draw_api_v1* api, const Telemetry& live, double now)
{
    api_ = api;
    destroy_ = api->destroy_canvas;
    destroy_ctx_ = api->ctx;
    const double elapsed = clamp(now - last_frame_, 0, .1);
    last_frame_ = now;
    const auto is = [&live](uint32_t bit) { return (live.flags & bit) != 0; }; // in the title, right now
    if (!live.ready || !g_options[Enabled].value || is(flag::BusyScreen)) return gone();
    if (is(flag::Paused)) return false;

    art_ = art();
    if (!art_) return false;
    if (api->viewport_width < 320 || api->viewport_height < 240) return false;
    // The title's picture. In a window of another shape it has black bars around it, and everything here belongs in the picture.
    double width = api->viewport_width, height = api->viewport_height;
    if (const double aspect = g_hud_aspect; aspect > 0 && std::abs(width / height / aspect - 1) > .01) {
        if (width > height * aspect) width = std::round(height * aspect);
        else height = std::round(width / aspect);
    }
    const double bar_x = std::round((api->viewport_width - width) / 2), bar_y = std::round((api->viewport_height - height) / 2);
    // As large as the rest of the HUD, times the player's choice. At 1440p this is 2.4 pixels per unit.
    // The largest is what fits in a picture of 1024 pixels.
    static constexpr double sizes[] = {.75, 1, 1.25, 1.5, 1.75, 2};
    const double hud_width = std::min(width, height * 16 / 9), hud = g_hud_scale;
    scale_ = std::round(clamp(hud_width / 3840 * 3.6 * hud * sizes[g_options[Size].value], .4, 7) * 1000) / 1000;
    square_ = g_options[Style].value != 0;
    hdr_ = hdr_colours();
    white_ = g_hud_white;
    frame_ = Frame(hdr_, white_, g_vise_white);
    build(); // on foot too, so everything is ready when the player gets in

    if (is(flag::HudHidden)) return gone(); // car menu, weapon wheel or cinematic camera
    const bool riding = is(flag::Vehicle);
    if (riding) {
        ride_ = live;
        has_ride_ = true;
    } else if (!has_ride_ || fade_ < .01) {
        return gone();
    }
    const Telemetry& ride = ride_;
    const auto has = [&ride](uint32_t bit) { return (ride.flags & bit) != 0; }; // in the vehicle

    // Boats and aircraft have no gears to change, so there is no shift mark and full power is not red
    const bool on_road = !has(flag::Boat | flag::Aircraft), in_knots = g_options[Knots].value && !on_road, kph = in_kph();
    const double factor = in_knots ? 1.9438444924 : kph ? 3.6 : 2.2369362921;
    const double speed = ride.speed < .08f ? 0 : ride.speed;
    bool revs_known = has(flag::Revs);
    double revs = 0;
    if (revs_known) {
        revs = last_revs_ = std::min(1.f, ride.revs);
        last_revs_at_ = now;
    } else if (drawn_vehicle_ == ride.vehicle && now - last_revs_at_ < .25) { // the engine record can move between two reads
        revs = last_revs_;
        revs_known = true;
    }
    const bool warning = on_road && revs_known && revs >= kShiftAt;
    if (warning && !was_warning_) warning_started_ = now;
    was_warning_ = warning;
    if (drawn_vehicle_ != ride.vehicle) {
        drawn_vehicle_ = ride.vehicle;
        speed_.jump(speed);
        revs_.jump(revs);
        fuel_.jump(std::max(0.f, ride.fuel));
        nitrous_.jump(std::max(0.f, ride.nitrous));
        warning_ = warning;
    } else {
        warning_ += (warning - warning_) * (1 - std::exp(-elapsed / (warning ? .045 : .09)));
    }
    const double shown_speed = speed_.step(speed, elapsed, .13);
    const double shown_revs = clamp(revs_.step(revs, elapsed, .16), 0, 1);

    // Popups: a message or a call lifts the dial above the cards. The phone fills the whole corner while the
    // player looks at it, so there the dial fades out instead. In a call it is at the ear, and only the card is left.
    const auto popup_starts = [&] { // unless one is on already
        if (now < popup_until_ || now < activity_until_) return;
        popup_started_ = now;
        strip_ = 0;
    };
    const bool message = is(flag::PopupsKnown) && (live.popups & kPopupTypes), card = is(flag::CardShown), preview = is(flag::PopupPreview);
    if (message || card || preview) {
        popup_starts();
        popup_until_ = std::max(popup_until_, now + (message || !card ? kPopupHold : kCardHold));
    }
    if (is(flag::PhoneOut) && (is(flag::PhoneInView) || !card)) phone_until_ = now + kPopupHold;
    if (live.prompts > 0) prompts_until_ = now + kPopupHold;
    if (is(flag::ActivityShown)) { // the display of a race is in the cards' column too, and stays for the whole race
        popup_starts();
        activity_until_ = now + kCardHold;
        activity_left_ = live.activity > 0 ? live.activity : 1 - (1 - kColumn) * hud;
    }
    if (is(flag::PanelShown)) panel_until_ = now + kPopupHold;
    bool racing = now < activity_until_, busy = now < popup_until_, phone = now < phone_until_, prompted = now < prompts_until_;
    const bool panel = now < panel_until_, entering = fade_ == 0;

    // Opposite the minimap: as far from the side of the title's centred 16:9 area as the map, 1/60 of its width, or from the
    // edge of the screen. Cards, prompts and the display of a race end on the same line.
    // Cards, prompts and the phone always stay in the 16:9 area, up to 1/60 from its side: a dial beside them stays as it is.
    const double hud_right = (width + hud_width) / 2, margin = hud_width / 60 * hud, column = 1 - (1 - kColumn) * hud;
    double centre_x = (at_screen_edge() ? width : hud_right) - margin - kHalf * scale_;
    const double cards_right = g_wide_layout && g_map_at_edge ? width : hud_right; // in a wide layout they are at the edge of the screen too
    double centre_y = std::min(height - hud_width * .0582 * hud, height - 62 * scale_);
    if (centre_x - kHalf * scale_ >= cards_right - margin) busy = prompted = phone = racing = false;

    enum { MoveAway, Hide, DoNothing };
    const int mode = g_options[Popup].value;
    const bool hidden = mode != DoNothing && (phone || ((busy || prompted) && mode == Hide));
    if (riding && fade_ == 0 && built_ < kPictures) return false; // still making the pictures
    fade_ += ((hidden || !riding ? 0 : 1) - fade_) * (1 - std::exp(-elapsed / kFade));

    double lift = 0;
    // In a race the dial can also stay beside its display. A card then comes above that display and is as wide as the column.
    const bool beside = racing && g_options[Races].value && mode != DoNothing;
    // Up above a card or the display of a race, which would otherwise be hidden for the whole race. Not for a panel: that is
    // too high, and whatever is above it is in the same column, which the dial leaves to the left.
    if (!panel && !beside && ((racing && mode != DoNothing) || (busy && mode == MoveAway))) {
        // Down again only after a while: the dial must not bob while cards come and go
        if (live.cards > kCardGone * hud && (live.cards >= strip_ || now - strip_at_ > kPopupHold)) strip_ = live.cards;
        if (live.cards >= strip_) strip_at_ = now;
        const bool guess = strip_ == 0 && (live.cards == 0 || now - popup_started_ > kCardWait || preview);
        lift = clamp(centre_y + kBottom * scale_ - height * (1 - (guess ? kPopupStrip * hud : strip_)), 0, std::max(0., centre_y - 90 * scale_));
    }
    // Button prompts (what you can say to someone) and panels: make room by moving left. Cards are above the prompts, so a dial
    // above the cards has nothing to avoid.
    double reach = prompted && live.prompts > 0 && mode == MoveAway ? live.prompts : 1;
    if (beside) {
        const double more = std::max(0., margin * kRaceGap - (kPromptGap - kHalf) * scale_) / hud_width;
        reach = std::min(reach, busy && mode == MoveAway ? column : activity_left_ - more);
    }
    if (reach < 1) {
        if (now >= side_until_ || reach <= side_ || now - side_at_ > kPopupHold) side_ = reach; // back to the right only after a while
        if (reach <= side_) side_at_ = now;
        side_until_ = now + kPopupHold;
    }
    double aside = 0;
    if (now < side_until_ && lift == 0) aside = std::max(0., centre_x + kPromptGap * scale_ - (cards_right - hud_width) - hud_width * side_);
    if (entering) { // appear in the right place instead of moving there
        lift_.jump(lift);
        aside_.jump(aside);
    }
    centre_y -= lift_.step(lift, elapsed, .28);
    centre_x -= aside_.step(aside, elapsed, .28);
    if (fade_ < .01) return false;

    const int size = static_cast<int>(std::ceil(kDialSize * scale_));
    const double x = bar_x + std::round(centre_x - size / 2.), y = bar_y + std::round(centre_y - size / 2.), mx = x + size / 2., my = y + size / 2.;
    const bool complete = built_ == kPictures;
    show(dial_, x, y, {1, 1, 1}, fade_);
    draw_symbol(in_knots ? UnitKts : kph ? UnitKph : UnitMph, mx, my + 16.8 * scale_, kUnitGrey);

    // At the shift point the bar turns red and flashes: down to 55% in Square, 70% in Rounded, where the ground is darker
    const double flash = std::abs(std::fmod((now - warning_started_) * kFlashHz, 1) * 2 - 1);
    if (revs_known && complete)
        draw_bar(rev_bar_, x, y, kRev.span * shown_revs, mixed(kWhite, kRed, warning_), fade_ * (1 - (square_ ? .45 : .3) * warning_ * (1 - flash)));
    if (on_road) {
        const auto [cx, cy] = mark_place(mx, my);
        draw_symbol(ShiftMark, cx, cy, kWhite);
    }

    draw_number(static_cast<int>(clamp(std::round(shown_speed * factor), 0, 999)), mx, my - 4.7 * scale_);
    if (g_options[Gear].value && ride.gear >= 0 && ride.gear <= 10 && (on_road || (ride.gear == 0 && has(flag::Boat))))
        draw_symbol(Gears + ride.gear, mx, my + 32.2 * scale_, mixed(kWhite, kRed, warning_));
    if (complete && g_options[Fuel].value && ride.fuel >= 0)
        draw_side(1, fuel_track_, fuel_bar_, fuel_.step(ride.fuel, elapsed, .3), has(flag::Electric) ? Battery : FuelPump,
                  ride.fuel <= kFuelEmpty ? kRed : ride.fuel <= kFuelLow ? kYellow : kBarBlue, false, mx, my);
    if (complete && g_options[Nitrous].value && ride.nitrous >= 0)
        draw_side(-1, nitrous_track_, nitrous_bar_, nitrous_.step(ride.nitrous, elapsed, .16), NitrousArrows, kBarBlue, has(flag::NitrousOn), mx, my);
    draw_lamps(now, ride.flags, mx, my);
    return true;
}

} // namespace speedo
