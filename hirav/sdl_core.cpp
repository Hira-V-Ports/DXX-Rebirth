// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// sdl_core.cpp -- SDL 1.2's interface as DXX-Rebirth uses it (hirav/sdl/),
// over the platform's few calls (hirav/plat.h) (Hira-V; not SDL, and none of
// its code). Built into the game, for Hira-V and the host reference alike:
// everything here is the same on both, so the two run the game the same way.
//
//   - surfaces: 8-bit, each with its own palette. The game draws into its
//     canvas surface, blits it whole to the screen surface and flips: the
//     flip presents the screen's pixels with the palette the blit carried.
//   - events: a queue the platform's events are put on by SDL_PumpEvents
//     (also by SDL_Flip and SDL_Delay), with the key and button state.
//   - sound: the game's callback, run whenever the platform wants frames --
//     from the game's thread when it presents, sleeps or looks for events, and
//     on Hira-V from an audio thread too (plat_audio_start), so SDL_LockAudio
//     is the platform's lock, held while the callback runs.
//   - SDL_RWops over memory, and SDL_image's reader for 8-bit PCX files.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "SDL.h"
#include "SDL_image.h"
#include "plat.h"

namespace {

SDL_Surface *s_screen;
char s_error[128];

// ---------------------------------------------------------------------------
//  Surfaces
// ---------------------------------------------------------------------------
struct Surface {
	SDL_Surface s;
	SDL_PixelFormat format;
	SDL_Palette palette;
	SDL_Color colors[256];
};

SDL_Surface *make_surface(int w, int h)
{
	Surface *const p = static_cast<Surface *>(calloc(1, sizeof(Surface)));
	if (!p)
		return nullptr;
	// 32-byte aligned (a cache line): the canvas is copied out whole every frame
	const size_t bytes = (size_t(w) * size_t(h) + 31) & ~size_t{31};
	p->s.pixels = aligned_alloc(32, bytes);
	if (!p->s.pixels)
	{
		free(p);
		return nullptr;
	}
	memset(p->s.pixels, 0, bytes);
	p->palette.ncolors = 256;
	p->palette.colors = p->colors;
	p->format.palette = &p->palette;
	p->format.BitsPerPixel = 8;
	p->format.BytesPerPixel = 1;
	p->s.format = &p->format;
	p->s.w = w;
	p->s.h = h;
	p->s.pitch = Uint16(w);
	return &p->s;
}

// The palette the screen last showed, as plat_present takes it.
uint32_t s_shown_palette[256];
bool s_palette_shown;

// ---------------------------------------------------------------------------
//  Events
// ---------------------------------------------------------------------------
constexpr unsigned kQueue = 256;
SDL_Event s_queue[kQueue];
unsigned s_head, s_count;
Uint8 s_keys[SDLK_LAST];
bool s_unicode, s_repeat;
int s_mouse_x, s_mouse_y, s_rel_x, s_rel_y;
Uint8 s_buttons;

void push(const SDL_Event &e)
{
	if (s_count == kQueue)
		return;			// full: dropped, as SDL drops them
	s_queue[(s_head + s_count++) % kQueue] = e;
}

Uint8 button_mask(int buttons)
{
	// plat: bit 0 left, 1 right, 2 middle; SDL: bit n-1 for button n
	return Uint8((buttons & 1 ? 1 : 0) | (buttons & 4 ? 2 : 0) | (buttons & 2 ? 4 : 0));
}

// ---------------------------------------------------------------------------
//  Sound
// ---------------------------------------------------------------------------
SDL_AudioSpec s_audio;
bool s_audio_open, s_audio_paused = true;
int16_t s_audio_buf[2048 * 2];

void audio_service()
{
	if (!s_audio_open)
		return;
	plat_audio_lock();
	const unsigned frame_bytes = 2u * s_audio.channels;
	const unsigned cap = sizeof s_audio_buf / frame_bytes;
	for (uint32_t room = plat_audio_room(); room;)
	{
		const unsigned n = room < cap ? room : cap;
		if (s_audio_paused)
			memset(s_audio_buf, 0, n * frame_bytes);
		else
			s_audio.callback(s_audio.userdata, reinterpret_cast<Uint8 *>(s_audio_buf), int(n * frame_bytes));
		plat_audio_write(s_audio_buf, n);
		room -= n;
	}
	plat_audio_unlock();
}

void pump()
{
	plat_event e;
	while (plat_poll(&e))
	{
		SDL_Event ev{};
		switch (e.type)
		{
			case PLAT_KEY_DOWN:
			case PLAT_KEY_UP:
			{
				const bool down = e.type == PLAT_KEY_DOWN;
				if (e.key <= 0 || e.key >= SDLK_LAST)
					break;
				if (down && e.repeat && !s_repeat)
					break;
				s_keys[e.key] = down;
				ev.key.type = Uint8(down ? SDL_KEYDOWN : SDL_KEYUP);
				ev.key.state = Uint8(down ? SDL_PRESSED : SDL_RELEASED);
				ev.key.keysym.sym = SDLKey(e.key);
				ev.key.keysym.unicode = Uint16(down && s_unicode ? e.unicode : 0);
				push(ev);
				break;
			}
			case PLAT_MOUSE_MOVE:
				s_mouse_x = e.x;
				s_mouse_y = e.y;
				s_rel_x += e.dx;
				s_rel_y += e.dy;
				s_buttons = button_mask(e.buttons);
				ev.motion.type = SDL_MOUSEMOTION;
				ev.motion.state = s_buttons;
				ev.motion.x = Uint16(e.x);
				ev.motion.y = Uint16(e.y);
				ev.motion.xrel = Sint16(e.dx);
				ev.motion.yrel = Sint16(e.dy);
				push(ev);
				break;
			case PLAT_MOUSE_DOWN:
			case PLAT_MOUSE_UP:
			{
				const bool down = e.type == PLAT_MOUSE_DOWN;
				if (e.button >= 1 && e.button <= 3)
				{
					const Uint8 bit = Uint8(1u << (e.button - 1));
					s_buttons = down ? Uint8(s_buttons | bit) : Uint8(s_buttons & ~bit);
				}
				ev.button.type = Uint8(down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP);
				ev.button.button = Uint8(e.button);
				ev.button.state = Uint8(down ? SDL_PRESSED : SDL_RELEASED);
				ev.button.x = Uint16(e.x);
				ev.button.y = Uint16(e.y);
				push(ev);
				break;
			}
			case PLAT_QUIT:
				ev.quit.type = SDL_QUIT;
				push(ev);
				break;
		}
	}
}

// ---------------------------------------------------------------------------
//  RWops over memory
// ---------------------------------------------------------------------------
int mem_seek(SDL_RWops *c, int offset, int whence)
{
	Uint8 *const base = c->hidden.mem.base, *const stop = c->hidden.mem.stop;
	Uint8 *p = whence == RW_SEEK_SET ? base + offset : whence == RW_SEEK_CUR ? c->hidden.mem.here + offset : stop + offset;
	if (p < base)
		p = base;
	if (p > stop)
		p = stop;
	c->hidden.mem.here = p;
	return int(p - base);
}

int mem_read(SDL_RWops *c, void *ptr, int size, int maxnum)
{
	if (size <= 0 || maxnum <= 0)
		return 0;
	const int avail = int(c->hidden.mem.stop - c->hidden.mem.here) / size;
	const int n = maxnum < avail ? maxnum : avail;
	memcpy(ptr, c->hidden.mem.here, size_t(n) * size_t(size));
	c->hidden.mem.here += n * size;
	return n;
}

int mem_write(SDL_RWops *c, const void *ptr, int size, int num)
{
	if (size <= 0 || num <= 0)
		return 0;
	const int avail = int(c->hidden.mem.stop - c->hidden.mem.here) / size;
	const int n = num < avail ? num : avail;
	memcpy(c->hidden.mem.here, ptr, size_t(n) * size_t(size));
	c->hidden.mem.here += n * size;
	return n;
}

int const_write(SDL_RWops *, const void *, int, int) { return 0; }
int mem_close(SDL_RWops *c) { SDL_FreeRW(c); return 0; }

SDL_RWops *from_mem(void *mem, int size, bool writable)
{
	SDL_RWops *const c = SDL_AllocRW();
	if (!c)
		return nullptr;
	c->seek = mem_seek;
	c->read = mem_read;
	c->write = writable ? mem_write : const_write;
	c->close = mem_close;
	c->hidden.mem.base = c->hidden.mem.here = static_cast<Uint8 *>(mem);
	c->hidden.mem.stop = static_cast<Uint8 *>(mem) + size;
	return c;
}

const SDL_version s_version{SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL};
const SDL_version s_image_version{SDL_IMAGE_MAJOR_VERSION, SDL_IMAGE_MINOR_VERSION, SDL_IMAGE_PATCHLEVEL};

}  // namespace

