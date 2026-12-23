/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC 174: after the 173 environment probe A/B, operate at the observed
 * HDR -> LDR correction pass, before the nonlinear colour LUT and the
 * separate UI composition input. Exact original SPIR-V fingerprints
 * and IR operands only: do not modify other channels/shaders or assets.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
struct fc174_site {uint32_t result,colour,gain;};
struct fc174_rule {uint64_t hash;size_t words;uint32_t half;struct fc174_site site[3];};
static const struct fc174_rule fc174_rules[]={
    {UINT64_C(0x150bcfad749065ef),3667,899,{{606,597,605},{610,607,609},{614,601,613}}},
    {UINT64_C(0x4ff67973d88a0106),3923,990,{{648,630,647},{652,649,651},{656,634,655}}}
};
static inline const struct fc174_rule *fc174_find(uint64_t hash,size_t n){
    for(size_t i=0;i<sizeof(fc174_rules)/sizeof(fc174_rules[0]);i++)
        if(fc174_rules[i].hash==hash&&fc174_rules[i].words==n)return &fc174_rules[i];
    return NULL;
}
static uint32_t *fc174_apply_impl(const uint32_t *w,size_t n,const struct fc174_rule *rule,size_t *out_n){
    if(!w||!rule||n<5||w[0]!=0x07230203u||w[3]>=0x003ffffbu||n>SIZE_MAX/4-15)return NULL;
    unsigned half=0,hits[3]={0};
    for(size_t i=5;i<n;){
        unsigned len=w[i]>>16,op=w[i]&65535u;
        if(!len||len>n-i)return NULL;
        if(op==43&&len==4&&w[i+1]==4&&w[i+2]==rule->half&&w[i+3]==0x3f000000u)half++;
        if(op==133&&len==5&&w[i+1]==4)
            for(unsigned k=0;k<3;k++)if(w[i+2]==rule->site[k].result&&w[i+3]==rule->site[k].colour&&w[i+4]==rule->site[k].gain)hits[k]++;
        i+=len;
    }
    if(half!=1||hits[0]!=1||hits[1]!=1||hits[2]!=1)return NULL;
    uint32_t *o=malloc((n+15)*4);if(!o)return NULL;
    memcpy(o,w,5*4);o[3]=w[3]+3;
    size_t j=5;unsigned done=0;uint32_t fresh=w[3];
    for(size_t i=5;i<n;){
        const unsigned len=w[i]>>16,op=w[i]&65535u;
        int k=-1;
        if(op==133&&len==5&&w[i+1]==4)
            for(unsigned a=0;a<3;a++)if(w[i+2]==rule->site[a].result&&w[i+3]==rule->site[a].colour&&w[i+4]==rule->site[a].gain)k=(int)a;
        if(k>=0){
            /* Multiply the original, dynamic linear gain by 0.5
             * (one exposure stop) BEFORE the 3D LUT. No UI dimmer. */
            o[j++]=(5u<<16)|133u;o[j++]=4;o[j++]=fresh;
            o[j++]=rule->site[k].gain;o[j++]=rule->half;
            memcpy(o+j,w+i,5*4);o[j+4]=fresh++;j+=5;done++;
        }else{memcpy(o+j,w+i,len*4);j+=len;}
        i+=len;
    }
    if(done!=3||j!=n+15){free(o);return NULL;}
    *out_n=j;return o;
}
static uint32_t *fc174_apply(const uint32_t *w,size_t n,uint64_t hash,size_t *out_n){
    const struct fc174_rule *r=fc174_find(hash,n);
    return r?fc174_apply_impl(w,n,r,out_n):NULL;
}
