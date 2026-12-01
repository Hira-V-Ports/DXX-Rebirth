// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// dxhost.cpp -- the host reference: the game as DXX-Rebirth.app builds it, on a
// fixed clock, with no window (Hira-V; not part of DXX-Rebirth). hirav/plat.h
// over files: each present is a display frame, 1/60 s of the clock; nothing
// else moves the clock but SDL_Delay. The game is the same code as on Hira-V
// (the same SDL subset, PhysFS and C library calls), so the pictures and
// sound it makes here are what DXX-Rebirth.app makes, frame for frame -- and every
// speed change in the port is held to `make ref`'s build (no HIRAV_FAST),
// which takes upstream's code paths.
//
//   dxhost DATA_DIR FRAMES [OUT]
//
// DATA_DIR has descent.hog and descent.pig. OUT.txt gets a line a frame: the
// frame, a hash of its picture and palette, a hash of the sound made since the
// last; OUT.ppm the last picture (OUT-NNNNN.ppm every DXHOST_SNAP frames).
// The game's own files (descent.cfg, the pilot) go in OUT.user/, emptied at
// the start: the game is told it is there (argv[0]), and writes beside itself.
//
//   DXHOST_INPUT=F:kp:enter,F:kd:up,F:ku:up,F:type:PILOT|,...
//
// before present F: a key pressed (down, and up two frames later), down, up,
// or text typed a key every four frames (| a RETURN). Key names: a-z 0-9,
// enter esc space tab bksp up down left right lctrl lshift lalt f1-f12, or
// the character itself.
#include <algorithm>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "SDL.h"
#include "plat.h"
#include "hv_sys.h"

int d1x_main(int argc, char *argv[]);