extern "C" {

// ---------------------------------------------------------------------------
//  Version, init, errors
// ---------------------------------------------------------------------------
const SDL_version *SDL_Linked_Version(void) { return &s_version; }
int SDL_Init(Uint32) { return 0; }
int SDL_InitSubSystem(Uint32) { return 0; }
void SDL_Quit(void) { }
const char *SDL_GetError(void) { return s_error; }
int SDL_putenv(char *) { return 0; }

void SDL_SetError(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s_error, sizeof s_error, fmt, ap);
	va_end(ap);
}

// ---------------------------------------------------------------------------
//  Time
// ---------------------------------------------------------------------------
Uint32 SDL_GetTicks(void) { return plat_ticks_ms(); }

void SDL_Delay(Uint32 ms)
{
	audio_service();
	plat_delay_ms(ms);
	audio_service();
}

// ---------------------------------------------------------------------------
//  Video
// ---------------------------------------------------------------------------
SDL_Surface *SDL_SetVideoMode(int width, int height, int, Uint32 flags)
{
	if (!SDL_VideoModeOK(width, height, 8, flags) || plat_video_open(width, height))
		return nullptr;
	if (s_screen)
		SDL_FreeSurface(s_screen);
	s_screen = make_surface(width, height);
	if (s_screen)
		s_screen->flags = flags;
	s_palette_shown = false;
	return s_screen;
}

