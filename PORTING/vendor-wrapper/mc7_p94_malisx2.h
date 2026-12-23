/* SPDX-License-Identifier: GPL-3.0-or-later
 * P94: independent ID9 adaptations of malisx2 0.7.2's precision rules.
 * No changes to native GPU command streams, projection, or game assets.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Keep historical choices. Mode 3 (148-172 docked default, now opt-in) is the
 * single-colour-attachment FP32 Inf hold. 173: docked FC 0.2.2.1 uses the
 * handheld set 1. No B10G11R11, feedback-loop emulation or global NaN rewrite. */
static inline int p94_light_mode(bool fc,bool exact,const char *opmode,const char *opt){
    if(!fc)return 0;
    if(opt&&*opt){
        if(!strcmp(opt,"0"))return 0;
        if(!strcmp(opt,"130")||!strcmp(opt,"2"))return 2;
        if(!strcmp(opt,"3"))return 3;
        return 1; /* preserve previous explicit choice semantics */
    }
    if(!opmode||!*opmode||!strcmp(opmode,"0"))return 1;
    return exact&&!strcmp(opmode,"1")?1:0; /* 173: was 3 */
}
static inline int p94_target_mode(int mode){
    return mode==2?1:mode==1?2:mode==3?3:0;
}

/* malisx2 mali_shader.c: drop_trunc_before_f2i. Port only the direct,
 * single-use FP32 trunc -> i32/u32 conversion (both round toward zero).
 * No reassociation, clamp movement, narrowing or fast math. The SPIR-V
 * boundary lacks NIR def-use metadata: conservatively count every raw
 * operand equal to an ID, even literal coincidences; these can only
 * suppress a candidate, never cause a live trunc to be removed.
 * Reject relaxed precision, decoration groups, non-fragment/compute
 * modules and unknown operand shape. Caller validates before dispatch.
 */
#define P94_MAX_ID 131072u
#define P94_MAX_WORDS (1u<<20)
struct p94_id {
    uint32_t def, src, convert;
    uint32_t refs;
    uint8_t kind, width; /* 1 float32, 2 signed32, 3 unsigned32; width 1..4 */
};
static inline uint32_t *p94_trunc_apply(const uint32_t *w,size_t n,size_t *on,unsigned *removed){
    if(on)*on=0;
    if(removed)*removed=0;
    if(!w||!on||!removed||n<5||n>P94_MAX_WORDS||w[0]!=0x07230203u||w[3]<2||w[3]>P94_MAX_ID)return NULL;
    const uint32_t bound=w[3];uint32_t glsl=0;bool entry=false,trunc=false,cast=false;
    for(size_t i=5;i<n;){
        const uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(!len||len>n-i)return NULL;
        if(op==11&&len==6&&w[i+2]==0x4c534c47u&&w[i+3]==0x6474732eu&&w[i+4]==0x3035342eu&&w[i+5]==0u){ /* GLSL.std.450 */
            if(!w[i+1]||w[i+1]>=bound||glsl)return NULL;
            glsl=w[i+1];
        }
        if(op==15){
            if(len<4||(w[i+1]!=4u&&w[i+1]!=5u))return NULL;
            entry=true;
        }
        if((op==71&&len>=3&&(w[i+2]==0u||w[i+2]==39u||w[i+2]==40u))||
           (op==72&&len>=4&&(w[i+3]==0u||w[i+3]==39u||w[i+3]==40u))||
           op==73||op==74||op==75)return NULL;
        if(op==12&&len==6&&w[i+3]==glsl&&glsl&&w[i+4]==3u)trunc=true;
        if((op==109||op==110)&&len==4)cast=true;
        i+=len;
    }
    if(!entry||!glsl||!trunc||!cast)return NULL;
    struct p94_id *ids=calloc(bound,sizeof(*ids));if(!ids)return NULL;
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        for(uint32_t j=1;j<len;j++){const uint32_t v=w[i+j];if(v&&v<bound&&ids[v].refs<UINT32_MAX)ids[v].refs++;}
        if(op==22&&len==3&&w[i+1]<bound&&w[i+1]&&w[i+2]==32){ids[w[i+1]].kind=1;ids[w[i+1]].width=1;}
        if(op==21&&len==4&&w[i+1]<bound&&w[i+1]&&w[i+2]==32&&w[i+3]<=1){ids[w[i+1]].kind=w[i+3]?2:3;ids[w[i+1]].width=1;}
        if(op==23&&len==4&&w[i+1]&&w[i+1]<bound&&w[i+2]&&w[i+2]<bound&&w[i+3]>=2&&w[i+3]<=4&&ids[w[i+2]].width==1){
            ids[w[i+1]].kind=ids[w[i+2]].kind;ids[w[i+1]].width=(uint8_t)w[i+3];
        }
        if(op==12&&len==6&&w[i+3]==glsl&&w[i+4]==3u){
            const uint32_t type=w[i+1],id=w[i+2],src=w[i+5];
            if(!type||type>=bound||!id||id>=bound||!src||src>=bound)goto fail;
            if(ids[type].kind==1&&ids[type].width){ids[id].def=(uint32_t)i;ids[id].src=src;ids[id].width=ids[type].width;}
        }
        if((op==109||op==110)&&len==4){
            const uint32_t type=w[i+1],id=w[i+2],src=w[i+3];
            if(!type||type>=bound||!id||id>=bound||!src||src>=bound)goto fail;
            if(ids[src].def&&ids[type].kind==(op==109?3:2)&&ids[type].width==ids[src].width)
                ids[src].convert=(uint32_t)i;
        }
        i+=len;
    }
    unsigned count=0;
    for(uint32_t id=1;id<bound;id++){
        if(ids[id].def&&ids[id].convert&&ids[id].refs==2u)count++;
        else ids[id].convert=0;
    }
    if(!count)goto fail;
    uint32_t *o=malloc((n-(size_t)count*6u)*sizeof(*o));if(!o)goto fail;
    memcpy(o,w,5*sizeof(*o));size_t k=5;
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(op==12&&len==6&&w[i+2]<bound&&ids[w[i+2]].def==i&&ids[w[i+2]].convert){i+=len;continue;}
        memcpy(o+k,w+i,len*sizeof(*o));
        if((op==109||op==110)&&len==4&&w[i+3]<bound&&ids[w[i+3]].convert==i)o[k+3]=ids[w[i+3]].src;
        k+=len;i+=len;
    }
    free(ids);*on=k;*removed=count;return o;
fail:
    free(ids);return NULL;
}
