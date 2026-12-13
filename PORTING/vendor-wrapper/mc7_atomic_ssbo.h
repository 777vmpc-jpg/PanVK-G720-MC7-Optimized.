/* SPDX-License-Identifier: GPL-3.0-or-later
 * Experimental ARM erratum 3843108 workaround. Atomic-only scalar R32
 * storage texel buffer -> std430 StorageBuffer. The caller MUST change
 * the descriptor type to STORAGE_BUFFER and bind the same bytes/range.
 * Never turn atomics into non-atomic load/store. Fail closed for any
 * unhandled access, descriptor array, memory model or SPIR-V shape.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t *v; size_t n, cap; int bad; } mc7_as_vec;
static inline void mc7_as_word(mc7_as_vec *v,uint32_t x){
    if(v->bad)return;
    if(v->n==v->cap){
        if(v->cap>SIZE_MAX/8){v->bad=1;return;}
        size_t cap=v->cap?v->cap*2:1024;
        uint32_t *p=(uint32_t*)realloc(v->v,cap*4);
        if(!p){v->bad=1;return;}v->v=p;v->cap=cap;
    }
    v->v[v->n++]=x;
}
static inline void mc7_as_inst(mc7_as_vec *v,unsigned op,const uint32_t *a,unsigned n){
    mc7_as_word(v,((n+1u)<<16)|op);
    for(unsigned i=0;i<n;i++)mc7_as_word(v,a[i]);
}
static inline void mc7_as_copy(mc7_as_vec *v,const uint32_t *w,size_t n){
    for(size_t i=0;i<n;i++)mc7_as_word(v,w[i]);
}
typedef struct {
    uint32_t kind, type, sc, elem, dim, fmt, sign, value;
    uint32_t set, binding, var, sem_atomic, sem_barrier;
} mc7_as_id;
/* Returns malloc'ed transformed words, or NULL. The input is not changed.
 * Only direct R32i/R32ui OpImageTexelPointer and integer atomics.
 * The original OpAtomic opcode, scope, values and result IDs stay intact.
 * Barriers covering ImageMemory also cover UniformMemory.
 */