// The game's own 320 x 200 up to 1280 x 960, 4 pixels at a time across (the window shows any of
// them at its scale: a drag of its frame asks for one, plat_res_wanted). The menu lists four.
int SDL_VideoModeOK(int width, int height, int, Uint32)
{
	return width >= 320 && width <= 1280 && width % 4 == 0 && height >= 200 && height <= 960 ? 8 : 0;
}

SDL_Rect **SDL_ListModes(SDL_PixelFormat *, Uint32)
{
	static SDL_Rect modes[] = {{0, 0, 640, 480}, {0, 0, 640, 400}, {0, 0, 320, 240}, {0, 0, 320, 200}};
	static SDL_Rect *list[] = {&modes[0], &modes[1], &modes[2], &modes[3], nullptr};
	return list;
}

SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int, Uint32, Uint32, Uint32, Uint32)
{
	SDL_Surface *const s = make_surface(width, height);
	if (s)
		s->flags = flags;
	return s;
}

void SDL_FreeSurface(SDL_Surface *surface)
{
	if (!surface)
		return;
	if (surface == s_screen)
		s_screen = nullptr;
	free(surface->pixels);
	free(reinterpret_cast<Surface *>(surface));
}

int SDL_SetColors(SDL_Surface *surface, SDL_Color *colors, int firstcolor, int ncolors)
{
	if (!surface || !surface->format->palette)
		return 0;
	SDL_Palette *const p = surface->format->palette;
	for (int i = 0; i < ncolors && firstcolor + i < p->ncolors; ++i)
		p->colors[firstcolor + i] = colors[i];
	return 1;
}

Uint32 SDL_MapRGB(const SDL_PixelFormat *fmt, Uint8 r, Uint8 g, Uint8 b)
{
	// the nearest entry, as SDL maps a colour into an 8-bit format
	const SDL_Palette *const p = fmt->palette;
	if (!p)
		return 0;
	Uint32 best = 0, best_d = ~0u;
	for (int i = 0; i < p->ncolors; ++i)
	{
		const int dr = p->colors[i].r - r, dg = p->colors[i].g - g, db = p->colors[i].b - b;
		const Uint32 d = Uint32(dr * dr + dg * dg + db * db);
		if (d < best_d)
		{
			best_d = d;
			best = Uint32(i);
		}
	}
	return best;
}

int SDL_FillRect(SDL_Surface *dst, SDL_Rect *r, Uint32 color)
{
	if (!dst)
		return -1;
	int x0 = 0, y0 = 0, x1 = dst->w, y1 = dst->h;
	if (r)
	{
		x0 = r->x; y0 = r->y; x1 = r->x + r->w; y1 = r->y + r->h;
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > dst->w) x1 = dst->w;
		if (y1 > dst->h) y1 = dst->h;
	}
	for (int y = y0; y < y1; ++y)
		memset(static_cast<Uint8 *>(dst->pixels) + y * dst->pitch + x0, int(color), size_t(x1 > x0 ? x1 - x0 : 0));
	return 0;
}

