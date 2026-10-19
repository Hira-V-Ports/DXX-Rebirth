/*
 * Portions of this file are copyright Rebirth contributors and licensed as
 * described in COPYING.txt.
 * Portions of this file are copyright Parallax Software and licensed
 * according to the Parallax license below.
 * See COPYING.txt for license details.

THE COMPUTER CODE CONTAINED HEREIN IS THE SOLE PROPERTY OF PARALLAX
SOFTWARE CORPORATION ("PARALLAX").  PARALLAX, IN DISTRIBUTING THE CODE TO
END-USERS, AND SUBJECT TO ALL OF THE TERMS AND CONDITIONS HEREIN, GRANTS A
ROYALTY-FREE, PERPETUAL LICENSE TO SUCH END-USERS FOR USE BY SUCH END-USERS
IN USING, DISPLAYING,  AND CREATING DERIVATIVE WORKS THEREOF, SO LONG AS
SUCH USE, DISPLAY OR CREATION IS FOR NON-COMMERCIAL, ROYALTY OR REVENUE
FREE PURPOSES.  IN NO EVENT SHALL THE END-USER USE THE COMPUTER CODE
CONTAINED HEREIN FOR REVENUE-BEARING PURPOSES.  THE END-USER UNDERSTANDS
AND AGREES TO THE TERMS HEREIN AND ACCEPTS THE SAME BY USE OF THIS FILE.
COPYRIGHT 1993-1998 PARALLAX SOFTWARE CORPORATION.  ALL RIGHTS RESERVED.
*/

/*
 *
 * Routines to draw the texture mapped scanlines.
 *
 */

#include <math.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "maths.h"
#include "gr.h"
#include "grdef.h"
#include "texmap.h"
#include "texmapl.h"
#include "scanline.h"
#include "strutil.h"
#include "dxxerror.h"

namespace dcx {

tmap_scanline_function_table tmap_scanline_functions;

void c_tmap_scanline_flat()
{
	uint8_t *dest;
        int x, index = fx_xleft + (bytes_per_row * fx_y );

	dest = (write_buffer + fx_xleft + (bytes_per_row * fx_y ));

	for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
		if (++index >= SWIDTH*SHEIGHT) return;
		*dest++ = tmap_flat_color;
	}
//         memset(dest,tmap_flat_color,fx_xright-fx_xleft+1);
}

void c_tmap_scanline_shaded(const gr_fade_level fade)
{
	uint8_t tmp;
	int x, index = fx_xleft + (bytes_per_row * fx_y );

	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];
	for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
		if (++index >= SWIDTH*SHEIGHT) return;
		tmp = *dest;
		*dest++ = gr_fade_table[fade][tmp];
	}
}

void c_tmap_scanline_lin_nolight()
{
	uint c;
	int x, index = fx_xleft + (bytes_per_row * fx_y );
	fix u,v,dudx, dvdx;

	u = fx_u;
	v = fx_v*64;
	dudx = fx_du_dx; 
	dvdx = fx_dv_dx*64; 

	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];

	if (!Transparency_on)	{
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			*dest++ = static_cast<uint32_t>(pixptr[ (f2i(v)&(64*63)) + (f2i(u)&63) ]);
			u += dudx;
			v += dvdx;
		}
	} else {
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			c = static_cast<uint32_t>(pixptr[ (f2i(v)&(64*63)) + (f2i(u)&63) ]);
			if ( c!=255)
				*dest = c;
			dest++;
			u += dudx;
			v += dvdx;
		}
	}
}

