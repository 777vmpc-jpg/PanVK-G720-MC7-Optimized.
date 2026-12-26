/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P168 (118.40.228): FC 27's big pixel shaders read the lights, the shadows and the crowd's people in rows.
 *
 * ARM's compiler for this GPU (malioc, Mali-G720) counts one cycle of the memory unit for a read, of one number as of four side by side, and the big pixel shaders wait for that
 * unit: 104 cycles of it beside 15 of arithmetic in one of the stadium's. Every light is about forty numbers, read one by one for every pixel, because the host writes the
 * address of each on its own and a compiler may not know that two of them are neighbours. P154 says so for the vertex shaders (p154_rows: the second becomes the first + 1; the
 * same places are read in the same order). In 215 it was tried on pixel shaders by count alone, before P163, and set aside.
 *
 * Over the 298 pixel shaders of the 215 dump, after P163: 179 change, 6468 -> 4828 cycles of the memory unit, none worse, no more registers but in three small ones.
 * The small ones stay as they are: the driver knows some of them by their very words. MC7_FC_ROWS=0 off. */
#ifndef MC7_P168_PIXEL_ROWS_H
#define MC7_P168_PIXEL_ROWS_H
#include "mc7_p154_geometry.h"
#define P168_LEAST 4000u   /* words, as P163 */
/* NULL: it stays as it is. */
static uint32_t *p168_pixel(const uint32_t *w,size_t n,size_t *on,unsigned *uses,unsigned *rows){
    *on=0;*uses=*rows=0;return n<P168_LEAST?NULL:p154_rows(w,n,4,on,uses,rows);
}
#endif
