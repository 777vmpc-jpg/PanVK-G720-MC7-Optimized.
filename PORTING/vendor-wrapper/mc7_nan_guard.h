/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40: NaN guard on fragment outputs (118.40.36).
 *
 * The 118.40.35 NaN scan found Hogwarts' fragment shader 56aa7ed34e604447
 * (a full-screen 640x360 pass) writing 4,000-45,000 NaN texels a frame on
 * the vendor compiler; filtering and the lighting passes spread them into
 * the broken shadows. This rewrites a fragment module so that every store
 * of a 32-bit float scalar or vector into an Output variable (directly or
 * through an access chain) first replaces NaN components with 0:
 *     %n = OpIsNan %bool(vecN) %v ; %s = OpSelect %T %n %null_T %v
 * Missing bool / bool vector types and the null constants are appended to
 * the declarations, after every existing one. A module it does not
 * understand is returned unchanged. Pure C, no Vulkan calls: unit-tested.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

enum { NG_OpTypeBool=20, NG_OpTypeFloat=22, NG_OpTypeVector=23, NG_OpTypePointer=32,
       NG_OpConstantNull=46, NG_OpFunction=54, NG_OpVariable=59, NG_OpStore=62,
       NG_OpAccessChain=65, NG_OpInBoundsAccessChain=66, NG_OpEntryPoint=15,
       NG_OpIsNan=156, NG_OpSelect=169, NG_StorageOutput=3, NG_ModelFragment=4 };

