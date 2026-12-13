/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40/P78: sanitize only invalid components of fragment colour stores.
 * Keep BuiltIns (depth, sample mask), integer and non-colour outputs intact. */
#pragma once
#include <stdlib.h>
#include <string.h>
#include "mc7_fp_output.h"

static uint32_t *mc7_nan_guard_ex(const uint32_t *w,size_t n,size_t *out_n,unsigned *guarded,bool inf){
    if(guarded)*guarded=0;
    if(!w||n<5||w[0]!=0x07230203u||!out_n)return NULL;
    uint32_t bound=w[3];
    if(bound<2||bound>(1u<<22))return NULL;
    uint8_t *kind=calloc(bound,1),*flags=calloc(bound,1);
    uint32_t *a=calloc(bound,sizeof(*a));
    if(!kind||!a||!flags)goto fail;
    struct mc7_fp_types types={0};
    unsigned entries=0;bool fragment=false;size_t first_fn=0;
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)goto fail;
        if(op==15&&wc>=3){entries++;fragment=w[i+1]==4;}
        if(op==71&&wc>=3&&w[i+1]<bound){
            if(w[i+2]==30)flags[w[i+1]]|=1;
            if(w[i+2]==11)flags[w[i+1]]|=2;
        }
        if(!first_fn)mc7_fp_type(&types,kind,a,w+i,bound);
        if(op==32&&wc==4&&w[i+2]==3&&w[i+1]<bound&&w[i+3]<bound){kind[w[i+1]]=5;a[w[i+1]]=w[i+3];}
        if(op==59&&wc>=4&&w[i+3]==3&&w[i+1]<bound&&w[i+2]<bound&&kind[w[i+1]]==5&&flags[w[i+2]]==1){
            kind[w[i+2]]=6;a[w[i+2]]=a[w[i+1]];
        }
        if(op==54&&!first_fn)first_fn=i;
        if((op==65||op==66)&&wc>=4&&w[i+1]<bound&&w[i+2]<bound&&w[i+3]<bound&&kind[w[i+3]]==6&&kind[w[i+1]]==5){
            kind[w[i+2]]=6;a[w[i+2]]=a[w[i+1]];
        }
        i+=wc;
    }
    if(!fragment||entries!=1||!first_fn)goto fail;
    unsigned need=0,stores=0;
    for(size_t i=first_fn;i<n;i+=w[i]>>16){
        if((w[i]&65535u)!=62||(w[i]>>16)<3||w[i+1]>=bound||kind[w[i+1]]!=6)continue;
        unsigned c=mc7_fp_lanes(a[w[i+1]],kind,a);
        if(c){need|=1u<<c;stores++;}
    }
    if(!stores)goto fail;
    uint32_t decl[48],next=bound;
    size_t nd=mc7_fp_declare(&types,need,true,&next,decl);
    if(n>SIZE_MAX/4-nd||stores>(SIZE_MAX/4-n-nd)/27u)goto fail;
    uint32_t *o=malloc((n+nd+(size_t)stores*27u)*sizeof(*o));
    if(!o)goto fail;
    memcpy(o,w,first_fn*4);memcpy(o+first_fn,decl,nd*4);
    size_t k=first_fn+nd;
    for(size_t i=first_fn;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        uint32_t t=(op==62&&wc>=3&&w[i+1]<bound&&kind[w[i+1]]==6)?a[w[i+1]]:0;
        unsigned c=mc7_fp_lanes(t,kind,a);
        if(c){
            uint32_t val=w[i+2];
            bool half=kind[t]==MC7_FP_HALF;
            if(half)val=mc7_fp_convert(o,&k,&next,types.fp32[c],val);
            uint32_t bad=mc7_fp_invalid(o,&k,&next,types.boolean[c],val,inf),sel=next++;
            o[k++]=(6u<<16)|169;o[k++]=types.fp32[c];o[k++]=sel;o[k++]=bad;o[k++]=types.zero[c];o[k++]=val;
            if(half)sel=mc7_fp_convert(o,&k,&next,t,sel);
            memcpy(o+k,w+i,wc*4);o[k+2]=sel;
        }else memcpy(o+k,w+i,wc*4);
        i+=wc;k+=wc;
    }
    free(kind);free(a);free(flags);
    if(next>(1u<<22)){free(o);return NULL;}
    o[3]=next;*out_n=k;if(guarded)*guarded=stores;
    return o;
fail:
    free(kind);free(a);free(flags);return NULL;
}
static uint32_t *mc7_nan_guard(const uint32_t *w,size_t n,size_t *out_n,unsigned *guarded){
    return mc7_nan_guard_ex(w,n,out_n,guarded,false);
}
