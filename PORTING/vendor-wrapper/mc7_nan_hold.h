/* SPDX-License-Identifier: GPL-3.0-or-later
 * P68 (118.40.122): NaN hold for float data targets.
 *
 * FC 27 renders a 256x1 R32G32B32A32_SFLOAT target (with three more of that
 * shape) that a scan of this phone found written all NaN in bursts: one NaN
 * that every texel reads. Without P40's guard the bursts reached the field
 * light and flickered (118.40.120); with it (118.40.121, every fragment
 * output's NaN made 0) the target holds zeros in those frames, and the
 * light came out brighter near the goal, where the bursts come. For a
 * pipeline whose colour targets are 32-bit floats the fragment module is
 * rewritten instead so that a NaN written is not written at all: before
 * each return of the entry point, every float Location output it stores is
 * read back, and when any component is NaN the invocation ends (OpKill;
 * OpTerminateInvocation from SPIR-V 1.6). The host loads colour targets
 * (it clears only when the game does), so the texel keeps what it held: the
 * last frame's value. Applied to the module as the game made it (P40's
 * NaN-to-0 is not in it), for that pipeline only. A module it does not
 * understand is returned unchanged. Pure C, no Vulkan calls: unit-tested.
 */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

enum { NH_OpEntryPoint=15, NH_OpDecorate=71, NH_OpTypeBool=20, NH_OpTypeInt=21, NH_OpTypeFloat=22, NH_OpTypeVector=23, NH_OpTypePointer=32,
       NH_OpConstant=43, NH_OpConstantComposite=44, NH_OpBitcast=124, NH_OpUGreaterThan=172, NH_OpBitwiseAnd=199,
       NH_OpFunction=54, NH_OpFunctionEnd=56, NH_OpVariable=59, NH_OpLoad=61, NH_OpStore=62, NH_OpAccessChain=65,
       NH_OpInBoundsAccessChain=66, NH_OpAny=154, NH_OpIsNan=156, NH_OpLogicalOr=166, NH_OpSelectionMerge=247, NH_OpLabel=248,
       NH_OpBranchConditional=250, NH_OpKill=252, NH_OpReturn=253, NH_OpTerminateInvocation=4416,
       NH_DecBuiltIn=11, NH_DecLocation=30, NH_StorageOutput=3, NH_ModelFragment=4, NH_MAXOUT=8 };

