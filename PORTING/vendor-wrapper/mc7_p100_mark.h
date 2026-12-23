/* SPDX-License-Identifier: GPL-3.0-or-later
 * P100 (118.40.178): the vertex shaders of FC 27's menu backgrounds, marked.
 *
 * The 177 GPU profile: the menus' backgrounds are drawn into the HDR frame with a
 * D32S8 depth buffer (the match uses D32), so P69 (8-bit frame) never met them:
 * the main menu's photo by 0f0e256ae6e0aeba (6 vertices), the green room by
 * f8429b2ed4a39c65 with the depth prepass 65bdd075110fab75 (108 vertices each).
 * Those names are the pack's keys; the driver only sees SPIR-V, which the host may
 * have edited. So the private library (mc7_p95_dual_all.h) gives these modules one
 * OpString more, without effect on the shader, and the driver looks for it.
 */
#ifndef MC7_P100_MARK_H
#define MC7_P100_MARK_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define P100_KEY_QUAD UINT64_C(0x0f0e256ae6e0aeba)
#define P100_KEY_MESH UINT64_C(0xf8429b2ed4a39c65)
#define P100_KEY_MESH_DEPTH UINT64_C(0x65bdd075110fab75)
enum{P100_NONE=0,P100_QUAD=1,P100_MESH=2,P100_MESH_DEPTH=3};
static inline int p100_key_kind(uint64_t k){return k==P100_KEY_QUAD?P100_QUAD:k==P100_KEY_MESH?P100_MESH:k==P100_KEY_MESH_DEPTH?P100_MESH_DEPTH:P100_NONE;}
/* where the debug section starts: after the capabilities, extensions, imports, memory model, entry points and modes */
static inline int p100_head(uint32_t op){return op==17||op==10||op==11||op==14||op==15||op==16||op==331;}
/* The words with OpString "mc7-p100-<kind>" (malloc'd), or NULL. */
static inline uint32_t *p100_mark(const uint32_t *w,size_t n,int kind,size_t *on){
 if(!w||n<6||w[0]!=0x07230203u||kind<1||kind>9||!w[3]||w[3]>=0x3fffffu)return NULL;
 size_t i=5;
 while(i<n){const uint32_t len=w[i]>>16;if(!len||len>n-i)return NULL;if(!p100_head(w[i]&0xffffu))break;i+=len;}
 if(i>=n)return NULL;
 uint32_t s[5]={5u<<16|7u,w[3],0,0,0};char t[12]="mc7-p100-0";t[9]=(char)('0'+kind);memcpy(s+2,t,12);
 uint32_t *o=malloc((n+5)*4);if(!o)return NULL;
 memcpy(o,w,i*4);memcpy(o+i,s,sizeof s);memcpy(o+i+5,w+i,(n-i)*4);
 o[3]=w[3]+1;*on=n+5;return o;
}
/* The kind a module is marked with, or 0. */
static inline int p100_kind(const uint32_t *w,size_t n){
 if(!w||n<6||w[0]!=0x07230203u)return 0;
 for(size_t i=5;i<n;){
  const uint32_t len=w[i]>>16,op=w[i]&0xffffu;if(!len||len>n-i)return 0;
  if(op==7&&len==5&&!memcmp(w+i+2,"mc7-p100-",9)){const char *c=(const char *)(w+i+2);return c[9]>='1'&&c[9]<='3'&&!c[10]?c[9]-'0':0;}
  if(!p100_head(op)&&op!=7&&op!=3&&op!=4&&op!=2&&op!=330)return 0;   /* past the debug strings and sources */
  i+=len;
 }
 return 0;
}
#endif
