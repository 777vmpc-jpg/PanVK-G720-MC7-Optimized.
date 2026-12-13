/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* An output can be half precision even when Float16 arithmetic is disabled.
 * StorageInputOutput16 permits FConvert. Test widened values and keep the
 * original I/O types, decorations, capabilities and storage byte counts. */
struct mc7_fp_types {
    uint32_t fp32[5],boolean[5],zero[5];
};
enum { MC7_FP_SINGLE=1, MC7_FP_HALF=7 };
static inline void mc7_fp_type(struct mc7_fp_types *s,uint8_t *kind,uint32_t *width,
                               const uint32_t *p,uint32_t bound){
    unsigned op=p[0]&65535u,wc=p[0]>>16;
    if(wc<2||p[1]>=bound)return;
    uint32_t id=p[1];
    if(op==20)s->boolean[1]=id;
    if(op==22&&wc==3&&(p[2]==32||p[2]==16)){
        kind[id]=p[2]==32?MC7_FP_SINGLE:MC7_FP_HALF;
        width[id]=1;
        if(p[2]==32)s->fp32[1]=id;
    }
    if(op==23&&wc==4&&p[2]<bound&&p[3]>=2&&p[3]<=4){
        unsigned c=p[3];
        if(p[2]==s->boolean[1])s->boolean[c]=id;
        if(kind[p[2]]==MC7_FP_SINGLE||kind[p[2]]==MC7_FP_HALF){
            kind[id]=kind[p[2]];width[id]=c;
            if(kind[id]==MC7_FP_SINGLE)s->fp32[c]=id;
        }
    }
    if(op==46&&wc==3&&p[2]<bound&&kind[id]==MC7_FP_SINGLE)s->zero[width[id]]=p[2];
}
static inline unsigned mc7_fp_lanes(uint32_t id,const uint8_t *kind,const uint32_t *width){
    return kind[id]==MC7_FP_HALF||kind[id]==MC7_FP_SINGLE?width[id]:0;
}
/* At most 41 words: two scalars, six vectors and four nulls. */
static inline size_t mc7_fp_declare(struct mc7_fp_types *s,unsigned need,bool zeros,
                                    uint32_t *next,uint32_t decl[48]){
    size_t n=0;
    if(!s->boolean[1]){decl[n++]=(2u<<16)|20;decl[n++]=s->boolean[1]=(*next)++;}
    if(!s->fp32[1]){decl[n++]=(3u<<16)|22;decl[n++]=s->fp32[1]=(*next)++;decl[n++]=32;}
    for(unsigned c=1;c<=4;c++)if(need&(1u<<c)){
        uint32_t *v[2]={s->fp32,s->boolean};
        for(unsigned j=0;j<2;j++)if(!v[j][c]){
            decl[n++]=(4u<<16)|23;decl[n++]=v[j][c]=(*next)++;decl[n++]=v[j][1];decl[n++]=c;
        }
        if(zeros&&!s->zero[c]){
            decl[n++]=(3u<<16)|46;decl[n++]=s->fp32[c];decl[n++]=s->zero[c]=(*next)++;
        }
    }
    return n;
}
static inline uint32_t mc7_fp_convert(uint32_t *o,size_t *k,uint32_t *next,uint32_t type,uint32_t value){
    uint32_t id=(*next)++;
    o[(*k)++]=(4u<<16)|115; o[(*k)++]=type; o[(*k)++]=id; o[(*k)++]=value;
    return id;
}
/* Up to 13 words. The optional infinity check is for selected HDR passes
 * only. Values above display white are valid scene data. */
static inline uint32_t mc7_fp_invalid(uint32_t *o,size_t *k,uint32_t *next,uint32_t bt,uint32_t value,bool inf){
    uint32_t nan=(*next)++;
    o[(*k)++]=(4u<<16)|156;o[(*k)++]=bt;o[(*k)++]=nan;o[(*k)++]=value;
    if(!inf)return nan;
    uint32_t infinity=(*next)++,bad=(*next)++;
    o[(*k)++]=(4u<<16)|157;o[(*k)++]=bt;o[(*k)++]=infinity;o[(*k)++]=value;
    o[(*k)++]=(5u<<16)|166;o[(*k)++]=bt;o[(*k)++]=bad;o[(*k)++]=nan;o[(*k)++]=infinity;
    return bad;
}