/* Returns a malloc'd module (words in *out_n) or NULL to keep the input. *held: the outputs checked; *sites: the returns guarded. */
static uint32_t *mc7_nan_hold(const uint32_t *w,size_t n,size_t *out_n,unsigned *held,unsigned *sites){
    if(held)*held=0;
    if(sites)*sites=0;
    if(!w||n<5||w[0]!=0x07230203u)return NULL;
    const uint32_t bound=w[3];
    if(bound<2||bound>(1u<<22))return NULL;
    /* per id: 1 float32, 2 float32 vector, 3 bool, 4 bool vector, 5 Output pointer type, 6 Output variable;
     * a[]: vector size, or the pointee type; root[]: the Output variable a pointer is into; fl[]: 1 Location, 2 BuiltIn, 4 stored */
    uint8_t *kind=calloc(bound,1),*fl=calloc(bound,1);
    uint32_t *a=calloc(bound,sizeof(uint32_t)),*root=calloc(bound,sizeof(uint32_t));
    if(!kind||!fl||!a||!root){free(kind);free(fl);free(a);free(root);return NULL;}
    uint32_t boolT=0,bvec[5]={0},floatT=0,entry=0,uintT=0,uvec[5]={0};
    unsigned nentry=0;size_t first_fn=0;
    for(size_t i=5;i<n;){
        const uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)goto fail;
        if(op==NH_OpEntryPoint&&wc>=3){nentry++;if(w[i+1]==NH_ModelFragment)entry=w[i+2];}
        if(op==NH_OpDecorate&&wc>=3&&w[i+1]<bound){if(w[i+2]==NH_DecLocation)fl[w[i+1]]|=1;if(w[i+2]==NH_DecBuiltIn)fl[w[i+1]]|=2;}
        if(op==NH_OpTypeInt&&wc>=4&&w[i+2]==32&&w[i+3]==0&&w[i+1]<bound)uintT=w[i+1];
        if(op==NH_OpTypeFloat&&wc>=3&&w[i+2]==32&&w[i+1]<bound){kind[w[i+1]]=1;floatT=w[i+1];}
        if(op==NH_OpTypeBool&&wc>=2&&w[i+1]<bound){kind[w[i+1]]=3;boolT=w[i+1];}
        if(op==NH_OpTypeVector&&wc>=4&&w[i+1]<bound&&w[i+2]<bound&&w[i+3]>=2&&w[i+3]<=4){
            if(uintT&&w[i+2]==uintT)uvec[w[i+3]]=w[i+1];
            if(kind[w[i+2]]==1){kind[w[i+1]]=2;a[w[i+1]]=w[i+3];}
            else if(kind[w[i+2]]==3){kind[w[i+1]]=4;a[w[i+1]]=w[i+3];bvec[w[i+3]]=w[i+1];}
        }
        if(op==NH_OpTypePointer&&wc>=4&&w[i+2]==NH_StorageOutput&&w[i+1]<bound&&w[i+3]<bound){kind[w[i+1]]=5;a[w[i+1]]=w[i+3];}
        if(op==NH_OpVariable&&wc>=4&&w[i+3]==NH_StorageOutput&&w[i+1]<bound&&w[i+2]<bound&&kind[w[i+1]]==5){
            kind[w[i+2]]=6;a[w[i+2]]=a[w[i+1]];root[w[i+2]]=w[i+2];}
        if(op==NH_OpFunction&&!first_fn)first_fn=i;
        if((op==NH_OpAccessChain||op==NH_OpInBoundsAccessChain)&&wc>=4&&w[i+2]<bound&&w[i+3]<bound&&root[w[i+3]])root[w[i+2]]=root[w[i+3]];
        if(op==NH_OpStore&&wc>=3&&w[i+1]<bound&&root[w[i+1]])fl[root[w[i+1]]]|=4;
        i+=wc;
    }
    if(nentry!=1||!entry||entry>=bound||!first_fn||!floatT)goto fail;
    /* the outputs checked: float32 scalars and vectors at a Location, stored somewhere */
    uint32_t ov[NH_MAXOUT],ot[NH_MAXOUT],oc[NH_MAXOUT];unsigned no=0;
    for(uint32_t id=1;id<bound;id++){
        if(kind[id]!=6||root[id]!=id||(fl[id]&7u)!=5u)continue;
        const uint32_t t=a[id];
        const unsigned c=t==floatT?1u:(t<bound&&kind[t]==2)?a[t]:0u;
        if(!c)continue;
        if(no==NH_MAXOUT)goto fail;
        ov[no]=id;ot[no]=t;oc[no]=c;no++;
    }
    if(!no)goto fail;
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
    uint32_t decl[96];size_t nd=0;uint32_t next=bound;
    if(!boolT){boolT=next++;decl[nd++]=(2u<<16)|NH_OpTypeBool;decl[nd++]=boolT;}
    for(unsigned k=0;k<no;k++)if(oc[k]>1&&!bvec[oc[k]]){
        bvec[oc[k]]=next++;decl[nd++]=(4u<<16)|NH_OpTypeVector;decl[nd++]=bvec[oc[k]];decl[nd++]=boolT;decl[nd++]=oc[k];}
    bvec[1]=boolT;
    /* Output types are known to be float32. Generate the integer test
     * here, not with a whole-module float-width heuristic. This also
     * works if unrelated half/double operations exist in the module. */
    if(!uintT){uintT=next++;decl[nd++]=(4u<<16)|NH_OpTypeInt;decl[nd++]=uintT;decl[nd++]=32;decl[nd++]=0;}
    uvec[1]=uintT;
    uint32_t mask[5]={0},inf[5]={0};
    mask[1]=next++;decl[nd++]=(4u<<16)|NH_OpConstant;decl[nd++]=uintT;decl[nd++]=mask[1];decl[nd++]=0x7fffffffu;
    inf[1]=next++;decl[nd++]=(4u<<16)|NH_OpConstant;decl[nd++]=uintT;decl[nd++]=inf[1];decl[nd++]=0x7f800000u;
    for(unsigned k=0;k<no;k++){
        unsigned c=oc[k];
        if(c==1||mask[c])continue;
        if(!uvec[c]){uvec[c]=next++;decl[nd++]=(4u<<16)|NH_OpTypeVector;decl[nd++]=uvec[c];decl[nd++]=uintT;decl[nd++]=c;}
        mask[c]=next++;decl[nd++]=((3u+c)<<16)|NH_OpConstantComposite;decl[nd++]=uvec[c];decl[nd++]=mask[c];
        for(unsigned j=0;j<c;j++)decl[nd++]=mask[1];
        inf[c]=next++;decl[nd++]=((3u+c)<<16)|NH_OpConstantComposite;decl[nd++]=uvec[c];decl[nd++]=inf[c];
        for(unsigned j=0;j<c;j++)decl[nd++]=inf[1];
    }
    const bool v16=w[1]>=0x00010600u;
    /* per return: a load, a test and an any (4 words each) per output, an or (5) per output after the first, merge, branch, two labels, the end */
    const size_t per=(size_t)no*27u+3u+4u+2u+1u+2u;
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
                const uint32_t ld=next++,isn=next++;
                o[k++]=(4u<<16)|NH_OpLoad;o[k++]=ot[q];o[k++]=ld;o[k++]=ov[q];
                const unsigned c=oc[q];const uint32_t bits=next++,mag=next++;
                o[k++]=(4u<<16)|NH_OpBitcast;o[k++]=uvec[c];o[k++]=bits;o[k++]=ld;
                o[k++]=(5u<<16)|NH_OpBitwiseAnd;o[k++]=uvec[c];o[k++]=mag;o[k++]=bits;o[k++]=mask[c];
                o[k++]=(5u<<16)|NH_OpUGreaterThan;o[k++]=bvec[c];o[k++]=isn;o[k++]=mag;o[k++]=inf[c];
                uint32_t b=isn;
                if(oc[q]>1){b=next++;o[k++]=(4u<<16)|NH_OpAny;o[k++]=boolT;o[k++]=b;o[k++]=isn;}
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
    if(!done||k>cap){free(o);return NULL;}
    o[3]=next;
    *out_n=k;
    if(held)*held=no;
    if(sites)*sites=done;
    return o;
fail:
    free(kind);free(fl);free(a);free(root);
    return NULL;
}
