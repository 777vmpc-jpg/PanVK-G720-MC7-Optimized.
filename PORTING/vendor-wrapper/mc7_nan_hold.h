/* SPDX-License-Identifier: GPL-3.0-or-later
 * P68 (118.40.122): NaN hold for float data targets.
 *
 * P78 checks FP16/FP32, only the channels backed by the attachment.
 * Discard leaves the current target unchanged, including its clear value.
 * Production callers restrict this to a single depthless colour output.
 * A compatibility render pass alone cannot guarantee a prior frame.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "mc7_fp_output.h"

enum { NH_OpEntryPoint=15, NH_OpDecorate=71, NH_OpTypeBool=20, NH_OpTypeFloat=22, NH_OpTypeVector=23, NH_OpTypePointer=32,
       NH_OpFunction=54, NH_OpFunctionEnd=56, NH_OpVariable=59, NH_OpLoad=61, NH_OpStore=62, NH_OpAccessChain=65,
       NH_OpInBoundsAccessChain=66, NH_OpAny=154, NH_OpIsNan=156, NH_OpLogicalOr=166, NH_OpSelectionMerge=247, NH_OpLabel=248,
       NH_OpBranchConditional=250, NH_OpKill=252, NH_OpReturn=253, NH_OpTerminateInvocation=4416,
       NH_DecBuiltIn=11, NH_DecLocation=30, NH_StorageOutput=3, NH_ModelFragment=4, NH_MAXOUT=8 };

/* Returns a malloc'd module (words in *out_n) or NULL to keep the input. *held: the outputs checked; *sites: the returns guarded. */
static uint32_t *mc7_nan_hold_lanes(const uint32_t *w,size_t n,size_t *out_n,unsigned *held,unsigned *sites,bool inf,unsigned lanes){
    if(held)*held=0;
    if(sites)*sites=0;
    if(!w||n<5||w[0]!=0x07230203u)return NULL;
    const uint32_t bound=w[3];
    if(bound<2||bound>(1u<<22))return NULL;
    /* per id: 1 float32, 7 float16, 5 Output pointer type, 6 Output variable;
     * a[]: vector size, or the pointee type; root[]: the Output variable a pointer is into; fl[]: 1 Location, 2 BuiltIn, 4 stored */
    uint8_t *kind=calloc(bound,1),*fl=calloc(bound,1);
    uint32_t *a=calloc(bound,sizeof(uint32_t)),*root=calloc(bound,sizeof(uint32_t));
    if(!kind||!fl||!a||!root){free(kind);free(fl);free(a);free(root);return NULL;}
    struct mc7_fp_types types={0};uint32_t entry=0;
    unsigned nentry=0;size_t first_fn=0;
    for(size_t i=5;i<n;){
        const uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)goto fail;
        if(op==NH_OpEntryPoint&&wc>=3){nentry++;if(w[i+1]==NH_ModelFragment)entry=w[i+2];}
        if(op==NH_OpDecorate&&wc>=3&&w[i+1]<bound){if(w[i+2]==NH_DecLocation&&wc>=4)fl[w[i+1]]|=w[i+3]?9:1;
            if((w[i+2]==31||w[i+2]==32)&&wc>=4&&w[i+3])fl[w[i+1]]|=8;
            if(w[i+2]==NH_DecBuiltIn)fl[w[i+1]]|=2;}
        if(!first_fn)mc7_fp_type(&types,kind,a,w+i,bound);
        if(op==NH_OpTypePointer&&wc>=4&&w[i+2]==NH_StorageOutput&&w[i+1]<bound&&w[i+3]<bound){kind[w[i+1]]=5;a[w[i+1]]=w[i+3];}
        if(op==NH_OpVariable&&wc>=4&&w[i+3]==NH_StorageOutput&&w[i+1]<bound&&w[i+2]<bound&&kind[w[i+1]]==5){
            kind[w[i+2]]=6;a[w[i+2]]=a[w[i+1]];root[w[i+2]]=w[i+2];}
        if(op==NH_OpFunction&&!first_fn)first_fn=i;
        if((op==NH_OpAccessChain||op==NH_OpInBoundsAccessChain)&&wc>=4&&w[i+2]<bound&&w[i+3]<bound&&root[w[i+3]])root[w[i+2]]=root[w[i+3]];
        if(op==NH_OpStore&&wc>=3&&w[i+1]<bound&&root[w[i+1]])fl[root[w[i+1]]]|=4;
        i+=wc;
    }
    if(nentry!=1||!entry||entry>=bound||!first_fn||!out_n)goto fail;
    /* the outputs checked: FP16/FP32 scalars and vectors at a Location, stored somewhere */
    uint32_t ov[NH_MAXOUT],ot[NH_MAXOUT],oc[NH_MAXOUT];unsigned no=0;
    for(uint32_t id=1;id<bound;id++){
        if(kind[id]!=6||root[id]!=id)continue;
        /* In production only Location 0, Component 0, Index 0 is covered.
         * Never kill for a stored built-in or for an unwritten colour. */
        if(lanes&&(fl[id]&4u)&&(fl[id]&15u)!=5u)goto fail;
        if((fl[id]&7u)!=5u)continue;
        const uint32_t t=a[id];
        const unsigned c=mc7_fp_lanes(t,kind,a);
        if(!c)continue;
        if(no==NH_MAXOUT)goto fail;
        ov[no]=id;ot[no]=t;oc[no]=c;no++;
    }
    if(!no||(lanes&&no!=1))goto fail;
    /* the entry point's returns */
    size_t fs=0,fe=0;unsigned nret=0;
    for(size_t i=first_fn;i<n;){
        const uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(op==NH_OpFunction&&wc>=5&&w[i+2]==entry)fs=i;
        if(fs&&!fe&&op==NH_OpReturn)nret++;
        if(fs&&!fe&&op==NH_OpFunctionEnd){fe=i;break;}
        i+=wc;
    }
    if(!fs||!fe||!nret)goto fail;
    /* new declarations, before the first function */
    uint32_t decl[48],next=bound;
    unsigned need=0;
    for(unsigned q=0;q<no;q++)need|=1u<<oc[q];
    if(lanes&&lanes<oc[0])need|=1u<<lanes;
    size_t nd=mc7_fp_declare(&types,need,false,&next,decl);
    uint32_t boolT=types.boolean[1];
    const bool v16=w[1]>=0x00010600u;
    /* Per output: load, optional widen, invalid test, any, or. */
    const size_t per=(size_t)no*38u+12u;
    if(n>SIZE_MAX/4-nd||nret>(SIZE_MAX/4-n-nd)/per)goto fail;
    size_t cap=n+nd+(size_t)nret*per;
    uint32_t *o=malloc(cap*sizeof(uint32_t));
    if(!o)goto fail;
    size_t k=0;
    memcpy(o,w,first_fn*sizeof(uint32_t));k=first_fn;
    memcpy(o+k,decl,nd*sizeof(uint32_t));k+=nd;
    unsigned done=0;
    for(size_t i=first_fn;i<n;){
        const uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(op==NH_OpReturn&&i>fs&&i<fe){
            uint32_t acc=0;
            for(unsigned q=0;q<no;q++){
                uint32_t ld=next++;
                o[k++]=(4u<<16)|NH_OpLoad;o[k++]=ot[q];o[k++]=ld;o[k++]=ov[q];
                if(kind[ot[q]]==MC7_FP_HALF)ld=mc7_fp_convert(o,&k,&next,types.fp32[oc[q]],ld);
                unsigned nc=oc[q];
                /* An R/RG target often has a vec4 output with undefined BA. */
                if(lanes&&lanes<nc){
                    uint32_t sub=next++;
                    if(lanes==1){
                        o[k++]=(5u<<16)|81;o[k++]=types.fp32[1];o[k++]=sub;o[k++]=ld;o[k++]=0;
                    }else{
                        o[k++]=((5u+lanes)<<16)|79;o[k++]=types.fp32[lanes];o[k++]=sub;o[k++]=ld;o[k++]=ld;
                        for(unsigned x=0;x<lanes;x++)o[k++]=x;
                    }
                    nc=lanes;ld=sub;
                }
                uint32_t isn=mc7_fp_invalid(o,&k,&next,types.boolean[nc],ld,inf);
                uint32_t b=isn;
                if(nc>1){b=next++;o[k++]=(4u<<16)|NH_OpAny;o[k++]=boolT;o[k++]=b;o[k++]=isn;}
                if(acc){const uint32_t orr=next++;o[k++]=(5u<<16)|NH_OpLogicalOr;o[k++]=boolT;o[k++]=orr;o[k++]=acc;o[k++]=b;acc=orr;}
                else acc=b;
            }
            const uint32_t kill=next++,merge=next++;
            o[k++]=(3u<<16)|NH_OpSelectionMerge;o[k++]=merge;o[k++]=0;
            o[k++]=(4u<<16)|NH_OpBranchConditional;o[k++]=acc;o[k++]=kill;o[k++]=merge;
            o[k++]=(2u<<16)|NH_OpLabel;o[k++]=kill;
            o[k++]=(1u<<16)|(v16?NH_OpTerminateInvocation:NH_OpKill);
            o[k++]=(2u<<16)|NH_OpLabel;o[k++]=merge;
            o[k++]=w[i];                                  /* the return */
            done++;
        }else{memcpy(o+k,w+i,wc*sizeof(uint32_t));k+=wc;}
        i+=wc;
    }
    free(kind);free(fl);free(a);free(root);
    if(!done||k>cap||next>(1u<<22)){free(o);return NULL;}
    o[3]=next;
    *out_n=k;
    if(held)*held=no;
    if(sites)*sites=done;
    return o;
fail:
    free(kind);free(fl);free(a);free(root);
    return NULL;
}
static inline uint32_t *mc7_nan_hold(const uint32_t *w,size_t n,size_t *out_n,unsigned *held,unsigned *sites){
    return mc7_nan_hold_lanes(w,n,out_n,held,sites,false,0);
}