namespace {

uint64_t g_now_us;                      // the fixed clock
uint32_t g_frame;                       // presents so far
uint32_t g_frames = 600;                // presents to run
std::string g_out = "dxhost";
uint32_t g_snap;
FILE *g_log;
int g_w, g_h;
uint64_t g_audio_frames;                // sound frames handed over
int g_audio_rate, g_audio_channels;
uint32_t g_audio_hash = 2166136261u;
FILE *g_raw;                            // OUT.raw: the sound, when DXHOST_RAW is set

uint32_t fnv(uint32_t h, const void *p, size_t n)
{
	const uint8_t *b = static_cast<const uint8_t *>(p);
	for (size_t i = 0; i < n; ++i)
		h = (h ^ b[i]) * 16777619u;
	return h;
}

uint64_t frame_time_us(uint32_t f) { return uint64_t(f) * 1000000u / 60u; }

// ---------------------------------------------------------------------------
//  Scripted input
// ---------------------------------------------------------------------------
struct Scripted { uint32_t frame; plat_event e; };
std::vector<Scripted> g_script;
size_t g_next;
std::vector<plat_event> g_pending;

int key_by_name(const std::string &n, int *unicode)
{
	*unicode = 0;
	static const struct { const char *name; int key; int ch; } names[] = {
		{"enter", SDLK_RETURN, 13}, {"esc", SDLK_ESCAPE, 27}, {"space", SDLK_SPACE, ' '}, {"tab", SDLK_TAB, 9},
		{"bksp", SDLK_BACKSPACE, 8}, {"up", SDLK_UP, 0}, {"down", SDLK_DOWN, 0}, {"left", SDLK_LEFT, 0},
		{"right", SDLK_RIGHT, 0}, {"lctrl", SDLK_LCTRL, 0}, {"lshift", SDLK_LSHIFT, 0}, {"lalt", SDLK_LALT, 0},
		{"f1", SDLK_F1, 0}, {"f2", SDLK_F2, 0}, {"f3", SDLK_F3, 0}, {"f4", SDLK_F4, 0}, {"f5", SDLK_F5, 0},
		{"f6", SDLK_F6, 0}, {"f7", SDLK_F7, 0}, {"f8", SDLK_F8, 0}, {"f9", SDLK_F9, 0}, {"f10", SDLK_F10, 0},
		{"f11", SDLK_F11, 0}, {"f12", SDLK_F12, 0}, {"kp8", SDLK_KP8, 0}, {"kp2", SDLK_KP2, 0},
		{"kp4", SDLK_KP4, 0}, {"kp6", SDLK_KP6, 0}, {"pgup", SDLK_PAGEUP, 0}, {"pgdn", SDLK_PAGEDOWN, 0},
	};
	for (const auto &k : names)
		if (n == k.name)
		{
			*unicode = k.ch;
			return k.key;
		}
	if (n.size() == 1)
	{
		const char c = n[0];
		if (c >= 'A' && c <= 'Z')
		{
			*unicode = c;
			return SDLK_a + (c - 'A');
		}
		*unicode = c;
		if (c >= 'a' && c <= 'z')
			return SDLK_a + (c - 'a');
		if (c >= '0' && c <= '9')
			return SDLK_0 + (c - '0');
		if (c == '|')
		{
			*unicode = 13;
			return SDLK_RETURN;
		}
		switch (c)
		{
			case '-': return SDLK_MINUS;
			case '=': return SDLK_EQUALS;
			case '.': return SDLK_PERIOD;
			case ',': return SDLK_COMMA;
			case '/': return SDLK_SLASH;
			case ';': return SDLK_SEMICOLON;
			case ' ': return SDLK_SPACE;
		}
	}
	fprintf(stderr, "dxhost: no key named \"%s\"\n", n.c_str());
	exit(2);
}

void add_key(uint32_t frame, int type, int key, int unicode)
{
	plat_event e{};
	e.type = type;
	e.key = key;
	e.unicode = unicode;
	g_script.push_back({frame, e});
}

void parse_script(const char *s)
{
	std::string all(s ? s : "");
	size_t p = 0;
	while (p < all.size())
	{
		size_t q = all.find(',', p);
		if (q == std::string::npos)
			q = all.size();
		const std::string item = all.substr(p, q - p);
		p = q + 1;
		const size_t c1 = item.find(':'), c2 = c1 == std::string::npos ? c1 : item.find(':', c1 + 1);
		if (c2 == std::string::npos)
		{
			fprintf(stderr, "dxhost: bad input item \"%s\"\n", item.c_str());
			exit(2);
		}
		const uint32_t f = uint32_t(strtoul(item.c_str(), nullptr, 10));
		const std::string op = item.substr(c1 + 1, c2 - c1 - 1), arg = item.substr(c2 + 1);
		int unicode;
		if (op == "type")
		{
			for (size_t i = 0; i < arg.size(); ++i)
			{
				const int key = key_by_name(std::string(1, arg[i]), &unicode);
				add_key(f + 4 * uint32_t(i), PLAT_KEY_DOWN, key, unicode);
				add_key(f + 4 * uint32_t(i) + 2, PLAT_KEY_UP, key, 0);
			}
			continue;
		}
		const int key = key_by_name(arg, &unicode);
		if (op == "kp")
		{
			add_key(f, PLAT_KEY_DOWN, key, unicode);
			add_key(f + 2, PLAT_KEY_UP, key, 0);
		}
		else if (op == "kd")
			add_key(f, PLAT_KEY_DOWN, key, unicode);
		else if (op == "ku")
			add_key(f, PLAT_KEY_UP, key, 0);
		else
		{
			fprintf(stderr, "dxhost: bad input op \"%s\"\n", op.c_str());
			exit(2);
		}
	}
	std::stable_sort(g_script.begin(), g_script.end(), [](const Scripted &a, const Scripted &b) { return a.frame < b.frame; });
}

void write_ppm(const std::string &path, const uint8_t *pixels, int pitch, const uint32_t *pal)
{
	FILE *f = fopen(path.c_str(), "wb");
	if (!f)
		return;
	fprintf(f, "P6\n%d %d\n255\n", g_w, g_h);
	for (int y = 0; y < g_h; ++y)
		for (int x = 0; x < g_w; ++x)
		{
			const uint32_t c = pal[pixels[y * pitch + x]];
			const uint8_t rgb[3] = {uint8_t(c >> 16), uint8_t(c >> 8), uint8_t(c)};
			fwrite(rgb, 1, 3, f);
		}
	fclose(f);
}

void finish()
{
	if (g_log)
		fclose(g_log);
	if (g_raw)
		fclose(g_raw);
	exit(0);
}

}  // namespace

