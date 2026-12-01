// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
#ifndef HIRAV_SDL_H
#define HIRAV_SDL_H
// SDL.h -- the part of SDL 1.2's interface DXX-Rebirth's software build uses
// (Hira-V; not SDL, and none of its code). The game is written against SDL;
// here SDL is just the platform's interface: these declarations, implemented
// once for Hira-V by the frontend (DXX-Rebirth/dxx-rebirth.cpp: the window manager,
// the audio ring, the clock) and once for the host reference
// (host/dxhost.cpp: POSIX, a fixed clock, pictures to files). Names and
// meanings are SDL 1.2's; the values of the key symbols are this file's own
// (nothing outside the two implementations sees them).
//
// Plain C and only <stdint.h>: the frontend is freestanding and the game
// hosted, and both include this.
#include <stdint.h>

#define SDL_MAJOR_VERSION 1
#define SDL_MINOR_VERSION 2
#define SDL_PATCHLEVEL 15

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t  Uint8;
typedef int8_t   Sint8;
typedef uint16_t Uint16;
typedef int16_t  Sint16;
typedef uint32_t Uint32;
typedef int32_t  Sint32;
typedef uint64_t Uint64;
typedef int64_t  Sint64;
typedef enum { SDL_FALSE = 0, SDL_TRUE = 1 } SDL_bool;

// ---------------------------------------------------------------------------
//  Version, init, errors
// ---------------------------------------------------------------------------
typedef struct SDL_version { Uint8 major, minor, patch; } SDL_version;
#define SDL_VERSION(X) do { (X)->major = SDL_MAJOR_VERSION; (X)->minor = SDL_MINOR_VERSION; (X)->patch = SDL_PATCHLEVEL; } while (0)
const SDL_version *SDL_Linked_Version(void);

#define SDL_INIT_TIMER  0x00000001u
#define SDL_INIT_AUDIO  0x00000010u
#define SDL_INIT_VIDEO  0x00000020u
int  SDL_Init(Uint32 flags);
int  SDL_InitSubSystem(Uint32 flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
int  SDL_putenv(char *variable);

// ---------------------------------------------------------------------------
//  Time
// ---------------------------------------------------------------------------
Uint32 SDL_GetTicks(void);
void   SDL_Delay(Uint32 ms);

// ---------------------------------------------------------------------------
//  Video: one 8-bit palettised screen
// ---------------------------------------------------------------------------
typedef struct SDL_Color { Uint8 r, g, b, unused; } SDL_Color;
typedef struct SDL_Palette { int ncolors; SDL_Color *colors; } SDL_Palette;
typedef struct SDL_PixelFormat { SDL_Palette *palette; Uint8 BitsPerPixel, BytesPerPixel; } SDL_PixelFormat;
typedef struct SDL_Rect { Sint16 x, y; Uint16 w, h; } SDL_Rect;
typedef struct SDL_Surface {
	Uint32 flags;
	SDL_PixelFormat *format;
	int w, h;
	Uint16 pitch;
	void *pixels;
} SDL_Surface;

#define SDL_SWSURFACE   0x00000000u
#define SDL_HWSURFACE   0x00000001u
#define SDL_ASYNCBLIT   0x00000004u
#define SDL_HWPALETTE   0x20000000u
#define SDL_DOUBLEBUF   0x40000000u
#define SDL_FULLSCREEN  0x80000000u
#define SDL_NOFRAME     0x00000020u

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags);
int  SDL_VideoModeOK(int width, int height, int bpp, Uint32 flags);
SDL_Rect **SDL_ListModes(SDL_PixelFormat *format, Uint32 flags);
SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask, Uint32 Bmask, Uint32 Amask);
void SDL_FreeSurface(SDL_Surface *surface);
int  SDL_SetColors(SDL_Surface *surface, SDL_Color *colors, int firstcolor, int ncolors);
Uint32 SDL_MapRGB(const SDL_PixelFormat *fmt, Uint8 r, Uint8 g, Uint8 b);
int  SDL_FillRect(SDL_Surface *dst, SDL_Rect *dstrect, Uint32 color);
int  SDL_BlitSurface(SDL_Surface *src, SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect);
int  SDL_Flip(SDL_Surface *screen);
void SDL_WM_SetCaption(const char *title, const char *icon);
void SDL_WM_SetIcon(SDL_Surface *icon, Uint8 *mask);
int  SDL_WM_ToggleFullScreen(SDL_Surface *surface);
SDL_Surface *SDL_LoadBMP(const char *file);

