// Lists the title's loaded electric vehicles, then logs the height of the bottom right cards for 20 s: evtest <process id of the title> <title base from vise.log>
#include <windows.h>
#undef min
#undef max
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <unordered_map>
#include <cstdio>
#include <cstdlib>
#define private public
#include "reader.hpp"
int main(int, char** v) {
    HANDLE h = OpenProcess(0x0410, FALSE, atoi(v[1]));
    speedo::Reader r(h, strtoull(v[2], 0, 16));
    printf("bind %d\n", r.bind());
    auto& cars = r.vehicle_;
    int no = 0, yes = 0, bad = 0; uint32_t cap = 0;
    r.m_.get(cars.kinds_ + 2 * 0x238 + 0x10, cap);
    for (uint32_t i = 0; i < cap; ++i) {
        uint64_t e, a; uint32_t model = 0; bool on = false;
        const uint64_t tags = cars.lookup(cars.vehicles_, 0x40000 | i, 0x0D);
        if (!tags || !r.m_.get(tags + 8, e)) continue;
        cars.forget(e & ~15ull);
        if (!cars.identify()) continue; // not a vehicle that is in use
        if (!r.electric(on)) { ++bad; continue; }
        on ? ++yes : ++no;
        if (on && r.m_.get(cars.car_ + 0x20, a) && r.m_.get(a + 0x68, model)) printf("  electric 0x%08X\n", model);
    }
    printf("electric %d, not %d, unreadable %d\n", yes, no, bad);
    auto s = r.sample(); bool on = false;
    printf("player in vehicle %d fuel %.2f", s.handle != 0, s.fuel);
    if (s.handle && r.electric(on)) printf(" electric %d", on);
    puts("");
    float last = -1, side = 0, before = 0;
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f);
    double most = 0;
    for (int i = 0; i < 2000; ++i, Sleep(10)) {
        QueryPerformanceCounter(&a);
        const float c = r.card_height(GetTickCount64(), side);
        QueryPerformanceCounter(&b);
        most = std::max(most, (b.QuadPart - a.QuadPart) * 1e6 / f.QuadPart);
        if (c != last || side != before) printf("%.2f s cards %.0f units, prompts from x %.0f\n", i * .01, c * 2160, side * 3840);
        last = c, before = side;
    }
    printf("slowest read %.0f us\n", most);
}
