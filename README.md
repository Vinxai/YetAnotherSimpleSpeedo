# YASS: Yet Another Simple Speedo

A speedometer, drawn by [VISE](https://github.com/letilav0/VISE). It sits at the bottom right, follows what the
title is doing, and gets out of the way when the title needs the space.

Version 5.1.4, for title build 1.0.2.1 and VISE 0.9.0 or newer. On any other title build it switches itself off.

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

Both follow the title's own HUD. Change between them in the menu, also while driving.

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
- **Six sizes,** each drawn for itself, so digits and symbols stay sharp.
- **HDR is recognised by itself.** The dial then uses HDR colours and is as bright as the title's own HUD, also when you change that brightness.
- **Light:** one file, and well under 0.1 ms per frame.
- **Careful:** it only reads the title's memory and never writes to it.

![The dial at the edge of an ultrawide screen](docs/images/screen-edge.png)

## Install

1. Close the title. It only loads plugins when it starts.
2. Download the newest `YASS-....zip` from [Releases](https://github.com/Vinxai/YetAnotherSimpleSpeedo/releases) and unpack it.
3. Copy the `plugins` folder from it into the title's folder, the one where VISE is installed. It already has a folder with this name: let Windows
   merge them, and replace the file if it asks.
4. Start the title, get into a vehicle, and press **End** for the settings.

**Update:** the same again. Your settings are kept, they are in `plugins\yass.ini`. That is also so when VISE reloads YASS while the
title runs (**Reload Eligible Plugins**, or `enable_plugin_watch`).

**From version 4 or older:** also delete `scripts\yass.luau` and `scripts\lib\yass_art_*.luau`. They are not used any more.

**Remove:** delete `plugins\yass.asi` and `plugins\yass.ini`.

## Settings

<img src="docs/images/menu.png" alt="The settings menu" width="400">

**End** opens the menu. Up and Down pick a row, Left and Right change it, End closes it. Everything is saved in `plugins\yass.ini`.

It is also in the title's **pause menu**: **VISE Plugins**, then **YASS**. Before VISE 0.9.8 it is **YASS** in the pause menu itself. The title stays paused while you change things, so you see the result on the dial when you go on.
Opened from there, the menu is in the middle of the screen.
Closing the menu takes you back to where you opened it.

If the runner does not expose live PlayStation input through SDL3 or XInput, YASS also reads native DualShock 4 and DualSense HID input (USB or Bluetooth). This fallback uses a shared, read-only controller handle while the menu is open; it does not send any output or change your controller configuration. Set `VISE_HID_PAD=0` to disable the native HID fallback.

| | Keyboard | Controller |
|---|---|---|
| Pick a row | Up, Down | D-pad; in the pause menu also the left stick |
| Change it | Left, Right; in the pause menu also Enter | D-pad; in the pause menu also the left stick and A / Cross |
| Close | End, Backspace | B / Circle |

| Row | Choices |
|---|---|
| Speedo | on, off |
| Units | MPH, KPH, Auto. Auto follows the units in the title's settings |
| Aircraft and Boats | Same (as in cars), Knots |
| Size | 0.75x to 2.0x. 1.0x is made for a 1440p screen; the same size is 0.75x at 1080p and 1.5x at 4K |
| Style | Rounded (round ends, thin light outline like the title's map) or Square (straight ends, thin dark outline like the compass) |
| Gear, Fuel Gauge, Nitrous Gauge | on, off |
| Wheel Slip, Check Engine, Headlight and Indicator Lamps | on, off. Headlight is the underglow in boats |
| Anchor and Landing Gear | on, off |
| On Messages and Prompts | Move Away, Hide, Do Nothing. Changing it shows what the dial does for two seconds. Do Nothing also counts in races |
| In Races | Above, Left (of lap, place and time) |
| Position | Auto, Centered, Screen Edge |
| HDR Colours | Auto, On, Off |

**Position** only matters on screens wider than 16:9. The title keeps its HUD in a 16:9 area in the middle, and the dial mirrors the minimap there.
If the HUD placement setting puts the minimap at the edge of the screen, Auto moves the dial to the opposite edge.

## If something is wrong

`vise.log` in the title folder has lines starting with `[yass]`:

- `plugin 5.1.4 started`: the plugin is loaded. If it is missing, `yass.asi` is not in `plugins\`.
- `needs VISE 0.9.0 or newer`: update VISE.
- `native PlayStation HID menu input`: settings are receiving navigation through the native HID fallback.
- `pause menu entry ready`: YASS is in the pause menu. `no pause menu entry`: VISE had no room for it (before VISE 0.9.8: four entries for all mods together) or
  could not add it. End still opens the menu.
- `waiting for yass.asi`: an old `scripts\yass.luau` is still there. Delete it.
- `title picture: HDR (...), HUD white 300 nits`: what it found out about the picture.
- `VISE converts to HDR itself, with white at 200 nits`: normal with VISE 0.9.7 or newer. VISE's white is then the brightest the dial can be. If your
  HUD is brighter, set the environment variable `VISE_OVERLAY_HDR_NITS` to the HUD's number (80 to 1000) and restart the title. It also counts for
  other mods that draw with VISE.
- `menu: drawn in the title's lettering`: the menu uses the title's own font. VISE makes it while you play, so for the first minutes the menu can still have
  VISE's font. It always has with VISE 0.9.0, or if the line says `using VISE's`.
- `menu: the screen or HDR changed`: to be safe the menu then has VISE's font until you start the title again. After changing the resolution, HDR or the
  window mode it is best to restart the title.
- `the title's units: metric`: what Units = Auto goes by.
- `not title build 1.0.2.1`: the title was updated, and YASS stays off until it is updated too.

If the colours look washed out with VISE 0.9.7, update YASS to 5.1.0 or newer. If they are too bright or too dull, set HDR Colours to On or Off instead of Auto.

## For developers

Building needs Windows and Visual Studio 2022 or its free Build Tools, with C++. The rest comes with Windows.

    powershell -ExecutionPolicy Bypass -File build.ps1

This makes `compiled\plugins\yass.asi`, and `release\YASS-....zip` with it.

| File | Contents |
|---|---|
| `source\plugin\speedo.cpp` | The plugin itself: starts and stops, collects what the others need |
| `source\plugin\dial.hpp` | Where the dial goes and how it is drawn |
| `source\plugin\menu.hpp` | The settings and their menu |
| `source\plugin\gamefont.hpp` | The title's own font for the menu, from VISE |
| `source\plugin\pad.hpp` | Reads the controller for the menu |
| `source\plugin\sony_hid.hpp`, `sony_report.hpp` | Read-only native Sony input fallback and input-report decoder |
| `source\plugin\reader.hpp`, `vehicle.hpp`, `memory.hpp` | Read the title's screen and the vehicle |
| `source\plugin\hdr.hpp` | Finds out about HDR and its brightness |
| `source\plugin\colour.hpp` | Turns colours into what the final frame needs, in SDR and HDR |
| `source\plugin\art.hpp`, `source\artwork\MakeAssets.cs` | The digits and symbols: read and draw them |
| `source\artwork\art.bin` | The finished digits and symbols, which become part of `yass.asi` |
| `source\artwork\letters.py` | Draws the digits and letters in art.bin, from the font next to it. Needs Python and Pillow |
| `source\plugin\vise.h` | VISE's plugin interface |

While the menu is open the plugin asks the title, through VISE, to ignore the arrow keys, the D-pad and B / Circle.

## Licence and credits

YASS is under the MIT licence: `LICENSE`. It is a project of its own and needs nothing else besides VISE.
`source\plugin\vise.h` is VISE's, also under the MIT licence: `licenses\VISE.txt`. The Sony HID input report layouts also follow VISE's MIT-licensed Sony pad reader.
The digits and letters are drawn with [DINish](https://github.com/playbeing/dinish) Condensed Bold, under the SIL Open Font License: `licenses\DINISH.txt`.
