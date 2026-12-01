// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
#ifndef BUILD_DXXSCONF_H_SEEN
#define BUILD_DXXSCONF_H_SEEN
// dxxsconf.h -- what DXX-Rebirth's SConstruct would write for this build
// (Hira-V; not part of DXX-Rebirth). SCons runs its tests against the
// compiler and writes this file; here it is written by hand, once, for GCC on
// a little-endian 32-bit target with no SDL (hirav/sdl/ is a subset of SDL
// 1.2's interface of our own, with SDL_image's PCX reader), no OpenGL, no SDL_mixer, no
// joysticks, and the UDP multiplayer code built (upstream does not build
// without it) over sockets that do not open (hirav/net.cpp). The same file
// for the host reference (host/dxhost.cpp) and for Hira-V.
#define DXX_WORDS_BIGENDIAN 0
#define DXX_WORDS_NEED_ALIGNMENT 0
#define DXX_USE_OGL 0
#define DXX_USE_OGLES 0
#define DXX_USE_DEBUG_MEMORY_ALLOCATOR 0
#define DXX_USE_EDITOR 0
#define DXX_USE_IPv6 0
#define DXX_USE_STEREOSCOPIC_RENDER 0
#define DXX_USE_MULTIPLAYER 1
#define DXX_USE_UDP 1
#define DXX_USE_TRACKER 0
#define DXX_USE_ADLMIDI 0
#define DXX_USE_SCREENSHOT_FORMAT_PNG 0
#define DXX_USE_SCREENSHOT_FORMAT_LEGACY 0
#define DXX_USE_SCREENSHOT 0
#define DXX_MAX_JOYSTICKS 0
#define DXX_MAX_AXES_PER_JOYSTICK 0
#define DXX_MAX_BUTTONS_PER_JOYSTICK 0
#define DXX_MAX_HATS_PER_JOYSTICK 0
#define DXX_USE_SDL_REDBOOK_AUDIO 0
#define DXX_USE_SDLIMAGE 1	// only IMG_LoadPCX_RW: hirav/sdl_core.cpp's own PCX reader
#define DXX_USE_SDLMIXER 0
#define DXX_HAVE_ATTRIBUTE_ERROR
#define dxx_compiler_attribute_error(M) __attribute__((__error__(M)))

#ifndef DXX_SCONF_NO_INCLUDES
dxx_compiler_attribute_error("must never be called")
void DXX_ALWAYS_ERROR_FUNCTION(const char *);
#endif
#define DXX_HAVE_BUILTIN_BSWAP
#define DXX_HAVE_BUILTIN_CONSTANT_P
#define DXX_CONSTANT_TRUE(E) (__builtin_constant_p((E)) && (E))
#define dxx_builtin_constant_p(A) __builtin_constant_p(A)
#define likely(A) __builtin_expect(!!(A), 1)
#define unlikely(A) __builtin_expect(!!(A), 0)
#define DXX_HAVE_CXX_BUILTIN_FILE_LINE 1
#define DXX_HAVE_BUILTIN_OBJECT_SIZE 1
#define DXX_BEGIN_COMPOUND_STATEMENT
#define DXX_END_COMPOUND_STATEMENT
#define dxx_compiler_attribute_always_inline() [[gnu::always_inline]]
#define dxx_compiler_attribute_cold [[gnu::cold]]
#define dxx_compiler_attribute_format_arg(A) __attribute__((format_arg(A)))
#define dxx_compiler_attribute_format_printf(A,B) __attribute__((format(printf,A,B)))
#define dxx_compiler_attribute_nonnull(...) __attribute__((nonnull __VA_ARGS__))
#define dxx_compiler_attribute_used __attribute__((used))
#define dxx_compiler_attribute_unused __attribute__((unused))
#define DXX_HAVE_CXX_DISAMBIGUATE_USING_NAMESPACE
#define DXX_HAVE_POISON_OVERWRITE 0
#define DXX_HAVE_POISON_VALGRIND 0
#define DXX_HAVE_POISON 0
#define DXX_PRI_size_type "zu"
#define DXX_ptrdiff_cast_int static_cast<int>
#define DXX_size_t_cast_unsigned_int static_cast<unsigned>
#define DXX_HAVE_STRCASECMP
#define DXX_HAVE_STRUCT_TIMESPEC
#define DXX_HAVE_STDCXX_CONSTEXPR_BITSET_MODIFIER_METHODS 1

// Hira-V: an exception is a report and an exit -- there is no unwinder (the
// program is built -fno-exceptions). Every `throw E` in the core is
// DXX_HIRAV_THROW(E): the expression is not evaluated, only named.
#if defined(__cplusplus) && !defined(DXX_SCONF_NO_INCLUDES)
[[noreturn]] void dxx_hirav_throw(const char *what, const char *file, unsigned line);
#define DXX_HIRAV_THROW(...)	dxx_hirav_throw(#__VA_ARGS__, __FILE__, __LINE__)
// The error classes the game derives from std::logic_error and
// std::out_of_range (valptridx.h, partial_range.h) derive from this instead:
// they are named, never thrown, and libstdc++'s exception classes are not
// linked.
struct dxx_hirav_error
{
	template <typename T>
		explicit dxx_hirav_error(const T &) {}
	const char *what() const { return "internal error"; }
};
#define DXX_HIRAV_EXCEPTION(E)	dxx_hirav_error
#endif

#if defined(__cplusplus) && !defined(DXX_SCONF_NO_INCLUDES) && defined(HIRAV_FAST)
// What a palette load's work depends on besides the palettes themselves
// (similar/arch/sdl/gr.cpp): counted where each changes.
extern unsigned hirav_palette_table_gen;	// a palette file's fade tables read
extern unsigned hirav_font_gen;			// a font loaded
extern unsigned hirav_colors_gen;		// the screen's colours set (a fade step)
#endif

#endif /* BUILD_DXXSCONF_H_SEEN */
