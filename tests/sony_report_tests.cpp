// Standalone C++17 regression tests (no game or physical controller required).
// g++ -std=c++17 -Wall -Wextra -Werror tests/sony_report_tests.cpp -o /tmp/yass-sony-test && /tmp/yass-sony-test
#include "../source/plugin/sony_report.hpp"
#include <array>
#include <cassert>
#include <cstdio>

using speedo::sony::State;
using speedo::sony::decode;

static void check_layout(uint16_t product, bool usb, uint8_t id, size_t axes, size_t face)
{
    std::array<uint8_t, 78> report{};
    report[0] = id;
    report[axes] = report[axes + 1] = 128;
    State state{};
    constexpr uint16_t hats[] = {1, 9, 8, 10, 2, 6, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0};
    for (uint8_t h = 0; h < 16; ++h) {
        report[face] = h;
        assert(decode(product, usb, report.data(), report.size(), state));
        assert(state.buttons == hats[h]);
    }
    report[face] = 0x28; // Cross, neutral d-pad
    assert(decode(product, usb, report.data(), report.size(), state) && state.buttons == 0x1000);
    report[face] = 0x48; // Circle, neutral d-pad
    assert(decode(product, usb, report.data(), report.size(), state) && state.buttons == 0x2000);
    report[face] = 0x98; // Square + Triangle: irrelevant to settings
    assert(decode(product, usb, report.data(), report.size(), state) && state.buttons == 0);
    report[axes] = 0;
    report[axes + 1] = 255;
    assert(decode(product, usb, report.data(), report.size(), state));
    assert(state.lx == -32768 && state.ly == 32767);
    report[axes] = 255;
    report[axes + 1] = 0;
    assert(decode(product, usb, report.data(), report.size(), state));
    assert(state.lx == 32767 && state.ly == -32768);
    assert(!decode(product, usb, report.data(), face + 2, state));
    assert(!decode(product, usb, nullptr, 0, state));
    report[0] = 0xff;
    assert(!decode(product, usb, report.data(), report.size(), state));
}

int main()
{
    check_layout(0x05c4, true, 0x01, 1, 5);   // DS4 rev1 USB
    check_layout(0x09cc, false, 0x11, 3, 7);  // DS4 rev2 Bluetooth full
    check_layout(0x09cc, false, 0x01, 1, 5);  // DS4 Bluetooth simple
    check_layout(0x0ce6, true, 0x01, 1, 8);   // DualSense USB
    check_layout(0x0ce6, false, 0x31, 2, 9);  // DualSense Bluetooth full
    check_layout(0x0df2, false, 0x01, 1, 5);  // DualSense Edge Bluetooth simple
    assert(!speedo::sony::supported(0xffff, 0x05c4));
    assert(!speedo::sony::supported(0x054c, 0xffff));
    assert(!speedo::sony::supported(0x054c, 0x0ba0)); // separate USB dongle not supported
    std::array<uint8_t, 78> invalid{};
    State state{};
    invalid[0] = 0x31;
    assert(!decode(0x05c4, false, invalid.data(), invalid.size(), state));
    invalid[0] = 0x11;
    assert(!decode(0x0ce6, false, invalid.data(), invalid.size(), state));
    assert(!decode(0x05c4, true, invalid.data(), invalid.size(), state));
    assert(!decode(0xffff, false, invalid.data(), invalid.size(), state));

    speedo::sony::Gate gate;
    assert(gate.filter(16) == 0); // Cross which opened the pause page
    assert(gate.filter(16) == 0);
    assert(gate.filter(0) == 0); // release
    assert(gate.filter(2) == 2); // D-pad Down now navigates
    assert(gate.filter(16) == 16); // Cross changes option
    assert(gate.filter(32) == 32); // Circle closes page
    gate.reset(); // primary backend took over or device disconnected
    assert(gate.filter(16) == 0);
    assert(gate.filter(0) == 0);
    assert(gate.filter(1) == 1);
    std::puts("Sony HID report and menu release-gate tests passed");
}
