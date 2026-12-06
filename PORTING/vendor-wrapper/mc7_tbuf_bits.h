/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.68): texel buffers the host types float but reads only as
 * integer bits (floatBitsToInt / floatBitsToUint of every fetched lane).
 * On the Switch a texel fetch moves the texel's 32 bits; on this GPU a
 * float-typed fetch may flush denormals and quiet NaNs, and converts an
 * integer view's texels to float, so small integers (light counts, list
 * offsets, -1 terminators) come back wrong. Such bindings are retyped uint
 * with vka_spv_img_retype (the host's own rewrite; each fetch bit-cast back
 * to the float vector the body expects): the bits pass unchanged. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "vka_spvpatch.h"


/* Whether operand word j (0-based after the opcode word) of an instruction
 * names an id: literal words (constants, indices, masks, enum operands)
 * must not be taken for one. Unknown opcodes: every word may be an id. */
static bool mc7_spv_is_id(uint32_t op,uint32_t j){
    switch(op){
    case 1:case 3:case 4:case 7:case 10:case 11:case 14:case 16:case 17:case 43:case 50:case 330:return false;
    case 8:case 247:return j==0;                 /* OpLine, OpSelectionMerge */
    case 246:return j<2;                         /* OpLoopMerge */
    case 250:return j<3;                         /* OpBranchConditional */
    case 251:return j<2;                         /* OpSwitch */
    case 81:return j<3;                          /* OpCompositeExtract */
    case 82:return j<4;                          /* OpCompositeInsert */
    case 79:return j<4;                          /* OpVectorShuffle */
    case 12:return j!=3;                         /* OpExtInst */
    case 59:return j<2||j>=3;                    /* OpVariable */
    case 61:case 62:return j<3;                  /* OpLoad / OpStore: memory operands */
    default:return true;
    }
}
/* Set-0 bindings (one bit per binding, 1024 bindings) of non-arrayed float
 * texel buffers whose every fetched lane is only bit-cast to an integer.
 * Returns how many, 0 when none or the module cannot be read. */
/* 118.40.78: does the module declare a Buffer image (OpTypeImage Dim 5)?
 * Types come before the first function, so the scan stops there: most
 * modules have none and skip the per-id tables below. */
