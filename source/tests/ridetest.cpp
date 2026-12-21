// Logs what the plugin reads while somebody drives: getting in and out, gears, lights, wheel slip, damage. Only reads memory.
//   ridetest.exe <process id of the title> <title base from vise.log> [seconds]
#include "vehicle.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv)
{
    if (argc < 3) { puts("ridetest.exe <pid> <base> [seconds]"); return 1; }
    setvbuf(stdout, nullptr, _IONBF, 0);
    const HANDLE title = OpenProcess(0x100410, 0, atoi(argv[1]));
    speedo::Memory memory(title, strtoull(argv[2], nullptr, 16));
    speedo::VehicleReader reader(memory);
    if (!title || !reader.bind()) { puts("Not the known title build, or not the right base."); return 1; }
    const ULONGLONG end = GetTickCount64() + (argc > 3 ? atoi(argv[3]) : 30) * 1000ull;
    ULONGLONG status = 0;
    auto last = reader.read();
    last.handle = ~last.handle;
    while (GetTickCount64() < end && WaitForSingleObject(title, 10) == WAIT_TIMEOUT) {
        const auto now = reader.read();
        const bool lights = now.left != last.left || now.right != last.right || now.low_beam != last.low_beam || now.high_beam != last.high_beam;
        const bool changed = now.handle != last.handle || now.gear != last.gear || lights || now.wheelspin != last.wheelspin
            || now.kind != last.kind || now.landing_gear != last.landing_gear || now.anchored != last.anchored || now.underglow != last.underglow
            || now.nitrous_active != last.nitrous_active || std::fabs(now.engine_damage - last.engine_damage) > .01f;
        if (!changed && GetTickCount64() < status) continue;
        status = GetTickCount64() + 5000;
        last = now;
        SYSTEMTIME t;
        GetLocalTime(&t);
        printf("%02d:%02d:%02d.%03d vehicle %x speed %.1f m/s revs %.2f gear %d fuel %.3f damage %.3f nitrous %.2f%s slip %d lights %d%d%d%d kind %d landing gear %d anchor %d underglow %d/%d\n", t.wHour, t.wMinute, t.wSecond,
            t.wMilliseconds, now.handle, now.speed, now.revs_valid ? now.revs : -1.f, int(now.gear), now.fuel, now.engine_damage, now.nitrous, now.nitrous_active ? " on" : "",
            int(now.wheelspin), int(now.left), int(now.right), int(now.low_beam), int(now.high_beam),
            int(now.kind), int(now.landing_gear), int(now.anchored), int(now.underglow), int(now.has_underglow));
    }
}
