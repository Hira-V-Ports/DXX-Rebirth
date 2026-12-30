# Porting DXX-Rebirth (Descent) to Hira-V: what we learned

DXX-Rebirth's D1X (Descent 1) runs on Hira-V as `DXX-Rebirth.app`: software-rendered at
320×200, with its own sound and its HMP music on an emulated OPL3. The code and its README
are in [`software/ports/DXX-Rebirth/`](../README.hira-v.md). Commits:
`e08f1795` (the port), `a4392812` (the 2D phase), `f4f21dd4` (each song's banks, the HOG
first), all 2026-10-19; later `a136aadc` (the window manager's magnify), `6fa60e6a` (USB
usages), `f8efa0e1` (the move from `payload/Descent/`), `0204fd29` (data folders).

**Status (2026-10-26).** Tested working on both machines, the Tang and the Blackhole
(2026-10-26). Every speed figure here is a Tang board figure from the commits of the port
(2026-10-19); none has been taken since the move to `software/ports/`, and there are no
Blackhole figures. There is no emulator test; each speed change is held exact to a host
build of the same game (§7).

This is the record of how it was done: what the platform needed, what had to change, and
how each change was checked.

---

## 1. The shape of it

D1X is a large hosted C++ program written against SDL 1.2, with SCons generating its
configuration. Nothing of SDL is taken. The port has four layers:

- **the game**, `d1x/`: upstream's tree, the parts a software-rendered build uses
  (`common/`, `similar/`, `d1x-rebirth/main/`, and `d2x-rebirth/libmve/`, which it
  references). Every change under `HIRAV`, each speed change under `HIRAV_FAST` too.
- **SDL**, `hirav/sdl/` and `hirav/sdl_core.cpp`: the subset of SDL 1.2's interface D1X
  calls, written for this port: 8-bit surfaces each with its palette, an event queue with
  key and button state, the audio callback, `SDL_RWops` over memory, SDL_image's PCX
  reader. It is the same on Hira-V and on the host, so the two run the game the same way.
- **the platform**, `hirav/plat.h`: the few calls under that SDL (the clock, the picture,
  input, sound), plain C. `dxx-rebirth.cpp` implements them on Hira-V; `host/dxhost.cpp` on
  the host.
- **the files and C library**: PhysicsFS 3.2 (`physfs/`: the directory and HOG archivers
  only, with a platform of our own) over `hirav/hv_sys.h`; `hirav/compat.cpp` for the C
  and C++ library calls.

The frontend never calls the game but to start it (`d1x_main`, upstream's `main`
renamed by `-Dmain=d1x_main` on `inferno.cpp`). The game runs its own loop and calls the
platform.

**SCons' configuration, by hand.** `hirav/dxxsconf.h` is what SConstruct would write after
testing the compiler: little-endian, no alignment needed (`DXX_WORDS_NEED_ALIGNMENT 0`),
no OpenGL, no SDL_mixer, no joysticks, no screenshots, no editor, and the UDP multiplayer
code built, since upstream does not build without it, over sockets that never open
(`hirav/net.cpp`). kconfig's menu links (`kconfig.udlr.h`) are generated from its own
table by upstream's `generate-kconfig-udlr.py`, as SCons does, in both builds.
`hirav/glue.cpp` supplies what the SCons build adds besides the sources: the build strings
demos carry (`g_descent_CXX = "Hira-V"`).

---

## 2. Hosted headers, no hosted library

The game is hosted C++23, compiled against newlib's and libstdc++'s **headers** with
neither library linked: their code addresses its data absolutely, which a program the
loader moves cannot have (QuickNES and FrodoC64 found the same). The app is a dynamic
program (`DYN_APPS`). The frontend and `hirav/sys.cpp` stay freestanding, over libu: libu's
headers need the freestanding `<cstdlib>`, so the hosted units cannot include them, and
`hv_sys.h` gives them plain C calls instead.

What the game still needs, and where it comes from:

- **libu**: the heap, `mem*`, `operator new/delete`, `__cxa_pure_virtual`.
- **64-bit division**: libu's (`software/lib/libu/div64.cpp`), as every program's.
- **`<math.h>`**: umath ([`umath.md`](../../../../docs/umath.md)), in every program. `compat.cpp` is built
  `-fno-math-errno`, so `sqrt` is the A25's `fsqrt.d`.