static bool mc7_spv_has_buffer_image(const uint32_t *w,size_t n){
    if(!w||n<5||w[0]!=0x07230203u)return false;
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)return true;   /* (malformed: let the full scan decide) */
        if(op==54)return false;        /* OpFunction */
        if(op==25&&wc>=4&&w[i+3]==5)return true;
        i+=wc;
    }
    return false;
}
static int mc7_tbits_scan(const uint32_t *w,size_t n,uint64_t mask[16]){
    memset(mask,0,16*sizeof(uint64_t));
    if(!w||n<5||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return 0;
    if(!mc7_spv_has_buffer_image(w,n))return 0;
    uint32_t b=w[3];
    /* per id: kind (1 float scalar type, 2 int scalar type, 3 vector of int,
     * 4 float texel buffer image, 5 sampled image of 4, 6 pointer to 4/5,
     * 7 var, 8 tracked value, 9 fetch result, 10 lane), aux */
    uint8_t *k=calloc(b,1);uint32_t *aux=calloc(b,4),*bind=malloc(b*4),*set=malloc(b*4);
    uint8_t *bad=calloc(b,1);
    int cnt=0;
    if(!k||!aux||!bind||!set||!bad)goto out;
    memset(bind,0xff,b*4);memset(set,0xff,b*4);
    for(int pass=0;pass<2;pass++)
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i+1;
        if(!wc||wc>n-i){cnt=-1;goto out;}
        if(pass==0){
            if(op==22&&wc>=3&&a[0]<b&&a[1]==32)k[a[0]]=1;
            else if(op==21&&wc>=4&&a[0]<b&&a[1]==32)k[a[0]]=2;
            else if(op==23&&wc>=4&&a[0]<b&&a[1]<b&&k[a[1]]==2)k[a[0]]=3;
            else if(op==25&&wc>=9&&a[0]<b&&a[1]<b&&k[a[1]]==1&&a[2]==5&&a[6]==1&&a[3]!=1&&!a[4]&&!a[5])k[a[0]]=4;
            else if(op==27&&wc>=3&&a[0]<b&&a[1]<b&&k[a[1]]==4)k[a[0]]=5;
            else if(op==32&&wc>=4&&a[0]<b&&a[2]<b&&a[1]==0&&(k[a[2]]==4||k[a[2]]==5))k[a[0]]=6;
            else if(op==59&&wc>=4&&a[1]<b&&a[0]<b&&k[a[0]]==6&&a[2]==0)k[a[1]]=7;
            else if(op==71&&wc>=4&&a[0]<b){if(a[1]==33)bind[a[0]]=a[2];else if(a[1]==34)set[a[0]]=a[2];}
        }else{
            /* value flow from the variables: load / copy / OpImage keep the
             * variable in aux; a fetch makes a result; extract / shuffle /
             * copy of a result keep it; bitcast to int ends it; any other use
             * of a tracked id marks its variable bad */
            uint32_t res=0,src=0;int flow=0;
            if((op==61||op==83||op==100)&&wc>=4){res=a[1];src=a[2];flow=1;}
            else if(op==95&&wc>=5){res=a[1];src=a[2];flow=2;}
            else if(op==81&&wc>=4){res=a[1];src=a[2];flow=3;}
            else if(op==79&&wc>=5){res=a[1];src=a[2];flow=4;}
            else if(op==124&&wc>=4){res=a[1];src=a[2];flow=5;}
            if(flow&&src<b&&res<b&&(k[src]==7||k[src]==8||k[src]==9||k[src]==10)){
                uint32_t v=k[src]==7?src:aux[src];
                if(flow==1&&k[src]!=9&&k[src]!=10){k[res]=8;aux[res]=v;}
                else if(flow==1&&op==83){k[res]=k[src];aux[res]=v;}
                else if(flow==2&&k[src]==8){k[res]=9;aux[res]=v;}
                else if((flow==3||flow==4)&&(k[src]==9||k[src]==10)){k[res]=10;aux[res]=v;
                    if(flow==4&&a[3]<b&&a[3]!=src&&(k[a[3]]>=7))bad[v]=1;}
                else if(flow==5&&(k[src]==9||k[src]==10)&&a[0]<b&&(k[a[0]]==2||k[a[0]]==3)){}
                else bad[v]=1;
                /* other operands of the same instruction */
                for(uint32_t j=3;j<wc-1;j++){uint32_t x=a[j];if(mc7_spv_is_id(op,j)&&x<b&&(k[x]>=7&&k[x]<=10)&&x!=src)bad[k[x]==7?x:aux[x]]=1;}
            }else if(op!=71&&op!=72&&op!=5&&op!=6&&op!=15&&op!=59){
                /* any other instruction that names a tracked id */
                for(uint32_t j=0;j<wc-1;j++){uint32_t x=a[j];if(mc7_spv_is_id(op,j)&&x<b&&k[x]>=7&&k[x]<=10)bad[k[x]==7?x:aux[x]]=1;}
            }
        }
        i+=wc;
    }
    for(uint32_t v=1;v<b;v++)if(k[v]==7&&!bad[v]&&set[v]==0&&bind[v]<1024){mask[bind[v]>>6]|=1ull<<(bind[v]&63);cnt++;}
out:
    free(k);free(aux);free(bind);free(set);free(bad);
    return cnt<0?0:cnt;
}
/* The module with those bindings retyped, malloc'd (*out_n words), or NULL. */
static uint32_t *mc7_tbits_apply(const uint32_t *w,size_t n,size_t *out_n,int *count){
    uint64_t m[16];*count=mc7_tbits_scan(w,n,m);
    if(*count<=0)return NULL;
    uint32_t *cur=NULL;const uint32_t *in=w;size_t in_n=n;
    for(uint32_t r=0;r<16;r++){
        if(!m[r])continue;
        char err[160];size_t on=0;
        uint32_t *o=vka_spv_img_retype(in,in_n,r*64,m[r],0,&on,err,sizeof(err));
        if(!o){free(cur);return NULL;}
        free(cur);cur=o;in=o;in_n=on;
    }
    *out_n=in_n;return cur;
}

/* 118.40.71: the store side. Float storage texel buffers (no format) whose
 * every use is an imageStore of integer bits (intBitsToFloat of each lane,
 * or a vector built from such and constants): the probe measured a float
 * store into an R32UI view converted (1.0f -> 1, the rest 0). Retyped uint
 * (vka_spv_img_retype: each store bit-casts its vector), the bits reach an
 * integer view unchanged. Hogwarts' light grid count store (b2ba5ef1...)
 * is one. Opt-in: MC7_SBUF_BITS=1. */
