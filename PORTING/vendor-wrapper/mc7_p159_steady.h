/* SPDX-License-Identifier: GPL-3.0-or-later
 * P159 (118.40.220): what FC 27's automatic exposure is told holds still inside a shot.
 *
 * The game averages the log of the light of the whole picture, reads the result back and lets its exposure follow it. The advertising boards are lit and take up to 40 % of a close
 * shot. In a video of the 219 run a goalkeeper stands before a white board; it turns black, with no cut, and within a second the red of the shirt goes from 0.50 to 0.73 of the
 * screen and the seats from 0.21 to 0.27. At 22 s of the same video a black board turns white and everything goes dark. That is one kind of the light that comes and goes in scenes
 * and replays, and P106, which works on the finished picture, sees too little of it: boards are not pitch, and what stands before them changes much more than the picture's mean.
 *
 * So the module that adds the tiles up (P97's mean, test_p97/mean.comp with -DSTEADY) keeps the last picture's tiles. A cut takes what is measured at once, as before. Inside a shot
 * what is handed on moves by the mean change of the tiles, each held within 0.12 of a natural log: a camera that turns to the sky is followed, a board that jumps by 3 counts for
 * a thirtieth of it. What is left is closed at 0.6 % a picture, and quickly while one shot dissolves into another. Menus are as measured.
 *
 * Only what the game measures is changed. Both numbers of its exposure (the one the scene is drawn with, the one of the last step) are the game's, made from the same reading, so
 * they stay with each other; P156 changed one of them and came apart at every cut. That a changed reading moves the game's exposure was seen on the device in 183 and 184.
 *
 * Only for exactly the module P97 puts in the game's place. Without bufferDeviceAddress, or for what is not a number: as measured. MC7_FC_STEADY=0 turns it off. */
#ifndef MC7_P159_STEADY_H
#define MC7_P159_STEADY_H
#include "mc7_p156_eye.h"
/* floats of the state, as mean.comp's Meter has them; it is where P156's would be (the two are never on together) */
enum{P159_HELD=0,P159_SCENE,P159_VALID,P159_AGE,P159_CUTS,P159_STAY,P159_LIKE,P159_KIND=P156_KIND};
static inline uint32_t *p159_steady(const uint32_t *w,size_t n,uint64_t state,size_t *on){
 if(!w||!state||state&15u||n!=sizeof p97_mean_spv/4||memcmp(w,p97_mean_spv,sizeof p97_mean_spv))return NULL;
 return p156_ours(p97_mean_steady_spv,sizeof p97_mean_steady_spv/4,state,on);
}
#endif
