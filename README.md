# DXX-Rebirth (Descent)

`DXX-Rebirth.app` (`Descent.app` until 2026-11-17): Parallax's Descent (1995) in a window, for
Hira-V. It is DXX-Rebirth's D1X engine, software-rendered, with a Hira-V platform layer; its music is
played on an emulated OPL3 by Hira-V's `opl3.lib`.

This repository is one of the "Hira-V Ports": a program another project wrote, made to run on
Hira-V as an app bundle. Hira-V's `software/ports/README.md` describes them all.

## Upstream

| | |
|---|---|
| Project | DXX-Rebirth: <https://github.com/dxx-rebirth/dxx-rebirth> |
| Version | D1X, `DXX_VERSION_SEQ=0,61,0` |
| Commit | `6943b924bea749543ef5729f31a28345e79716d2` (2026-10-11, "Merge branch python-version into master"), found afterwards by comparison, not recorded at the time: of the 348 files in `d1x/` as first committed here (`92715f7`, 2026-10-19), 293 are byte-identical to that commit, and the other 55 are exactly the files Hira-V changed (each carries `HIRAV` / `Hira-V:` edits). No upstream commit matches more files or fewer changed lines. The merge just before it (`356bf573`) and two side-branch commits merged later (`4699afb1`, `4ba2f0ac`, dated 2026-10-20/21, after the port) have the same contents for these files; `6943b924` is the last master commit with them before the port. |
| Taken | in `d1x/`: `common/`, `similar/`, `d1x-rebirth/main/` and, from D2X, only `d2x-rebirth/libmve/`; upstream's `COPYING.txt`, `GPL-3.txt`, `README.md` |
| Also taken | [PhysicsFS](https://icculus.org/physfs/) 3.2, in `physfs/`: the core and the directory and HOG archivers only |

## Licence

GPL-3.0 with DXX-Rebirth's additional permission for Parallax's original code, which stays under
Parallax's non-commercial licence: [LICENSE.txt](LICENSE.txt) has both texts (upstream's
`d1x/COPYING.txt` and `d1x/GPL-3.txt`, kept there too) and notes. PhysicsFS is under the zlib
licence ([physfs/LICENSE.txt](physfs/LICENSE.txt)). The bundle says "Parallax non-commercial,
GPL-3". Hira-V's own files here (the table below) are under the Mozilla Public License 2.0 (MPL-2.0), as is the Hira-V SDK the port builds against; each of their source files carries MPL-2.0's notice, and the MPL-2.0 text is at the end of LICENSE.txt. MPL-2.0 is compatible with the GPL (it names the GPL as a Secondary License, MPL-2.0 §3.3), so these files can be part of the GPL app, which is distributed under the GPL with its full source.

## What Hira-V changed and added

Every change to D1X is under `HIRAV` (55 files in `d1x/`; speed changes also under `HIRAV_FAST`),
commented `Hira-V:` in place and summarised in [README.hira-v.md](README.hira-v.md), "Local
changes": no exceptions, no libstdc++ beyond its headers, three upstream bugs fixed, the platform,
and speed. Hira-V added:

| File | What |
|---|---|
| `dxx-rebirth.cpp` | the frontend: the window, keys, sound, clock (the platform under the SDL interface) |
| `hirav/sdl/`, `hirav/plat.h`, `hirav/sdl_core.cpp` | the part of SDL 1.2's interface the game uses, written for Hira-V (no SDL code) |
| `hirav/glue.cpp`, `hirav/compat.cpp`, `hirav/sys.cpp`, `hirav/hv_sys.h`, `hirav/dxxsconf.h` | the C library pieces, files and configuration |
| `hirav/music.cpp` | the music, through `opl3.lib` |
| `hirav/net.cpp`, `hirav/net/` | the sockets the multiplayer code is built against (stubs) |
| `physfs/physfs_platform_hirav.c` | PhysicsFS's platform for Hira-V |
| `host/` | the same game built for a PC: the reference every speed change is held to |
| `DXX-Rebirth.app/`, `icon.txt` | the bundle's skeleton (`info.cfg`, strings) and its icon |

## Building