static int mc7_sbits_scan(const uint32_t *w,size_t n,uint64_t mask[16]){
    memset(mask,0,16*sizeof(uint64_t));
    if(!w||n<5||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return 0;
    uint32_t b=w[3];int cnt=0;
    /* kind: 1 float scalar, 2 int scalar, 3 int vector, 4 float storage
     * buffer image, 6 pointer to 4, 7 variable, 8 loaded image */
    uint8_t *k=calloc(b,1),*bad=calloc(b,1);uint32_t *ty=calloc(b,4),*at=calloc(b,4),*aux=calloc(b,4);
    uint32_t *bind=malloc(b*4),*set=malloc(b*4);
    if(!k||!bad||!ty||!at||!aux||!bind||!set)goto out;
    memset(bind,0xff,b*4);memset(set,0xff,b*4);
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i+1;
        if(!wc||wc>n-i){cnt=-1;goto out;}
        if(op==22&&wc>=3&&a[0]<b&&a[1]==32)k[a[0]]=1;
        else if(op==21&&wc>=4&&a[0]<b&&a[1]==32)k[a[0]]=2;
        else if(op==23&&wc>=4&&a[0]<b&&a[1]<b&&k[a[1]]==2)k[a[0]]=3;
        else if(op==25&&wc>=9&&a[0]<b&&a[1]<b&&k[a[1]]==1&&a[2]==5&&a[6]==2&&!a[4]&&!a[5]&&a[7]==0)k[a[0]]=4;
        else if(op==32&&wc>=4&&a[0]<b&&a[2]<b&&a[1]==0&&k[a[2]]==4)k[a[0]]=6;
        else if(op==59&&wc>=4&&a[1]<b&&a[0]<b&&k[a[0]]==6&&a[2]==0)k[a[1]]=7;
        else if(op==71&&wc>=4&&a[0]<b){if(a[1]==33)bind[a[0]]=a[2];else if(a[1]==34)set[a[0]]=a[2];}
        /* result types and definitions of value instructions */
        if(wc>=3&&(op==124||op==80||op==61||op==83||op==43||op==46||op==44)&&a[1]<b){ty[a[1]]=a[0];at[a[1]]=(uint32_t)i;}
        else if(wc>=3&&op!=71&&op!=72&&a[1]<b&&a[0]<b&&(k[a[0]]==2||k[a[0]]==3))ty[a[1]]=a[0];   /* any integer-typed result */
        i+=wc;
    }
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i+1;
        if((op==61||op==83)&&wc>=4&&a[2]<b&&a[1]<b&&(k[a[2]]==7||k[a[2]]==8)){k[a[1]]=8;aux[a[1]]=k[a[2]]==7?a[2]:aux[a[2]];}
        else if(op==99&&wc>=4&&a[0]<b&&k[a[0]]==8){
            uint32_t v=aux[a[0]],t=a[2];bool ok=t<b&&at[t];
            if(ok){const uint32_t *d=w+at[t];uint32_t dop=d[0]&65535u,dwc=d[0]>>16;
                if(dop==124)ok=d[3]<b&&(k[ty[d[3]]]==2||k[ty[d[3]]]==3);
                else if(dop==80){for(uint32_t j=3;j<dwc&&ok;j++){uint32_t c=d[j];
                        if(c>=b||!at[c]){ok=false;break;}
                        const uint32_t *e=w+at[c];uint32_t eop=e[0]&65535u;
                        if(eop==124)ok=e[3]<b&&(k[ty[e[3]]]==2||k[ty[e[3]]]==3);
                        else ok=eop==43||eop==46||eop==44;}}
                else ok=false;}
            if(!ok)bad[v]=1;
        }else if(op!=71&&op!=72&&op!=5&&op!=6&&op!=15&&op!=59){
            for(uint32_t j=0;j+1<wc;j++){uint32_t x=a[j];if(mc7_spv_is_id(op,j)&&x<b&&(k[x]==7||k[x]==8))bad[k[x]==7?x:aux[x]]=1;}
        }
        i+=wc;
    }
    for(uint32_t v=1;v<b;v++)if(k[v]==7&&!bad[v]&&set[v]==0&&bind[v]<1024){mask[bind[v]>>6]|=1ull<<(bind[v]&63);cnt++;}
out:
    free(k);free(bad);free(ty);free(at);free(aux);free(bind);free(set);
    return cnt<0?0:cnt;
}
static uint32_t *mc7_sbits_apply(const uint32_t *w,size_t n,size_t *out_n,int *count){
    uint64_t m[16];*count=mc7_sbits_scan(w,n,m);
    if(*count<=0)return NULL;
    uint32_t *cur=NULL;const uint32_t *in=w;size_t in_n=n;
    for(uint32_t r=0;r<16;r++){
        if(!m[r])continue;
        char err[160];size_t on=0;
        uint32_t *o=vka_spv_img_retype(in,in_n,r*64,m[r],0,&on,err,sizeof(err));
        if(!o){free(cur);return NULL;}
        free(cur);cur=o;in=o;in_n=on;
    }
    *out_n=in_n;return cur;
}
