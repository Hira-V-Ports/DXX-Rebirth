# DXX-Rebirth (Descent) on Hira-V

`DXX-Rebirth.app`: Descent 1 in a window, on DXX-Rebirth's D1X engine, software-rendered at the
game's own 320×200, with its music played on an emulated OPL3, as a DOS FM card
played it.

```
DXX-Rebirth                 the game, from the data in the settings' folders
DXX-Rebirth -- ARGS...      ...with D1X's own arguments (DXX-Rebirth -- -help lists them)
DXX-Rebirth --res=640x480   the game drawn at that size (320x200 to 1280x960; kept in state.cfg)
DXX-Rebirth --size=2:1      the window opened at that scale (--size=WxH, --size=I:O, --size=auto)
```

## Status

- **Tested working on both machines** (2026-10-26).
- **The Tang** (A25, RV32): built (`DYN_APPS` in `software/Makefile`). The speed figures
  in the commits (`e08f1795`, `a4392812`; [Speed](#speed)) are board measurements from
  when it was ported (2026-10-19). None has been taken since the port moved
  (`payload/Descent/` → `software/ports/Descent/`, `f8efa0e1`; renamed `software/ports/DXX-Rebirth/` since) and its keys went to USB
  usages (`6fa60e6a`).
- **The Blackhole** (X280, RV64): built ("Both machines build every port", `f8efa0e1`);
  no speed figures taken there.
- No emulator test (`emu/tests/` has none for DXX-Rebirth). Each speed change is held to the
  host reference instead ([Testing](#testing)).

## Where it came from

| | |
|---|---|
| The game | [DXX-Rebirth](https://github.com/dxx-rebirth/dxx-rebirth)'s D1X (`DXX_VERSION_SEQ=0,61,0`), in `d1x/`: `common/`, `similar/`, `d1x-rebirth/main/` and, from D2X, only `d2x-rebirth/libmve/`. Taken at upstream commit `6943b924bea749543ef5729f31a28345e79716d2` (2026-10-11), as far as a comparison shows: of the 348 files in `d1x/` as first committed (`92715f7`), 293 are identical to that commit and the other 55 are the ones Hira-V changed (README.md, "Upstream"). GPL-3 (`d1x/COPYING.txt`, `d1x/GPL-3.txt`), over Parallax's original source licence. |
| The music | opl3.lib (`software/lib/opl3/opl3.hpp`, docs/MIDI.md), loaded with the game. By default (`OPL3_ENGINE=drv`) it is hvopl3's own MIDI driver and chip (`software/submodules/hvopl3/`, BSD-3-Clause). `OPL3_ENGINE=adl` builds it on [libADLMIDI](https://github.com/Wohlstand/libADLMIDI) 1.6.3 instead (in `software/lib/opl3/adlmidi/` since 2026-10-29; it was `adlmidi/` here): its MIDI sequencer, MIDI-to-OPL voice allocation and, with `OPL3_CHIP=dosbox`, DOSBox's OPL3 emulator (DBOPL); LGPL-2.1 / GPL (`software/lib/opl3/adlmidi/LICENSE*.txt`). The port was made on libADLMIDI and DBOPL. |
| The files | [PhysicsFS](https://icculus.org/physfs/) 3.2, in `physfs/`: the core, the directory and HOG archivers only, and a platform of our own (`physfs_platform_hirav.c`). zlib licence (`physfs/LICENSE.txt`). |
| The data | Parallax's, not free to give away, never committed (below). |

`DXX-Rebirth.app` links D1X statically, so as a whole it is GPL-3; the bundle says
"Parallax non-commercial, GPL-3" (`DXX-Rebirth.app/info.cfg`).

### Local changes

Every change to D1X is under `HIRAV` (55 files in `d1x/`), each speed change under
`HIRAV_FAST` as well, and each is commented `Hira-V:` in place. By kind:

1. **No exceptions** (built `-fno-exceptions`, no unwinder): every `throw` is
   `DXX_HIRAV_THROW`, a report and an exit (`hirav/dxxsconf.h`, `hirav/glue.cpp`). The two
   places upstream catches one (`similar/main/state.cpp`, `paging.cpp`) check first instead;
   `args.cpp` reports a bad argument where it finds it.
2. **No libstdc++ beyond its headers**: no `std::locale` (`inferno.cpp`), no
   `std::random_device` (`net_udp.cpp`), no iostreams (`scores.cpp`).
3. **Upstream bugs fixed** (each marked `Hira-V: fix:`):
   - `piggy.cpp`: each shareware sound was given the compressed length of the one before
     it (sound 0 silent, the rest noise).
   - `bmread.cpp`: a sound's name was looked up without its terminating NUL, so no sound
     was ever found by name.
   - `titles.cpp`: the title cards fade their palette, as the original did; upstream's
     black blend through the game palette's fade table gave bright specks.
4. **The platform**: 320×200 by default (`config.cpp`, `game.cpp`); 48 kHz stereo mixing
   (`digi_audio.cpp`); the music is `hirav/music.cpp`'s (`songs.cpp`, `songs.h`, `menu.cpp`);
   yields while a frame's time passes (`game.cpp`, `timer.cpp`); the HOG first in the
   search path (`inferno.cpp`); a vclip with too many frames reported and skipped rather
   than ending the game (`paging.cpp`); where a frame's time goes (`game.cpp`,
   `gamerend.cpp`).
5. **Speed** (`HIRAV_FAST`): the 4-pixel perspective texture mapper, the cached masked RLE
   blits, the palette reload skipped when nothing changed, 32-byte aligned allocations
   (`u_mem.h`), texture lines touched in one run (`ntmap.cpp`). See
   [software/ports/DXX-Rebirth/docs/DXX-Rebirth_Porting.md](docs/DXX-Rebirth_Porting.md).

libADLMIDI (in opl3.lib's `adl` engine): `HIRAV_FAST` speed changes to DBOPL (two-operator channels, bulk
`generate32`, baked rate tables in `dbopl_rates.h`), its read-only data for a pure library
(`DBOPL_PURE`: `dbopl_tables.h` and `constexpr` tables; a fixed library-wide error string, a
`constexpr` empty instrument), and one `std::abort()` for a `throw`. PhysicsFS: only the platform selection (`physfs_platforms.h`).

## The files

| File | What |
|---|---|
| `dxx-rebirth.cpp` | The frontend: the window, keys and pointer, the sound ring and its thread, the clock, the data folder, the test options. It implements `hirav/plat.h` and calls the game only to start it (`d1x_main`). |
| `hirav/plat.h` | All the game's side and the frontend share: the clock, the picture, input, sound. Plain C. |
| `hirav/sdl/`, `hirav/sdl_core.cpp` | The subset of SDL 1.2's interface D1X uses, ours (none of SDL's code): 8-bit surfaces, an event queue, the audio callback, `SDL_RWops` over memory, SDL_image's PCX reader. |
| `hirav/music.cpp` | Descent's HMP songs through opl3.lib, with the game's own instrument banks. |
| `hirav/compat.cpp` | The C and C++ library the game and PhysicsFS call (stdio to the console, `vsnprintf`, `sscanf`, `strtod`, `<string.h>`, `<ctype.h>`, `<time.h>`, libstdc++'s out-of-line parts, libgcc's float/64-bit conversions). |
| `hirav/sys.cpp`, `hirav/hv_sys.h` | Hira-V's files, clock and console for that library and PhysicsFS (freestanding, over libu). |
| `hirav/dxxsconf.h` | What DXX-Rebirth's SConstruct would write, by hand. |
| `hirav/glue.cpp` | What its build supplies besides the sources (the exception report, the build strings demos carry, the phase counters). |
| `hirav/net.cpp`, `hirav/net/` | Sockets that never open: the UDP game builds, and its menus say the network cannot be reached. |
| `physfs/physfs_platform_hirav.c` | PhysicsFS's platform, over `hv_sys.h`. |
| `host/` | The host reference: `dxhost.cpp`, `sys_host.c` (POSIX `hv_sys.h`), its `Makefile`. |
| `DXX-Rebirth.app/`, `icon.txt` | The bundle's skeleton and its icon. |

## Building and installing

`software/Makefile` (DXX-REBIRTH) builds the game, PhysicsFS and `hirav/` into
`software/build_out/<config>/ports/DXX-Rebirth/libdxx-rebirth.a`, and the frontend against it. The
game's units are hosted C++23 (`-std=gnu++23 -funsigned-char`, `int32_t` as `int`), compiled
against newlib's and libstdc++'s headers with neither linked; the frontend and `sys.cpp` are
freestanding, like every app. kconfig's menu links (`gen/kconfig.udlr.h`) are generated from
its own table by upstream's `generate-kconfig-udlr.py`, as SCons does. The app is a dynamic
program.

The built bundle is `build_out/<config>/ports/DXX-Rebirth/DXX-Rebirth.app`, and its zar form
`build_out/<config>/apps/packed/DXX-Rebirth.app`, which the installs put on a volume
(`BUNDLE_FORM=zar`, the default; `BUNDLE_FORM=dir` for the folder): `make install-apps
DEST=<volume>` copies it to `DEST/apps/`; `make disk` stages it in `/apps` of
`software/disk_out/<config>/`. Its base settings are
`software/disk/config/DXX-Rebirth/app.base.cfg`. Bundle figures (`info.cfg`): stack 256K (min
256K, max 512K), heap 32M (min 24M, max 48M); the program asks for a 256 KiB stack and a
32 MiB heap.

## The data

Parallax's, not free to give away, and kept out by `.gitignore` (`*.hog`, `*.pig`, `*.ham`,
missions, demos, pilots, saves): `descent.hog` and `descent.pig` from the shareware (1.4)
or the registered game, with any missions beside them. The app looks for `descent.hog` in
each `data` folder of the settings, in order, and takes the first that has it; with no
`data` line, `assets/descent/` in each of the system's data folders, in its order:
`/net/data/assets/descent/` then `/local/disks/sys/data/assets/descent/` (`dxx-rebirth.cpp`
`find_data`; the folders are `SYS_DIR`'s, Hira-V's docs/Directories.md). `software/disk/data/assets` is a committed link to the assets
kept outside the repository; `make disk` stages through it. The folder found is passed to
the game as `-hogdir`.

The game writes its own files (`descent.cfg`, pilots, saved games) where it thinks it is:
it is told it is in its home, the app's config folder as `SYS_DIR` names it (CONFIG + APP,
made if it is not there): `/local/disks/sys/config/DXX-Rebirth/`, or `/net/config/DXX-Rebirth/`
on a machine with no system volume (`find_home`). Its controls are kept there too.

## Settings: `/local/disks/sys/config/DXX-Rebirth/app.cfg` over `app.base.cfg`

```
data = /net/data/assets/descent/   where descent.hog is; one line a folder, in order
```

The base sets no `data` line: the system's data folders are the default (above).

The window opens where it was last, at the size and resolution it last had (`state.cfg`'s
`main.x`/`main.y`, `main.w`/`main.h` and `res`), else centred at the biggest whole scale that fits
(2× at most).

## How it runs

**The picture** is the game's palette indices (320×200 by default) in a `WM_INDEXED8` canvas view
with three buffers, the game's 256 colours the canvas palette's (written only when the game's
palette changes); the canvas is the picture's size, so the game's 64,000 bytes are all that is ever
copied, in one streamed `memcpy`. The window manager draws it at a SCALE (`software/apps/common/picture.hpp`):
Ctrl+F11 / Ctrl+F12 step it (¼ to 4×, RENDER's magnify or minify -- magnified, a big window for
little drawing; minified, smoothed), `--size` opens at one. A drag of the frame keeps the scale and
asks the game for the resolution that fills the window (the client area over the scale; 320×200 to
1280×960, the width a multiple of 4): the game takes it between frames while it is played (d1x
`game.cpp` `hirav_res_poll`, as its resolution menu applies one; in a menu it waits), and the
window is fitted round what it draws. The game's own resolution menu does the same.

**The clock.** A present waits for a free buffer of three, so the game runs at the
display's 60 frames a second at most (its VSync is on), and measures its own frame time.

**The sound**: the game's mixer at 48 kHz stereo (its 11,025 Hz sounds stepped and
interpolated), the music added under it, into a 4096-frame ring kept 3 display frames
ahead: a planar stream (`u::audio::Stream`, docs/Audio-Graph.md §9), its two planes split from the
interleaved frames. It is filled whenever the game presents, sleeps or polls for events, and by an
audio thread every 4 ms under the game's audio lock, so it keeps playing while a level
loads.

**The music**: each HMP song is turned into a MIDI file by D1X's `hmp2mid` and played by
opl3.lib (hvopl3's driver and chip by default) at 48 kHz, with the instrument banks the DOS game loaded into an FM
card: the pair `descent.sng` names for the song (the registered game), else `melodic.bnk`
and `drum.bnk` (the shareware). A song plays its `.hmq` (the FM arrangement) where there is
one, else its `.hmp`.

**Keys** go by position (USB usage) to the SDL keys D1X knows, for its menus and its own
keys (F-keys, Esc); any layout works. Pause is a key of its own.
**Flying** is the system's game controls (docs/Gamepads.md, "DXX-Rebirth (Descent)"): 35 button functions
(D1X's keyboard list and its weapon keys) and 6 axes, each bound to a key and/or a game controller's control, in
`/local/disks/sys/config/DXX-Rebirth/controls.cfg` (its defaults, D1X's keys, `controls.base.cfg`). Options >
Controls > "Game controls..." opens the system's dialog in place of D1X's keyboard menu; the
game reads them once a frame (`similar/main/kconfig.cpp` under `HIRAV`, `hirav/plat.h`
`plat_controls_*`). The pointer is passed to the game in picture coordinates. Losing focus
or events lets go of every key. The close box ends the game at once (its own Quit asks
first; its settings and pilot are saved as they change).

**The network**: none. The UDP game is built (upstream does not build without it) over
sockets that never open.

## Test options

Before any `--`, as the host reference has them, so a run can be held to it picture for
picture:

```
--input SCRIPT    keys by picture number: F:kp:KEY (down, up two pictures later), F:kd:KEY,
                  F:ku:KEY, F:type:TEXT (a key every four pictures, | a RETURN), comma-separated;
                  @FILE reads the script from a file (a command line is 200 bytes at most)
--frames N        the report, "dxx-rebirth: done", and out, after N pictures
--seconds N       ...or after N seconds
--fixed-clock     the host's clock: 1/60 s a picture, and only what the game sleeps besides
--res=WxH         the size the game draws
--size=WxH, --size=I:O, --size=auto   the window's scale to open at
```

Key names: `a`-`z`, `0`-`9`, `enter esc space tab bksp up down left right lctrl lshift lalt
f1`-`f12 kp8 kp2 kp4 kp6 pgup pgdn`, or the character itself.

## Speed

At window open the console says what 32 KiB costs to copy heap to heap and heap to canvas.
Every 5 s it gives the pictures, the game's time a picture, the waits for a buffer and the
sleeps, and a picture's frame wait, logic, 3D, 2D and copy. At exit it gives one line for
the whole run's level pictures, `dxx-rebirth: level N pictures: logic . 3D . 2D . copy . us`:
the one a timing run reads, since the 5 s lines are often garbled on the console
(`a4392812`).

On the board, a level picture at 320×200 (2026-10-19): the copy 2.45 → 0.69 ms, 3D
7.57 → 6.43 ms (`e08f1795`); 2D (cockpit, gauges, HUD) 2.24 → 1.88 ms, of which the
cockpit's redraw ~0.8 ms and the gauges' ~0.8 ms (`a4392812`). Menus: a frame, from 600 ms
(the palette reload skipped, `e08f1795`). The logic phase is not in the commits.

## Testing

The host reference, `host/` (`make -C software/ports/DXX-Rebirth/host`, GCC 16 by default):

- `dxhost`: the game as `DXX-Rebirth.app` builds it (`HIRAV_FAST`);
- `dxhost-ref` (`make ... ref`): without `HIRAV_FAST`, upstream's code paths.

`dxhost DATA_DIR FRAMES [OUT]` runs the game headless on a fixed clock (each present 1/60 s,
nothing else moving the clock but `SDL_Delay`): `OUT.txt` gets a line a frame (the frame, a
hash of its picture and palette, a hash of the sound since the last), `OUT.ppm` the last
picture. `DXHOST_INPUT` is the same key script as `--input`; `DXHOST_SNAP=N` a picture every
N frames; `DXHOST_RAW` the sound to `OUT.raw`. Every `HIRAV_FAST` change was held picture-
and sound-exact to `dxhost-ref`, and seen to fail on a planted bug (`e08f1795`, `a4392812`).
The script that compares the two runs is not committed.

## Not yet

- Board timings since the move to `software/ports/` and the USB-usage keys (it works on the
  board, 2026-10-26; the figures are the port's).
- An emulator test like `emu/tests/quicknes.sh`.
- Speed figures on the Blackhole (it works there, 2026-10-26).
- Network play: `hirav/net.cpp`'s sockets are stubs (none open), so the UDP game's menus say the network cannot be reached. (Game controllers work, through the system's game controls.)

## History

**First light** (`e08f1795`, 2026-10-19): the port, its sound and music, the host reference,
the first speed work. **The 2D phase** (`a4392812`, 2026-10-19): the cached masked RLE
blits. **The music** (`f4f21dd4`, 2026-10-19): each song's own banks and `.hmq`; the HOG
first in the search path. **Magnify** (`a136aadc`, 2026-10-20): `--1x`..`--4x` by the window
manager; the CPU's own 2x doubling and `--scale` gone (2026-10-27: `picture.hpp`'s scale and `--res`). **Data folders** (`0204fd29`,
2026-10-25): `/net/data/...` then `/sd/data/...` (from `/sd/descent/`, `/net/descent/`). <!-- sd-compat: history -->
**The system's folders** (2026-12-30, Hira-V ABI 0.29): the data folders and the game's home from
`SYS_DIR` (docs/Directories.md §9), as the old name of the system volume went.
