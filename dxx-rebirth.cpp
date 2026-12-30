// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// dxx-rebirth -- DXX-Rebirth.app: DXX-Rebirth's D1X engine playing Descent 1, in a
// window, software-rendered at the game's own 320 x 200.
//
//   DXX-Rebirth                   the game, from the data in the settings' folders
//   DXX-Rebirth -- ARGS...        ...with D1X's own arguments (-help lists them)
//
// THE TEST OPTIONS (before any --), as the host reference (host/dxhost.cpp) has
// them, so a run here can be held to it picture for picture:
//
//   --input SCRIPT    keys by picture number: F:kp:KEY (pressed), F:kd:KEY,
//                     F:ku:KEY, F:type:TEXT, comma-separated (dxhost.cpp's names);
//                     @FILE: the script from that file
//   --frames N        the report, "dxx-rebirth: done", and out, after N pictures
//   --seconds N       ...or after N seconds
//   --res=WxH         the size the game draws: 320x200 up to 1280x960, the width
//                     a multiple of 4 (its menu changes it, and a drag of the window's
//                     frame asks for the window's size; kept in state.cfg)
//   --size=WxH, --size=I:O, --size=auto
//                     the window's size to open at, instead of the last one --
//                     apps/common/picture.hpp (Ctrl+F11 / Ctrl+F12 step it)
//   --fixed-clock     the host's clock: 1/60 s a picture, and only what the
//                     game sleeps besides
//
// THE GAME is D1X (DXX-Rebirth/d1x/, DXX-Rebirth/README.hira-v.md): written against
// SDL 1.2, which here is a subset of our own (hirav/sdl/, hirav/sdl_core.cpp)
// over this file's few calls (hirav/plat.h): the window, the keys and the
// pointer, the sound, the clock. The game runs its own loop and calls them;
// this file never calls the game but to start it.
//
// THE DATA is Parallax's, not free to give away: descent.hog and descent.pig
// from the shareware (1.4) or the registered game, in a `data` folder of the
// settings. The game writes its own settings, pilots and saved games in its
// home: this app's config folder, as SYS_DIR names it (CONFIG + APP:
// /local/disks/sys/config/DXX-Rebirth/, or /net/config/DXX-Rebirth/ with no system volume).
//
// THE CONTROLS are the system's (lib/libu/upadmap.hpp; docs/Gamepads.md "Game controls"): the
// game's flying functions -- its keyboard ones, and six axes (pitch, turn, slide, bank, throttle)
// -- each bound to a game controller's control and/or a key, in controls.cfg in its home
// (until the dialog makes it, controls.base.cfg: D1X's default keys). Its Options > Controls >
// "Game controls..." opens the system's dialog (D1X's own key, joystick and weapon-key menus are
// gone). The game's kconfig reads them once a frame (hirav/plat.h, plat_controls_*); the mouse
// stays the game's.
//
// THE SETTINGS, /local/disks/sys/config/DXX-Rebirth/app.cfg over app.base.cfg (ucfg):
//
//   data = /net/data/assets/descent/ where descent.hog is; one line a folder, in order;
//                                    unset: assets/descent/ in each data folder (SYS_DIR)
//
// THE PICTURE is palette indices (WM_INDEXED8), the game's 256 colours the
// canvas palette's, in a canvas view the picture's own size, drawn by the window
// manager at the window's size (apps/common/picture.hpp: any drag, the window
// shrunk round the picture on release; Ctrl+F11 / Ctrl+F12 the next whole size,
// RENDER's magnify or minify) -- so the game's 64,000 bytes are all that is ever
// copied. The game's own resolution (--res, its menu) is the texture, shown at the
// scale the steps (or --size) set: a drag of the frame keeps that scale and asks the
// game for the resolution that fills the window (between its frames, while it is
// played), and the window is fitted round what it draws. Magnified: a big window for
// little drawing; minified: smoothed.
//
// THE CLOCK. The present paces the game (apps/common/pacer.hpp; its own cap is
// off, its VSync setting on): the next picture is begun as late as it can be and
// still be ready for the window manager's next take, so the game runs at the
// display's 60 frames a second at most, with the freshest input; a picture that
// takes a display frame or more is begun at once. The game measures its own
// frame time.
//
// THE SOUND: the game's mixer (48 kHz stereo, hirav's in digi_audio.cpp) and
// the music are run whenever the game presents, sleeps or looks for events,
// and by an audio thread every few milliseconds (it keeps playing while the
// game loads), to keep the ring a few display frames ahead.
#include "libu.hpp"
#include "audiostream.hpp"
#include "ucfg.hpp"
#include "picture.hpp"
#include "pacer.hpp"
#include "umutex.hpp"                 // include/ (the build gives -Iinclude)
#include "ui/fit.hpp"
#include "upadmap.hpp"                // the game controls (lib/libu)
#include "plat.h"
#include "SDL.h"

using namespace u;

HIRAV_THREADS(1, 65536);                   // the audio thread (kAudioStack)

HIRAV_STACK(262144);
// The game's data in memory (the PIG's bitmaps and sounds, a level, its
// robots' models), its 320 x 200 canvas, the sound ring.
HIRAV_HEAP(33554432);

int d1x_main(int argc, char *argv[]);
extern "C" char __image_start[];          // user/dyn.ld: where the loader put this image