- **`hirav/compat.cpp`**, the rest:
  - stdio to the console a line at a time; `vsnprintf` with the formats the game uses
    (`%d %i %u %x %c %s %p %f`, flags, width, precision, `*`); `sscanf` for its settings
    files; stdio's file calls opening nothing;
  - `<string.h>`, `<ctype.h>`, `<stdlib.h>`, `<time.h>` (local time from the system's
    clock; 0 if it is not set);
  - `strtod` correctly rounded whenever the digits fit 2^53 and the power of ten is within
    10^±22, which covers every number the game reads (`bitmaps.tbl`, the console), so a
    value read here is the value the host reads;
  - libstdc++'s out-of-line parts the headers name: the red-black tree's rebalancing
    (`std::map`), the hash table's prime growth policy (`std::unordered_map`),
    `basic_string<char>`, `std::list`'s node links, `make_shared`'s tag, `steady_clock`,
    and the `std::__throw_*` (a report and an exit);
  - libgcc's double/float ↔ 64-bit integer conversions: libgcc's own read their constants
    by absolute address, which hvlink refuses;
  - `__sync_add/sub_and_fetch_4` for PhysicsFS's reference counts, as plain loads and
    stores: only the game's thread uses PhysicsFS (the audio thread plays from memory;
    songs are read on the game's thread).

  It is built `-fno-builtin -fno-tree-loop-distribute-patterns`, so its `strlen` and
  `memset` loops do not become calls to themselves.

**No exceptions.** The program is built `-fno-exceptions`; there is no unwinder. Every
`throw E` in the game is `DXX_HIRAV_THROW(E)`: the expression is named, not evaluated, and
`dxx_hirav_throw` reports it through the game's `Error` and ends. The game's error
classes derived from `std::logic_error`/`std::out_of_range` derive from an empty
`dxx_hirav_error` instead, so libstdc++'s exception classes are never linked. Where
upstream catches an exception (`state.cpp`, `paging.cpp`) the code checks first, and
`paging.cpp` reports a vclip with too many frames and skips its paging, as upstream's
catch does, rather than ending the game (`f4f21dd4`). libADLMIDI's one `throw` (now in
opl3.lib) is `std::abort()`.

**Smaller removals**: no `std::locale` (`inferno.cpp`: the "C" locale's behaviour by
hand), no `std::random_device` (`net_udp.cpp`), no iostreams (`scores.cpp`: the score's
digits by hand).

**Types.** newlib's riscv32 `int32_t` is `long`: the same 32 bits, but PhysicsFS's and the
game's types then disagree. Every unit of the game, its C library and PhysicsFS is built
with `int32_t` as `int` (`DXX_INT32` in `software/Makefile`), as on every host DXX-Rebirth
is written for. `char` is unsigned on RISC-V; both builds pass `-funsigned-char`, so the
host reference sees the same.

**The image.** The game's `.bss` is in its image, and that needed two platform changes
(`e08f1795`): `ufs.hpp`'s `kImageMax` raised to 16 MiB, and `dyn.ld` discarding
`.fini_array`/`.dtors` (static destructors, which nothing runs). The bundle asks for a
256 KiB stack and a 32 MiB heap (the PIG's bitmaps and sounds, a level, the robots'
models, the sound ring).

---

## 3. Files

PhysicsFS keeps its own archivers and search path; only its platform is ours
(`physfs_platform_hirav.c`, written to the contract in `physfs_internal.h` after the
POSIX one): files and directories through `hv_sys.h`, a mutex as a no-op (only the game's thread uses it),
no CD-ROMs. `hv_sys.h` is implemented twice: `hirav/sys.cpp` over libu (FAT dates turned
into seconds since 1970) and `host/sys_host.c` over POSIX.

**The data folder.** The app looks for `descent.hog` in each of the settings' `data`
folders (with none set, `assets/descent/` in each of `SYS_DIR`'s data folders:
`/net/data/assets/descent/` then `/local/disks/sys/data/assets/descent/`; before ABI 0.29 the
same two by hand, `0204fd29`) and passes the first to the game as `-hogdir`. A process has
no current folder, and the game writes beside its program, so it is told its program is
`d1x-rebirth` in its home, the app's config folder (`SYS_DIR`'s CONFIG + APP, made if it is
not there: `/local/disks/sys/config/DXX-Rebirth/`, or under `/net/config/` with no system
volume; the owner's decision, Hira-V's docs/Directories.md §13 question 9): its
`descent.cfg`, pilots and saves land beside the app's own settings. (Before ABI 0.29 the app
chose the card's folder only if it already existed, else `/net`'s.)

