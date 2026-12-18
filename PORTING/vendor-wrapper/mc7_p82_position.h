/* SPDX-License-Identifier: GPL-3.0-or-later
 * P82: conservative adaptation of Core-v2 76e753e for the native bridge.
 * Decorate only a vertex entry point's BuiltIn Position output. No new IDs,
 * no changes to instructions/precision/coordinates; never touch mixed stages
 * or grouped decorations. The caller validates before passing to the HAL. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#define P82_SPV_MAX_WORDS (1024u*1024u)
struct p82_position { uint32_t target, member; unsigned words; };
static inline uint32_t *p82_invariant(const uint32_t *w,size_t n,size_t *on){
    *on=0;
    if(!w||n<5||n>P82_SPV_MAX_WORDS||w[0]!=0x07230203u)return NULL;
    struct p82_position pos[16];unsigned count=0,entries=0;size_t insert=0;
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)return NULL;
        if(op==15u){ /* OpEntryPoint: single vertex module only */
            if(wc<4||w[i+1]!=0u||++entries!=1)return NULL;
        }
        if(op==73u||op==74u||op==75u)return NULL; /* decoration groups */
        const int direct=op==71u&&wc==4&&w[i+2]==11u&&w[i+3]==0u;
        const int member=op==72u&&wc==5&&w[i+3]==11u&&w[i+4]==0u;
        if(direct||member){
            struct p82_position p={w[i+1],member?w[i+2]:0u,member?5u:4u};
            unsigned k=0;
            for(;k<count;k++)if(pos[k].target==p.target&&pos[k].member==p.member&&pos[k].words==p.words)break;
            if(k==count){if(count==16u)return NULL;pos[count++]=p;}
            insert=i+wc;
        }
        i+=wc;
    }
    if(entries!=1||!count)return NULL;
    /* Invariant itself consumes one fewer word than BuiltIn; check all
     * existing annotations even if they precede/follow BuiltIn. */
    size_t extra=0;
    for(unsigned k=0;k<count;k++){
        for(size_t i=5;i<n;i+=w[i]>>16){
            unsigned wc=w[i]>>16,op=w[i]&65535u;
            if((pos[k].words==4u&&op==71u&&wc==3u&&w[i+1]==pos[k].target&&w[i+2]==18u)||
               (pos[k].words==5u&&op==72u&&wc==4u&&w[i+1]==pos[k].target&&w[i+2]==pos[k].member&&w[i+3]==18u)){
                pos[k].words=0;break;
            }
        }
        if(pos[k].words)extra+=pos[k].words-1u;
    }
    if(!extra)return NULL;
    uint32_t *out=malloc((n+extra)*sizeof(*out));if(!out)return NULL;
    memcpy(out,w,insert*sizeof(*w));size_t p=insert;
    for(unsigned k=0;k<count;k++){
        if(pos[k].words==4u){out[p++]=(3u<<16)|71u;out[p++]=pos[k].target;out[p++]=18u;}
        else if(pos[k].words==5u){out[p++]=(4u<<16)|72u;out[p++]=pos[k].target;out[p++]=pos[k].member;out[p++]=18u;}
    }
    memcpy(out+p,w+insert,(n-insert)*sizeof(*w));*on=n+extra;return out;
}
