// Sony HID input reports used by the read-only menu fallback. Layouts are based on
// VISE's Sony pad reader (MIT, letilav0; see licenses/VISE.txt).
#pragma once
#include <cstddef>
#include <cstdint>

namespace speedo::sony {
struct State {
    uint16_t buttons = 0; // XInput layout
    int16_t lx = 0, ly = 0; // y grows downwards, like SDL
};

inline bool supported(uint16_t vendor, uint16_t product)
{
    return vendor == 0x054c && (product == 0x05c4 || product == 0x09cc ||
                              product == 0x0ce6 || product == 0x0df2);
}

// Invalid or truncated reports must not become button presses.
inline bool decode(uint16_t product, bool usb, const uint8_t* data, size_t count, State& out)
{
    if (!supported(0x054c, product) || !data || !count) return false;
    const bool sense = product == 0x0ce6 || product == 0x0df2;
    size_t sticks, buttons;
    switch (data[0]) {
    case 0x01: // DS4 USB, basic Bluetooth; DualSense USB or basic Bluetooth.
        sticks = 1;
        buttons = sense && usb ? 8 : 5;
        break;
    case 0x11: // DS4 Bluetooth full report
        if (sense || usb) return false;
        sticks = 3;
        buttons = 7;
        break;
    case 0x31: // DualSense Bluetooth full report
        if (!sense || usb) return false;
        sticks = 2;
        buttons = 9;
        break;
    default: return false;
    }
    if (count < buttons + 3 || count < sticks + 2) return false;
    static constexpr uint16_t hat[] = {1, 1 | 8, 8, 2 | 8, 2, 2 | 4, 4, 1 | 4};
    const uint8_t face = data[buttons];
    const uint8_t direction = face & 0x0f;
    out.buttons = direction < 8 ? hat[direction] : 0;
    if (face & 0x20) out.buttons |= 0x1000; // Cross
    if (face & 0x40) out.buttons |= 0x2000; // Circle
    out.lx = static_cast<int16_t>(static_cast<int>(data[sticks]) * 257 - 32768);
    out.ly = static_cast<int16_t>(static_cast<int>(data[sticks + 1]) * 257 - 32768);
    return true;
}

// The first report after opening a menu/device can include the Cross press that
// selected the entry. Require a release before passing held navigation through.
class Gate {
public:
    uint32_t filter(uint32_t held) {
        if (!held) { armed_ = true; return 0; }
        return armed_ ? held : 0;
    }
    void reset() { armed_ = false; }
private:
    bool armed_ = false;
};
} // namespace speedo::sony