static inline uint32_t *mc7_atomic_ssbo_lower(const uint32_t *w,size_t nw,
    unsigned set,unsigned binding,size_t *out_n,unsigned *sites){
    enum {TINT=21,TIMAGE=25,TPTR=32,CONST=43,VAR=59,ITP=60,
          DEC=71,FUNCTION=54,AC=65,ATLOAD=227,ATSTORE=228,ATCAS=230,ATCASW=231,ATLAST=242};
    if(out_n)*out_n=0;
    if(sites)*sites=0;
    if(!w||nw<6||w[0]!=0x07230203u||w[1]<0x00010300u||
       w[1]>0x00010600u||!w[3]||w[3]>(1u<<20))return NULL;
    uint32_t bound=w[3],target=0,scalar=0,first_fn=0,first_type=0,next=bound,count=0;
    uint32_t *answer=NULL;
    mc7_as_vec v={0};
    /* Fast scan: no image texel pointer means no work. */
    int any=0;
    for(size_t i=5;i<nw;){
        unsigned n=w[i]>>16,op=w[i]&65535u;
        if(!n||n>nw-i)return NULL;
        if(op==ITP)any=1;
        i+=n;
    }
    if(!any)return NULL;
    mc7_as_id *d=(mc7_as_id*)calloc(bound,sizeof *d);
    if(!d)return NULL;
#define ID(x) ((x)>0&&(x)<bound)
    for(size_t i=5;i<nw;){
        unsigned n=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i;
        if(op==14 && (n!=3 || a[1]!=0 || a[2]!=1))goto done; /* Logical GLSL450 only */
        if(op>=19&&op<=39&&!first_type)first_type=(uint32_t)i;
        if(op==FUNCTION&&!first_fn)first_fn=(uint32_t)i;
        if(op==DEC&&n==4&&ID(a[1])){
            if(a[2]==34)d[a[1]].set=a[3]+1;
            if(a[2]==33)d[a[1]].binding=a[3]+1;
        }
        if(op==TINT&&n==4&&ID(a[1])){d[a[1]].kind=TINT;d[a[1]].elem=a[2];d[a[1]].sign=a[3];}
        if(op==TIMAGE&&n==9&&ID(a[1])){
            d[a[1]].kind=TIMAGE;d[a[1]].elem=a[2];d[a[1]].dim=a[3];d[a[1]].fmt=a[8];
            d[a[1]].sc=(a[4]==0&&a[5]==0&&a[6]==0&&a[7]==2);
        }
        if(op==TPTR&&n==4&&ID(a[1])){d[a[1]].kind=TPTR;d[a[1]].sc=a[2];d[a[1]].elem=a[3];}
        if(op==CONST&&n==4&&ID(a[2])){d[a[2]].kind=CONST;d[a[2]].type=a[1];d[a[2]].value=a[3];}
        if(op==VAR&&n==4&&ID(a[2])){d[a[2]].kind=VAR;d[a[2]].type=a[1];d[a[2]].sc=a[3];}
        i+=n;
    }
    if(!first_type||!first_fn)goto done;
    for(uint32_t x=1;x<bound;x++){
        if(d[x].kind!=VAR||d[x].set!=set+1||d[x].binding!=binding+1)continue;
        if(target||d[x].sc!=0||!ID(d[x].type))goto done;
        mc7_as_id p=d[d[x].type];if(p.kind!=TPTR||p.sc!=0||!ID(p.elem))goto done;
        mc7_as_id im=d[p.elem];
        if(im.kind!=TIMAGE||im.dim!=5||!im.sc||!ID(im.elem))goto done;
        mc7_as_id t=d[im.elem];
        if(t.kind!=TINT||t.elem!=32||!((im.fmt==24&&t.sign==1)||(im.fmt==33&&t.sign==0)))goto done;
        target=x;scalar=im.elem;
    }
    if(!target)goto done;
    /* Record direct image texel pointers; sample must be literal constant 0. */
    for(size_t i=first_fn;i<nw;){
        unsigned n=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i;
        if(op==ITP&&n==6&&a[3]==target){
            if(!ID(a[1])||!ID(a[2])||!ID(a[4])||!ID(a[5])||
               d[a[1]].kind!=TPTR||d[a[1]].sc!=11||d[a[1]].elem!=scalar||
               d[a[5]].kind!=CONST||d[a[5]].value!=0)goto done;
            d[a[2]].var=target;
            count++;
        }
        i+=n;
    }
    if(!count)goto done;
    /* Reject anything using the target except direct ITP and atomics on
     * those pointers. Conservative operand scan may reject literals that
     * happen to equal an ID; that is deliberate, never an unsafe rewrite.
     */
    unsigned atoms=0;
    for(size_t i=5;i<nw;){
        unsigned n=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i;
        if(i<first_fn){
            if((op==74||op==75)&&n>=3){for(unsigned k=1;k<n;k++)if(a[k]==target)goto done;}
            if(op==DEC&&n>=3&&a[1]==target){
                unsigned dec=a[2];
                if(dec!=33&&dec!=34&&dec!=19&&dec!=20&&dec!=21&&dec!=23&&dec!=24&&dec!=25)goto done;
            }
            i+=n;continue;
        }
        unsigned ptr_at=op==ATSTORE?1:3;
        int atomic=op>=ATLOAD&&op<=ATLAST&&n>ptr_at&&ID(a[ptr_at])&&d[a[ptr_at]].var==target;
        for(unsigned k=1;k<n;k++){
            uint32_t x=a[k];
            if(x==target && !(op==ITP&&n==6&&k==3))goto done;
            if(ID(x)&&d[x].var==target&&
               !(op==ITP&&n==6&&k==2&&a[3]==target)&&!(atomic&&k==ptr_at))goto done;
        }
        if(atomic){
            unsigned sem=op==ATSTORE?3:5,ns=(op==ATCAS||op==ATCASW)?2:1;
            if(n<sem+ns)goto done;
            for(unsigned k=sem;k<sem+ns;k++){
                uint32_t x=a[k];
                if(!ID(x)||d[x].kind!=CONST||!ID(d[x].type)||d[d[x].type].kind!=TINT||d[d[x].type].elem!=32)goto done;
                /* Preserve ordering/scope. Change the memory class for
                 * this atomic, never remove the operation itself. */
                if(d[x].value&0x800u)d[x].sem_atomic=1;
            }
            atoms++;
        }
        /* A barrier ordering images must also order the new SSBO. */
        if(op==224||op==225){
            unsigned k=op==224?3:2;
            if(n<=k||!ID(a[k])||d[a[k]].kind!=CONST)goto done;
            if(d[a[k]].value&0x800u)d[a[k]].sem_barrier=1;
        }
        i+=n;
    }
    if(!atoms)goto done;
    uint32_t arr=next++,block=next++,bp=next++,ep=next++,zero=next++;
    for(uint32_t x=1;x<bound;x++){
        if(d[x].sem_atomic)d[x].sem_atomic=next++;
        if(d[x].sem_barrier)d[x].sem_barrier=next++;
    }
    mc7_as_copy(&v,w,5);
    for(size_t i=5;i<nw;){
        unsigned n=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i;
        if(i==first_type){
            uint32_t ar[]={arr,6,4},bl[]={block,2},off[]={block,0,35,0};
            mc7_as_inst(&v,DEC,ar,3);mc7_as_inst(&v,DEC,bl,2);mc7_as_inst(&v,72,off,4);
        }
        if(i==first_fn){
            for(uint32_t x=1;x<bound;x++){
                if(d[x].sem_atomic){uint32_t c[]={d[x].type,d[x].sem_atomic,(d[x].value&~0x800u)|0x40u};mc7_as_inst(&v,CONST,c,3);}
                if(d[x].sem_barrier){uint32_t c[]={d[x].type,d[x].sem_barrier,d[x].value|0x40u};mc7_as_inst(&v,CONST,c,3);}
            }
        }
        if(op==VAR&&n==4&&a[2]==target){
            uint32_t r[]={arr,scalar},b[]={block,arr},p[]={bp,12,block},e[]={ep,12,scalar},z[]={scalar,zero,0},var[]={bp,target,12};
            mc7_as_inst(&v,29,r,2);mc7_as_inst(&v,30,b,2);mc7_as_inst(&v,TPTR,p,3);mc7_as_inst(&v,TPTR,e,3);
            mc7_as_inst(&v,CONST,z,3);mc7_as_inst(&v,VAR,var,3);
        }else if(op==ITP&&n==6&&a[3]==target){
            uint32_t x[]={ep,a[2],target,zero,a[4]};mc7_as_inst(&v,AC,x,5);
        }else{
            unsigned pa=op==ATSTORE?1:3;
            int atomic=op>=ATLOAD&&op<=ATLAST&&n>pa&&ID(a[pa])&&d[a[pa]].var==target;
            unsigned sm=op==ATSTORE?3:5,ns=(op==ATCAS||op==ATCASW)?2:1;
            for(unsigned k=0;k<n;k++){
                uint32_t x=a[k];
                if(atomic&&k>=sm&&k<sm+ns&&ID(x)&&d[x].sem_atomic)x=d[x].sem_atomic;
                if((op==224||op==225)&&k==(op==224?3u:2u)&&ID(x)&&d[x].sem_barrier)x=d[x].sem_barrier;
                mc7_as_word(&v,x);
            }
        }
        i+=n;
    }
    if(v.bad||!v.v)goto done;
    v.v[3]=next;answer=v.v;v.v=NULL;
    if(out_n)*out_n=v.n;
    if(sites)*sites=atoms;
done:
    free(v.v);free(d);
    return answer;
#undef ID
}
