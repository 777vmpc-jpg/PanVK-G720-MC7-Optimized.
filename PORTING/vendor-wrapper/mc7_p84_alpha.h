/* SPDX-License-Identifier: GPL-3.0-or-later
 * P84: conservative scalar specialization freeze for the reviewed NVN
 * alpha-test ABI. Independent implementation; no dependence on core-v2.
 * Reject composites, spec operations, decoration groups, multi-entry
 * modules, unknown specialization maps, and invalid instruction sizes. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
static inline uint32_t *p84_fold(const uint32_t *w,size_t n,uint32_t value,size_t *out){
    if(out)*out=0;
    if(!out||!w||n<5||n>(1u<<20)||w[0]!=0x07230203u||!w[3]||value<1||value>8)return NULL;
    uint32_t ids[16]={0},spec[16]={0},found[16]={0},alpha=0,ty=0;unsigned count=0,entries=0;
    /* Discover the exact direct SpecId decoration, and reject grouped
     * decoration rather than guessing its meaning. */
    for(size_t i=5;i<n;){
        uint32_t op=w[i]&65535u,l=w[i]>>16;
        if(!l||l>n-i)return NULL;
        if(op==15){if(l<4||w[i+1]!=4||++entries!=1)return NULL;}
        if(op==73||op==74||op==75||op==51||op==52||op==332)return NULL;
        if(op==71&&l>=3&&w[i+2]==1){
            if(l!=4||count==16||!w[i+1]||w[i+1]>=w[3])return NULL;
            for(unsigned j=0;j<count;j++)if(ids[j]==w[i+1]||spec[j]==w[i+3])return NULL;
            ids[count]=w[i+1];spec[count++]=w[i+3];if(w[i+3]==1)alpha=w[i+1];
        }
        i+=l;
    }
    if(entries!=1||!alpha)return NULL;
    for(size_t i=5;i<n;){
        uint32_t op=w[i]&65535u,l=w[i]>>16;
        if(op==48||op==49||op==50){
            if((op==50?l<4:l!=3)||!w[i+2]||w[i+2]>=w[3])return NULL;
            for(unsigned j=0;j<count;j++)if(ids[j]==w[i+2]){
                if(found[j]++)return NULL;
                if(ids[j]==alpha){if(op!=50||l!=4||w[i+3]!=0)return NULL;ty=w[i+1];}
            }
        }
        i+=l;
    }
    for(unsigned j=0;j<count;j++)if(found[j]!=1)return NULL;
    bool typed=false;
    for(size_t i=5;i<n;i+=w[i]>>16)
        if((w[i]&65535u)==21&&(w[i]>>16)==4&&w[i+1]==ty&&w[i+2]==32&&w[i+3]==0)typed=true;
    if(!typed)return NULL;
    uint32_t *r=malloc(n*sizeof(*r));if(!r)return NULL;
    memcpy(r,w,5*sizeof(*r));size_t k=5;
    for(size_t i=5;i<n;){
        uint32_t op=w[i]&65535u,l=w[i]>>16;
        if(op==71&&l==4&&w[i+2]==1){i+=l;continue;}
        memcpy(r+k,w+i,l*sizeof(*r));
        if(op==48||op==49||op==50){
            r[k]=(l<<16)|(op-7u);
            if(w[i+2]==alpha)r[k+3]=value;
        }
        i+=l;k+=l;
    }
    *out=k;return r;
}