**The HOG first** (`f4f21dd4`). Upstream appends the HOG to the search path, so each file
the game opens is looked for in the write folder and the data folder first: a stat, a
failed open and a stat in each, some 750 before the first level, every one a FAT directory
walk over the card's SPI or a round trip on `/net`. Prepended, nearly every open hits the
HOG at once. Files not in it (the PIG, the pilot, the settings) are found where they were;
a loose file can no longer override one in the HOG.

---

## 4. The picture

The game draws 320×200 palette indices (D1X's default changed from 1024×768 in
`config.cpp`; `game.cpp`'s large screen mode to match). The window is `WM_INDEXED8` with
four buffers, the game's palette written into the canvas palette only when it changes.

**One copy, streamed.** The game's canvas is 32-byte aligned (`sdl_core.cpp`), rows of 320
bytes; a canvas row's stride is a multiple of 32. In a window the picture's size the two
are the same contiguous 64,000 bytes: one `memcpy`, which streams it (`memword.hpp`,
[`Memcpy_Resample.md`](../../../../docs/Memcpy_Resample.md)). The present went from 2.45 to 0.69 ms on the
board (`e08f1795`). At window open the app times 32 KiB copied heap to heap and heap to
canvas, best of four, and prints both.

**Bigger is the window manager's** (`a136aadc`): the picture is a canvas view drawn at a scale
(`software/apps/common/picture.hpp`, 2026-10-27; before that the canvas's render size, and
`WM_MAGNIFY` until 2026-10-26): Ctrl+F11 / Ctrl+F12 step it, `--size` opens at one. A drag keeps
the scale and asks the game for another resolution (`--res=WxH`, kept in `state.cfg`'s `res`);
the game applies it between frames (`hirav_res_poll`). Before all that the app doubled the
picture on the CPU (`--scale 1|2`); that path is gone, and the canvas never grows.

**Pacing** (`apps/common/pacer.hpp`, 2026-10-27; before that a present waited for a free buffer
of three). Four buffers, each present `WM_PRESENT_LATEST`. `WM_EV_FRAME`'s `b` says when the
window manager's frame took the presents waiting, so the next takes are known to the tick: the
next picture is begun at that take less what a picture takes (a decaying maximum) less 1.5 ms,
sleeping until then on a futex's timeout. The game runs at the display's 60 a second at most
(facing a wall it would draw 75), reads its input as close to the take as it can, and a picture
that takes a display frame or more is begun at once -- waiting instead for each take's
`WM_EV_FRAME`, which comes 2-4 ms after it, had held games near 60 a second to 30-45, as 3D
Demo was held to 42. The game measures its own frame time. Where the game
waits out a frame by the clock it now yields (`game.cpp`, `timer.cpp`: a 0 ms delay is a
`yield()`), so other processes run.

**The title cards' fade** is an upstream fix (`titles.cpp`): upstream blends a black
rectangle through `gr_fade_table`, which is built for the game's palette, not the card's
own, so near black the card's colours mapped to unrelated entries: bright specks. Here the
palette is faded (`gr_palette_fade_level`), as the original game did.

---

## 5. Sound and music

**The mixer** (`similar/arch/sdl/digi_audio.cpp`) is rewritten for 48 kHz 16-bit stereo,
the platform's own rate, so nothing resamples it again. Each 11,025 Hz sound is stepped at
11025/48000 of a sample a frame in 16.16 with linear interpolation between the two samples
it lies between; the volume and pan arithmetic is the 8-bit mixer's, kept to 16 bits. The
music is added under it.

Two upstream bugs had to go before the shareware's sounds were right (`e08f1795`):

- `piggy.cpp`: `SoundCompressed` was indexed after registering had advanced the count
  past the sound, so each shareware sound got the compressed length of the one before:
  sound 0 silent, the rest decompressed wrong (noise).
- `bmread.cpp`: the name looked up was a span into `"NAME.raw"`, and `piggy_find_sound`
  reads to the NUL, so no sound was ever found by name.

**The ring.** 4096 stereo frames (5 display frames), kept 3 display frames ahead
(`kAhead`); an underrun plays silence. It is filled whenever the game presents, sleeps or
polls for events, and by an audio thread every 4 ms (64 KiB stack: the mixer's and the
OPL3's blocks are on it) under `SDL_LockAudio`, which is the platform's mutex. A movie's sound is libmve's own ring,
queued by the game's thread and played by that service; upstream guards it with a
`std::mutex`, here the platform's `plat_mve_lock` (taken inside the audio lock on the
thread's side; until 2026-10-26 it was a no-op written for one thread). Loading a
level reads files for a second or more with no present, sleep or poll, so without the
thread the sound stopped; it plays the part DOS's sound card interrupt played. The host
reference fills only from the game's thread, on its clock.

**The music** (`hirav/music.cpp`). Upstream plays HMP through SDL_mixer or Windows' MIDI;
here `songs.cpp` calls `music.cpp`, and the music menu offers it (it needed SDL_mixer
before):

- D1X's `hmp2mid` makes a standard MIDI file of a song, and **opl3.lib** plays it
  (`software/lib/opl3/opl3.hpp`, [MIDI.md](../../../../docs/MIDI.md) section 9; a system library in `/local/disks/sys/lib`,
  loaded with the game since 2026-10-29): libADLMIDI 1.6.3's sequencer and MIDI-to-OPL voice
  allocation, DOSBox's OPL3 emulator (DBOPL) at 48 kHz, with no embedded banks and only the
  DOSBox emulators on Hira-V. The host build links the same `lib/opl3/opl3.cpp` and libADLMIDI in,
  with Nuked and Opal compiled too. (Since then opl3.lib's default engine is hvopl3's own MIDI
  driver and chip, `OPL3_ENGINE=drv`; libADLMIDI is `OPL3_ENGINE=adl`, kept for A/B comparison.)
  The move was held to the host reference: the same sound,
  byte for byte, 30 s of the title (with a planted change caught), and under the emulator the
  DAC the host's samples for 27 s.
- The instruments are Descent's own, what its DOS driver (HMI's SOS) loaded into an FM
  card: AdLib Visual Composer banks, a drum's key in its name record, with HMI's volume
  curve and deep tremolo and vibrato. Each song gets the pair `descent.sng` names for it
  (the registered game's melodic/drum and `ham-`, `int-`, `rick-` pairs, whose melodic
  banks use the OPL3's waveform 4); `melodic.bnk`/`drum.bnk` otherwise (`f4f21dd4`).
- A song plays its `.hmq` where there is one (the arrangement the DOS game played on OPL2
  and OPL3 cards), else its `.hmp` (the General MIDI one) (`f4f21dd4`).

**DBOPL's speed** (`HIRAV_FAST`, `e08f1795`): the two-operator FM channels, most of the
music, with both operators' state in registers for a block and their envelopes stepped
inline in `TemplateVolume`'s own arithmetic (a change of envelope state goes back through
the handler); pan hoisted; `generate32` a run at a time at the PCM rate rather than one
call through the resampler each frame; and `ComputeRateDependent`'s tables baked
(`dbopl_rates.h`: each is a simulation of every attack rate, about 130 M instructions on
the A25, which was a 0.4 s stall at the first song). The tables were printed by the code
itself, the same in the emulator and on the host.

---

## 6. Speed

All on the board, at 320×200, for a picture during a level (the commits' figures):

| | Before | After | Commit |
|---|---|---|---|
| The present (copy) | 2.45 ms | 0.69 ms | `e08f1795` |
| 3D (the view) | 7.57 ms | 6.43 ms | `e08f1795` |
| 2D (cockpit, gauges, HUD) | 2.24 ms | 1.88 ms | `a4392812` |
| A menu frame | 600 ms | a frame | `e08f1795` |

The logic phase's figure is not in the commits.

**Where the time goes is measured inside the game.** `hirav_phase_us` (`plat.h`) counts
microseconds in four phases: the frame timer's wait, the game's logic, the 3D view and the
2D (cockpit, gauges, HUD), added up in `game.cpp` and `gamerend.cpp` (the view's time taken
out of what `game.cpp` counts as 2D). The frontend prints them every 5 s and, at exit, one
line averaging every level picture (one whose view took any time):
`dxx-rebirth: level N pictures: logic . 3D . 2D . copy . us`. A timing run reads that line: the
5 s lines are often garbled on the console (`a4392812`).

**The board timing recipe** is built from the test options: `--fixed-clock` (the host's
clock), a key script with `--input @FILE` to fly a level the same way each time, and
`--frames N` to stop, then the exit line. The script used for the figures above is not
committed.

**The texture mapper** (`common/texmap/scanline.cpp`, `e08f1795`). Upstream's perspective
scanline divides twice a pixel. The port's *definition* (`HIRAV`, which the host reference
draws too) divides the texture coordinates out exactly only at span ends, every 4 screen
columns (x a multiple of 4, so a span is one aligned word), one single-precision
`65536/z` each, and interpolates in 16.16 texels between. A line on which that is not safe
(z not positive at both ends, u, v or z leaving 32 bits, or a texel coordinate past 2^14 at
either end) is drawn the exact way. `HIRAV_FAST`'s loop, with the divide pipelined under
the span, is held to that definition picture for picture. Upstream's exact scanline is kept
as `c_tmap_scanline_per_exact`.

**Texture lines touched first** (`ntmap.cpp`): a texture is read along the polygon's
diagonals, nearly a cold line a row, each a whole DDR round trip. When the texture changes
from the last polygon's, its lines are touched in one sequential run the memory bridge
prefetches (`memword::touch_lines`). Loads only.

**The masked RLE blits, cached** (`common/2d/bitblt.cpp`, `a4392812`). The cockpit (a
whole-screen RLE bitmap with a see-through window) and the gauges are redrawn every frame,
each row decoded every time. Now each bitmap is decoded once into a row of 255s (the
colour the expander leaves alone, so a byte not 255 is one it wrote) and kept with each
row's runs of written bytes; a blit copies the runs, clipped. Keyed by data, size, flags
and the row-length table; the 32 last used kept. 22,361 blits came from 15 decodes in the
test flight. A large cached blit is streamed: per ~4 KiB block the decoded rows' lines are
touched in one run, then the canvas rows', then copied. The masked copy goes a word at a
time where source and destination align: the 255 bytes found by the Andes `cmpeq8` (on the
host, Hacker's Delight's exact zero-byte test), kept from the destination. Knock-outs put
the cockpit's redraw at ~0.8 ms and the gauges' at ~0.8 ms of what is left.

**The palette reload skipped** (`similar/arch/sdl/gr.cpp`). A menu loads the same palette
every frame, and a load recomputes 256 nearest colours, rebuilds the colour map and
re-reads every colour font from its file: from the card or the network, every frame. A
load exactly like the last, with nothing it depends on changed since, is skipped. What it
depends on besides the palettes is counted where each changes: `hirav_palette_table_gen`
(`palette.cpp`), `hirav_font_gen` (`font.cpp`), `hirav_colors_gen` (`gr.cpp`). Menus went
from 600 ms a frame to a frame.

**Smaller ones**: every game allocation on a 32-byte boundary (`u_mem.h`), so bitmaps,
canvases and their rows start on a cache line; a same-size bitmap blit (a menu's
background) copied row by row; the mixer's block cleared only for the frames it uses.

**Misaligned access** was not a problem here: the build says no alignment is needed
(`DXX_WORDS_NEED_ALIGNMENT 0`), and the game reads its data files' fields directly. On the
X280, which traps misaligned accesses, the kernel emulates them
(`software/system/arch/misaligned.hpp`, from the QuickNES port); Descent runs there
(tested working, 2026-10-26).

---

## 7. Holding every change to upstream

`host/` builds the same game sources, the same PhysicsFS and the same SDL subset for the
host (`make -C software/ports/DXX-Rebirth/host`, GCC 16 by default), with `dxhost.cpp` in place
of the frontend:

- `dxhost`: the port as `DXX-Rebirth.app` has it (`HIRAV_FAST`);
- `dxhost-ref` (`make ... ref`): without `HIRAV_FAST`, upstream's code paths (with the
  `HIRAV` definitions, such as the 4-pixel texture mapper).

`dxhost DATA_DIR FRAMES [OUT]` runs the game headless on a **fixed clock**: each present is
1/60 s, nothing else moves the clock but `SDL_Delay`, and a game watching the clock moves
it 250 µs a look after 8 looks with no present or sleep between. `OUT.txt` gets a line a
frame: the frame, a hash of its picture and palette, and a hash of the sound made since the
last. `DXHOST_INPUT` is a key script by frame number (`F:kp:KEY`, `F:kd:`, `F:ku:`,
`F:type:TEXT`), `DXHOST_SNAP=N` a PPM every N frames, `DXHOST_RAW` the sound to a file.
The game's own files go in `OUT.user/`, emptied at the start.

**The rule** (`e08f1795`): each `HIRAV_FAST` change is picture- and sound-exact to
`dxhost-ref`, frame by frame, and was seen to fail on a planted bug. For the blits
(`a4392812`) the mutants were a row's last run dropped and the mask inverted. The
comparison script itself is not committed.

**The app takes the same options** (`--input`, `--frames`, `--seconds`, `--fixed-clock`),
with the same key names and the same fixed-clock rules, so a run on Hira-V can be held to
the host picture for picture. No emulator test does this yet.

---

## 8. Input

Keys come from the window manager as USB usages (`6fa60e6a`, which converted every port
from Set-2 codes) and are mapped by position to the SDL keys the game knows, so D1X's own
key settings apply on any layout. Pause comes as its own key. The character a key types
goes with its press (for the game's text entry). A key the kernel repeats is marked, and
`sdl_core.cpp` passes it on only while the game has key repeat on (`SDL_EnableKeyRepeat`). Losing focus or events (`WM_EV_LOST`) lets go of every key held. The pointer is
passed in picture coordinates (divided by the magnify, less the picture's offset), with
relative motion. The close box ends the game at once; its own Quit asks first, and its
settings and pilot are saved as they change. No joystick (`DXX_MAX_JOYSTICKS 0`).

---

## 9. Rules worth keeping

- **A small platform is enough for a large game.** SDL's interface as the game
  uses it, over `plat.h`, kept the frontend to one file and let a host build run the exact
  same game code.
- **A fixed clock makes a game deterministic**, and then every speed change can be held to
  upstream frame by frame, picture and sound.
- **Define the approximation, then optimize to it.** The 4-pixel texture mapper is a
  definition both builds draw; the fast loop is exact to it, not to upstream's exact
  divide.
- **A whole-path cost is often a file system's.** The search path order cost ~750 failed
  lookups before the first level; a menu's palette reload re-read fonts from the card every
  frame.
- **Sound needs its own thread when a game blocks.** Filling only from the game's loop
  stops the sound for every level load.

---

## 10. Open items

- **The board's figures**: it works on the Tang (2026-10-26), but no timing has been taken
  since the move to `software/ports/` (`f8efa0e1`) and the USB-usage keys (`6fa60e6a`).
- **An emulator test** like `emu/tests/quicknes.sh`, holding `DXX-Rebirth.app` to `dxhost`
  frame by frame, and a committed comparison script for `dxhost` against `dxhost-ref`.
- **The 2D phase**: the cockpit's redraw (~0.8 ms) and the gauges' (~0.8 ms) are most of
  the 1.88 ms left (`a4392812`).
- **3D**: 6.43 ms a level picture; no breakdown of it is in the commits.
- **The Blackhole**: tested working (2026-10-26); no speed figures taken there.
- **Network play**: the UDP game is built over sockets that never open; the system has a
  network stack now ([`TCP.md`](../../../../docs/TCP.md), [`Ethernet.md`](../../../../docs/Ethernet.md)).