/* Returns a malloc'd module (words in *out_n) or NULL to keep the input. */
static uint32_t *mc7_nan_guard(const uint32_t *w,size_t n,size_t *out_n,unsigned *guarded){
    if(guarded)*guarded=0;
    if(!w||n<5||w[0]!=0x07230203u)return NULL;
    uint32_t bound=w[3];
    if(bound<2||bound>(1u<<22))return NULL;
    /* Per id: kind of type and its data */
    uint8_t *kind=calloc(bound,1);        /* 1 float32, 2 vec of float32, 3 bool, 4 bvec, 5 output pointer, 6 output var/chain */
    uint32_t *a=calloc(bound,sizeof(uint32_t));   /* vec: component count; ptr/var: pointee type id */
    if(!kind||!a){free(kind);free(a);return NULL;}
    uint32_t boolT=0,bvec[5]={0},nullOf[5]={0};   /* index: component count 1..4 (1 = scalar) */
    uint32_t floatT=0,vecT[5]={0};
    bool fragment=false;size_t first_fn=0;
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i){free(kind);free(a);return NULL;}
        if(op==NG_OpEntryPoint&&wc>=3&&w[i+1]==NG_ModelFragment)fragment=true;
        if(op==NG_OpTypeFloat&&wc>=3&&w[i+2]==32&&w[i+1]<bound){kind[w[i+1]]=1;floatT=w[i+1];}
        if(op==NG_OpTypeBool&&wc>=2&&w[i+1]<bound){kind[w[i+1]]=3;boolT=w[i+1];}
        if(op==NG_OpTypeVector&&wc>=4&&w[i+1]<bound&&w[i+2]<bound&&w[i+3]>=2&&w[i+3]<=4){
            if(kind[w[i+2]]==1){kind[w[i+1]]=2;a[w[i+1]]=w[i+3];vecT[w[i+3]]=w[i+1];}
            else if(kind[w[i+2]]==3){kind[w[i+1]]=4;a[w[i+1]]=w[i+3];bvec[w[i+3]]=w[i+1];}
        }
        if(op==NG_OpTypePointer&&wc>=4&&w[i+2]==NG_StorageOutput&&w[i+1]<bound&&w[i+3]<bound){kind[w[i+1]]=5;a[w[i+1]]=w[i+3];}
        /* OpConstantNull: result type, result id */
        if(op==NG_OpConstantNull&&wc>=3&&w[i+1]<bound&&w[i+2]<bound){
            uint32_t t=w[i+1];
            if(t==floatT&&floatT)nullOf[1]=w[i+2];
            else if(kind[t]==2)nullOf[a[t]]=w[i+2];
        }
        if(op==NG_OpVariable&&wc>=4&&w[i+3]==NG_StorageOutput&&w[i+1]<bound&&w[i+2]<bound&&kind[w[i+1]]==5){kind[w[i+2]]=6;a[w[i+2]]=a[w[i+1]];}
        if(op==NG_OpFunction&&!first_fn)first_fn=i;
        if((op==NG_OpAccessChain||op==NG_OpInBoundsAccessChain)&&wc>=4&&w[i+1]<bound&&w[i+2]<bound&&w[i+3]<bound&&
           kind[w[i+3]]==6&&kind[w[i+1]]==5){kind[w[i+2]]=6;a[w[i+2]]=a[w[i+1]];}
        i+=wc;
    }
    if(!fragment||!first_fn||!floatT){free(kind);free(a);return NULL;}
    /* Which component counts are stored into outputs? */
    unsigned need=0,stores=0;
    for(size_t i=first_fn;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(op==NG_OpStore&&wc>=3&&w[i+1]<bound&&kind[w[i+1]]==6){
            uint32_t t=a[w[i+1]];
            if(t==floatT){need|=2u;stores++;}
            else if(t<bound&&kind[t]==2){need|=1u<<a[t];stores++;}
        }
        i+=wc;
    }
    if(!stores){free(kind);free(a);return NULL;}
    /* New declarations */
    uint32_t decl[64];size_t nd=0;uint32_t next=bound;
    if(!boolT){boolT=next++;decl[nd++]=(2u<<16)|NG_OpTypeBool;decl[nd++]=boolT;}
    for(unsigned c=2;c<=4;c++)if((need>>c)&1u){
        if(!vecT[c])continue;
        if(!bvec[c]){bvec[c]=next++;decl[nd++]=(4u<<16)|NG_OpTypeVector;decl[nd++]=bvec[c];decl[nd++]=boolT;decl[nd++]=c;}
    }
    bvec[1]=boolT;vecT[1]=floatT;
    for(unsigned c=1;c<=4;c++)if((need>>c)&1u){
        if(!vecT[c])continue;
        if(!nullOf[c]){nullOf[c]=next++;decl[nd++]=(3u<<16)|NG_OpConstantNull;decl[nd++]=vecT[c];decl[nd++]=nullOf[c];}
    }
    /* Output: input + declarations + 10 words (IsNan 4, Select 6) per store */
    size_t cap=n+nd+(size_t)stores*10u;
    uint32_t *o=malloc(cap*sizeof(uint32_t));
    if(!o){free(kind);free(a);return NULL;}
    size_t k=0;
    memcpy(o,w,first_fn*sizeof(uint32_t));k=first_fn;
    memcpy(o+k,decl,nd*sizeof(uint32_t));k+=nd;
    unsigned done=0;
    for(size_t i=first_fn;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        uint32_t t=(op==NG_OpStore&&wc>=3&&w[i+1]<bound&&kind[w[i+1]]==6)?a[w[i+1]]:0;
        unsigned c=t==floatT?1u:(t&&t<bound&&kind[t]==2)?a[t]:0u;
        if(c&&vecT[c]==t&&bvec[c]&&nullOf[c]){
            uint32_t isn=next++,sel=next++;
            o[k++]=(4u<<16)|NG_OpIsNan;o[k++]=bvec[c];o[k++]=isn;o[k++]=w[i+2];
            o[k++]=(6u<<16)|NG_OpSelect;o[k++]=t;o[k++]=sel;o[k++]=isn;o[k++]=nullOf[c];o[k++]=w[i+2];
            memcpy(o+k,w+i,wc*sizeof(uint32_t));o[k+2]=sel;k+=wc;done++;
        }else{memcpy(o+k,w+i,wc*sizeof(uint32_t));k+=wc;}
        i+=wc;
    }
    free(kind);free(a);
    if(!done){free(o);return NULL;}
    o[3]=next;
    *out_n=k;if(guarded)*guarded=done;
    return o;
}
