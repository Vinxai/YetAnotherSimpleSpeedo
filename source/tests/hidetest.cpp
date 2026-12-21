// Watches the running title and prints when the plugin would hide the dial: car menu, weapon wheel, cinematic camera.
// hidetest.exe <process id> <base> <seconds>
#include "reader.hpp"
#include <cstdio>
#include <cstdlib>
int main(int count, char** args)
{
    if (count < 4) return 1;
    speedo::Reader reader(OpenProcess(0x0410, FALSE, atoi(args[1])), strtoull(args[2], nullptr, 16));
    if (!reader.bind()) return printf("FAIL  not readable\n"), 1;
    const ULONGLONG end = GetTickCount64() + atoi(args[3]) * 1000ull;
    int last = -1;
    while (GetTickCount64() < end) {
        const int now = int{reader.hud_hidden(GetTickCount64())} | int{reader.cinematic()} << 1;
        if (now != last) {
            SYSTEMTIME t;
            GetLocalTime(&t);
            printf("%02d:%02d:%02d.%03d menu or wheel %d, cinematic %d\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, now & 1, now >> 1);
            fflush(stdout);
            last = now;
        }
        Sleep(10);
    }
}