namespace {

using i16 = int16_t;

constexpr u32 kBuffers = pacer::Frames::kBuffers;
constexpr u32 kRing = 4096;               // frames (left/right pairs): 5 display frames
constexpr u32 kAhead = 3;                 // display frames of sound kept in the ring
constexpr u32 kPath = 256;

void say(const char *s) { Line().s("dxx-rebirth: ").s(s).out(); }
void close_all();

// ---------------------------------------------------------------------------
//  The window
// ---------------------------------------------------------------------------
i32  g_win = -1;
u8*  g_canvas = nullptr;
u32  g_stride = 0;
u32  g_cw = 0, g_ch = 0;
usys::uaddr_t g_canvas_id = 0;            // the canvas view's texture: what a present names
picture::Window g_pic;                    // the window: the picture's view and its size
u32* g_palette = nullptr;                 // the canvas's (the GPU's) 256 entries
pacer::Frames g_frames;                   // its buffers and the pace (apps/common/pacer.hpp)
const Args *g_args = nullptr;             // umain's: --size, --res
i32  g_gw = 0, g_gh = 0;                  // the game's picture
i32  g_ox = 0, g_oy = 0;                  // where it is in the client
char g_title[usys::kTitleMax] = "DXX-Rebirth";   // until the game sets its own ("D1X-Rebirth ...")
ucfg::Cfg g_config;
ucfg::State *g_state = nullptr;

// Measured: the game's own time a picture (from the last present's return to
// this one's call), the copy into the canvas, and the waits for the display.
u32 g_presents = 0;
u64 g_copy_us = 0;
Clock g_returned{};                       // when the last present returned
u64 g_game_us = 0, g_span_game_us = 0;
u32 g_span_max_us = 0;
u64 g_span_wait_us = 0, g_span_sleep_us = 0;   // waiting for a buffer, in SDL_Delay
u64 g_span_copy_us = 0;
// The whole run's level pictures (a picture whose view took any time):
// what each phase took, for the one summary line a timing run reads.
u64 g_level_us[HIRAV_PHASES + 1] = {};     // the phases, then the copy
u64 g_phase_seen[HIRAV_PHASES] = {};       // hirav_phase_us at the last present
u32 g_level_pictures = 0;
u32 g_span_pictures = 0, g_span_sleeps = 0;
Clock g_span_start{};
bool g_span_started = false;

// For tests and benchmarks (THE TEST OPTIONS, above): a key script by picture
// number, a picture count to stop at, and the host reference's fixed clock.
struct Scripted { u32 frame; plat_event e; };
constexpr u32 kScript = 256;
Scripted g_script[kScript];
u32 g_script_n = 0, g_script_next = 0;
u32 g_stop_after = 0;                     // 0: run until closed
u32 g_stop_seconds = 0;                   // likewise
Clock g_started{};
bool g_fixed = false;
u64 g_fixed_us = 0;                       // the fixed clock (as host/dxhost.cpp's)
u32 g_looks = 0;

// Whole seconds since `t` (us_between is 32 bits: about 53 s at most)
u32 seconds_since(const Clock &t)
{
    const Clock now = clock();
    return t.per_us ? u32((now.ticks - t.ticks) / t.per_us / 1000000u) : 0u;
}

void layout()
{
    g_ox = i32(g_cw) > g_gw ? (i32(g_cw) - g_gw) / 2 & ~3 : 0;
    g_oy = i32(g_ch) > g_gh ? (i32(g_ch) - g_gh) / 2 : 0;
    for (u32 b = 0; b < kBuffers; ++b) memset(g_canvas + b * g_stride * g_ch, 0, g_stride * g_ch);
}

// ---------------------------------------------------------------------------
//  Events: kept here until the game asks (plat_poll)
// ---------------------------------------------------------------------------
constexpr u32 kEvents = 256;
plat_event g_events[kEvents];
u32 g_ev_head = 0, g_ev_count = 0;
i32 g_mouse_x = 0, g_mouse_y = 0;
bool g_down[256] = {};                    // keys held, by usage: let go when the focus goes

void post(const plat_event &e)
{
    if (g_ev_count == kEvents) return;
    g_events[(g_ev_head + g_ev_count++) % kEvents] = e;
}

// A key, by position (its USB usage, usys::HID_KEY_*), to the SDL key the game knows it by.
int sdl_key(u32 code)
{
    switch (code)
    {
    // letters
    case usys::HID_KEY_A: return SDLK_a; case usys::HID_KEY_B: return SDLK_b; case usys::HID_KEY_C: return SDLK_c; case usys::HID_KEY_D: return SDLK_d;
    case usys::HID_KEY_E: return SDLK_e; case usys::HID_KEY_F: return SDLK_f; case usys::HID_KEY_G: return SDLK_g; case usys::HID_KEY_H: return SDLK_h;
    case usys::HID_KEY_I: return SDLK_i; case usys::HID_KEY_J: return SDLK_j; case usys::HID_KEY_K: return SDLK_k; case usys::HID_KEY_L: return SDLK_l;
    case usys::HID_KEY_M: return SDLK_m; case usys::HID_KEY_N: return SDLK_n; case usys::HID_KEY_O: return SDLK_o; case usys::HID_KEY_P: return SDLK_p;
    case usys::HID_KEY_Q: return SDLK_q; case usys::HID_KEY_R: return SDLK_r; case usys::HID_KEY_S: return SDLK_s; case usys::HID_KEY_T: return SDLK_t;
    case usys::HID_KEY_U: return SDLK_u; case usys::HID_KEY_V: return SDLK_v; case usys::HID_KEY_W: return SDLK_w; case usys::HID_KEY_X: return SDLK_x;
    case usys::HID_KEY_Y: return SDLK_y; case usys::HID_KEY_Z: return SDLK_z;
    // digits
    case usys::HID_KEY_1: return SDLK_1; case usys::HID_KEY_2: return SDLK_2; case usys::HID_KEY_3: return SDLK_3; case usys::HID_KEY_4: return SDLK_4;
    case usys::HID_KEY_5: return SDLK_5; case usys::HID_KEY_6: return SDLK_6; case usys::HID_KEY_7: return SDLK_7; case usys::HID_KEY_8: return SDLK_8;
    case usys::HID_KEY_9: return SDLK_9; case usys::HID_KEY_0: return SDLK_0;
    // punctuation
    case usys::HID_KEY_GRAVE: return SDLK_BACKQUOTE; case usys::HID_KEY_MINUS: return SDLK_MINUS; case usys::HID_KEY_EQUALS: return SDLK_EQUALS;
    case usys::HID_KEY_LBRACKET: return SDLK_LEFTBRACKET; case usys::HID_KEY_RBRACKET: return SDLK_RIGHTBRACKET; case usys::HID_KEY_BACKSLASH: return SDLK_BACKSLASH;
    case usys::HID_KEY_SEMICOLON: return SDLK_SEMICOLON; case usys::HID_KEY_APOSTROPHE: return SDLK_QUOTE; case usys::HID_KEY_COMMA: return SDLK_COMMA;
    case usys::HID_KEY_PERIOD: return SDLK_PERIOD; case usys::HID_KEY_SLASH: return SDLK_SLASH;
    // the rest of the main block
    case usys::HID_KEY_SPACE: return SDLK_SPACE; case usys::HID_KEY_TAB: return SDLK_TAB; case usys::HID_KEY_ENTER: return SDLK_RETURN;
    case usys::HID_KEY_BACKSPACE: return SDLK_BACKSPACE; case usys::HID_KEY_ESCAPE: return SDLK_ESCAPE; case usys::HID_KEY_CAPSLOCK: return SDLK_CAPSLOCK;
    case usys::HID_KEY_LSHIFT: return SDLK_LSHIFT; case usys::HID_KEY_RSHIFT: return SDLK_RSHIFT;
    case usys::HID_KEY_LCTRL: return SDLK_LCTRL; case usys::HID_KEY_RCTRL: return SDLK_RCTRL;
    case usys::HID_KEY_LALT: return SDLK_LALT; case usys::HID_KEY_RALT: return SDLK_RALT;
    case usys::HID_KEY_LGUI: return SDLK_LMETA; case usys::HID_KEY_RGUI: return SDLK_RMETA;
    // function keys
    case usys::HID_KEY_F1: return SDLK_F1; case usys::HID_KEY_F2: return SDLK_F2; case usys::HID_KEY_F3: return SDLK_F3; case usys::HID_KEY_F4: return SDLK_F4;
    case usys::HID_KEY_F5: return SDLK_F5; case usys::HID_KEY_F6: return SDLK_F6; case usys::HID_KEY_F7: return SDLK_F7; case usys::HID_KEY_F8: return SDLK_F8;
    case usys::HID_KEY_F9: return SDLK_F9; case usys::HID_KEY_F10: return SDLK_F10; case usys::HID_KEY_F11: return SDLK_F11; case usys::HID_KEY_F12: return SDLK_F12;
    // arrows and the block above them
    case usys::HID_KEY_UP: return SDLK_UP; case usys::HID_KEY_DOWN: return SDLK_DOWN;
    case usys::HID_KEY_LEFT: return SDLK_LEFT; case usys::HID_KEY_RIGHT: return SDLK_RIGHT;
    case usys::HID_KEY_INSERT: return SDLK_INSERT; case usys::HID_KEY_DELETE: return SDLK_DELETE;
    case usys::HID_KEY_HOME: return SDLK_HOME; case usys::HID_KEY_END: return SDLK_END;
    case usys::HID_KEY_PAGEUP: return SDLK_PAGEUP; case usys::HID_KEY_PAGEDOWN: return SDLK_PAGEDOWN;
    case usys::HID_KEY_PRINTSCREEN: return SDLK_PRINT;
    // the keypad
    case usys::HID_KEY_KP_0: return SDLK_KP0; case usys::HID_KEY_KP_1: return SDLK_KP1; case usys::HID_KEY_KP_2: return SDLK_KP2; case usys::HID_KEY_KP_3: return SDLK_KP3;
    case usys::HID_KEY_KP_4: return SDLK_KP4; case usys::HID_KEY_KP_5: return SDLK_KP5; case usys::HID_KEY_KP_6: return SDLK_KP6; case usys::HID_KEY_KP_7: return SDLK_KP7;
    case usys::HID_KEY_KP_8: return SDLK_KP8; case usys::HID_KEY_KP_9: return SDLK_KP9; case usys::HID_KEY_KP_PERIOD: return SDLK_KP_PERIOD;
    case usys::HID_KEY_KP_PLUS: return SDLK_KP_PLUS; case usys::HID_KEY_KP_MINUS: return SDLK_KP_MINUS; case usys::HID_KEY_KP_MULTIPLY: return SDLK_KP_MULTIPLY;
    case usys::HID_KEY_KP_DIVIDE: return SDLK_KP_DIVIDE; case usys::HID_KEY_KP_ENTER: return SDLK_KP_ENTER;
    case usys::HID_KEY_NUMLOCK: return SDLK_NUMLOCK; case usys::HID_KEY_SCROLLLOCK: return SDLK_SCROLLOCK;
    }
    return SDLK_UNKNOWN;
}

// The game controls (plat_controls_*): their names, in plat.h's order, an axis ":axis".
const char *const kControls[PLAT_CTL_COUNT] = {
    "Pitch forward", "Pitch backward", "Turn left", "Turn right",
    "Slide on", "Slide left", "Slide right", "Slide up", "Slide down",
    "Bank on", "Bank left", "Bank right",
    "Fire primary", "Fire secondary", "Fire flare", "Accelerate", "Reverse",
    "Drop bomb", "Rear view", "Cruise faster", "Cruise slower", "Cruise off",
    "Automap", "Cycle primary", "Cycle secondary",
    "Select laser", "Select vulcan", "Select spreadfire", "Select plasma", "Select fusion",
    "Select concussion", "Select homing", "Select proximity", "Select smart", "Select mega",
    "Pitch:axis", "Turn:axis", "Slide horizontal:axis", "Slide vertical:axis", "Bank:axis", "Throttle:axis",
};
upadmap::Input *g_controls = nullptr;

// A key to the controls too: its usage, held or let go (a script's keys have no modifiers).
void control_key(u32 usage, bool down, u32 flags = 0)
{
    if (!g_controls || !usage) return;
    usys::WmEvent e{};
    e.type = usys::WM_EV_KEY;
    e.a = usage;
    e.y = (down ? usys::KEY_PRESSED : 0u) | flags;
    g_controls->key(e);
}

void key(const usys::WmEvent &e)
{
    if (g_pic.key(e)) return;                         // Ctrl+F11 / Ctrl+F12: the next whole size (picture.hpp)
    if (g_controls) g_controls->key(e);
    using namespace usys;
    plat_event p{};
    const bool down = e.y & KEY_PRESSED;
    if (e.x == KEY_PAUSE)
        p.key = SDLK_PAUSE;
    else
    {
        const u32 code = usys::key_usage(e.a);
        p.key = sdl_key(code);
        if (!(e.y & KEY_REPEAT)) g_down[code] = down;
    }
    if (p.key == SDLK_UNKNOWN) return;
    p.type = down ? PLAT_KEY_DOWN : PLAT_KEY_UP;
    p.repeat = (e.y & KEY_REPEAT) != 0;
    p.unicode = down && e.b < 0x100 ? i32(e.b) : 0;
    post(p);
}

void release_all()
{
    if (g_controls) g_controls->all_up();
    for (u32 c = 0; c < 256; ++c)
        if (g_down[c])
        {
            g_down[c] = false;
            plat_event p{};
            p.type = PLAT_KEY_UP;
            p.key = sdl_key(c);
            if (p.key != SDLK_UNKNOWN) post(p);
        }
}

// The pointer, in the game's picture.
void pointer(const usys::WmEvent &e)
{
    // the client area's coordinates to the canvas's (wm_map: the view's place and size)
    usys::WmPoint m{};
    wm_map(g_win, 0, e.x, e.y, &m);
    const i32 x = m.tx - g_ox, y = m.ty - g_oy;
    plat_event p{};
    p.x = x;
    p.y = y;
    if (e.type == usys::WM_EV_MOVE)
    {
        p.type = PLAT_MOUSE_MOVE;
        p.dx = x - g_mouse_x;
        p.dy = y - g_mouse_y;
        p.buttons = i32(e.a & 7u);
    }
    else
    {
        const u32 changed = e.b & 7u;
        if (!changed) return;
        p.type = e.type == usys::WM_EV_DOWN ? PLAT_MOUSE_DOWN : PLAT_MOUSE_UP;
        // plat: 1 left, 2 middle, 3 right; the window manager: bit 0 left, 1 right, 2 middle
        p.button = changed & 1u ? 1 : changed & 4u ? 2 : 3;
    }
    g_mouse_x = x;
    g_mouse_y = y;
    post(p);
}


void events(bool block)
{
    usys::WmEvent ev[16];
    for (u32 flags = block ? usys::WM_WAIT_BLOCK : 0u;; flags = 0)
    {
        const i32 n = g_pic.wait(ev, 16, flags);   // (less the toolkit's: picture.hpp)
        if (n <= 0) return;
        for (i32 i = 0; i < n; ++i)
        {
            const usys::WmEvent &e = ev[i];
            switch (e.type)
            {
            case usys::WM_EV_KEY: key(e); break;
            case usys::WM_EV_MOVE: case usys::WM_EV_DOWN: case usys::WM_EV_UP: pointer(e); break;
            case usys::WM_EV_SHOWN: g_frames.on_shown(u32(e.x)); break;
            case usys::WM_EV_FRAME: g_frames.on_frame(u32(e.x), e.b); break;
            case usys::WM_EV_RESIZED: g_pic.resized(e); break;
            case usys::WM_EV_CLOSE:
                // the close box ends it at once (the game's own Quit asks first;
                // its settings and pilot are saved as they change)
                close_all();
                exit(0);
            case usys::WM_EV_FOCUS: if (!e.a) release_all(); break;
            case usys::WM_EV_LOST: release_all(); break;
            }
        }
        if (n < 16) return;
    }
}

// ---------------------------------------------------------------------------
//  The picture
// ---------------------------------------------------------------------------
// The game's picture into the canvas -- always 1:1: the window manager draws it
// at the window's size (RENDER's magnify or minify across). Both are
// DDR; the game's rows are 320 bytes, 32-byte aligned (hirav/sdl_core.cpp),
// and a canvas row's stride is a multiple of 32, so in a window the picture's
// size the two are the same contiguous 64,000 bytes: one memcpy, which
// streams it (memword.hpp, docs/Memcpy_Resample.md).
void copy_picture(u8 *base, const u8 *pixels, u32 pitch, u32 rows, u32 cols)
{
    if (pitch == cols && g_stride == cols)
        memcpy(base, pixels, rows * cols);
    else
        for (u32 y = 0; y < rows; ++y)
            memcpy(base + y * g_stride, pixels + y * pitch, cols);
}

// ---------------------------------------------------------------------------
//  The sound ring
// ---------------------------------------------------------------------------
// Stereo, 16-bit: a planar stream (u::audio::Stream, docs/Audio-Graph.md §9), its two planes kRing frames each.
constinit u::audio::Stream g_snd;
u32 g_per = 800;                          // frames a display frame

// A canvas view w x h for the game's picture (the window's view 0, a new texture replacing any
// before it), its buffers black.
bool make_canvas(i32 w, i32 h)
{
    usys::WmCanvas cq{};
    cq.w = u32(w); cq.h = u32(h); cq.flags = usys::WM_INDEXED8; cq.buffers = kBuffers;
    if (!g_pic.canvas(cq, "dxx-rebirth")) return false;
    g_canvas = reinterpret_cast<u8 *>(uintptr_t(cq.canvas));
    g_canvas_id = cq.canvas;
    g_stride = cq.stride;
    g_cw = u32(w);
    g_ch = u32(h);
    g_palette = reinterpret_cast<u32 *>(uintptr_t(cq.palette));
    for (u32 i = 0; i < 256; ++i) g_palette[i] = 0xFF000000u;
    g_frames.reset();
    return true;
}

bool open_window(i32 w, i32 h)
{
    usys::WmCreate req{};
    req.bg = 0xFF000000u;                                           // the filler round the picture while it is resized
    req.flags = usys::WM_FRAME_EVENTS;                              // the pace's (pacer.hpp)
    g_pic.game = true;                                              // a drag asks for another resolution
    if (!g_pic.open(req, u32(w), u32(h), *g_state, *g_args, "dxx-rebirth")) return false;
    g_win = g_pic.win;
    if (!make_canvas(w, h)) return false;
    g_pic.title(g_title);                    // shaped in the theme's UI font (ui.lib)
    layout();
    wm_present(g_win);                                              // the window shown
    // What a picture's copy costs here: 32 KiB heap to heap, then heap to the
    // canvas (the window manager's memory), the best of four of each.
    {
        constexpr u32 kProbe = 32768;
        u8 *a = static_cast<u8 *>(aligned_alloc(32, kProbe)), *c = static_cast<u8 *>(aligned_alloc(32, kProbe));
        const u32 room = g_stride * g_ch;
        if (a && c && room >= kProbe)
        {
            memset(a, 1, kProbe);
            u32 heap = ~0u, canvas = ~0u;
            for (u32 i = 0; i < 4; ++i)
            {
                Clock t0 = clock();
                memcpy(c, a, kProbe);
                const u32 h = us_between(t0, clock());
                t0 = clock();
                memcpy(g_canvas + (kBuffers - 1) * room, a, kProbe);
                const u32 v = us_between(t0, clock());
                if (h < heap) heap = h;
                if (v < canvas) canvas = v;
            }
            memset(g_canvas + (kBuffers - 1) * room, 0, kProbe);
            Line().s("dxx-rebirth: 32 KiB copied heap to heap in ").d(heap).s(" us, heap to canvas in ").d(canvas).s(" us").out();
        }
        free(a);
        free(c);
    }
    return true;
}

void close_all()
{
    g_snd.close();
    if (g_win >= 0)
    {
        if (g_state)
        {
            char r[24];                                // the size the game drew, for next time
            u32 n = 0;
            auto num = [&](u32 v) { char t[10]; u32 k = 0; do t[k++] = char('0' + v % 10u); while (v /= 10u); while (k) r[n++] = t[--k]; };
            num(u32(g_gw)); r[n++] = 'x'; num(u32(g_gh)); r[n] = 0;
            g_state->set("res", r);
            g_pic.save(*g_state);                      // where it was and how big
        }
        wm_destroy(g_win);
        g_win = -1;
    }
    if (const u32 n = g_level_pictures)
        Line().s("dxx-rebirth: level ").d(n).s(" pictures: logic ").d(u32(g_level_us[HIRAV_PHASE_LOGIC] / n))
              .s(" 3D ").d(u32(g_level_us[HIRAV_PHASE_3D] / n)).s(" 2D ").d(u32(g_level_us[HIRAV_PHASE_2D] / n))
              .s(" copy ").d(u32(g_level_us[HIRAV_PHASES] / n)).s(" us").out();
    if (g_presents)
        Line().s("dxx-rebirth: ").d(g_presents).s(" pictures, the game ").d(u32(g_game_us / g_presents))
              .s(" us each, the copy ").d(u32(g_copy_us / g_presents)).s(" us, ").d(g_frames.waits).s(" waits for the display, ")
              .d(g_frames.replaced).s(" replaced unseen, ").d(g_frames.late_count).s(" late").out();
}

// ---------------------------------------------------------------------------
//  Files: the data folder
// ---------------------------------------------------------------------------
bool exists(const char *path) { usys::Stat st{}; return stat(ustr(path), &st) == 0; }

void cat(char *d, u32 cap, const char *a, const char *b = "", const char *c = "")
{
    u32 n = 0;
    for (const char *s : {a, b, c}) while (*s && n + 1 < cap) d[n++] = *s++;
    d[n] = 0;
}

// The first `data` folder with descent.hog in it (a trailing slash added).
bool find_data(char *dir)
{
    bool found = false;
    auto look = [&](const char *d) {
        if (found) return;
        const u32 n = u::strlen(d);
        char path[kPath];
        cat(path, kPath, d, n && d[n - 1] == '/' ? "" : "/", "descent.hog");
        if (exists(path))
        {
            cat(dir, kPath, d, n && d[n - 1] == '/' ? "" : "/");
            found = true;
        }
    };
    ucfg::each_folder(g_config, "data", usys::DIR_DATA, "assets/descent/", look);
    return found;
}

// The game's home, where it keeps its own files (descent.cfg, pilots, saved games) and its
// controls: this app's config folder (SYS_DIR's CONFIG + APP), made if it is not there --
// /local/disks/sys/config/DXX-Rebirth/, or /net/config/DXX-Rebirth/ with no system volume.
// False if there is nowhere to write.
bool find_home(char *dir)
{
    return u::dir(usys::DIR_CONFIG, usys::DIR_APP | usys::DIR_WRITE | u::DIR_CREATE, dir, kPath) > 0;
}

// THE TEST OPTIONS' key names (host/dxhost.cpp's): a-z 0-9, enter esc space
// tab bksp up down left right lctrl lshift lalt f1-f12, or the character.
int key_by_name(const char *n, u32 len, i32 *unicode)
{
    static const struct { const char *name; int key; int ch; } names[] = {
        {"enter", SDLK_RETURN, 13}, {"esc", SDLK_ESCAPE, 27}, {"space", SDLK_SPACE, ' '}, {"tab", SDLK_TAB, 9},
        {"bksp", SDLK_BACKSPACE, 8}, {"up", SDLK_UP, 0}, {"down", SDLK_DOWN, 0}, {"left", SDLK_LEFT, 0},
        {"right", SDLK_RIGHT, 0}, {"lctrl", SDLK_LCTRL, 0}, {"lshift", SDLK_LSHIFT, 0}, {"lalt", SDLK_LALT, 0},
        {"f1", SDLK_F1, 0}, {"f2", SDLK_F2, 0}, {"f3", SDLK_F3, 0}, {"f4", SDLK_F4, 0}, {"f5", SDLK_F5, 0},
        {"f6", SDLK_F6, 0}, {"f7", SDLK_F7, 0}, {"f8", SDLK_F8, 0}, {"f9", SDLK_F9, 0}, {"f10", SDLK_F10, 0},
        {"f11", SDLK_F11, 0}, {"f12", SDLK_F12, 0}, {"kp8", SDLK_KP8, 0}, {"kp2", SDLK_KP2, 0},
        {"kp4", SDLK_KP4, 0}, {"kp6", SDLK_KP6, 0}, {"pgup", SDLK_PAGEUP, 0}, {"pgdn", SDLK_PAGEDOWN, 0},
    };
    *unicode = 0;
    for (const auto &k : names)
        if (u::strlen(k.name) == len && !memcmp(k.name, n, len)) { *unicode = k.ch; return k.key; }
    if (len != 1) return SDLK_UNKNOWN;
    const char c = n[0];
    *unicode = c;
    if (c >= 'A' && c <= 'Z') return SDLK_a + (c - 'A');
    if (c >= 'a' && c <= 'z') return SDLK_a + (c - 'a');
    if (c >= '0' && c <= '9') return SDLK_0 + (c - '0');
    if (c == '|') { *unicode = 13; return SDLK_RETURN; }
    switch (c)
    {
    case '-': return SDLK_MINUS; case '=': return SDLK_EQUALS; case '.': return SDLK_PERIOD;
    case ',': return SDLK_COMMA; case '/': return SDLK_SLASH; case ';': return SDLK_SEMICOLON;
    case ' ': return SDLK_SPACE;
    }
    return SDLK_UNKNOWN;
}

void add_key(u32 frame, int type, int key, i32 unicode)
{
    if (g_script_n == kScript) return;
    // kept in frame order (stable): an insertion
    u32 i = g_script_n++;
    while (i && g_script[i - 1].frame > frame) { g_script[i] = g_script[i - 1]; --i; }
    g_script[i] = Scripted{frame, plat_event{}};
    g_script[i].e.type = type;
    g_script[i].e.key = key;
    g_script[i].e.unicode = unicode;
}

// F:kp:KEY (down, up two pictures later), F:kd:KEY, F:ku:KEY, F:type:TEXT (a
// key every four pictures, | a RETURN), comma-separated. False if malformed.
bool parse_script(const char *s)
{
    while (*s)
    {
        const char *e = s;
        while (*e && *e != ',') ++e;
        const char *c1 = s;
        while (c1 < e && *c1 != ':') ++c1;
        const char *c2 = c1 < e ? c1 + 1 : e;
        while (c2 < e && *c2 != ':') ++c2;
        if (c2 >= e) return false;
        u32 f = 0;
        for (const char *d = s; d < c1; ++d) { if (*d < '0' || *d > '9') return false; f = f * 10 + u32(*d - '0'); }
        const char *op = c1 + 1, *arg = c2 + 1;
        const u32 oplen = u32(c2 - op), arglen = u32(e - arg);
        i32 uc;
        if (oplen == 4 && !memcmp(op, "type", 4))
        {
            for (u32 i = 0; i < arglen; ++i)
            {
                const int k = key_by_name(arg + i, 1, &uc);
                if (k == SDLK_UNKNOWN) return false;
                add_key(f + 4 * i, PLAT_KEY_DOWN, k, uc);
                add_key(f + 4 * i + 2, PLAT_KEY_UP, k, 0);
            }
        }
        else
        {
            const int k = key_by_name(arg, arglen, &uc);
            if (k == SDLK_UNKNOWN || oplen != 2) return false;
            if (!memcmp(op, "kp", 2)) { add_key(f, PLAT_KEY_DOWN, k, uc); add_key(f + 2, PLAT_KEY_UP, k, 0); }
            else if (!memcmp(op, "kd", 2)) add_key(f, PLAT_KEY_DOWN, k, uc);
            else if (!memcmp(op, "ku", 2)) add_key(f, PLAT_KEY_UP, k, 0);
            else return false;
        }
        s = *e ? e + 1 : e;
    }
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
//  plat.h: what SDL asks of the platform
// ---------------------------------------------------------------------------
extern "C" {

uint64_t plat_time_us(void)
{
    const Clock c = clock();
    return c.per_us ? c.ticks / c.per_us : 0u;
}

uint32_t plat_ticks_ms(void)
{
    if (g_fixed)
    {
        // host/dxhost.cpp's: a game watching the clock moves it, 250 us a
        // look after 8 with no present or sleep between them
        if (++g_looks > 8) g_fixed_us += 250;
        return u32(g_fixed_us / 1000u);
    }
    const Clock c = clock();
    return c.per_us ? u32(c.ticks / c.per_us / 1000u) : 0u;
}

void plat_delay_ms(uint32_t ms)
{
    events(false);
    // a 0 ms sleep is a yield (the game waiting out a frame by the clock)
    if (g_fixed) { if (ms) { g_fixed_us += u64(ms) * 1000u; g_looks = 0; } return; }
    if (!ms) { yield(); return; }
    const Clock t0 = clock();
    sleep_ms(ms);
    g_span_sleep_us += us_between(t0, clock());
    ++g_span_sleeps;
}

int plat_video_open(int w, int h)
{
    g_gw = w;
    g_gh = h;
    if (g_win < 0) return open_window(w, h) ? 0 : -1;
    if (u32(w) != g_cw || u32(h) != g_ch)
    {
        // another resolution (the game's menu, or a drag's): a texture its size, shown at the
        // same scale
        if (!make_canvas(w, h)) return -1;
        g_pic.rescale(u32(w), u32(h));
    }
    layout();
    return 0;
}

// --res=WxH, else the size it last drew (state.cfg's res): the game's resolution, over its own
// settings' (d1x config.cpp) -- if the game can draw it (hirav/sdl_core.cpp's modes).
// A drag's resolution (picture.hpp: the client area over the scale, the window kept at its
// scale), made one the game draws -- 4 pixels at a time across, 320 x 200 to 1280 x 960 --
// for the game to take between frames (d1x game.cpp hirav_res_poll); whatever it takes comes
// back as plat_video_open's, shown at the same scale.
int plat_res_wanted(int *w, int *h)
{
    u32 rw, rh;
    if (!g_pic.wanted(rw, rh)) return 0;
    rw = rw < 320u ? 320u : rw > 1280u ? 1280u : rw & ~3u;
    rh = rh < 200u ? 200u : rh > 960u ? 960u : rh;
    if (i32(rw) == g_gw && i32(rh) == g_gh) return 0;
    *w = i32(rw);
    *h = i32(rh);
    return 1;
}

int plat_res(int *w, int *h)
{
    i32 rw = 0, rh = 0;
    if (!g_args || !picture::res(*g_args, g_state, rw, rh, "dxx-rebirth")) return 0;
    if (!SDL_VideoModeOK(rw, rh, 8, 0))
    {
        Line().s("dxx-rebirth: --res: 320x200 to 1280x960, the width a multiple of 4, not ").d(u32(rw)).c('x').d(u32(rh)).out();
        return 0;
    }
    *w = rw;
    *h = rh;
    return 1;
}

void plat_present(const uint8_t *pixels, int pitch, const uint32_t *palette, int palette_changed)
{
    if (g_win < 0) return;
    const Clock called = clock();
    if (g_presents)
    {
        const u32 game = us_between(g_returned, called);
        g_game_us += game;
        g_span_game_us += game;
        if (game > g_span_max_us) g_span_max_us = game;
    }
    events(false);                                                  // the latest take (WM_EV_FRAME) before the pace's sum
    const u32 b = g_frames.free_buffer();
    if (b == kBuffers) return;                                      // (cannot be: pacer.hpp)
    const Clock t0 = clock();
    u8 *const base = g_canvas + b * g_stride * g_ch + u32(g_oy) * g_stride + u32(g_ox);
    const i32 rows = g_gh <= i32(g_ch) ? g_gh : i32(g_ch);
    const i32 cols = g_gw <= i32(g_cw) ? g_gw : i32(g_cw);
    copy_picture(base, pixels, u32(pitch), u32(rows), u32(cols));
    if (palette_changed)
        for (u32 i = 0; i < 256; ++i)
        {
            const u32 c = palette[i];
            g_palette[i] = 0xFF000000u | (c & 0xFFu) << 16 | (c & 0xFF00u) | (c >> 16 & 0xFFu);
        }
    const u32 copy = us_between(t0, clock());
    g_copy_us += copy;
    g_span_copy_us += copy;
    g_frames.present(g_win, b, g_canvas_id);
    ++g_presents;
    if (hirav_phase_us[HIRAV_PHASE_3D] != g_phase_seen[HIRAV_PHASE_3D])
    {
        for (u32 i = 0; i < HIRAV_PHASES; ++i) g_level_us[i] += hirav_phase_us[i] - g_phase_seen[i];
        g_level_us[HIRAV_PHASES] += copy;
        ++g_level_pictures;
    }
    for (u32 i = 0; i < HIRAV_PHASES; ++i) g_phase_seen[i] = hirav_phase_us[i];
    // every 5 s: what a picture took, and where the rest of the time went
    ++g_span_pictures;
    if (!g_span_started) { g_span_start = called; g_span_started = true; }
    const u32 span = us_between(g_span_start, clock());
    if (span >= 5000000u)
    {
        Line().s("dxx-rebirth: ").d(g_span_pictures).s(" pictures in ").d(span / 1000u).s(" ms: the game ")
              .d(u32(g_span_game_us / g_span_pictures)).s(" us a picture (max ").d(g_span_max_us).s("), waits for the display ")
              .d(u32(g_span_wait_us / 1000u)).s(" ms, sleeps ").d(g_span_sleeps).s(" for ").d(u32(g_span_sleep_us / 1000u))
              .s(" ms").out();
        const u32 n = g_span_pictures;
        Line().s("dxx-rebirth:   a picture: frame wait ").d(u32(hirav_phase_us[HIRAV_PHASE_WAIT] / n)).s(" us, logic ")
              .d(u32(hirav_phase_us[HIRAV_PHASE_LOGIC] / n)).s(", 3D ").d(u32(hirav_phase_us[HIRAV_PHASE_3D] / n))
              .s(", 2D ").d(u32(hirav_phase_us[HIRAV_PHASE_2D] / n)).s(", copy ").d(u32(g_span_copy_us / n)).out();
        for (u64 &p : hirav_phase_us) p = 0;
        for (u64 &p : g_phase_seen) p = 0;
        g_span_copy_us = 0;
        g_span_game_us = g_span_wait_us = g_span_sleep_us = 0;
        g_span_max_us = g_span_pictures = g_span_sleeps = 0;
        g_span_start = clock();
    }
    if (g_fixed)
    {
        g_looks = 0;
        const u64 t = u64(g_presents) * 1000000u / 60u;
        if (g_fixed_us < t) g_fixed_us = t;
    }
    while (g_script_next < g_script_n && g_script[g_script_next].frame <= g_presents)
    {
        const plat_event &e = g_script[g_script_next++].e;
        post(e);
        if (e.type == PLAT_KEY_DOWN || e.type == PLAT_KEY_UP)   // the controls hear it too, by its usage
            for (u32 u = 1; u < 256; ++u)
                if (sdl_key(u) == e.key) { control_key(u, e.type == PLAT_KEY_DOWN); break; }
    }
    if ((g_stop_after && g_presents >= g_stop_after) ||
        (g_stop_seconds && seconds_since(g_started) >= g_stop_seconds))
    {
        close_all();
        say("done");
        exit(0);
    }
    // the next picture: begun as late as it can be and be ready for its take (pacer.hpp)
    const u64 waited = g_frames.wait_us;
    g_frames.pace();
    g_span_wait_us += g_frames.wait_us - waited;
    g_returned = clock();
}

void plat_title(const char *title)
{
    cat(g_title, sizeof g_title, title);
    if (g_win >= 0) g_pic.title(g_title);                    // shaped in the theme's UI font (ui.lib)
}

void plat_cursor(int) { }

void plat_controls_begin(void) { if (g_controls) g_controls->poll(); }
int  plat_control_down(int f) { return g_controls && f >= 0 && f < PLAT_CTL_COUNT && g_controls->down(0, u32(f)); }
int  plat_control_axis(int f) { return g_controls && f >= 0 && f < PLAT_CTL_COUNT ? int(g_controls->axis(0, u32(f))) : 0; }
void plat_controls_end(void) { if (g_controls) g_controls->end_frame(); }
void plat_controls_release(void) { if (g_controls) g_controls->all_up(); }
void plat_controls_dialog(void)
{
    if (g_controls && g_controls->open_dialog("DXX-Rebirth", nullptr, 0) <= 0)
        Line().s("dxx-rebirth: the controls dialog would not start").out();
}

int plat_poll(plat_event *e)
{
    if (!g_ev_count) events(false);
    if (!g_ev_count) return 0;
    *e = g_events[g_ev_head];
    g_ev_head = (g_ev_head + 1) % kEvents;
    --g_ev_count;
    return 1;
}

}  // extern "C"

// THE AUDIO THREAD keeps the ring filled while the game is busy -- loading a
// level reads files for a second or more with no present, sleep or event poll
// to fill from -- as DOS's sound card interrupt did. It runs the same service
// the game's thread does (hirav/sdl_core.cpp audio_service, the game's mixer and
// the music), under the lock the game takes to change what is playing
// (SDL_LockAudio), every few milliseconds: the ring holds kAhead display frames.
constexpr u32 kAudioStack = 65536;     // the mixer's and the OPL3's blocks are on the stack
usys::Mutex g_audio_lock;
void (*g_service)(void) = nullptr;
volatile bool g_audio_quit = false, g_audio_done = false;
bool g_audio_thread = false;

void audio_thread(u32)
{
    while (!g_audio_quit)
    {
        g_service();
        sleep_ms(4);
    }
    g_audio_done = true;
}

extern "C" {

int plat_audio_open(int rate, int channels)
{
    if (rate != 48000 || channels != 2) return -1;
    u::audio::Stream::Config sc;                 // open zeroes the planes: an underrun plays silence, not old memory
    sc.channels = 2; sc.sample = u::audio::Sample::S16; sc.samples = kRing;
    const i32 e = g_snd.open(sc);
    if (e < 0) { Line().s("dxx-rebirth: no sound: ").d(e).out(); return -1; }
    g_per = g_snd.per_frame() ? g_snd.per_frame() : 800;
    return 0;
}

// Frames wanted: enough to keep kAhead display frames in the ring.
uint32_t plat_audio_room(void)
{
    if (!g_snd.is_open()) return 0;
    usys::AudioRing &h = g_snd.header();
    audio_space(&h, kRing);
    const u32 queued = h.write - __atomic_load_n(&h.read, __ATOMIC_ACQUIRE);
    const u32 want = kAhead * g_per;
    return queued < want ? want - queued : 0u;
}

void plat_audio_write(const int16_t *frames, uint32_t n)
{
    usys::AudioRing &h = g_snd.header();
    // the game's frames, interleaved, into the two planes (write, read and the planes counted in frames)
    const u32 room = audio_space(&h, kRing);
    if (n > room) n = room;
    const u32 w = h.write;
    int16_t *const l = g_snd.s16(0), *const r = g_snd.s16(1);
    for (u32 i = 0; i < n; ++i)
    {
        const u32 at = (w + i) % kRing;
        l[at] = frames[2 * i];
        r[at] = frames[2 * i + 1];
    }
    __atomic_store_n(&h.write, w + n, __ATOMIC_RELEASE);
}

void plat_audio_close(void)
{
    // the thread stopped first (it fills through g_snd), then the stream
    if (g_audio_thread)
    {
        g_audio_quit = true;
        for (u32 i = 0; i < 500 && !g_audio_done; ++i) sleep_ms(1);
        g_audio_thread = false;
    }
    g_snd.close();
}

void plat_audio_lock(void) { g_audio_lock.lock(); }
void plat_audio_unlock(void) { g_audio_lock.unlock(); }

// libmve's ring of movie sound: queued by the game's thread, played by the
// service on the audio thread (under g_audio_lock, then this; never the reverse).
usys::Mutex g_mve_lock;
void plat_mve_lock(void) { g_mve_lock.lock(); }
void plat_mve_unlock(void) { g_mve_lock.unlock(); }

void plat_audio_start(void (*service)(void))
{
    if (g_audio_thread || !g_snd.is_open()) return;
    g_service = service;
    g_audio_quit = false;
    g_audio_done = false;
    g_audio_thread = thread_spawn(audio_thread, 0, kAudioStack) >= 0;
    if (!g_audio_thread) Line().s("dxx-rebirth: no audio thread; the sound is filled from the game's").out();
}

}  // extern "C"

int umain(const Args &args)
{
    g_args = &args;
    g_config = ucfg::load_cfg(args);
    g_state = new ucfg::State(args);

    // The game writes where its program is: tell it it is in its home.
    static char data[kPath], prog[kPath], dir[kPath];
    if (!find_home(dir))
    {
        say("nowhere to keep the game's own files (no system volume and no /net)");
        return 1;
    }
    Line().s("dxx-rebirth: the game's own files in ").s(dir).out();
    // The controls: controls.cfg beside the game's files, or its base until the dialog makes it.
    static char controls[kPath];
    cat(controls, kPath, dir, "controls.cfg");
    g_controls = new upadmap::Input();
    g_controls->begin(controls, kControls, PLAT_CTL_COUNT, 1);
    if (!g_controls->load()) Line().s("dxx-rebirth: controls: neither ").s(controls).s(" nor its .base.cfg -- no keys").out();
    if (!find_data(data))
    {
        say("no descent.hog in the settings' data folders (assets/descent/ in each data folder by default)");
        return 1;
    }
    cat(prog, kPath, dir, "d1x-rebirth");
    Line().s("dxx-rebirth: data ").s(data).out();

    Line().s("dxx-rebirth: image at ").x(u32(uintptr_t(__image_start))).out();

    // D1X's arguments: after a "--", passed on as they are
    static char words[24][kPath];
    static char *argv[24];
    int argc = 0;
    argv[argc++] = prog;
    argv[argc++] = const_cast<char *>("-hogdir");
    argv[argc++] = data;
    bool pass = false;
    static char script[1024];
    for (u32 a = 1; a < args.count() && argc < 23; ++a)
    {
        char word[kPath] = {};
        args[a].copy_to(word, kPath - 1);
        if (!pass)
        {
            auto next = [&](char *to, u32 cap) { if (a + 1 < args.count()) to[args[++a].copy_to(to, cap - 1)] = 0; };
            if (word[0] == '-' && word[1] == '-' && !word[2]) pass = true;
            else if (!strcmp(word, "--input")) next(script, sizeof script);
            else if (!strcmp(word, "--fixed-clock")) g_fixed = true;
            else if (picture::is_option(args[a])) {}          // open_window's, plat_res's
            else if (!strcmp(word, "--frames") || !strcmp(word, "--seconds"))
            {
                char n[16] = {};
                next(n, sizeof n);
                u32 &v = word[2] == 'f' ? g_stop_after : g_stop_seconds;
                for (const char *d = n; *d >= '0' && *d <= '9'; ++d) v = v * 10 + u32(*d - '0');
            }
            else { Line().s("dxx-rebirth: what is ").s(word).s("? (--input SCRIPT, --frames N, --seconds N, --size=..., --res=WxH, --fixed-clock, -- D1X's own)").out(); return 2; }
            continue;
        }
        cat(words[argc], kPath, word);
        argv[argc] = words[argc];
        ++argc;
    }
    argv[argc] = nullptr;
    if (script[0] == '@')
    {
        // the script from a file (a command line is 200 bytes at most)
        const i32 fd = open(ustr(script + 1), usys::OPEN_RDONLY);
        const i32 n = fd >= 0 ? read(fd, script, sizeof script - 1) : -1;
        if (fd >= 0) close(fd);
        if (n < 0) { say("--input @FILE: not read"); return 2; }
        script[n] = 0;
        for (i32 i = n - 1; i >= 0 && (script[i] == '\n' || script[i] == '\r' || script[i] == ' '); --i) script[i] = 0;
    }
    if (script[0] && !parse_script(script)) { say("--input: F:kp|kd|ku:KEY or F:type:TEXT, comma-separated"); return 2; }

    g_started = clock();
    const int r = d1x_main(argc, argv);
    close_all();
    return r;
}
