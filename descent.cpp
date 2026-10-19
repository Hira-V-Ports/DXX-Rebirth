// descent -- Descent.app ("Descent"): DXX-Rebirth's D1X, Descent 1, in a
// window, software-rendered at the game's own 320 x 200.
//
//   Descent                       the game, from the data in the settings' folders
//   Descent -- ARGS...            ...with D1X's own arguments (descent -help lists them)
//
// THE TEST OPTIONS (before any --), as the host reference (host/dxhost.cpp) has
// them, so a run here can be held to it picture for picture:
//
//   --input SCRIPT    keys by picture number: F:kp:KEY (pressed), F:kd:KEY,
//                     F:ku:KEY, F:type:TEXT, comma-separated (dxhost.cpp's names);
//                     @FILE: the script from that file
//   --frames N        the report, "descent: done", and out, after N pictures
//   --seconds N       ...or after N seconds
//   --scale 1|2       the picture at 1x or 2x, over the scale setting
//   --fixed-clock     the host's clock: 1/60 s a picture, and only what the
//                     game sleeps besides
//
// THE GAME is D1X (Descent/d1x/, Descent/README.hira-v.md): written against
// SDL 1.2, which here is a subset of our own (hirav/sdl/, hirav/sdl_core.cpp)
// over this file's few calls (hirav/plat.h): the window, the keys and the
// pointer, the sound, the clock. The game runs its own loop and calls them;
// this file never calls the game but to start it.
//
// THE DATA is Parallax's, not free to give away: descent.hog and descent.pig
// from the shareware (1.4) or the registered game, in a `data` folder of the
// settings. The game writes its own settings, pilots and saved games beside
// this app's settings (/sd/config/Descent/).
//
// THE SETTINGS, /sd/config/Descent/app.cfg over app.base.cfg (ucfg):
//
//   data = /sd/descent/          where descent.hog is; one line a folder, in order
//   scale = auto                 the picture at 1x or 2x (auto: 2x if the screen holds it)
//
// THE PICTURE is palette indices (WM_INDEXED8), the game's 256 colours the
// canvas palette's. At 2x each pixel is doubled across (four of the A25's DSP
// byte unpacks a row word) and each row twice.
//
// THE CLOCK. A present waits for a free buffer of three, so the game runs at
// the display's 60 frames a second at most (its VSync setting is on), and
// measures its own frame time.
//
// THE SOUND: the game's mixer (48 kHz stereo, hirav's in digi_audio.cpp) is
// run whenever the game presents, sleeps or looks for events, to keep the
// ring a few display frames ahead.
#include "libu.hpp"
#include "../memword.hpp"
#include "ucfg.hpp"
#include "../umutex.hpp"
#include "ui/fit.hpp"
#include "plat.h"
#include "SDL.h"
#ifdef __riscv_dsp
#include <nds_intrinsic.h>
#endif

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

constexpr u32 kBuffers = 3;
constexpr u32 kRing = 4096;               // frames (left/right pairs): 5 display frames
constexpr u32 kAhead = 3;                 // display frames of sound kept in the ring
constexpr u32 kPath = 256;
constexpr u32 kExt = 0x100;               // keys.hpp: the E0 page of a Set-2 code

void say(const char *s) { Line().s("descent: ").s(s).out(); }
void close_all();

// ---------------------------------------------------------------------------
//  The window
// ---------------------------------------------------------------------------
i32  g_win = -1;
u8*  g_canvas = nullptr;
u32  g_stride = 0;
u32  g_cw = 0, g_ch = 0;
u32  g_canvas_id = 0;
u32* g_palette = nullptr;                 // the canvas's (the GPU's) 256 entries
i32  g_shown = -1;
u32  g_queue[kBuffers] = {};
u32  g_queued = 0;
u32  g_scale = 1;                         // 1 or 2
u32  g_scale_arg = 0;                     // --scale: 1 or 2 over the setting
i32  g_gw = 0, g_gh = 0;                  // the game's picture
i32  g_ox = 0, g_oy = 0;                  // where it is in the client
char g_title[usys::kTitleMax] = "Descent";
ucfg::Cfg g_config;
ucfg::State *g_state = nullptr;

// Measured: the game's own time a picture (from the last present's return to
// this one's call), the copy into the canvas, and the waits for a buffer.
u32 g_presents = 0, g_waits = 0;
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