#define SDL_QUERY   (-1)
#define SDL_DISABLE 0
#define SDL_ENABLE  1
int  SDL_ShowCursor(int toggle);
typedef enum { SDL_GRAB_QUERY = -1, SDL_GRAB_OFF = 0, SDL_GRAB_ON = 1 } SDL_GrabMode;
SDL_GrabMode SDL_WM_GrabInput(SDL_GrabMode mode);

// ---------------------------------------------------------------------------
//  Keys
// ---------------------------------------------------------------------------
typedef enum {
	SDLK_UNKNOWN = 0,
	SDLK_BACKSPACE = 8, SDLK_TAB = 9, SDLK_RETURN = 13, SDLK_PAUSE = 19, SDLK_ESCAPE = 27,
	SDLK_SPACE = 32, SDLK_QUOTE = 39, SDLK_COMMA = 44, SDLK_MINUS = 45, SDLK_PERIOD = 46, SDLK_SLASH = 47,
	SDLK_0 = 48, SDLK_1, SDLK_2, SDLK_3, SDLK_4, SDLK_5, SDLK_6, SDLK_7, SDLK_8, SDLK_9,
	SDLK_SEMICOLON = 59, SDLK_EQUALS = 61,
	SDLK_LEFTBRACKET = 91, SDLK_BACKSLASH = 92, SDLK_RIGHTBRACKET = 93, SDLK_BACKQUOTE = 96,
	SDLK_a = 97, SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_g, SDLK_h, SDLK_i, SDLK_j, SDLK_k, SDLK_l, SDLK_m,
	SDLK_n, SDLK_o, SDLK_p, SDLK_q, SDLK_r, SDLK_s, SDLK_t, SDLK_u, SDLK_v, SDLK_w, SDLK_x, SDLK_y, SDLK_z,
	SDLK_DELETE = 127,
	SDLK_WORLD_0 = 160, SDLK_WORLD_1, SDLK_WORLD_2, SDLK_WORLD_3, SDLK_WORLD_4, SDLK_WORLD_5, SDLK_WORLD_6, SDLK_WORLD_7,
	SDLK_WORLD_8, SDLK_WORLD_9, SDLK_WORLD_10, SDLK_WORLD_11, SDLK_WORLD_12, SDLK_WORLD_13, SDLK_WORLD_14, SDLK_WORLD_15,
	SDLK_WORLD_16, SDLK_WORLD_17, SDLK_WORLD_18, SDLK_WORLD_19, SDLK_WORLD_20, SDLK_WORLD_21, SDLK_WORLD_22, SDLK_WORLD_23,
	SDLK_WORLD_24, SDLK_WORLD_25, SDLK_WORLD_26, SDLK_WORLD_27, SDLK_WORLD_28, SDLK_WORLD_29, SDLK_WORLD_30, SDLK_WORLD_31,
	SDLK_WORLD_32, SDLK_WORLD_33, SDLK_WORLD_34, SDLK_WORLD_35, SDLK_WORLD_36, SDLK_WORLD_37, SDLK_WORLD_38, SDLK_WORLD_39,
	SDLK_WORLD_40, SDLK_WORLD_41, SDLK_WORLD_42, SDLK_WORLD_43, SDLK_WORLD_44, SDLK_WORLD_45, SDLK_WORLD_46, SDLK_WORLD_47,
	SDLK_WORLD_48, SDLK_WORLD_49, SDLK_WORLD_50, SDLK_WORLD_51, SDLK_WORLD_52, SDLK_WORLD_53, SDLK_WORLD_54, SDLK_WORLD_55,
	SDLK_WORLD_56, SDLK_WORLD_57, SDLK_WORLD_58, SDLK_WORLD_59, SDLK_WORLD_60, SDLK_WORLD_61, SDLK_WORLD_62, SDLK_WORLD_63,
	SDLK_WORLD_64, SDLK_WORLD_65, SDLK_WORLD_66, SDLK_WORLD_67, SDLK_WORLD_68, SDLK_WORLD_69, SDLK_WORLD_70, SDLK_WORLD_71,
	SDLK_WORLD_72, SDLK_WORLD_73, SDLK_WORLD_74, SDLK_WORLD_75, SDLK_WORLD_76, SDLK_WORLD_77, SDLK_WORLD_78, SDLK_WORLD_79,
	SDLK_WORLD_80, SDLK_WORLD_81, SDLK_WORLD_82, SDLK_WORLD_83, SDLK_WORLD_84, SDLK_WORLD_85, SDLK_WORLD_86, SDLK_WORLD_87,
	SDLK_WORLD_88, SDLK_WORLD_89, SDLK_WORLD_90, SDLK_WORLD_91, SDLK_WORLD_92, SDLK_WORLD_93, SDLK_WORLD_94, SDLK_WORLD_95,
	SDLK_KP0 = 256, SDLK_KP1, SDLK_KP2, SDLK_KP3, SDLK_KP4, SDLK_KP5, SDLK_KP6, SDLK_KP7, SDLK_KP8, SDLK_KP9,
	SDLK_KP_PERIOD = 266, SDLK_KP_DIVIDE, SDLK_KP_MULTIPLY, SDLK_KP_MINUS, SDLK_KP_PLUS, SDLK_KP_ENTER, SDLK_KP_EQUALS,
	SDLK_UP = 273, SDLK_DOWN, SDLK_RIGHT, SDLK_LEFT, SDLK_INSERT, SDLK_HOME, SDLK_END, SDLK_PAGEUP, SDLK_PAGEDOWN,
	SDLK_F1 = 282, SDLK_F2, SDLK_F3, SDLK_F4, SDLK_F5, SDLK_F6, SDLK_F7, SDLK_F8, SDLK_F9, SDLK_F10, SDLK_F11, SDLK_F12,
	SDLK_NUMLOCK = 300, SDLK_CAPSLOCK, SDLK_SCROLLOCK, SDLK_RSHIFT, SDLK_LSHIFT, SDLK_RCTRL, SDLK_LCTRL,
	SDLK_RALT, SDLK_LALT, SDLK_RMETA, SDLK_LMETA,
	SDLK_PRINT = 316,
	SDLK_LAST = 323
} SDLKey;