Not on its own: this repository is a submodule of Hira-V, at `software/ports/DXX-Rebirth`, and is
built only as part of Hira-V. It needs Hira-V's headers (`software/include/`), its libraries
(`software/lib/NAME/`, included as `"NAME/NAME.hpp"`) and its `software/Makefile`.

- Fetch it with Hira-V: `git clone --recurse-submodules`, or `git submodule update --init
  software/ports` in a clone. A port that is not checked out is left out of the build
  (`PORTS_ABSENT`).
- Hira-V's `software/Makefile` builds it with the other apps (`make -C software apps`; also
  `all`, `disk`, `install-apps`, `install-disk`). There it is the program `dxx-rebirth`
  (`PORT_PROGS`: `dxx-rebirth:DXX-Rebirth`) and the bundle `DXX-Rebirth.app`; its rules are the section headed
  DXX-REBIRTH.
- Products: `software/build_out/<config>/ports/DXX-Rebirth/` (the objects, `dxx-rebirth.elf`, `dxx-rebirth.bin`,
  the bundle `DXX-Rebirth.app`), and the zar bundle the installs put on a card,
  `software/build_out/<config>/apps/packed/DXX-Rebirth.app`.
- It loads `opl3.lib` (Hira-V's `software/lib/opl3/`) for its music. Its base settings are
  Hira-V's `software/disk/config/DXX-Rebirth/app.base.cfg`.

## Machines

Built for every Hira-V machine (`DYN_APPS` in Hira-V's `software/Makefile`): the Tang (Andes A25, RV32), the Blackhole (X280), the Pioneer (SG2042), the VisionFive 2 (JH7110) and the SpacemiT K3. Hira-V's `software/ports/README.md` records it as tested working on the Tang and the Blackhole (2026-10-26). Its speed figures are Tang board figures from when it was ported
(2026-10-19); none have been taken on the Blackhole. See [README.hira-v.md](README.hira-v.md),
"Status".

## ROMs and data

Descent's data, which is Parallax's and not free to give away: `descent.hog` and `descent.pig` from
the shareware (1.4) or the registered game, with any missions beside them. None are in this
repository (`.gitignore` keeps out `*.hog`, `*.pig`, `*.ham`, missions, demos, pilots, saves). They
are looked for in the settings' `data` folders: `/net/data/assets/descent/`, then
`/local/disks/sys/data/assets/descent/`. The game writes its own files (`descent.cfg`, pilots, saved
games) in `/local/disks/sys/config/DXX-Rebirth/`.

ROMs, disk images and game data are never committed to this repository.

## Status and limits

- No emulator test of the game; each speed change is held to the host reference instead. (Its home and
  controls are: Hira-V's `emu/tests/game_home.sh`.)
- Network play does not work: `hirav/net.cpp`'s sockets are stubs.
- Not yet: board timings since the move to `software/ports/` and to USB-usage keys; speed figures
  on the Blackhole.

## Using it

```
DXX-Rebirth                  the game, from the data in the settings' folders
DXX-Rebirth -- ARGS...       ...with D1X's own arguments
```

### Settings

`/local/disks/sys/config/DXX-Rebirth/app.cfg` over `app.base.cfg`: `data` (folders `descent.hog` and
`descent.pig` are looked for in). The game keeps its own settings, pilots and saved games
beside them.

### The controls

Descent's flying is the system's game controls (Hira-V's docs/Gamepads.md, "DXX-Rebirth (Descent)"): its 35 button
functions and 6 axes, each bound to a key and/or a game controller's control, in
`/local/disks/sys/config/DXX-Rebirth/controls.cfg` over `controls.base.cfg`. **Options > Controls > Game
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

### The app's own keys

D1X's own keys (F1 help, Esc the menu, ...) are the game's. And Ctrl+F11 / Ctrl+F12: the picture
a whole size smaller / bigger.

## More

- [README.hira-v.md](README.hira-v.md): how it was ported, how it runs, its speed and tests
- [docs/DXX-Rebirth_Porting.md](docs/DXX-Rebirth_Porting.md): what the port taught
- [d1x/README.md](d1x/README.md): upstream's own README