bool busy(u32 b)
{
    if (i32(b) == g_shown) return true;
    for (u32 i = 0; i < g_queued; ++i) if (g_queue[i] == b) return true;
    return false;
}

u32 free_buffer()
{
    if (g_queued >= kBuffers - 1) return kBuffers;
    u32 b = 0;
    while (b < kBuffers && busy(b)) ++b;
    return b;
}

void on_shown(u32 b)
{
    u32 k = 0;
    while (k < g_queued && g_queue[k] != b) ++k;
    if (k == g_queued) return;
    for (u32 j = k + 1; j < g_queued; ++j) g_queue[j - k - 1] = g_queue[j];
    g_queued -= k + 1;
    g_shown = i32(b);
}

void layout()
{
    g_ox = i32(g_cw) > g_gw * i32(g_scale) ? (i32(g_cw) - g_gw * i32(g_scale)) / 2 & ~3 : 0;
    g_oy = i32(g_ch) > g_gh * i32(g_scale) ? (i32(g_ch) - g_gh * i32(g_scale)) / 2 : 0;
    for (u32 b = 0; b < kBuffers; ++b) memset(g_canvas + b * g_stride * g_ch, 0, g_stride * g_ch);
}

// ---------------------------------------------------------------------------
//  Events: kept here until the game asks (plat_poll)
// ---------------------------------------------------------------------------
constexpr u32 kEvents = 256;
plat_event g_events[kEvents];
u32 g_ev_head = 0, g_ev_count = 0;
i32 g_mouse_x = 0, g_mouse_y = 0;
bool g_down[512] = {};                    // Set-2 codes held: let go when the focus goes

void post(const plat_event &e)
{
    if (g_ev_count == kEvents) return;
    g_events[(g_ev_head + g_ev_count++) % kEvents] = e;
}

// A Set-2 code (E0 page at kExt) to the SDL key the game knows it by.
int sdl_key(u32 code)
{
    switch (code)
    {
    // letters
    case 0x1C: return SDLK_a; case 0x32: return SDLK_b; case 0x21: return SDLK_c; case 0x23: return SDLK_d;
    case 0x24: return SDLK_e; case 0x2B: return SDLK_f; case 0x34: return SDLK_g; case 0x33: return SDLK_h;
    case 0x43: return SDLK_i; case 0x3B: return SDLK_j; case 0x42: return SDLK_k; case 0x4B: return SDLK_l;
    case 0x3A: return SDLK_m; case 0x31: return SDLK_n; case 0x44: return SDLK_o; case 0x4D: return SDLK_p;
    case 0x15: return SDLK_q; case 0x2D: return SDLK_r; case 0x1B: return SDLK_s; case 0x2C: return SDLK_t;
    case 0x3C: return SDLK_u; case 0x2A: return SDLK_v; case 0x1D: return SDLK_w; case 0x22: return SDLK_x;
    case 0x35: return SDLK_y; case 0x1A: return SDLK_z;
    // digits
    case 0x16: return SDLK_1; case 0x1E: return SDLK_2; case 0x26: return SDLK_3; case 0x25: return SDLK_4;
    case 0x2E: return SDLK_5; case 0x36: return SDLK_6; case 0x3D: return SDLK_7; case 0x3E: return SDLK_8;
    case 0x46: return SDLK_9; case 0x45: return SDLK_0;
    // punctuation
    case 0x0E: return SDLK_BACKQUOTE; case 0x4E: return SDLK_MINUS; case 0x55: return SDLK_EQUALS;
    case 0x54: return SDLK_LEFTBRACKET; case 0x5B: return SDLK_RIGHTBRACKET; case 0x5D: return SDLK_BACKSLASH;
    case 0x4C: return SDLK_SEMICOLON; case 0x52: return SDLK_QUOTE; case 0x41: return SDLK_COMMA;
    case 0x49: return SDLK_PERIOD; case 0x4A: return SDLK_SLASH;
    // the rest of the main block
    case 0x29: return SDLK_SPACE; case 0x0D: return SDLK_TAB; case 0x5A: return SDLK_RETURN;
    case 0x66: return SDLK_BACKSPACE; case 0x76: return SDLK_ESCAPE; case 0x58: return SDLK_CAPSLOCK;
    case 0x12: return SDLK_LSHIFT; case 0x59: return SDLK_RSHIFT;
    case 0x14: return SDLK_LCTRL; case kExt | 0x14: return SDLK_RCTRL;
    case 0x11: return SDLK_LALT; case kExt | 0x11: return SDLK_RALT;
    case kExt | 0x1F: return SDLK_LMETA; case kExt | 0x27: return SDLK_RMETA;
    // function keys
    case 0x05: return SDLK_F1; case 0x06: return SDLK_F2; case 0x04: return SDLK_F3; case 0x0C: return SDLK_F4;
    case 0x03: return SDLK_F5; case 0x0B: return SDLK_F6; case 0x83: return SDLK_F7; case 0x0A: return SDLK_F8;
    case 0x01: return SDLK_F9; case 0x09: return SDLK_F10; case 0x78: return SDLK_F11; case 0x07: return SDLK_F12;
    // arrows and the block above them
    case kExt | 0x75: return SDLK_UP; case kExt | 0x72: return SDLK_DOWN;
    case kExt | 0x6B: return SDLK_LEFT; case kExt | 0x74: return SDLK_RIGHT;
    case kExt | 0x70: return SDLK_INSERT; case kExt | 0x71: return SDLK_DELETE;
    case kExt | 0x6C: return SDLK_HOME; case kExt | 0x69: return SDLK_END;
    case kExt | 0x7D: return SDLK_PAGEUP; case kExt | 0x7A: return SDLK_PAGEDOWN;
    case kExt | 0x7C: return SDLK_PRINT;
    // the keypad
    case 0x70: return SDLK_KP0; case 0x69: return SDLK_KP1; case 0x72: return SDLK_KP2; case 0x7A: return SDLK_KP3;
    case 0x6B: return SDLK_KP4; case 0x73: return SDLK_KP5; case 0x74: return SDLK_KP6; case 0x6C: return SDLK_KP7;
    case 0x75: return SDLK_KP8; case 0x7D: return SDLK_KP9; case 0x71: return SDLK_KP_PERIOD;
    case 0x79: return SDLK_KP_PLUS; case 0x7B: return SDLK_KP_MINUS; case 0x7C: return SDLK_KP_MULTIPLY;
    case kExt | 0x4A: return SDLK_KP_DIVIDE; case kExt | 0x5A: return SDLK_KP_ENTER;
    case 0x77: return SDLK_NUMLOCK; case 0x7E: return SDLK_SCROLLOCK;
    }
    return SDLK_UNKNOWN;
}

