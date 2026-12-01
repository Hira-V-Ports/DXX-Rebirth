// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// glue.cpp -- what DXX-Rebirth's build supplies besides its sources (Hira-V;
// not part of DXX-Rebirth). Built into the game, for Hira-V and for the host
// reference alike.
#include "dxxsconf.h"
#include "dxxerror.h"
#include "plat.h"

// An exception (DXX_HIRAV_THROW, dxxsconf.h): said, and the game ends -- as
// upstream's would have, uncaught, on every path but the two it catches
// (marked Hira-V: in similar/main/state.cpp and paging.cpp).
void dxx_hirav_throw(const char *what, const char *file, unsigned line)
{
	using namespace dcx;
	Error("internal error: %s (%s:%u)", what, file, line);
}

// The build's record of itself that demos carry (newdemo.cpp's DXX_RBE):
// SCons writes the compiler and its flags; here, the port's name.
extern const char g_descent_CPPFLAGS[] = "";
extern const char g_descent_CXX[] = "Hira-V";
extern const char g_descent_CXXFLAGS[] = "";
extern const char g_descent_CXX_version[] = "";
extern const char g_descent_LINKFLAGS[] = "";
extern const char g_descent_git_diffstat[] = "";
extern const char g_descent_git_status[] = "";

// where a game frame's time goes (hirav/plat.h)
uint64_t hirav_phase_us[HIRAV_PHASES];

#if defined(HIRAV_FAST)
// gr_palette_load's dependencies (dxxsconf.h), counted where each changes
unsigned hirav_palette_table_gen, hirav_font_gen, hirav_colors_gen;
#endif