typedef enum { KMOD_NONE = 0 } SDLMod;
typedef struct SDL_keysym {
	Uint8 scancode;
	SDLKey sym;
	SDLMod mod;
	Uint16 unicode;
} SDL_keysym;

int    SDL_EnableUNICODE(int enable);
int    SDL_EnableKeyRepeat(int delay, int interval);
Uint8 *SDL_GetKeyState(int *numkeys);

// ---------------------------------------------------------------------------
//  Events
// ---------------------------------------------------------------------------
#define SDL_RELEASED 0
#define SDL_PRESSED  1

#define SDL_BUTTON_LEFT      1
#define SDL_BUTTON_MIDDLE    2
#define SDL_BUTTON_RIGHT     3
#define SDL_BUTTON_WHEELUP   4
#define SDL_BUTTON_WHEELDOWN 5

typedef enum {
	SDL_NOEVENT = 0, SDL_ACTIVEEVENT, SDL_KEYDOWN, SDL_KEYUP, SDL_MOUSEMOTION, SDL_MOUSEBUTTONDOWN,
	SDL_MOUSEBUTTONUP, SDL_JOYAXISMOTION, SDL_JOYBALLMOTION, SDL_JOYHATMOTION, SDL_JOYBUTTONDOWN,
	SDL_JOYBUTTONUP, SDL_QUIT, SDL_SYSWMEVENT
} SDL_EventType;
#define SDL_ALLEVENTS 0xFFFFFFFFu