// Whole surfaces only (the game blits its canvas to the screen); the screen
// takes the canvas's palette with its pixels.
int SDL_BlitSurface(SDL_Surface *src, SDL_Rect *, SDL_Surface *dst, SDL_Rect *)
{
	if (!src || !dst)
		return -1;
	const int w = src->w < dst->w ? src->w : dst->w, h = src->h < dst->h ? src->h : dst->h;
	for (int y = 0; y < h; ++y)
		memcpy(static_cast<Uint8 *>(dst->pixels) + y * dst->pitch, static_cast<const Uint8 *>(src->pixels) + y * src->pitch, size_t(w));
	if (src->format->palette && dst->format->palette)
		memcpy(dst->format->palette->colors, src->format->palette->colors, sizeof(SDL_Color) * 256);
	return 0;
}

int SDL_Flip(SDL_Surface *screen)
{
	if (!screen)
		return -1;
	uint32_t pal[256];
	const SDL_Color *const c = screen->format->palette->colors;
	for (int i = 0; i < 256; ++i)
		pal[i] = uint32_t(c[i].r) << 16 | uint32_t(c[i].g) << 8 | c[i].b;
	const bool changed = !s_palette_shown || memcmp(pal, s_shown_palette, sizeof pal) != 0;
	if (changed)
	{
		memcpy(s_shown_palette, pal, sizeof pal);
		s_palette_shown = true;
	}
	audio_service();
	plat_present(static_cast<const uint8_t *>(screen->pixels), screen->pitch, s_shown_palette, changed);
	audio_service();
	pump();
	return 0;
}

void SDL_WM_SetCaption(const char *title, const char *) { if (title) plat_title(title); }
void SDL_WM_SetIcon(SDL_Surface *, Uint8 *) { }
int SDL_WM_ToggleFullScreen(SDL_Surface *) { return 0; }
SDL_Surface *SDL_LoadBMP(const char *) { return nullptr; }

int SDL_ShowCursor(int toggle)
{
	static int shown = 1;
	if (toggle != SDL_QUERY && toggle != shown)
	{
		shown = toggle;
		plat_cursor(toggle);
	}
	return shown;
}

SDL_GrabMode SDL_WM_GrabInput(SDL_GrabMode mode)
{
	static SDL_GrabMode grab = SDL_GRAB_OFF;
	if (mode != SDL_GRAB_QUERY)
		grab = mode;
	return grab;
}

// ---------------------------------------------------------------------------
//  Keys and events
// ---------------------------------------------------------------------------
int SDL_EnableUNICODE(int enable)
{
	const int was = s_unicode;
	if (enable >= 0)
		s_unicode = enable != 0;
	return was;
}

int SDL_EnableKeyRepeat(int delay, int) { s_repeat = delay != 0; return 0; }

Uint8 *SDL_GetKeyState(int *numkeys)
{
	if (numkeys)
		*numkeys = SDLK_LAST;
	return s_keys;
}

void SDL_PumpEvents(void)
{
	audio_service();
	pump();
}

int SDL_PeepEvents(SDL_Event *events, int numevents, SDL_eventaction action, Uint32)
{
	if (action == SDL_ADDEVENT)
	{
		for (int i = 0; i < numevents; ++i)
			push(events[i]);
		return numevents;
	}
	int n = 0;
	for (; n < numevents && unsigned(n) < s_count; ++n)
		events[n] = s_queue[(s_head + unsigned(n)) % kQueue];
	if (action == SDL_GETEVENT)
	{
		s_head = (s_head + unsigned(n)) % kQueue;
		s_count -= unsigned(n);
	}
	return n;
}

int SDL_PollEvent(SDL_Event *event)
{
	SDL_PumpEvents();
	if (!s_count)
		return 0;
	if (event)
	{
		*event = s_queue[s_head];
		s_head = (s_head + 1) % kQueue;
		--s_count;
	}
	return 1;
}

Uint8 SDL_GetMouseState(int *x, int *y)
{
	if (x)
		*x = s_mouse_x;
	if (y)
		*y = s_mouse_y;
	return s_buttons;
}

