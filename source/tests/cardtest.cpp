// Watches the running title and prints what the plugin knows about the bottom right corner: message types on screen
// (bit 14 = the card slot), the height of the card column the left edge of button
// prompts, whether a card is in the stack and whether the player looks at the phone.
// cardtest.exe <process id> <base> <seconds>
#include "reader.hpp"
#include <cstdio>
#include <cstdlib>
int main(int count, char** args)
{
    if (count < 4) return 1;
    speedo::Reader reader(OpenProcess(0x0410, FALSE, atoi(args[1])), strtoull(args[2], nullptr, 16));
    if (!reader.bind()) return printf("FAIL  not readable\n"), 1;
    const ULONGLONG end = GetTickCount64() + atoi(args[3]) * 1000ull;
    uint32_t last_popups = UINT32_MAX;
    int last_state = -1;
    float last_cards = -1, last_prompts = -1;
    while (GetTickCount64() < end) {
        const speedo::Sample s = reader.sample();
        const uint32_t popups = s.popups;
        float prompts;
        const float cards = reader.card_height(GetTickCount64(), prompts);
        reader.hud_hidden(GetTickCount64());
        const int state = int{reader.card_stacked()} | int{reader.layer_hidden()} << 1 | int{s.handle != 0} << 2 | int{reader.panel_shown()} << 3 | int{reader.activity_shown()} << 4;
        if (state != last_state || popups != last_popups || cards != last_cards || prompts != last_prompts) {
            SYSTEMTIME t;
            GetLocalTime(&t);
            printf("%02d:%02d:%02d.%03d popups %04x cards %.3f prompts %.3f card %d (stack %.0f) looking %d panel %d race %d left %.3f vehicle %d\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, popups, cards, prompts,
                   state & 1, reader.stack_height(), state >> 1 & 1, state >> 3 & 1, state >> 4, reader.activity_left(), state >> 2 & 1);
            fflush(stdout);
            last_popups = popups, last_cards = cards, last_prompts = prompts, last_state = state;
        }
        Sleep(10);
    }
}
