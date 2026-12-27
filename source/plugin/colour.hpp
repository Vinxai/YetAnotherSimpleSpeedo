// Colours for the title's final frame, for the dial and the menu.
// SDR: they stay as they are. HDR: the frame holds HDR10 code values, and there are two kinds of VISE:
//   before 0.9.7  it writes our colours into the frame as they are, so they are converted to HDR10 here;
//   since 0.9.7   it converts them itself, with a white of its own (g_vise_white), so they only get the right brightness here.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>

namespace speedo {

inline std::atomic<float> g_hud_white{203.f}; // how bright the title's HUD is in HDR, nits
inline std::atomic<float> g_vise_white{0.f};  // how bright VISE makes white in HDR, nits; 0: it does not convert

struct Rgb { double r, g, b; }; // 0 to 1
struct Rgba { Rgb colour; double alpha; };

class Frame {
public:
    Frame() = default;
    Frame(bool hdr, double hud_white, double vise_white)
        : hdr_(hdr), converted_(hdr && vise_white > 0), hud_(hud_white), vise_(vise_white),
          white_(converted_ ? std::min(hud_white, vise_white) : hud_white) {} // VISE's white is the brightest there is
    bool converted() const { return converted_; }

    Rgb colour(const Rgb& c) const // from sRGB
    {
        if (!hdr_) return c;
        const Rgb l{linear(c.r), linear(c.g), linear(c.b)};
        if (converted_) return {share(l.r * white_), share(l.g * white_), share(l.b * white_)};
        return {pq((.627404 * l.r + .329282 * l.g + .0433136 * l.b) * white_), pq((.069097 * l.r + .91954 * l.g + .0113612 * l.b) * white_),
                pq((.0163916 * l.r + .0880132 * l.g + .895595 * l.b) * white_)};
    }

    // A see-through colour that lies straight on the title's picture, not on something of ours. VISE 0.9.7 mixes light there, where
    // earlier versions mixed HDR10 values, and dark things would come out much too faint. This gives the colour and opacity that
    // look like before: the same on a dark and on a bright picture (2 and 150 nits if the HUD has 300), and close to it on others.
    Rgba over_game(const Rgb& c, double alpha) const
    {
        if (!converted_ || alpha <= 0 || alpha >= 1) return {colour(c), alpha};
        const double from[3] = {c.r, c.g, c.b}, night = hud_ / 150, day = hud_ / 2;
        const double night_code = pq(night), day_code = pq(day);
        double at_night[3], opacity = 0;
        for (int i = 0; i < 3; ++i) {
            const double own = alpha * pq(linear(from[i]) * white_);
            at_night[i] = nits(own + (1 - alpha) * night_code);
            opacity += (1 - (nits(own + (1 - alpha) * day_code) - at_night[i]) / (day - night)) / 3;
        }
        // Light things need hardly any opacity by day; at night they need enough of it, because nothing is brighter than white_
        for (const double light : at_night) opacity = std::max(opacity, (light - night) / (white_ - night));
        opacity = std::min(std::max(opacity, 1e-4), 1.);
        const auto own = [&](int i) { return share(std::max(0., at_night[i] - (1 - opacity) * night) / opacity); };
        return {{own(0), own(1), own(2)}, opacity};
    }

    static double linear(double s) { return s <= .04045 ? s / 12.92 : std::pow((s + .055) / 1.055, 2.4); }
    static double pq(double light) // nits to HDR10
    {
        const double y = std::pow(std::max(0., light) / 10000, .1593017578125);
        return std::pow((.8359375 + 18.8515625 * y) / (1 + 18.6875 * y), 78.84375);
    }
    static double nits(double code) // and back
    {
        const double p = std::pow(std::max(0., code), 1 / 78.84375);
        return 10000 * std::pow(std::max(0., p - .8359375) / (18.8515625 - 18.6875 * p), 1 / .1593017578125);
    }

private:
    bool hdr_ = false, converted_ = false;
    double hud_ = 203, vise_ = 0, white_ = 203;
    double share(double light) const // nits to the sRGB value that VISE turns into them
    {
        const double l = std::min(light / vise_, 1.);
        return l <= .0031308 ? l * 12.92 : 1.055 * std::pow(l, 1 / 2.4) - .055;
    }
};

} // namespace speedo