void key(const usys::WmEvent &e)
{
    using namespace usys;
    plat_event p{};
    const bool down = e.y & KEY_PRESSED;
    if (e.x == KEY_PAUSE)
        p.key = SDLK_PAUSE;
    else
    {
        const u32 code = e.a & 0x1FFu;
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
    for (u32 c = 0; c < 512; ++c)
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
    const i32 x = (e.x - g_ox) / i32(g_scale), y = (e.y - g_oy) / i32(g_scale);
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

void resized(const usys::WmEvent &e)
{
    g_canvas = reinterpret_cast<u8 *>(uintptr_t(e.a));
    g_canvas_id = e.a;
    g_stride = e.b & ~usys::WM_RESIZE_DONE;
    g_cw = u32(e.x);
    g_ch = u32(e.y);
    layout();
    g_queued = 0;
    g_shown = -1;
}

void events(bool block)
{
    usys::WmEvent ev[16];
    for (u32 flags = block ? usys::WM_WAIT_BLOCK : 0u;; flags = 0)
    {
        const i32 n = wm_wait(ev, 16, flags);
        if (n <= 0) return;
        for (i32 i = 0; i < n; ++i)
        {
            const usys::WmEvent &e = ev[i];
            switch (e.type)
            {
            case usys::WM_EV_KEY: key(e); break;
            case usys::WM_EV_MOVE: case usys::WM_EV_DOWN: case usys::WM_EV_UP: pointer(e); break;
            case usys::WM_EV_SHOWN: on_shown(u32(e.x)); break;
            case usys::WM_EV_RESIZED: resized(e); break;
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
//  The picture: one row of the game's, doubled across (2x)
// ---------------------------------------------------------------------------
void double_row(u32 *dst, const u32 *src, u32 words)
{
    for (u32 i = 0; i < words; ++i)
    {
        const u32 w = src[i];
#ifdef __riscv_dsp
        // bytes 1,0 and 3,2 to halfwords, then each halfword's byte into both
        const u32 lo = __nds__zunpkd810(w), hi = __nds__zunpkd832(w);
        dst[2 * i] = lo | lo << 8;
        dst[2 * i + 1] = hi | hi << 8;
#else
        const u32 lo = (w & 0xFFu) | (w & 0xFF00u) << 8, hi = (w >> 16 & 0xFFu) | (w >> 24) << 16;
        dst[2 * i] = lo | lo << 8;
        dst[2 * i + 1] = hi | hi << 8;
#endif
    }
}

// The game's picture into the canvas. Both are DDR, and the canvas is cold
// (the GPU read it last), so this is memcpy's streaming rule (memword.hpp,
// docs/Memcpy_Resample.md): lines brought in by loads in runs of one stream,
// then the work on lines that hit. The game's rows are 320 bytes -- ten cache
// lines -- 32-byte aligned (hirav/sdl_core.cpp), and a canvas row's stride is a
// multiple of 32, so at 1x in a window the picture's size the two are the same
// contiguous 64,000 bytes: one memcpy, which pipelines it. At 2x: groups of
// rows, about 4 KiB of canvas each -- the group's source touched, then its
// canvas rows (one run when they are contiguous), then widened and copied.
void copy_picture(u8 *base, const u8 *pixels, u32 pitch, u32 rows, u32 cols)
{
    if (g_scale != 2)
    {
        if (pitch == cols && g_stride == cols)
            memcpy(base, pixels, rows * cols);
        else
            for (u32 y = 0; y < rows; ++y)
                memcpy(base + y * g_stride, pixels + y * pitch, cols);
        return;
    }
    const u32 wide = 2 * cols;                         // a canvas row's bytes
    const u32 group = 4096 / (2 * wide) ? 4096 / (2 * wide) : 1;
    for (u32 y0 = 0; y0 < rows; y0 += group)
    {
        const u32 n = rows - y0 < group ? rows - y0 : group;
        const u8 *const src = pixels + y0 * pitch;
        u8 *const dst = base + 2 * y0 * g_stride;
        if (pitch == cols)
            memword::touch_lines(src, n * cols);
        else
            for (u32 y = 0; y < n; ++y) memword::touch_lines(src + y * pitch, cols);
        if (g_stride == wide)
            memword::touch_lines(dst, 2 * n * wide);
        else
            for (u32 y = 0; y < 2 * n; ++y) memword::touch_lines(dst + y * g_stride, wide);
        for (u32 y = 0; y < n; ++y)
        {
            u8 *const d0 = dst + 2 * y * g_stride;
            double_row(reinterpret_cast<u32 *>(d0), reinterpret_cast<const u32 *>(src + y * pitch), cols / 4);
            memword::copy_words(d0 + g_stride, d0, wide);
        }
    }
}

// ---------------------------------------------------------------------------
//  The sound ring
// ---------------------------------------------------------------------------
struct alignas(16) AudioBuf {
    usys::AudioRing h;
    i16 s[2 * kRing];                     // a stereo ring is counted in frames
};
AudioBuf *g_abuf = nullptr;
i32 g_stream = -1;
u32 g_per = 800;                          // frames a display frame

bool open_window(i32 w, i32 h)
{
    usys::WmCreate req{};
    usys::WmGeometry geo{};
    const bool have_geo = wm_geometry(-1, &geo) == 0;
    char scale[8] = "auto";
    if (g_scale_arg) scale[0] = char('0' + g_scale_arg), scale[1] = 0;
    else g_config.get("scale", scale, sizeof scale);
    g_scale = scale[0] == '1' ? 1 : 2;
    if (scale[0] != '1' && scale[0] != '2' && have_geo &&
        (geo.screen_w - geo.left - geo.right < 2 * w || geo.screen_h - geo.top - geo.bottom < 2 * h))
        g_scale = 1;
    req.w = u32(w) * g_scale;
    req.h = u32(h) * g_scale;
    req.bg = 0xFF000000u;
    req.flags = usys::WM_INDEXED8;
    req.buffers = kBuffers;
    if (have_geo)
    {
        ui::fit::Place p{-1, -1, i32(req.w), i32(req.h)};
        g_state->get("main.x", p.x);
        g_state->get("main.y", p.y);
        if (p.x < 0 && p.y < 0)
        {
            p.x = (geo.screen_w - (p.w + geo.left + geo.right)) / 2;
            p.y = (geo.screen_h - (p.h + geo.top + geo.bottom)) / 2;
        }
        p = ui::fit::window(p, ui::fit::Screen{geo.screen_w, geo.screen_h, geo.left, geo.top, geo.right, geo.bottom});
        req.x = p.x; req.y = p.y; req.w = u32(p.w); req.h = u32(p.h);
    }
    else
        req.flags |= usys::WM_PLACE_AUTO;
    g_win = wm_create(&req);
    if (g_win < 0) { Line().s("descent: no window: ").d(g_win).out(); return false; }
    g_canvas = reinterpret_cast<u8 *>(uintptr_t(req.canvas));
    g_stride = req.stride;
    g_cw = req.w;
    g_ch = req.h;
    g_palette = reinterpret_cast<u32 *>(uintptr_t(req.palette));
    for (u32 i = 0; i < 256; ++i) g_palette[i] = 0xFF000000u;
    wm_title(g_win, ustr(g_title));
    layout();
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
            Line().s("descent: 32 KiB copied heap to heap in ").d(heap).s(" us, heap to canvas in ").d(canvas).s(" us").out();
        }
        free(a);
        free(c);
    }
    return true;
}

void close_all()
{
    if (g_stream >= 0)
    {
        audio_close(g_stream);
        g_stream = -1;
    }
    if (g_win >= 0)
    {
        usys::WmGeometry geo{};
        if (wm_geometry(g_win, &geo) == 0 && g_state)
        {
            g_state->set("main.x", geo.x);
            g_state->set("main.y", geo.y);
            g_state->save();
        }
        wm_destroy(g_win);
        g_win = -1;
    }
    if (const u32 n = g_level_pictures)
        Line().s("descent: level ").d(n).s(" pictures: logic ").d(u32(g_level_us[HIRAV_PHASE_LOGIC] / n))
              .s(" 3D ").d(u32(g_level_us[HIRAV_PHASE_3D] / n)).s(" 2D ").d(u32(g_level_us[HIRAV_PHASE_2D] / n))
              .s(" copy ").d(u32(g_level_us[HIRAV_PHASES] / n)).s(" us").out();
    if (g_presents)
        Line().s("descent: ").d(g_presents).s(" pictures, the game ").d(u32(g_game_us / g_presents))
              .s(" us each, the copy ").d(u32(g_copy_us / g_presents)).s(" us, ").d(g_waits).s(" waits for a buffer").out();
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
    if (g_config.each("data", [&](const char *d, u32) { look(d); }) == 0)
    {
        look("/sd/descent/");
        look("/net/descent/");
    }
    return found;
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
    layout();
    return 0;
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
    events(false);
    u32 b;
    const Clock w0 = clock();
    while ((b = free_buffer()) == kBuffers)
    {
        ++g_waits;
        events(true);
        if (g_win < 0) return;
    }
    g_span_wait_us += us_between(w0, clock());
    const Clock t0 = clock();
    u8 *const base = g_canvas + b * g_stride * g_ch + u32(g_oy) * g_stride + u32(g_ox);
    const i32 rows = g_gh * i32(g_scale) <= i32(g_ch) ? g_gh : i32(g_ch) / i32(g_scale);
    const i32 cols = g_gw * i32(g_scale) <= i32(g_cw) ? g_gw : i32(g_cw) / i32(g_scale);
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
    if (wm_present(g_win, b, g_canvas_id) == 0)
        g_queue[g_queued++] = b;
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
        Line().s("descent: ").d(g_span_pictures).s(" pictures in ").d(span / 1000u).s(" ms: the game ")
              .d(u32(g_span_game_us / g_span_pictures)).s(" us a picture (max ").d(g_span_max_us).s("), waits for a buffer ")
              .d(u32(g_span_wait_us / 1000u)).s(" ms, sleeps ").d(g_span_sleeps).s(" for ").d(u32(g_span_sleep_us / 1000u))
              .s(" ms").out();
        const u32 n = g_span_pictures;
        Line().s("descent:   a picture: frame wait ").d(u32(hirav_phase_us[HIRAV_PHASE_WAIT] / n)).s(" us, logic ")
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
        post(g_script[g_script_next++].e);
    if ((g_stop_after && g_presents >= g_stop_after) ||
        (g_stop_seconds && seconds_since(g_started) >= g_stop_seconds))
    {
        close_all();
        say("done");
        exit(0);
    }
    g_returned = clock();
}

void plat_title(const char *title)
{
    cat(g_title, sizeof g_title, title);
    if (g_win >= 0) wm_title(g_win, ustr(g_title));
}

void plat_cursor(int) { }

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
    if (!g_abuf)
    {
        g_abuf = static_cast<AudioBuf *>(aligned_alloc(16, sizeof(AudioBuf)));
        if (!g_abuf) return -1;
    }
    g_abuf->h = usys::AudioRing{};
    memset(g_abuf->s, 0, sizeof g_abuf->s);   // an underrun plays silence, not old memory
    usys::AudioOpen ao{};
    ao.ring = u32(uintptr_t(g_abuf));
    ao.samples = kRing;
    ao.channels = 2;
    ao.volume = usys::AUDIO_UNITY;
    ao.pan = 0;
    g_stream = audio_open(&ao);
    if (g_stream < 0) { Line().s("descent: no sound: ").d(g_stream).out(); return -1; }
    g_per = ao.per_frame ? ao.per_frame : 800;
    return 0;
}

// Frames wanted: enough to keep kAhead display frames in the ring.
uint32_t plat_audio_room(void)
{
    if (g_stream < 0) return 0;
    usys::AudioRing &h = g_abuf->h;
    audio_space(&h, kRing);
    const u32 queued = h.write - __atomic_load_n(&h.read, __ATOMIC_ACQUIRE);
    const u32 want = kAhead * g_per;
    return queued < want ? want - queued : 0u;
}

void plat_audio_write(const int16_t *frames, uint32_t n)
{
    usys::AudioRing &h = g_abuf->h;
    // write, read and the ring's size are in frames: a frame is two samples
    const u32 room = audio_space(&h, kRing);
    if (n > room) n = room;
    const u32 w = h.write;
    for (u32 i = 0; i < n; ++i)
    {
        const u32 at = 2 * ((w + i) % kRing);
        g_abuf->s[at] = frames[2 * i];
        g_abuf->s[at + 1] = frames[2 * i + 1];
    }
    __atomic_store_n(&h.write, w + n, __ATOMIC_RELEASE);
}

void plat_audio_close(void)
{
    // the thread stopped first (it fills through g_stream), then the stream
    if (g_audio_thread)
    {
        g_audio_quit = true;
        for (u32 i = 0; i < 500 && !g_audio_done; ++i) sleep_ms(1);
        g_audio_thread = false;
    }
    if (g_stream >= 0) audio_close(g_stream);
    g_stream = -1;
}

void plat_audio_lock(void) { g_audio_lock.lock(); }
void plat_audio_unlock(void) { g_audio_lock.unlock(); }

void plat_audio_start(void (*service)(void))
{
    if (g_audio_thread || g_stream < 0) return;
    g_service = service;
    g_audio_quit = false;
    g_audio_done = false;
    g_audio_thread = thread_spawn(audio_thread, 0, kAudioStack) >= 0;
    if (!g_audio_thread) Line().s("descent: no audio thread; the sound is filled from the game's").out();
}

}  // extern "C"

int umain(const Args &args)
{
    g_config = ucfg::load_cfg(args);
    g_state = new ucfg::State(args);

    static char data[kPath], prog[kPath];
    if (!find_data(data))
    {
        say("no descent.hog in the settings' data folders (/sd/descent/, /net/descent/ by default)");
        return 1;
    }
    // The game writes where its program is: tell it it is in our settings' folder.
    const char *dir = "/sd/config/Descent/";
    if (!exists("/sd/config/Descent")) dir = "/net/config/Descent/";
    cat(prog, kPath, dir, "d1x-rebirth");
    Line().s("descent: data ").s(data).s(", the game's own files in ").s(dir).out();
    Line().s("descent: image at ").x(u32(uintptr_t(__image_start))).out();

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
            else if (!strcmp(word, "--scale"))
            {
                char n[8] = {};
                next(n, sizeof n);
                g_scale_arg = n[0] == '1' ? 1 : n[0] == '2' ? 2 : 0;
            }
            else if (!strcmp(word, "--frames") || !strcmp(word, "--seconds"))
            {
                char n[16] = {};
                next(n, sizeof n);
                u32 &v = word[2] == 'f' ? g_stop_after : g_stop_seconds;
                for (const char *d = n; *d >= '0' && *d <= '9'; ++d) v = v * 10 + u32(*d - '0');
            }
            else { Line().s("descent: what is ").s(word).s("? (--input SCRIPT, --frames N, --seconds N, --scale 1|2, --fixed-clock, -- D1X's own)").out(); return 2; }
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