void c_tmap_scanline_lin()
{
	uint c;
	int x, j, index = fx_xleft + (bytes_per_row * fx_y);
	fix u,v,l,dudx, dvdx, dldx;

	u = fx_u;
	v = fx_v*64;
	dudx = fx_du_dx; 
	dvdx = fx_dv_dx*64; 

	l = fx_l>>8;
	dldx = fx_dl_dx/256;
	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];

	if (!Transparency_on)	{
		const auto read_fade_table_entry = [&fadeTableLocalCopy = gr_fade_table, pixPtrLocalCopy = pixptr](const fix l, const fix v, const fix u) {
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			return fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[(f2i(v) & (64 * 63)) + (f2i(u) & 63)]];
			//end edit -MM
		};
		x = fx_xright-fx_xleft+1;

		if ((j = reinterpret_cast<uintptr_t>(dest) & 3) != 0)
			{
			j = 4 - j;

			if (j > x)
				j = x;

			while (j > 0)
				{	
				if (++index >= SWIDTH*SHEIGHT) return;
				*dest++ = read_fade_table_entry(l, v, u);
				l += dldx;
				u += dudx;
				v += dvdx;
				x--;
				j--;
				}
			}

		j &= ~3;
		while (j > 0)
			{
				uint32_t destlong;
			destlong = read_fade_table_entry(l, v, u) << 24;
			l += dldx;
			u += dudx;
			v += dvdx;
			destlong |= read_fade_table_entry(l, v, u) << 16;
			l += dldx;
			u += dudx;
			v += dvdx;
			destlong |= read_fade_table_entry(l, v, u) << 8;
			l += dldx;
			u += dudx;
			v += dvdx;
			destlong |= read_fade_table_entry(l, v, u);
			l += dldx;
			u += dudx;
			v += dvdx;
			*reinterpret_cast<uint32_t *>(dest) = destlong;
			dest += 4;
			x -= 4;
			j -= 4;
			index += 4;
			if (index+4 >= SWIDTH*SHEIGHT) return;
			}

		while (x-- > 0)
			{
			if (++index >= SWIDTH*SHEIGHT) return;
			*dest++ = read_fade_table_entry(l, v, u);
			l += dldx;
			u += dudx;
			v += dvdx;
			}

	} else {
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			c = static_cast<uint32_t>(pixptr[ (f2i(v)&(64*63)) + (f2i(u)&63) ]);
			if ( c!=TRANSPARENCY_COLOR)
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
				*dest = gr_fade_table.base_type::operator[]((l >> 8) & 0x7f)[c];
			//end edit -MM
			dest++;
			l += dldx;
			u += dudx;
			v += dvdx;
		}
	}
}

