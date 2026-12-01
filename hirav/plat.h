// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
#ifndef HIRAV_PLAT_H
#define HIRAV_PLAT_H
// plat.h -- what SDL (hirav/sdl_core.cpp) needs from the platform under it
// (Hira-V; not part of DXX-Rebirth). Implemented by the frontend
// (DXX-Rebirth/dxx-rebirth.cpp: the window manager, the audio ring, the clock) and by
// the host reference (host/dxhost.cpp: a fixed clock, pictures and sound to
// files). Plain C: the frontend is freestanding, the game hosted.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The clock, in milliseconds from any start. plat_delay_ms sleeps (and, on
// the host's fixed clock, is the only thing besides a present that moves it).
uint32_t plat_ticks_ms(void);
void     plat_delay_ms(uint32_t ms);
// A microsecond clock for measuring only (hirav_phase_us): nothing the game
// does depends on it.
uint64_t plat_time_us(void);

// Where a game frame's time goes, in microseconds since the platform last
// cleared them (hirav/glue.cpp; added up in similar/main/game.cpp and
// gamerend.cpp): HIRAV_PHASE_WAIT the frame timer's wait, _LOGIC the game's
// frame (physics, AI), _3D the view, _2D the cockpit, gauges and HUD.
enum { HIRAV_PHASE_WAIT, HIRAV_PHASE_LOGIC, HIRAV_PHASE_3D, HIRAV_PHASE_2D, HIRAV_PHASES };
extern uint64_t hirav_phase_us[HIRAV_PHASES];

// The picture: a w x h canvas of palette indices. plat_present shows one (the
// game's whole screen, each row `pitch` bytes apart) with its palette, 256
// entries of 0xRRGGBB, `palette_changed` if it is not the last one shown; it
// returns when the picture is taken (on Hira-V: when a buffer is free, so a
// present paces the game to the display).
int  plat_video_open(int w, int h);
int  plat_res(int *w, int *h);         // the size asked for (--res, the last one): nonzero if one
int  plat_res_wanted(int *w, int *h);  // ...by a drag of the window's frame since (once): nonzero if one
void plat_present(const uint8_t *pixels, int pitch, const uint32_t *palette, int palette_changed);
void plat_title(const char *title);
void plat_cursor(int show);

// Input, as SDL's: a key is an SDLKey (hirav/sdl/SDL.h) with the character it
// types (0 for none); the pointer is where it is in the picture, its motion,
// and the buttons (bit 0 left, 1 right, 2 middle).
enum {
	PLAT_NONE = 0,
	PLAT_KEY_DOWN,          // key, unicode; `repeat` if the platform's own repeat
	PLAT_KEY_UP,            // key
	PLAT_MOUSE_MOVE,        // x, y, dx, dy, buttons
	PLAT_MOUSE_DOWN,        // x, y, button (1 left, 2 middle, 3 right, 4/5 wheel)
	PLAT_MOUSE_UP,          // x, y, button
	PLAT_QUIT
};
typedef struct plat_event {
	int type;
	int key, unicode, repeat;
	int x, y, dx, dy;
	int button, buttons;
} plat_event;
int plat_poll(plat_event *e);      // 1 if *e is the next event, 0 if there is none

// The game's controls (the system's: lib/libu/upadmap.hpp, docs/Gamepads.md "Game controls"):
// each of these functions bound to a game controller's control and/or a key, the axes to a
// controller's whole axes -- kept in /sd/config/DXX-Rebirth/controls.cfg (its defaults
// controls.base.cfg), edited in the system's dialog. The game's kconfig reads them once a frame
// (similar/main/kconfig.cpp, HIRAV): plat_controls_begin, plat_control_down / _axis for each,
// plat_controls_end. The host reference (host/dxhost.cpp) gives the default keys alone.
enum {
	PLAT_CTL_PITCH_FORWARD, PLAT_CTL_PITCH_BACKWARD, PLAT_CTL_TURN_LEFT, PLAT_CTL_TURN_RIGHT,
	PLAT_CTL_SLIDE_ON, PLAT_CTL_SLIDE_LEFT, PLAT_CTL_SLIDE_RIGHT, PLAT_CTL_SLIDE_UP, PLAT_CTL_SLIDE_DOWN,
	PLAT_CTL_BANK_ON, PLAT_CTL_BANK_LEFT, PLAT_CTL_BANK_RIGHT,
	PLAT_CTL_FIRE_PRIMARY, PLAT_CTL_FIRE_SECONDARY, PLAT_CTL_FIRE_FLARE, PLAT_CTL_ACCELERATE, PLAT_CTL_REVERSE,
	PLAT_CTL_DROP_BOMB, PLAT_CTL_REAR_VIEW, PLAT_CTL_CRUISE_FASTER, PLAT_CTL_CRUISE_SLOWER, PLAT_CTL_CRUISE_OFF,
	PLAT_CTL_AUTOMAP, PLAT_CTL_CYCLE_PRIMARY, PLAT_CTL_CYCLE_SECONDARY,
	PLAT_CTL_WEAPON_1,                                  // ... _1 + 9: select primary 1-5, secondary 1-5
	PLAT_CTL_BUTTONS = PLAT_CTL_WEAPON_1 + 10,          // (how many buttons; the axes follow)
	PLAT_CTL_PITCH = PLAT_CTL_BUTTONS, PLAT_CTL_TURN, PLAT_CTL_SLIDE_HORIZONTAL, PLAT_CTL_SLIDE_VERTICAL,
	PLAT_CTL_BANK, PLAT_CTL_THROTTLE,
	PLAT_CTL_COUNT
};
void plat_controls_begin(void);    // once a frame, before reading: the controllers read
int  plat_control_down(int f);     // a button function held (or pressed since the last frame)
int  plat_control_axis(int f);     // an axis function: -32768 .. 32767, 0 for none
void plat_controls_end(void);      // after reading: a key pressed and let go is let go now
void plat_controls_dialog(void);   // the system's dialog for them (a process of its own)
void plat_controls_release(void);  // every key let go (the focus gone)

// Sound: interleaved signed 16-bit frames at `rate`, `channels` (1 or 2).
// plat_audio_room is how many frames the platform wants now (0: none yet);
// plat_audio_write hands them over. SDL's callback is run to fill them each
// time the game presents, sleeps or looks for events.
int      plat_audio_open(int rate, int channels);
// The audio lock (SDL_LockAudio): the game's changes to what is playing and the
// filling never overlap. plat_audio_start: the platform may call `service` (which
// fills) on a thread of its own besides, so the sound keeps going while the game
// is busy -- loading a level, say -- as DOS's did from the card's interrupt (the
// host reference does not: it fills only from the game's thread, on its clock).
uint32_t plat_audio_room(void);
void     plat_audio_write(const int16_t *frames, uint32_t n);
void     plat_audio_close(void);
void     plat_audio_lock(void);
void     plat_audio_unlock(void);
void     plat_audio_start(void (*service)(void));
// The movie player's lock (libmve's mve_audio_mutex): its audio ring is filled by
// the game's thread and emptied by `service`, which may be on the audio thread.
// Taken inside the audio lock on that side, alone on the game's.
void     plat_mve_lock(void);
void     plat_mve_unlock(void);

#ifdef __cplusplus
}
#endif

#endif