extern "C" {

// A game waiting by watching the clock (timer_delay_bound, with VSync, does)
// would see it stand still: after 8 looks with no present or sleep between
// them, each look moves it 250 us -- as the same code, it moves the same way
// in every build.
uint32_t g_looks;
uint64_t plat_time_us(void) { return g_now_us; }
uint32_t plat_ticks_ms(void)
{
	if (++g_looks > 8)
		g_now_us += 250;
	return uint32_t(g_now_us / 1000u);
}
void plat_delay_ms(uint32_t ms)
{
	// a 0 ms sleep is a yield: the clock is still only being watched
	if (ms)
	{
		g_now_us += uint64_t(ms) * 1000u;
		g_looks = 0;
	}
}

// No window to drag and no --res here: the game's own resolution (descent.cfg) stands.
int plat_res(int *, int *) { return 0; }
int plat_res_wanted(int *, int *) { return 0; }

int plat_video_open(int w, int h)
{
	g_w = w;
	g_h = h;
	fprintf(stderr, "dxhost: %d x %d\n", w, h);
	return 0;
}

void plat_present(const uint8_t *pixels, int pitch, const uint32_t *palette, int)
{
	uint32_t h = 2166136261u;
	for (int y = 0; y < g_h; ++y)
		h = fnv(h, pixels + y * pitch, size_t(g_w));
	h = fnv(h, palette, 256 * 4);
	fprintf(g_log, "%u %08x %08x\n", g_frame, h, g_audio_hash);
	g_audio_hash = 2166136261u;
	if (g_snap && g_frame % g_snap == 0)
	{
		char n[32];
		snprintf(n, sizeof n, "-%05u.ppm", g_frame);
		write_ppm(g_out + n, pixels, pitch, palette);
	}
	++g_frame;
	g_looks = 0;
	if (g_now_us < frame_time_us(g_frame))
		g_now_us = frame_time_us(g_frame);
	if (g_frame >= g_frames)
	{
		write_ppm(g_out + ".ppm", pixels, pitch, palette);
		finish();
	}
	while (g_next < g_script.size() && g_script[g_next].frame <= g_frame)
		g_pending.push_back(g_script[g_next++].e);
}

void plat_title(const char *) { }
void plat_cursor(int) { }

// The game controls: the default keys (DXX-Rebirth.app's controls.base.cfg's) over the keys the script
// holds -- the game's own picture of them; no game controllers here.
bool g_held[SDLK_LAST], g_tapped[SDLK_LAST];

int plat_poll(plat_event *e)
{
	if (g_pending.empty())
		return 0;
	*e = g_pending.front();
	g_pending.erase(g_pending.begin());
	if ((e->type == PLAT_KEY_DOWN || e->type == PLAT_KEY_UP) && e->key > 0 && e->key < SDLK_LAST)
	{
		g_held[e->key] = e->type == PLAT_KEY_DOWN;
		if (g_held[e->key]) g_tapped[e->key] = true;
	}
	return 1;
}

void plat_controls_begin(void) { }
int plat_control_down(int f)
{
	static const int keys[PLAT_CTL_BUTTONS] = {
		SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT,
		SDLK_LALT, SDLK_a, SDLK_d, SDLK_c, SDLK_x,
		0, SDLK_q, SDLK_e,
		SDLK_LCTRL, SDLK_SPACE, SDLK_f, SDLK_w, SDLK_s,
		SDLK_b, SDLK_r, 0, 0, 0,
		SDLK_TAB, SDLK_COMMA, SDLK_PERIOD,
		SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9, SDLK_0,
	};
	if (f < 0 || f >= PLAT_CTL_BUTTONS || !keys[f])
		return 0;
	return g_held[keys[f]] || g_tapped[keys[f]];
}
int plat_control_axis(int) { return 0; }
void plat_controls_end(void) { std::fill(std::begin(g_tapped), std::end(g_tapped), false); }
void plat_controls_dialog(void) { }
void plat_controls_release(void) { std::fill(std::begin(g_held), std::end(g_held), false); }

int plat_audio_open(int rate, int channels)
{
	g_audio_rate = rate;
	g_audio_channels = channels;
	g_audio_frames = g_now_us * uint64_t(rate) / 1000000u;
	return 0;
}

uint32_t plat_audio_room(void)
{
	if (!g_audio_rate)
		return 0;
	const uint64_t due = g_now_us * uint64_t(g_audio_rate) / 1000000u;
	return due > g_audio_frames ? uint32_t(due - g_audio_frames) : 0u;
}

void plat_audio_write(const int16_t *frames, uint32_t n)
{
	g_audio_hash = fnv(g_audio_hash, frames, size_t(n) * 2u * size_t(g_audio_channels));
	if (g_raw)
		fwrite(frames, 2u * size_t(g_audio_channels), n, g_raw);
	g_audio_frames += n;
}

void plat_audio_close(void) { g_audio_rate = 0; }
void plat_audio_lock(void) {}
void plat_audio_unlock(void) {}
void plat_audio_start(void (*)(void)) {}   // no thread: the reference's sound is on its clock
void plat_mve_lock(void) {}
void plat_mve_unlock(void) {}

}  // extern "C"

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		fprintf(stderr, "usage: dxhost DATA_DIR FRAMES [OUT]\n");
		return 2;
	}
	g_frames = uint32_t(strtoul(argv[2], nullptr, 10));
	if (argc > 3)
		g_out = argv[3];
	if (const char *s = getenv("DXHOST_SNAP"))
		g_snap = uint32_t(strtoul(s, nullptr, 10));
	parse_script(getenv("DXHOST_INPUT"));
	if (getenv("DXHOST_RAW"))
		g_raw = fopen((g_out + ".raw").c_str(), "wb");
	g_log = fopen((g_out + ".txt").c_str(), "w");
	if (!g_log)
	{
		perror(g_out.c_str());
		return 1;
	}
	const std::string user = g_out + ".user";
	const std::string clear = "rm -rf '" + user + "' && mkdir -p '" + user + "'";
	if (system(clear.c_str()) != 0)
		return 1;
	// the game writes where its program is (PhysFS's base directory)
	static std::string a_prog = user + "/d1x-rebirth", a_hog = argv[1];
	static char *args[] = {a_prog.data(), const_cast<char *>("-hogdir"), a_hog.data(), const_cast<char *>("-verbose"), nullptr};
	return d1x_main(getenv("DXHOST_VERBOSE") ? 4 : 3, args);
}
