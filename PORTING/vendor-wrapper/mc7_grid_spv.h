/* SPDX-License-Identifier: GPL-3.0-or-later
 * MC7 152. Use MaliPeanutGPT's MIT vka_spv_tbuf_atomic_ssbo, CP3.1
 * 5fda9d8bed6dd55695247ba9905790e032c0f125. The fork changes its guest
 * layout. The ID9 bridge instead moves just the rewritten resource to
 * an appended private set and never changes the application's descriptors.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "vka_spvpatch.h"

/* Carry the upstream notice in the importable two-file package as well. */
#if defined(__has_attribute)
#if __has_attribute(retain)
__attribute__((used,retain))
#else
__attribute__((used))
#endif
#endif
static const char mc7_mpg_notice[] =
    "MaliPeanutGPT CP3.1, dm/gfx/vk_android/vka_spvpatch.c and vka_spvpatch.h\n"
    "MIT License\n"
    "\n"
    "Copyright (c) 2026 seedds\n"
    "Copyright (c) 2026 Swap2-Native contributors\n"
    "Copyright (c) 2026 EddizEge (file-backed memory pools, from Anka Native)\n"
    "\n"
    "Permission is hereby granted, free of charge, to any person obtaining a copy\n"
    "of this software and associated documentation files (the \"Software\"), to deal\n"
    "in the Software without restriction, including without limitation the rights\n"
    "to use, copy, modify, merge, publish, distribute, sublicense, and/or sell\n"
    "copies of the Software, and to permit persons to whom the Software is\n"
    "furnished to do so, subject to the following conditions:\n"
    "\n"
    "The above copyright notice and this permission notice shall be included in all\n"
    "copies or substantial portions of the Software.\n"
    "\n"
    "THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR\n"
    "IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,\n"
    "FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE\n"
    "AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER\n"
    "LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,\n"
    "OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE\n"
    "SOFTWARE.\n";

#define MC7_GRID_BYTES (245760u * 4u)
static inline bool grid_binding(uint32_t b){return b==5 || b==7 || b==8;}
static inline bool grid_range(uint64_t size,uint64_t off,uint64_t n,uint64_t align){
    return n==MC7_GRID_BYTES && align && off%align==0 && off<=size && n<=size-off;
}
struct grid_code {uint32_t *w,binding;size_t n,set_word;};

/* Limit the upstream transform to one observed R32ui grid. Require
 * relaxed OR, so no ImageMemory semantics need to be translated. Reject
 * unknown consumers in the fork's use analysis before creating an alias. */
static bool grid_lower(const uint32_t *w,size_t n,struct grid_code *out){
    if(!w||!out||n<16||n>262144||w[0]!=0x07230203||w[1]<0x10000||
       w[1]>0x10600||!w[3]||w[3]>262144)return false;
    uint32_t var=0,entry=0,ptr[64],count=0,sem=0,binding=~0u,set=~0u;
    size_t fn=0;
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535;
        if(!len||len>n-i)return false;
        if(op==15){
            if(len<4||entry||w[i+1]!=5)return false;
            entry=w[i+2];
        }
        if(op==54&&!fn)fn=i;
        if(op==60){
            if(len!=6||count==64||!w[i+2]||!w[i+3]||(var&&var!=w[i+3]))return false;
            var=w[i+3];ptr[count++]=w[i+2];
        }
        i+=len;
    }
    if(!count||!fn||!entry)return false;
    uint64_t seen=0;
    for(size_t i=fn;i<n;i+=w[i]>>16){
        uint32_t op=w[i]&65535,len=w[i]>>16;
        if(op<227||op>242)continue;
        if(len<5)return false;
        for(unsigned j=0;j<count;j++)if(ptr[j]==w[i+(op==228?1:3)]){
            if(op!=241||len!=7||!w[i+5]||(sem&&sem!=w[i+5]))return false;
            sem=w[i+5];seen|=UINT64_C(1)<<j;
        }
    }
    if(seen!=(UINT64_MAX>>(64-count)))return false;
    bool relaxed=false;
    for(size_t i=5;i<fn;i+=w[i]>>16){
        if(w[i]==0x4002bu&&w[i+2]==sem&&w[i+3]==0)relaxed=true;
        if(w[i]==0x40047u&&w[i+1]==var){
            if(w[i+2]==33)binding=w[i+3];
            if(w[i+2]==34)set=w[i+3];
        }
    }
    if(!relaxed||set||!grid_binding(binding))return false;
    const uint64_t requested=UINT64_C(1)<<binding;
    uint64_t rewritten=0;
    size_t nw=0,sw=0,bw=0;
    uint32_t *v=vka_spv_tbuf_atomic_ssbo(w,n,0,requested,&nw,&rewritten,NULL,0);
    if(!v)return false;
    if(rewritten!=requested||nw<5||nw>n+256)goto reject;
    for(size_t i=5;i<nw;){
        uint32_t len=v[i]>>16;
        if(!len||len>nw-i)goto reject;
        if(v[i]==0x40047u&&v[i+1]==var){
            if(v[i+2]==34){if(sw)goto reject;sw=i+3;}
            if(v[i+2]==33){if(bw)goto reject;bw=i+3;}
        }
        i+=len;
    }
    if(!sw||!bw||v[sw]||v[bw]!=binding)goto reject;
    v[sw]=3; /* grid_variant patches this to the live setLayoutCount */
    v[bw]=0;
    *out=(struct grid_code){v,binding,nw,sw};
    return true;
reject:
    free(v);return false;
}
