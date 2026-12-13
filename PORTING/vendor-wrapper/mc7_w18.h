/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* W18: explicit local memory semantics for the exact three W16 light-list
 * compute modules. Device-scope relaxed atomics are not inherently invalid;
 * this is a scoped vendor compiler compatibility experiment. Do not alter
 * the histogram, SSBO or image atomics, float arithmetic or list capacity. */
struct w18_spec {
    uint32_t ptr_type,old_scope,old_sem,wg,acqrel,n;
    uint32_t ptr[5],opcode[5];
};
static inline const struct w18_spec *w18_rule(uint64_t hash){
    static const struct w18_spec r[]={
        {934,1022,1023,1089,1090,5,{1019,1083,1943,2171,2188},{239,239,234,227,230}},
        {2070,2179,2180,2087,2088,3,{2177,2186,3621},{237,239,234}},
        {3005,3126,3127,3034,3035,4,{3124,3133,5470,5567},{237,239,234,234}}
    };
    if(hash==UINT64_C(0xa3cd3a6c474f8128))return r;
    if(hash==UINT64_C(0xed8b78eb8202f73e))return r+1;
    if(hash==UINT64_C(0x218f6aea03ab4d07))return r+2;
    return NULL;
}
#define W18_OP(n,o) (((uint32_t)(n)<<16)|(uint32_t)(o))
static inline uint32_t *mc7_w18_apply(const uint32_t *w,size_t bytes,uint64_t hash,size_t *out_bytes){
    const struct w18_spec *s=w18_rule(hash);
    if(!s||!w||!out_bytes||bytes<20||bytes%4||bytes>(1u<<20)||
       w[0]!=0x07230203u||w[1]!=0x00010300u||!w[3]||w[3]==UINT32_MAX)return NULL;
    size_t n=bytes/4,first_fn=0,at[5]={0};
    uint32_t consts=0,ptrs=0,atomics=0;
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535;
        if(!len||len>n-i)return NULL;
        if(op==54&&!first_fn)first_fn=i;
        if(p[0]==W18_OP(4,32)&&p[1]==s->ptr_type&&p[2]==4&&p[3]==1)consts|=1;
        if(p[0]==W18_OP(4,43)&&p[1]==1){
            if(p[2]==s->old_scope&&p[3]==1)consts|=2;
            if(p[2]==s->old_sem&&!p[3])consts|=4;
            if(p[2]==s->wg&&p[3]==2)consts|=8;
            if(p[2]==s->acqrel&&p[3]==264)consts|=16;
        }
        for(unsigned k=0;k<s->n;k++){
            if((op==65||op==66)&&len>=5&&p[1]==s->ptr_type&&p[2]==s->ptr[k])ptrs|=1u<<k;
            if(op>=227&&op<=242&&len>=6&&p[3]==s->ptr[k]){
                unsigned want=s->opcode[k]==227?6:s->opcode[k]==230?9:7;
                if(op!=s->opcode[k]||len!=want||p[1]!=1||p[4]!=s->old_scope||
                   p[5]!=s->old_sem||(op==230&&p[6]!=s->old_sem)||(atomics&(1u<<k)))return NULL;
                atomics|=1u<<k;at[k]=i;
            }
        }
        i+=len;
    }
    unsigned mask=(1u<<s->n)-1;
    if(consts!=31||ptrs!=mask||atomics!=mask||!first_fn)return NULL;
    /* Acquire is needed only for the atomic load and the failed CAS. */
    const unsigned extra=s->n==5?4:0;
    uint32_t *out=malloc(bytes+extra*4);
    if(!out)return NULL;
    memcpy(out,w,first_fn*4);
    const uint32_t acquire=w[3];
    if(extra){
        const uint32_t c[]={W18_OP(4,43),1,acquire,258};
        memcpy(out+first_fn,c,sizeof c);out[3]++;
    }
    memcpy(out+first_fn+extra,w+first_fn,(n-first_fn)*4);
    for(unsigned k=0;k<s->n;k++){
        uint32_t *p=out+at[k]+(at[k]>=first_fn?extra:0);
        p[4]=s->wg;
        p[5]=s->opcode[k]==227?acquire:s->acqrel;
        if(s->opcode[k]==230)p[6]=acquire;
    }
    *out_bytes=bytes+extra*4;return out;
}
#undef W18_OP
