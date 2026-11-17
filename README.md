# DXX-Rebirth (Descent)

`DXX-Rebirth.app`: Parallax's Descent (1995), DXX-Rebirth's D1X with a Hira-V platform layer. How it
was ported and its internals: [README.hira-v.md](README.hira-v.md). Source: `dxx-rebirth.cpp` (the
window, keys, sound, clock), `hirav/` (D1X's SDL subset and `plat.h`), `d1x/` (upstream, with
`HIRAV` changes), `host/dxhost.cpp` (the host reference).

```
DXX-Rebirth                  the game, from the data in the settings' folders
DXX-Rebirth -- ARGS...       ...with D1X's own arguments
```

## Settings

`/sd/config/DXX-Rebirth/app.cfg` over `app.base.cfg`: `data` (folders `descent.hog` and
`descent.pig` are looked for in). The game keeps its own settings, pilots and saved games
beside them.

## The controls

Descent's flying is the system's game controls (docs/Gamepads.md, "DXX-Rebirth (Descent)"): its 35 button
functions and 6 axes, each bound to a key and/or a game controller's control, in
`/sd/config/DXX-Rebirth/controls.cfg` over `controls.base.cfg`. **Options > Controls > Game
controls...** opens the Controls dialog, in place of D1X's own keyboard and weapon-key menus.

| Functions | Default keys |
|---|---|
| Pitch forward, back; Turn left, right | the arrows |
| Slide on; Slide left, right, up, down | Left Alt; A, D, C, X |
| Bank on; Bank left, right | none; Q, E |
| Fire primary, secondary, flare; Drop bomb | Left Ctrl, Space, F, B |
| Accelerate, Reverse | W, S |
| Rear view, Automap | R, Tab |
| Cruise faster, slower, off | none |
| Cycle primary, secondary | `,` `.` |
| Select laser ... fusion; concussion ... mega | 1 – 5; 6 – 0 |
| Axes: Pitch, Turn, Slide horizontal, Slide vertical, Bank, Throttle | none — a controller's, set in the dialog |

Slide on and Bank on turn the Pitch and Turn axes into sliding and banking, as D1X's joystick
did. The mouse stays D1X's (Options > Controls > Customize Mouse).

## The app's own keys

D1X's own keys (F1 help, Esc the menu, ...) are the game's. And Ctrl+F11 / Ctrl+F12: the picture
a whole size smaller / bigger.
