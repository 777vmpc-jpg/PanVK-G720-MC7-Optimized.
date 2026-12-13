/* SPDX-License-Identifier: GPL-3.0-or-later
 * P40: OpIsNan / OpIsInf as integer bit tests (118.40.40).
 *
 * 2476 of Hogwarts' 2794 modules sanitise values with OpIsNan / OpIsInf
 * (texture coordinates, conversions, lighting terms): the translator
 * reproduces the Switch GPU's NaN rules that way. Without float controls
 * a Vulkan compiler may assume no NaN or Inf and fold those tests to false;
 * Mesa (PanVK) keeps them, and PanVK draws Hogwarts' shadows right. Here
 * each test on 32-bit floats becomes
 *     %u = OpBitcast %uintN %x
 *     %a = OpBitwiseAnd %uintN %u 0x7fffffff
 *     %r = OpUGreaterThan (NaN) / OpIEqual (Inf) %boolN %a 0x7f800000
 * which no float fast-math can fold. Types and constants it lacks are
 * appended after every existing declaration. In a mixed-precision module,
 * rewrite only operands proven FP32. In particular, a widened FP16
 * value must be checked after OpFConvert, never bitcast directly.
 * Pure C, no Vulkan calls: unit-tested against real modules.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

enum { NB_OpTypeBool=20, NB_OpTypeInt=21, NB_OpTypeFloat=22, NB_OpTypeVector=23,
       NB_OpConstant=43, NB_OpConstantComposite=44, NB_OpFunction=54,
       NB_OpIsNan=156, NB_OpIsInf=157, NB_OpBitcast=124, NB_OpBitwiseAnd=199,
       NB_OpIEqual=170, NB_OpUGreaterThan=172 };

/* Returns a malloc'd module (words in *out_n) or NULL to keep the input. */
static uint32_t *mc7_nan_bits(const uint32_t *w,size_t n,size_t *out_n,unsigned *rewritten){
    if(rewritten)*rewritten=0;
    if(!w||n<5||w[0]!=0x07230203u)return NULL;
    uint32_t bound=w[3];
    if(bound<2||bound>(1u<<22))return NULL;
    uint32_t uintT=0,uvec[5]={0},boolT=0;
    size_t first_fn=0;unsigned tests=0;bool other_float=false;
    uint8_t *bvec_of=calloc(bound,1);   /* bool type id -> component count */
    if(!bvec_of)return NULL;
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i){free(bvec_of);return NULL;}
        if(op==NB_OpTypeFloat&&wc>=3&&w[i+2]!=32)other_float=true;
        if(op==NB_OpTypeInt&&wc>=4&&w[i+2]==32&&w[i+3]==0)uintT=w[i+1];
        if(op==NB_OpTypeBool&&wc>=2&&w[i+1]<bound){boolT=w[i+1];bvec_of[boolT]=1;}
        if(op==NB_OpTypeVector&&wc>=4&&w[i+1]<bound&&w[i+3]>=2&&w[i+3]<=4){
            if(w[i+2]==boolT&&boolT)bvec_of[w[i+1]]=(uint8_t)w[i+3];
            if(w[i+2]==uintT&&uintT)uvec[w[i+3]]=w[i+1];
        }
        if(op==NB_OpFunction&&!first_fn)first_fn=i;
        if(first_fn&&(op==NB_OpIsNan||op==NB_OpIsInf)&&wc==4)tests++;
        i+=wc;
    }
    if(!first_fn||!tests){free(bvec_of);return NULL;}
    uint8_t *f32=NULL;
    if(other_float){
        f32=calloc(bound,1);
        if(!f32){free(bvec_of);return NULL;}
        /* The type and value ID namespaces are shared. Only follow known
         * typed definitions. A boolean result alone says nothing about
         * whether its input was 16, 32 or 64 bits wide. */
        for(size_t i=5;i<n;i+=w[i]>>16){
            uint32_t wc=w[i]>>16,op=w[i]&65535u;
            if(wc<3||w[i+1]>=bound)continue;
            if(op==NB_OpTypeFloat&&w[i+2]==32)f32[w[i+1]]=1;
            if(op==NB_OpTypeVector&&wc==4&&w[i+2]<bound&&f32[w[i+2]]==1&&w[i+3]>=2&&w[i+3]<=4)
                f32[w[i+1]]=(uint8_t)w[i+3];
            if((op==43||op==44||op==46||op==61||op==79||op==80||op==81||op==115||op==169)
                &&w[i+2]<bound)f32[w[i+2]]=f32[w[i+1]];
        }
    }
    /* Which widths are tested? */
    unsigned need=0;
    for(size_t i=first_fn;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if((op==NB_OpIsNan||op==NB_OpIsInf)&&wc==4&&w[i+1]<bound&&bvec_of[w[i+1]]&&
            (!f32||(w[i+3]<bound&&f32[w[i+3]]==bvec_of[w[i+1]])))need|=1u<<bvec_of[w[i+1]];
        i+=wc;
    }
    if(!need){free(f32);free(bvec_of);return NULL;}
    uint32_t decl[96];size_t nd=0;uint32_t next=bound;
    if(!uintT){uintT=next++;decl[nd++]=(4u<<16)|NB_OpTypeInt;decl[nd++]=uintT;decl[nd++]=32;decl[nd++]=0;uvec[2]=uvec[3]=uvec[4]=0;}
    uvec[1]=uintT;
    for(unsigned c=2;c<=4;c++)if((need>>c)&1u&&!uvec[c]){
        uvec[c]=next++;decl[nd++]=(4u<<16)|NB_OpTypeVector;decl[nd++]=uvec[c];decl[nd++]=uintT;decl[nd++]=c;}
    uint32_t mask[5]={0},inf[5]={0};
    mask[1]=next++;decl[nd++]=(4u<<16)|NB_OpConstant;decl[nd++]=uintT;decl[nd++]=mask[1];decl[nd++]=0x7fffffffu;
    inf[1]=next++;decl[nd++]=(4u<<16)|NB_OpConstant;decl[nd++]=uintT;decl[nd++]=inf[1];decl[nd++]=0x7f800000u;
    for(unsigned c=2;c<=4;c++)if((need>>c)&1u){
        mask[c]=next++;decl[nd++]=((3u+c)<<16)|NB_OpConstantComposite;decl[nd++]=uvec[c];decl[nd++]=mask[c];
        for(unsigned k=0;k<c;k++)decl[nd++]=mask[1];
        inf[c]=next++;decl[nd++]=((3u+c)<<16)|NB_OpConstantComposite;decl[nd++]=uvec[c];decl[nd++]=inf[c];
        for(unsigned k=0;k<c;k++)decl[nd++]=inf[1];
    }
    size_t cap=n+nd+(size_t)tests*10u;
    uint32_t *o=malloc(cap*sizeof(uint32_t));
    if(!o){free(f32);free(bvec_of);return NULL;}
    size_t k=first_fn;
    memcpy(o,w,first_fn*sizeof(uint32_t));
    memcpy(o+k,decl,nd*sizeof(uint32_t));k+=nd;
    unsigned done=0;
    for(size_t i=first_fn;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        unsigned c=((op==NB_OpIsNan||op==NB_OpIsInf)&&wc==4&&w[i+1]<bound)?bvec_of[w[i+1]]:0;
        if(c&&uvec[c]&&k+14<=cap&&(!f32||(w[i+3]<bound&&f32[w[i+3]]==c))){
            uint32_t u=next++,a=next++;
            o[k++]=(4u<<16)|NB_OpBitcast;o[k++]=uvec[c];o[k++]=u;o[k++]=w[i+3];
            o[k++]=(5u<<16)|NB_OpBitwiseAnd;o[k++]=uvec[c];o[k++]=a;o[k++]=u;o[k++]=mask[c];
            o[k++]=(5u<<16)|(op==NB_OpIsNan?NB_OpUGreaterThan:NB_OpIEqual);o[k++]=w[i+1];o[k++]=w[i+2];o[k++]=a;o[k++]=inf[c];
            done++;
        }else{memcpy(o+k,w+i,wc*sizeof(uint32_t));k+=wc;}
        i+=wc;
    }
    free(f32);free(bvec_of);
    if(!done||next>(1u<<22)){free(o);return NULL;}
    o[3]=next;
    *out_n=k;if(rewritten)*rewritten=done;
    return o;
}
