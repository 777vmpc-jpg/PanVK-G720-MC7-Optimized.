/* SPDX-License-Identifier: GPL-3.0-or-later
 * P97 (118.40.175): FC 27's automatic exposure, averaged over the whole screen.
 *
 * The 174 device log carried the code of the two shaders P96 refused:
 * a1181f933d1a660e averages a block of the frame into a tile, 595d7a47ad27b74b
 * averages the tiles into the texel exposure is taken from. Both add up 32-lane
 * warps first and join the eight warps through workgroup memory afterwards. As
 * one-lane subgroups (what the host does on 16-lane Mali) nothing is added: a
 * tile is one thread's four samples, and the screen's average is ONE tile of
 * the first 32. Exposure then follows whatever is under that tile.
 *
 * P96 cannot help: warps past the last one skip the second sum, so a barrier
 * there would hang. These modules (test_p97/tile.comp, mean.comp) do the same sums in
 * the same order without subgroups. Used only for exactly the reviewed modules.
 *
 * P98 (118.40.176): 0e63b702d529782e counts a tile's pixels in 256 bins and adds
 * them to a histogram. Each thread adds its own bin, and the warp's lanes with the
 * same address first add up among themselves (a XOR butterfly over 32 lanes).
 * Addresses are all different, so on real warps nothing is added; as one-lane
 * subgroups every shuffle returns the own value and each thread adds its count 32
 * times. test_p97/hist.comp adds it once. The other three FC compute shaders that
 * run as one-lane subgroups take per-thread paths when the ballot is not full.
 *
 * P97 dim (118.40.178): the mean module can hand on a brighter scene than metered,
 * so exposure settles lower. 177 did that by a quarter stop everywhere: its videos
 * show the pitch view at a mean of 91 of 255 (105 in 176; the user: too dark) and
 * close shots still with 13 to 20 % of the picture at 235 or more (too bright). Now
 * it follows how mixed the picture is: nothing for the pitch, up to 0.65 stops for
 * shots with sky, white shirts or posts; 179: up to 0.9, as 178 was still too bright
 * there (see also mc7_p103_present.h). A matter of taste, not a repair.
 *
 * P97 grass (118.40.183): the 182 photos have the same pitch at a luma of 104 to 107
 * in play, 151 in a close goal shot and 85 behind the goal, because exposure follows
 * the whole picture and grass is 90 % of it in one shot and 28 % in another. In play
 * the picture's mean is the grass's own (ratio 0.92 to 1.03 in three photos), so the
 * mean module now hands on the mean of the tiles that are grass, in every shot with
 * more than a few of them.
 *
 * 118.40.184: on the device that worked (grass at 75 to 94 in four shots), but not
 * for shots without grass and for the second or two after a cut from one (207), as
 * the eye still starts from there. The dim meant for those never did anything: a
 * tile's rgb is already exposed, its log luminance is the scene's own (the buffers
 * in the 174 and 175 host logs), and the dim compared them as they were, so it was
 * always 0. The module now finds the exposure from the tiles and takes it out. The
 * dim holds outdoors only, up to 1.2 stops; menus and rooms stay as metered.
 * MC7_FC_DIM=0: as metered.
 */
#ifndef MC7_P97_EXPOSURE_H
#define MC7_P97_EXPOSURE_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_p97_spv.h"
typedef struct { uint64_t hash; size_t words; const uint32_t *spv; size_t n; uint32_t shared; } p97_swap;
static const p97_swap p97_swaps[]={
 {UINT64_C(0xa830f40a2720aed7),19729,p97_tile_spv,sizeof p97_tile_spv/4,4096},   /* a1181f933d1a660e */
 {UINT64_C(0x92020c374fc2a200),19480,p97_mean_spv,sizeof p97_mean_spv/4,5120},   /* 595d7a47ad27b74b */
 {UINT64_C(0x47fd683ee2e1c70a),2355,p97_hist_spv,sizeof p97_hist_spv/4,1024},    /* 0e63b702d529782e (P98) */
};
/* The replacement (malloc'd) for exactly these words, or NULL. hash: p95_hash of them.
 * added: workgroup bytes past what the original has (the table never shrinks). */
static bool p97_grass;   /* set once, before the library is built */
static inline uint32_t *p97_exposure(uint64_t hash,size_t n,size_t *on,uint32_t shared,uint32_t *added){
 for(unsigned i=0;i<sizeof p97_swaps/sizeof *p97_swaps;i++){
  const p97_swap *s=&p97_swaps[i];
  if(s->words!=n||s->hash!=hash)continue;
  const bool grass=p97_grass&&s->spv==p97_mean_spv;
  const uint32_t *spv=grass?p97_grass_spv:s->spv;const size_t sn=grass?sizeof p97_grass_spv/4:s->n;
  const uint32_t need=s->shared+(grass?4096u:0u);   /* the grass module's second sum */
  uint32_t *o=malloc(sn*4);if(!o)return NULL;
  memcpy(o,spv,sn*4);*on=sn;*added=need>shared?need-shared:0;
  return o;
 }
 return NULL;
}
#endif