// This texture mapper uses floating point extensively and writes 8 pixels at once, so it likely works
// best on 64 bit RISC processors.
// WARNING: it is not endian clean. For big endian, reverse the shift counts in the unrolled loops. I
// have no means to test that, so I didn't try it. Please tell me if you get this to work on a big
// endian machine.
// If you're using an Alpha, use the Compaq compiler for this file for quite some fps more.
// Unfortunately, it won't compile the whole source, so simply compile everything, change the
// compiler to ccc, remove scanline.o and compile again.
// Please send comments/suggestions to falk.hueffner@student.uni-tuebingen.de.
static void c_fp_tmap_scanline_per()
{
	const auto read_pixptr_entry = [pixPtrLocalCopy = pixptr](const double rec_z, const fix v, const fix u) {
		return pixPtrLocalCopy[((static_cast<int>(v * rec_z)) & (64 * 63)) + ((static_cast<int>(u * rec_z)) & 63)];
	};
	const auto read_fade_table_entry = [&fadeTableLocalCopy = gr_fade_table, &read_pixptr_entry](const double rec_z, const fix v, const fix u, const double l) {
		return fadeTableLocalCopy.base_type::operator[](static_cast<int>(fabs(l)))[read_pixptr_entry(rec_z, v, u)];
	};
	const auto read_opaque_fade_table_entry = [&fadeTableLocalCopy = gr_fade_table](const double l, const unsigned c) {
		return fadeTableLocalCopy.base_type::operator[](static_cast<int>(fabs(l)))[c];
	};
	uint            c;
	int             x, j, index = fx_xleft + (bytes_per_row * fx_y);
	double          u, v, z, l, dudx, dvdx, dzdx, dldx, rec_z;

	u = f2db(fx_u);
	v = f2db(fx_v) * 64.0;
	z = f2db(fx_z);
	l = f2db(fx_l);
	dudx = f2db(fx_du_dx);
	dvdx = f2db(fx_dv_dx) * 64.0;
	dzdx = f2db(fx_dz_dx);
	dldx = f2db(fx_dl_dx);

	rec_z = 1.0 / z; // gcc 2.95.2 is won't do this optimization itself

	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];
	x = fx_xright - fx_xleft + 1;

	if (!Transparency_on) {
		if (x >= 8) {
			if ((j = reinterpret_cast<uintptr_t>(dest) & 7) != 0) {
				j = 8 - j;

				while (j > 0) {
					if (++index >= SWIDTH*SHEIGHT) return;
					*dest++ =
					    read_fade_table_entry(rec_z, v, u, l);
					l += dldx;
					u += dudx;
					v += dvdx;
					z += dzdx;
					rec_z = 1.0 / z;
					x--;
					j--;
				}
			}

			j = x;
			while (j >= 8) {
				uint64_t destlong =
					    read_fade_table_entry(rec_z, v, u, l);
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 8;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 16;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 24;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 32;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 40;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 48;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				destlong |=
				    static_cast<uint64_t>(read_fade_table_entry(rec_z, v, u, l)) << 56;
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;

				*(reinterpret_cast<uint64_t *>(dest)) = destlong;
				dest += 8;
				x -= 8;
				j -= 8;
				index += 8;
				if (index+8 >= SWIDTH*SHEIGHT) return;
			}
		}
		while (x-- > 0) {
			if (++index >= SWIDTH*SHEIGHT) return;
			*dest++ =
			    read_fade_table_entry(rec_z, v, u, l);
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			rec_z = 1.0 / z;
		}
	} else {
		if (x >= 8) {
			if ((j = reinterpret_cast<uintptr_t>(dest) & 7) != 0) {
				j = 8 - j;

				while (j > 0) {
					if (++index >= SWIDTH*SHEIGHT) return;
					const auto c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
					if (c != 255)
						*dest = read_opaque_fade_table_entry(l, c);
					dest++;
					l += dldx;
					u += dudx;
					v += dvdx;
					z += dzdx;
					rec_z = 1.0 / z;
					x--;
					j--;
				}
			}

			j = x;
			while (j >= 8) {
				uint64_t destlong;
				destlong = *(reinterpret_cast<uint64_t *>(dest));
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~static_cast<uint64_t>(0xFF);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c));
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 8);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 8;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 16);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 16;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 24);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 24;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 32);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 32;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 40);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 40;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 48);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 48;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;
				c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
				if (c != 255) {
					destlong &= ~(static_cast<uint64_t>(0xFF) << 56);
					destlong |= static_cast<uint64_t>(read_opaque_fade_table_entry(l, c)) << 56;
				}
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				rec_z = 1.0 / z;

				*(reinterpret_cast<uint64_t *>(dest)) = destlong;
				dest += 8;
				x -= 8;
				j -= 8;
				index += 8;
				if (index+8 >= SWIDTH*SHEIGHT) return;
			}
		}
		while (x-- > 0) {
			if (++index >= SWIDTH*SHEIGHT) return;
			c = static_cast<uint32_t>(read_pixptr_entry(rec_z, v, u));
			if (c != 255)
				*dest = read_opaque_fade_table_entry(l, c);
			dest++;
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			rec_z = 1.0 / z;
		}
	}
}

