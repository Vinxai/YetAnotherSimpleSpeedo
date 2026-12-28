# YASS for PengVIn: Yet Another Simple Speedo

A speedometer, drawn by [VISE](https://github.com/letilav0/VISE). It sits at the bottom right, follows what the
title is doing, and gets out of the way when the title needs the space.

Version 5.1.4-pengvin.2, for PengVIn on Linux, with its VISE mod, and title build 1.0.2.1. On any other title build it switches itself off.
On Windows, use the version on the [main branch](https://github.com/Vinxai/YetAnotherSimpleSpeedo).

The pictures are from the Windows version, some with an older font for the digits.

![YASS while driving](docs/images/driving.png)

- [What it shows](#what-it-shows)
- [Two styles](#two-styles)
- [What it does by itself](#what-it-does-by-itself)
- [Screens, sizes and HDR](#screens-sizes-and-hdr)
- [Install](#install)
- [Settings](#settings)
- [If something is wrong](#if-something-is-wrong)
- [For developers](#for-developers)

## What it shows

| Part | What it tells |
|---|---|
| Speed | in KPH or MPH; in aircraft and boats in knots, if you like |
| Rev bar | the engine's real revs. At the white mark the bar and the gear turn red: time to shift. In boats and planes it shows engine power, without a shift mark. Helicopters always run at the same revs, so it stays empty |
| Gear | the gear you are in, R is reverse. Boats only show R, aircraft and bicycles nothing |
| Right bar | fuel: yellow at 25%, red at 15% |
| Right bar, electric vehicles | battery charge, with a battery as its symbol instead of a pump. Recognised by itself when you get in |
| Left bar | nitrous, only in cars that have it. The symbol turns blue while it is in use |
| Engine lamp | yellow and red at the same damage where the title says "Engine damaged" and "Critical engine damage" |
| Wheel slip lamp | the driven wheels spin faster than the road |
| Headlight lamp | green for low beams, blue for high beams |
| Indicator arrows | the car's own left and right indicators |
| Underglow lamp | boats that have it: green while it is on |
| Anchor lamp | boats: yellow while the anchor is down |
| Landing gear lamp | aircraft that can retract it: green when down, yellow while it moves, red when broken |

Every part except the speed and the revs can be switched off.

| Electric vehicle | Nitrous and warning lamps |
|---|---|
| ![Battery symbol in an electric vehicle](docs/images/electric.png) | ![Nitrous bar and lamps](docs/images/nitrous-lamps.png) |

| Boat | Plane |
|---|---|
| ![A boat, with the anchor lamp](docs/images/boat.png) | ![A plane with its landing gear down](docs/images/plane.png) |

## Two styles

Both follow the title's own HUD. Change between them in the settings.

| Rounded | Square |
|---|---|
| ![Rounded style](docs/images/rounded.png) | ![Square style](docs/images/square.png) |
| Round ends and a thin light outline, like the title's map | Straight ends and a thin dark outline, like the title's compass |

## What it does by itself

| When | The dial |
|---|---|
| You sit down in a vehicle, or start to get out | fades in or out |
| A phone message or a call appears below it | moves up, exactly as far as the card needs, until the card is gone |
| Button prompts appear, such as when you face someone | moves left; with a message above them it only moves up |
| You look through races or other wide panels there | moves left of the panel |
| You are in a race, with lap, place and time shown there | stays above them or to their left for the whole race: your choice |
| You look at the phone | fades out |
| The car menu, the weapon wheel or the cinematic camera is on | disappears at once, then fades back in |
| The title is paused | is hidden |

If you prefer, it can hide for messages and prompts instead of moving, or do nothing.

| A message | Button prompts |
|---|---|
| ![The dial above a message](docs/images/message.png) | ![The dial left of button prompts](docs/images/prompts.png) |

| In Races: Above | In Races: Left |
|---|---|
| ![The dial above lap, place and time](docs/images/race-above.png) | ![The dial left of lap, place and time](docs/images/race-left.png) |

| Choosing a race |
|---|
| ![The dial left of a race's details](docs/images/race-list.png) |

## Screens, sizes and HDR

- **Any screen shape:** the dial sits opposite the minimap, as far from the side as the title's own HUD. On screens wider than 16:9 it follows
  where the minimap is: in the middle area, or at the edge of the screen.
- **As large as the rest of the HUD:** it follows the screen, the window and PengVIn's HUD scale by itself. Size makes it larger or smaller than that.
- **HDR:** PengVIn makes the dial HDR itself, as bright as its "Menu and HUD brightness".
- **Careful:** it only reads the title's memory and never writes to it.

![The dial at the edge of an ultrawide screen](docs/images/screen-edge.png)

## Install

You need PengVIn with mod interface 1.6 or newer, its **VISE** mod, and a Linux with glibc 2.34 and GCC 12's libstdc++ or newer.

1. Close the title.
2. Download the newest `YASS-PengVIn-....zip` from [Releases](https://github.com/Vinxai/YetAnotherSimpleSpeedo/releases) and unpack it.
3. Copy the `yass` folder from it into PengVIn's mods folder, usually `~/.local/share/PengVIn/mods`.
4. Switch on **VISE** and **YASS** in PengVIn's **Mods** tab, start the title and get into a vehicle.

**Update:** the same again. Your settings are kept.

**Remove:** delete the `yass` folder.

## Settings

They are in the title's own menu: **Pause**, **Settings**, **PengVIn**, **Mods**, then **YASS**. Once the title was started with YASS, they are also on PengVIn's own **Mods** page, for the next start. PengVIn saves them, and can set them back to the usual values.

| Row | Choices |
|---|---|
| Speedo | on, off |
| Units | MPH, KPH, Auto. Auto follows the units in the title's settings |
| Aircraft and Boats | Same (as in cars), Knots |
| Size | 0.75x to 2.0x, beside the rest of the HUD: 1.0x is made to fit it on every screen |
| Style | Square is the usual one. Rounded (round ends, thin light outline like the title's map) or Square (straight ends, thin dark outline like the compass) |
| Gear, Fuel Gauge, Nitrous Gauge | on, off |
| Wheel Slip, Check Engine, Headlight and Indicator Lamps | on, off. Headlight is the underglow in boats |
| Anchor and Landing Gear | on, off |
| On Messages and Prompts | Move Away, Hide, Do Nothing. After changing it the dial shows for two seconds what it does. Do Nothing also counts in races |
| In Races | Above, Left (of lap, place and time) |
| Position | Auto, Centered, Screen Edge |

**Position** only matters on screens wider than 16:9. Auto follows PengVIn's HUD placement setting: the dial goes opposite the minimap.

## If something is wrong

VISE's log, `.pengvin/logs/vise.log` in the mods folder, has lines starting with `[yass]`:

- `plugin 5.1.4-pengvin.2 started`: YASS is loaded. If it is missing, look whether VISE and YASS are both switched on in the Mods tab.
- `no dial yet, still trying`: YASS cannot read a part of the title. Please report the whole line, with your graphics card and driver.
- `HUD placement`, `interface layout`: what Position = Auto goes by. `only assumed` means that YASS could not find or understand PengVIn's setting: please report the line, and choose Centered or Screen Edge yourself until it is fixed.
- `the title's units: metric`: what Units = Auto goes by.
- `not title build 1.0.2.1`: the title was updated, and YASS stays off until it is updated too.

## For developers

Building needs g++ 12 or newer and Python 3:

    ./build.sh

This makes `compiled/yass`, and `release/YASS-PengVIn-....zip` with it.

| File | Contents |
|---|---|
| `source/plugin/speedo.cpp` | The plugin itself: starts and stops, collects what the others need |
| `source/plugin/dial.hpp` | Where the dial goes and how it is drawn |
| `source/plugin/menu.hpp` | The settings, as PengVIn shows them |
| `source/plugin/reader.hpp`, `vehicle.hpp`, `memory.hpp` | Read the title's screen and the vehicle |
| `source/plugin/colour.hpp` | Turns colours into what the final frame needs, in SDR and HDR |
| `source/plugin/art.hpp`, `source/artwork/MakeAssets.cs` | The digits and symbols: read and draw them |
| `source/artwork/art.bin` | What MakeAssets.cs makes; it only runs on Windows |
| `source/artwork/letters.py` | Draws the digits and letters in art.bin, from the font next to it. Needs Pillow |
| `source/plugin/vise.h` | VISE's plugin interface |
| `source/pengvin/` | What is different on PengVIn: how it starts, HUD placement, the few Windows calls the code uses, and PengVIn's mod interface |

## Licence and credits

YASS is under the MIT licence: `LICENSE`. It is a project of its own and needs nothing else besides PengVIn and its VISE mod.
`source/plugin/vise.h` is VISE's, also under the MIT licence: `licenses/VISE.txt`.
`source/pengvin/pengvin_mod.h` is PengVIn's, also under the MIT licence: `licenses/PENGVIN.txt`.
The digits and letters are drawn with [DINish](https://github.com/playbeing/dinish) Condensed Bold, under the SIL Open Font License: `licenses/DINISH.txt`.