Uint8 SDL_GetRelativeMouseState(int *x, int *y)
{
	if (x)
		*x = s_rel_x;
	if (y)
		*y = s_rel_y;
	s_rel_x = s_rel_y = 0;
	return s_buttons;
}

// ---------------------------------------------------------------------------
//  Sound
// ---------------------------------------------------------------------------
int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained)
{
	if (!desired || !desired->callback || desired->format != AUDIO_S16SYS ||
		(desired->channels != 1 && desired->channels != 2))
	{
		SDL_SetError("only signed 16-bit mono or stereo");
		return -1;
	}
	if (plat_audio_open(desired->freq, desired->channels))
	{
		SDL_SetError("no sound");
		return -1;
	}
	s_audio = *desired;
	s_audio.silence = 0;
	s_audio.size = Uint32(s_audio.samples) * 2u * s_audio.channels;
	if (obtained)
		*obtained = s_audio;
	s_audio_open = true;
	s_audio_paused = true;
	plat_audio_start(audio_service);
	return 0;
}

void SDL_PauseAudio(int pause_on) { s_audio_paused = pause_on != 0; }
void SDL_LockAudio(void) { plat_audio_lock(); }
void SDL_UnlockAudio(void) { plat_audio_unlock(); }

void SDL_CloseAudio(void)
{
	if (!s_audio_open)
		return;
	s_audio_open = false;
	plat_audio_close();
}

// ---------------------------------------------------------------------------
//  RWops
// ---------------------------------------------------------------------------
SDL_RWops *SDL_RWFromMem(void *mem, int size) { return from_mem(mem, size, true); }
SDL_RWops *SDL_RWFromConstMem(const void *mem, int size) { return from_mem(const_cast<void *>(mem), size, false); }
SDL_RWops *SDL_AllocRW(void) { return static_cast<SDL_RWops *>(calloc(1, sizeof(SDL_RWops))); }
void SDL_FreeRW(SDL_RWops *area) { free(area); }

// ---------------------------------------------------------------------------
//  SDL_image: 8-bit PCX (ZSoft, version 5, RLE, one plane, the 256 colours
//  after the picture)
// ---------------------------------------------------------------------------
int IMG_Init(int flags) { return flags; }
void IMG_Quit(void) { }
const SDL_version *IMG_Linked_Version(void) { return &s_image_version; }

SDL_Surface *IMG_LoadPCX_RW(SDL_RWops *src)
{
	if (!src)
		return nullptr;
	const int start = SDL_RWtell(src);
	const int end = SDL_RWseek(src, 0, RW_SEEK_END);
	SDL_RWseek(src, start, RW_SEEK_SET);
	const int size = end - start;
	if (size < 128 + 769)
		return nullptr;
	Uint8 *const data = static_cast<Uint8 *>(malloc(size_t(size)));
	if (!data)
		return nullptr;
	SDL_Surface *s = nullptr;
	if (SDL_RWread(src, data, 1, size) == size && data[0] == 10 && data[2] == 1 && data[3] == 8 && data[65] == 1 &&
		data[size - 769] == 12)
	{
		const int xmin = data[4] | data[5] << 8, ymin = data[6] | data[7] << 8;
		const int xmax = data[8] | data[9] << 8, ymax = data[10] | data[11] << 8;
		const int bytes_per_line = data[66] | data[67] << 8;
		const int w = xmax - xmin + 1, h = ymax - ymin + 1;
		if (w > 0 && h > 0 && bytes_per_line >= w && (s = make_surface(w, h)))
		{
			const Uint8 *p = data + 128, *const stop = data + size - 769;
			for (int y = 0; y < h; ++y)
			{
				Uint8 *const row = static_cast<Uint8 *>(s->pixels) + y * s->pitch;
				for (int x = 0; x < bytes_per_line && p < stop;)
				{
					Uint8 v = *p++;
					int run = 1;
					if ((v & 0xC0) == 0xC0)
					{
						run = v & 0x3F;
						v = p < stop ? *p++ : 0;
					}
					for (; run > 0 && x < bytes_per_line; --run, ++x)
						if (x < w)
							row[x] = v;
				}
			}
			const Uint8 *const pal = data + size - 768;
			for (int i = 0; i < 256; ++i)
				s->format->palette->colors[i] = SDL_Color{pal[3 * i], pal[3 * i + 1], pal[3 * i + 2], 0};
		}
	}
	free(data);
	return s;
}

}  // extern "C"