#if defined(HIRAV)
/* Hira-V: upstream's perspective scanline divides twice a pixel. */
// note the unrolling loop is broken. It is never called, and uses big endian. -- FH
static void c_tmap_scanline_per_exact()
{
	uint c;
	int x, j, index = fx_xleft + (bytes_per_row * fx_y);
	fix l,u,v,z;
	fix dudx, dvdx, dzdx, dldx;

	u = fx_u;
	v = fx_v*64;
	z = fx_z;
	dudx = fx_du_dx; 
	dvdx = fx_dv_dx*64; 
	dzdx = fx_dz_dx;

	l = fx_l>>8;
	dldx = fx_dl_dx/256;
	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];

	if (!Transparency_on)	{
		const auto pixPtrLocalCopy{pixptr};
		auto &fadeTableLocalCopy = gr_fade_table;

		x = fx_xright-fx_xleft+1; // x = number of pixels in scanline

		if ((j = reinterpret_cast<uintptr_t>(dest) & 3) != 0)
			{
			j = 4 - j;

			if (j > x)
				j = x;

			while (j > 0)
				{	
				if (++index >= SWIDTH*SHEIGHT) return;
				//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
				*dest++ = fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[static_cast<uint32_t>(pixPtrLocalCopy[((v / z) & (64 * 63)) + ((u / z) & 63)])];
				//end edit -MM
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				x--;
				j--;
				}
			}

		j &= ~3;
		while (j > 0)
			{
				uint32_t destlong;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong = fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ] << 24;
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong |= fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ] << 16;
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong |= fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ] << 8;
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong |= fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ];
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			*reinterpret_cast<uint32_t *>(dest) = destlong;
			dest += 4;
			x -= 4;
			j -= 4;
			index += 4;
			if (index+4 >= SWIDTH*SHEIGHT) return;
			}

		while (x-- > 0)
			{
			if (++index >= SWIDTH*SHEIGHT) return;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			*dest++ = fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ];
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			}

	} else {
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			c = static_cast<uint32_t>(pixptr[ ( (v/z)&(64*63) ) + ((u/z)&63) ]);
			if ( c!=TRANSPARENCY_COLOR)
				*dest = gr_fade_table.base_type::operator[]((l >> 8) & 0x7f)[c];
			dest++;
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
		}
	}
}


/* Hira-V: THE 4-PIXEL PERSPECTIVE SCANLINE. The texture coordinates are
 * divided out exactly only at span ends -- every 4 screen columns (x a
 * multiple of 4, so a whole span is one aligned word) -- and linearly
 * interpolated between, in 16.16 texels: one divide (65536/z, single precision)
 * every 4 pixels instead of 2 a pixel. The lighting and the transparency are
 * upstream's. A line on which this cannot be done safely -- z not positive at
 * both ends, or u, v or z leaving 32 bits, or a texel coordinate past 2^14 at
 * either end (u/z is monotonic between, z being positive) -- is drawn the exact
 * way. HIRAV is this definition (the host reference draws it so);
 * HIRAV_FAST's loop is held to it picture for picture. */
namespace {

struct tmap4_line
{
	int32_t u0, du, v0, dv, z0, dz;		// texels x z, and z, at pixel 0; a pixel's steps

	// 16.16 texel coordinates at pixel k
	void at(const int k, int32_t &U, int32_t &V) const
	{
		const int32_t z = int32_t(uint32_t(z0) + uint32_t(k) * uint32_t(dz));
		const int32_t u = int32_t(uint32_t(u0) + uint32_t(k) * uint32_t(du));
		const int32_t v = int32_t(uint32_t(v0) + uint32_t(k) * uint32_t(dv));
		const float r = 65536.0f / float(z);
		U = int32_t(float(u) * r);
		V = int32_t(float(v) * r);
	}

	// whether pixels 0..count (the last's end) are safe to draw this way
	bool usable(const int count) const
	{
		const auto end = [count](int32_t a, int32_t d) { return int64_t{a} + int64_t{d} * count; };
		const int64_t ze = end(z0, dz), ue = end(u0, du), ve = end(v0, dv);
		if (z0 <= 0 || ze <= 0 || ze > INT32_MAX || ue < INT32_MIN || ue > INT32_MAX || ve < INT32_MIN || ve > INT32_MAX)
			return false;
		// |t / z| < 2^14 for z > 0, as integers: no divide
		const auto ok = [](int64_t t, int64_t z) { return t > -(z << 14) && t < (z << 14); };
		return ok(u0, z0) && ok(v0, z0) && ok(ue, ze) && ok(ve, ze);
	}
};

}

