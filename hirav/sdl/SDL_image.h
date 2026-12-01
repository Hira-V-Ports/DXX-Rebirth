// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
#ifndef HIRAV_SDL_IMAGE_H
#define HIRAV_SDL_IMAGE_H
// SDL_image.h -- SDL_image's PCX reader, all DXX-Rebirth uses of it (Hira-V;
// not SDL_image: hirav/sdl_core.cpp's own reader for 8-bit RLE PCX files).
#include "SDL.h"

#define SDL_IMAGE_MAJOR_VERSION 1
#define SDL_IMAGE_MINOR_VERSION 2
#define SDL_IMAGE_PATCHLEVEL 12
#define SDL_IMAGE_VERSION(X) do { (X)->major = SDL_IMAGE_MAJOR_VERSION; (X)->minor = SDL_IMAGE_MINOR_VERSION; (X)->patch = SDL_IMAGE_PATCHLEVEL; } while (0)

#ifdef __cplusplus
extern "C" {
#endif
int  IMG_Init(int flags);
void IMG_Quit(void);
const SDL_version *IMG_Linked_Version(void);
// An 8-bit picture with its palette, or NULL. The stream is not closed.
SDL_Surface *IMG_LoadPCX_RW(SDL_RWops *src);
#ifdef __cplusplus
}
#endif

#endif