typedef struct SDL_KeyboardEvent { Uint8 type, which, state; SDL_keysym keysym; } SDL_KeyboardEvent;
typedef struct SDL_MouseMotionEvent { Uint8 type, which, state; Uint16 x, y; Sint16 xrel, yrel; } SDL_MouseMotionEvent;
typedef struct SDL_MouseButtonEvent { Uint8 type, which, button, state; Uint16 x, y; } SDL_MouseButtonEvent;
typedef struct SDL_QuitEvent { Uint8 type; } SDL_QuitEvent;
typedef union SDL_Event {
	Uint8 type;
	SDL_KeyboardEvent key;
	SDL_MouseMotionEvent motion;
	SDL_MouseButtonEvent button;
	SDL_QuitEvent quit;
} SDL_Event;

typedef enum { SDL_ADDEVENT, SDL_PEEKEVENT, SDL_GETEVENT } SDL_eventaction;
void SDL_PumpEvents(void);
int  SDL_PeepEvents(SDL_Event *events, int numevents, SDL_eventaction action, Uint32 mask);
int  SDL_PollEvent(SDL_Event *event);

Uint8 SDL_GetMouseState(int *x, int *y);
Uint8 SDL_GetRelativeMouseState(int *x, int *y);

// ---------------------------------------------------------------------------
//  RWops: a stream the game reads (PhysFS files, memory)
// ---------------------------------------------------------------------------
typedef struct SDL_RWops {
	int (*seek)(struct SDL_RWops *context, int offset, int whence);
	int (*read)(struct SDL_RWops *context, void *ptr, int size, int maxnum);
	int (*write)(struct SDL_RWops *context, const void *ptr, int size, int num);
	int (*close)(struct SDL_RWops *context);
	Uint32 type;
	union {
		struct { Uint8 *base, *here, *stop; } mem;
		struct { void *data1; } unknown;
	} hidden;
} SDL_RWops;
#define RW_SEEK_SET 0
#define RW_SEEK_CUR 1
#define RW_SEEK_END 2
SDL_RWops *SDL_RWFromMem(void *mem, int size);
SDL_RWops *SDL_RWFromConstMem(const void *mem, int size);
SDL_RWops *SDL_AllocRW(void);
void SDL_FreeRW(SDL_RWops *area);
#define SDL_RWseek(ctx, offset, whence)	(ctx)->seek(ctx, offset, whence)
#define SDL_RWtell(ctx)			(ctx)->seek(ctx, 0, RW_SEEK_CUR)
#define SDL_RWread(ctx, ptr, size, n)	(ctx)->read(ctx, ptr, size, n)
#define SDL_RWwrite(ctx, ptr, size, n)	(ctx)->write(ctx, ptr, size, n)
#define SDL_RWclose(ctx)		(ctx)->close(ctx)
void SDL_SetError(const char *fmt, ...);

// ---------------------------------------------------------------------------
//  Audio: one callback, called by the platform when it wants samples
// ---------------------------------------------------------------------------
#define AUDIO_U8     0x0008
#define AUDIO_S16LSB 0x8010
#define AUDIO_S16MSB 0x9010
#define AUDIO_S16SYS AUDIO_S16LSB
typedef struct SDL_AudioSpec {
	int freq;
	Uint16 format;
	Uint8 channels;
	Uint8 silence;
	Uint16 samples;
	Uint16 padding;
	Uint32 size;
	void (*callback)(void *userdata, Uint8 *stream, int len);
	void *userdata;
} SDL_AudioSpec;
int  SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained);
void SDL_PauseAudio(int pause_on);
void SDL_LockAudio(void);
void SDL_UnlockAudio(void);
void SDL_CloseAudio(void);

#ifdef __cplusplus
}
#endif

#endif