static void c_tmap_scanline_per()
{
	const int index0 = fx_xleft + bytes_per_row * fx_y;
	int count = fx_xright - fx_xleft + 1;
	// upstream stops at the screen's last byte but one (++index >= SWIDTH*SHEIGHT)
	const int limit = SWIDTH * SHEIGHT - index0 - 1;
	if (count > limit)
		count = limit;
	if (count <= 0)
		return;
	const tmap4_line line{fx_u, fx_du_dx, fx_v, fx_dv_dx, fx_z, fx_dz_dx};
	if (!line.usable(count))
	{
		c_tmap_scanline_per_exact();
		return;
	}
	uint8_t *const dest = &write_buffer[index0];
	const uint8_t *const fade = reinterpret_cast<const uint8_t *>(&gr_fade_table);
	const uint8_t *const tex = reinterpret_cast<const uint8_t *>(pixptr);
	fix l = fx_l >> 8;
	const fix dl = fx_dl_dx / 256;
	int32_t U0, V0;
	line.at(0, U0, V0);
#if !defined(HIRAV_FAST)
	for (int k = 0; k < count;)
	{
		// to the next column a multiple of 4
		const int toalign = 4 - ((index0 + k) & 3);
		const int n = count - k < toalign ? count - k : toalign;
		int32_t U1, V1;
		line.at(k + n, U1, V1);
		const int32_t dU = n == 4 ? (U1 - U0) >> 2 : (U1 - U0) / n;
		const int32_t dV = n == 4 ? (V1 - V0) >> 2 : (V1 - V0) / n;
		int32_t U = U0, V = V0;
		for (int j = 0; j < n; ++j, ++k)
		{
			const uint8_t c = tex[((V >> 16) & 63) * 64 + ((U >> 16) & 63)];
			if (!Transparency_on || c != TRANSPARENCY_COLOR)
				dest[k] = fade[((l >> 8) & 0x7f) * 256 + c];
			l += dl;
			U += dU;
			V += dV;
		}
		U0 = U1;
		V0 = V1;
	}
#else
	/* the texel: (V >> 16 & 63) * 64 + (U >> 16 & 63); the fade row:
	 * (l >> 8 & 0x7f) * 256 = l & 0x7f00 */
#define HIRAV_TEXEL(U, V)	tex[((V >> 10) & 0xfc0) | ((U >> 16) & 63)]
	int k = 0;
	const int head = (4 - (index0 & 3)) & 3;
	const bool see_through = Transparency_on;
	// a part span: up to the first aligned column, or the last few
	const auto part = [&](const int n) {
		int32_t U1, V1;
		line.at(k + n, U1, V1);
		const int32_t dU = n == 4 ? (U1 - U0) >> 2 : (U1 - U0) / n;
		const int32_t dV = n == 4 ? (V1 - V0) >> 2 : (V1 - V0) / n;
		int32_t U = U0, V = V0;
		for (int j = 0; j < n; ++j, ++k)
		{
			const uint8_t c = HIRAV_TEXEL(U, V);
			if (!see_through || c != TRANSPARENCY_COLOR)
				dest[k] = fade[(l & 0x7f00) + c];
			l += dl;
			U += dU;
			V += dV;
		}
		U0 = U1;
		V0 = V1;
	};
	if (head)
		part(head < count ? head : count);
	const int whole = k + ((count - k) & ~3);
	if (!see_through && k < whole)
	{
		/* Pipelined: a span's end comes from the reciprocal computed the
		 * span before, so that divide (17 cycles) runs under a span's
		 * pixels; u, v and z stepped by adds (what at() computes, mod 2^32). */
		const uint32_t du4 = uint32_t(line.du) * 4, dv4 = uint32_t(line.dv) * 4, dz4 = uint32_t(line.dz) * 4;
		uint32_t ue = uint32_t(line.u0) + uint32_t(k + 4) * uint32_t(line.du);
		uint32_t ve = uint32_t(line.v0) + uint32_t(k + 4) * uint32_t(line.dv);
		uint32_t ze = uint32_t(line.z0) + uint32_t(k + 4) * uint32_t(line.dz);
		float r = 65536.0f / float(int32_t(ze));
		for (; k < whole; k += 4)
		{
			const int32_t U1 = int32_t(float(int32_t(ue)) * r), V1 = int32_t(float(int32_t(ve)) * r);
			ue += du4;
			ve += dv4;
			ze += dz4;
			r = 65536.0f / float(int32_t(ze));		// the next span's (past the line: unused)
			const int32_t dU = (U1 - U0) >> 2, dV = (V1 - V0) >> 2;
			const int32_t Ua = U0 + dU, Va = V0 + dV, Ub = Ua + dU, Vb = Va + dV, Uc = Ub + dU, Vc = Vb + dV;
			const fix l1 = l + dl, l2 = l1 + dl, l3 = l2 + dl;
			const uint32_t p0 = fade[(l & 0x7f00) + HIRAV_TEXEL(U0, V0)];
			const uint32_t p1 = fade[(l1 & 0x7f00) + HIRAV_TEXEL(Ua, Va)];
			const uint32_t p2 = fade[(l2 & 0x7f00) + HIRAV_TEXEL(Ub, Vb)];
			const uint32_t p3 = fade[(l3 & 0x7f00) + HIRAV_TEXEL(Uc, Vc)];
			*reinterpret_cast<uint32_t *>(dest + k) = p0 | p1 << 8 | p2 << 16 | p3 << 24;
			l = l3 + dl;
			U0 = U1;
			V0 = V1;
		}
	}
	else
		for (; k < whole;)
			part(4);
	if (k < count)
		part(count - k);
#undef HIRAV_TEXEL
#endif
}

#else
// note the unrolling loop is broken. It is never called, and uses big endian. -- FH
static void c_tmap_scanline_per()
{
	uint c;
	int x, j, index = fx_xleft + (bytes_per_row * fx_y);
	fix l,u,v,z;
	fix dudx, dvdx, dzdx, dldx;

	u = fx_u;
	v = fx_v*64;
	z = fx_z;
	dudx = fx_du_dx; 
	dvdx = fx_dv_dx*64; 
	dzdx = fx_dz_dx;

	l = fx_l>>8;
	dldx = fx_dl_dx/256;
	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];

	if (!Transparency_on)	{
		const auto pixPtrLocalCopy{pixptr};
		auto &fadeTableLocalCopy = gr_fade_table;

		x = fx_xright-fx_xleft+1; // x = number of pixels in scanline

		if ((j = reinterpret_cast<uintptr_t>(dest) & 3) != 0)
			{
			j = 4 - j;

			if (j > x)
				j = x;

			while (j > 0)
				{	
				if (++index >= SWIDTH*SHEIGHT) return;
				//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
				*dest++ = fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[static_cast<uint32_t>(pixPtrLocalCopy[((v / z) & (64 * 63)) + ((u / z) & 63)])];
				//end edit -MM
				l += dldx;
				u += dudx;
				v += dvdx;
				z += dzdx;
				x--;
				j--;
				}
			}

		j &= ~3;
		while (j > 0)
			{
				uint32_t destlong;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong = fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ] << 24;
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong |= fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ] << 16;
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong |= fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ] << 8;
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			destlong |= fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ];
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			*reinterpret_cast<uint32_t *>(dest) = destlong;
			dest += 4;
			x -= 4;
			j -= 4;
			index += 4;
			if (index+4 >= SWIDTH*SHEIGHT) return;
			}

		while (x-- > 0)
			{
			if (++index >= SWIDTH*SHEIGHT) return;
			//edited 05/18/99 Matt Mueller - changed from 0xff00 to 0x7f00 to fix glitches
			*dest++ = fadeTableLocalCopy.base_type::operator[]((l >> 8) & 0x7f)[pixPtrLocalCopy[ ( (v/z)&(64*63) ) + ((u/z)&63) ] ];
			//end edit -MM
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
			}

	} else {
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			c = static_cast<uint32_t>(pixptr[ ( (v/z)&(64*63) ) + ((u/z)&63) ]);
			if ( c!=TRANSPARENCY_COLOR)
				*dest = gr_fade_table.base_type::operator[]((l >> 8) & 0x7f)[c];
			dest++;
			l += dldx;
			u += dudx;
			v += dvdx;
			z += dzdx;
		}
	}
}

#endif

static void c_tmap_scanline_quad()
{
	uint c;
	int x, index = fx_xleft + (bytes_per_row * fx_y);
	fix u,v,l,dudx, dvdx, dldx;

	// Quadratic setup stuff:
	fix a1, a2, b1, b2, dudx1, dvdx1;
	fix u0 = fx_u;
	fix u2 = fx_u + fx_du_dx*(fx_xright-fx_xleft+1);	// This just needs to be uright from outer loop
	fix v0 = fx_v;
	fix v2 = fx_v + fx_dv_dx*(fx_xright-fx_xleft+1);	// This just needs to be vright from outer loop
	fix w0 = fx_z;
	fix w2 = fx_z + fx_dz_dx*(fx_xright-fx_xleft+1);	// This just needs to be zright from outer loop
	fix u1 = fixdiv((u0+u2),(w0+w2));						
	fix v1 = fixdiv((v0+v2),(w0+w2));
	int dx = fx_xright-fx_xleft+1;		
	u0 = fixdiv( u0, w0 );	// Divide Z out.  This should be in outer loop
	v0 = fixdiv( v0, w0 );	// Divide Z out.  This should be in outer loop
	u2 = fixdiv( u2, w2 );	// Divide Z out.  This should be in outer loop
	v2 = fixdiv( v2, w2 );	// Divide Z out.  This should be in outer loop
	a1 = (-3*u0+4*u1-u2)/dx;			
	b1 = (-3*v0+4*v1-v2)/dx;
	a2 = (2*(u0-2*u1+u2))/(dx*dx);	
	b2 = (2*(v0-2*v1+v2))/(dx*dx);
	dudx = a1 + a2;
	dvdx = b1 + b2;
	dudx1 = 2*a2;
	dvdx1 = 2*b2;
	u = u0;
	v = v0;

	// Normal lighting setup
	l = fx_l>>8;
	dldx = fx_dl_dx>>8;
	
	// Normal destination pointer setup
	auto dest = &write_buffer[fx_xleft + (bytes_per_row * fx_y)];

	if (!Transparency_on)	{
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			*dest++ = gr_fade_table.base_type::operator[]((l >> 8) & 0x7f)[pixptr[  (f2i(v)&63)*64 + (f2i(u)&63) ] ];
			l += dldx;
			u += dudx;
			v += dvdx;
			dudx += dudx1;		// Extra add for quadratic!
			dvdx += dvdx1;		// Extra add for quadratic!
		}
	} else {
		for (x= fx_xright-fx_xleft+1 ; x > 0; --x ) {
			if (++index >= SWIDTH*SHEIGHT) return;
			c = static_cast<uint32_t>(pixptr[  (f2i(v)&63)*64 + (f2i(u)&63) ]);
			if ( c!=255)
				*dest = gr_fade_table.base_type::operator[]((l >> 8) & 0x7f)[c];
			dest++;
			l += dldx;
			u += dudx;
			v += dvdx;
			dudx += dudx1;		// Extra add for quadratic!
			dvdx += dvdx1;		// Extra add for quadratic!
		}
	}
}

//runtime selection of optimized tmappers.  12/07/99  Matthew Mueller
//the reason I did it this way rather than having a *tmap_funcs that then points to a c_tmap or fp_tmap struct thats already filled in, is to avoid a second pointer dereference.
void select_tmap(const std::string &type)
{
	if (type == "fp")
	{
		cur_tmap_scanline_per=c_fp_tmap_scanline_per;
	}
	else if (type == "quad")
	{
		cur_tmap_scanline_per=c_tmap_scanline_quad;
	}
	else {
		cur_tmap_scanline_per=c_tmap_scanline_per;
	}
}

}
