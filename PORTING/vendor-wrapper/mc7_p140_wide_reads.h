/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P140 (118.40.208): FC 27's pixel shaders read their buffers four values at a time.
 *
 * The console reads a buffer one 32-bit value at a time, and the host's translator writes it down like that: every read its own address, worked out from bytes. The
 * main materials of a scene read this way, for every pixel, 54 values of what the drawn object carries (a record of 292 bytes, three of every four values in it)
 * and 12 of the matrix of every shadow cascade they try. The unit that reads memory takes one read at a time, whether of one value or of four, and those are what it
 * has most of: about 80 reads against some 20 cycles of arithmetic. That the addresses are neighbours is hidden behind shifts, masks and an offset known only when
 * the shader runs, so a compiler may not see it.
 *
 * Here neighbours are read together:
 *  - constant buffers (an array of vec4) read with a computed index: two or more values of one vec4 become one read of the vec4;
 *  - storage buffers (an array of uint). An address is always element * size + field + (b - (b & -64)): b is where the game's buffer begins, the host binds it at a
 *    multiple of 64 and adds the rest in the shader. A second view of the same binding reads vec4s: elements whose size is a multiple of 16 as an array of vec4,
 *    others as an array of records that begin with vec4s (that needs scalarBlockLayout). It takes a buffer that begins at a multiple of 16 bytes, which is what the
 *    console's own reads of four values ask for.
 *
 * Every value is the one read before, from the same place. Reads do not move past a write to a storage buffer: a shader that writes one joins only what stands
 * between two writes. Pixel shaders only: counted with Mesa's compiler for this GPU family, the compute shaders lose with the registers what they gain with the
 * reads. (215: ARM's own compiler does not: vertex and compute shaders in mc7_p154_geometry.h.) MC7_FC_READS=0 off. */
#ifndef MC7_P140_WIDE_READS_H
#define MC7_P140_WIDE_READS_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
enum { S140_ENTRY=15,S140_TINT=21,S140_TFLOAT=22,S140_TVEC=23,S140_TARR=28,S140_TRARR=29,S140_TSTRUCT=30,S140_TPTR=32,S140_CONST=43,S140_NULL=46,
       S140_FUNCTION=54,S140_FUNCTION_END=56,S140_CALL=57,S140_VAR=59,S140_LOAD=61,S140_STORE=62,S140_COPYMEM=63,S140_COPYMEM2=64,S140_CHAIN=65,S140_CHAIN2=66,
       S140_DECORATE=71,S140_MEMBER=72,S140_EXTRACT=81,S140_COPY=83,S140_BITCAST=124,S140_IADD=128,S140_ISUB=130,S140_IMUL=132,
       S140_SHR=194,S140_SHL=196,S140_AND=199,S140_BAR0=224,S140_BAR1=225,S140_AT0=227,S140_AT1=242,S140_PHI=245,S140_LABEL=248,
       S140_BR=249,S140_BRC=250,S140_SWITCH=251 };
enum { D140_BLOCK=2,D140_BUFFER=3,D140_STRIDE=6,D140_NOWRITE=24,D140_BINDING=33,D140_SET=34,D140_OFFSET=35 };
enum { P140_TERMS=5,P140_GROUPS=512,P140_READS=2048,P140_VIEWS=16,P140_CONSTS=256,P140_RECORD=1024 };
enum { P140_UBO=1,P140_VEC=2,P140_REC=3 };
struct p140_sum { uint32_t t[P140_TERMS];bool neg[P140_TERMS];unsigned n;uint32_t k; };   /* t added up (or taken off) and k */
struct p140_group {
    uint8_t kind,used;bool out;uint32_t var,blk,seg,size,mask,k;    /* k: the byte its vec4 begins at; mask: what of b the shader adds itself */
    struct p140_sum s;uint32_t m,b;                                 /* storage: element * size, and b; ids of its first read */
    uint32_t index;size_t at;unsigned reads;uint32_t id;
};
struct p140_read { size_t at;uint32_t group,part; };
struct p140_view { uint32_t var,size,elem,v4,view,ptr;bool made; };       /* made: the module has no vec4 of these */
struct p140 {
    const uint32_t *w;size_t n;uint32_t bound,next;uint32_t *def;                 /* by id: its instruction's place */
    uint8_t *cls;                                                                 /* by id, variables: 1 constant buffer of vec4, 2 storage buffer of 32-bit values */
    struct p140_group *g;struct p140_read *r;unsigned ng,nr,nv,nk;struct p140_view v[P140_VIEWS];
    struct { uint32_t v,id;bool made; } k[P140_CONSTS];
    uint32_t uint_t;bool bad,writes;
    uint32_t *o;size_t on,cap;
};
static inline uint32_t p140_op(const struct p140 *p,uint32_t id){return id<p->bound&&p->def[id]?p->w[p->def[id]]&65535u:0;}
static inline uint32_t p140_arg(const struct p140 *p,uint32_t id,unsigned i){return p->w[p->def[id]+i];}   /* 1: the type, 3...: the operands (of what makes a value) */
static inline uint32_t p140_len(const struct p140 *p,uint32_t id){return p->w[p->def[id]]>>16;}
static uint32_t p140_bare(const struct p140 *p,uint32_t id){
    for(int i=0;i<16;i++){const uint32_t o=p140_op(p,id);if((o!=S140_BITCAST&&o!=S140_COPY)||p140_len(p,id)!=4)break;id=p140_arg(p,id,3);}
    return id;
}
static bool p140_known(const struct p140 *p,uint32_t id,uint32_t *v){
    id=p140_bare(p,id);const uint32_t o=p140_op(p,id);
    if(o==S140_NULL){*v=0;return true;}
    if(o!=S140_CONST||p140_len(p,id)!=4)return false;
    *v=p140_arg(p,id,3);return true;
}
/* A read whose place never changes while the shader runs: an input, or a constant buffer at a known place. */
static bool p140_fixed(const struct p140 *p,uint32_t id,uint32_t *var,uint32_t ix[4],unsigned *n){
    *n=0;if(p140_op(p,id)!=S140_LOAD)return false;
    uint32_t q=p140_arg(p,id,3);
    if(p140_op(p,q)==S140_CHAIN||p140_op(p,q)==S140_CHAIN2){
        const uint32_t c=p140_len(p,q);if(c<5||c>8)return false;
        for(uint32_t i=4;i<c;i++)if(!p140_known(p,p140_arg(p,q,i),&ix[(*n)++]))return false;
        q=p140_arg(p,q,3);
    }
    if(p140_op(p,q)!=S140_VAR)return false;
    *var=q;const uint32_t sc=p140_arg(p,q,3);
    return sc==1||(sc==2&&p->cls[q]==1);
}
static bool p140_same(const struct p140 *p,uint32_t a,uint32_t b,int deep){
    a=p140_bare(p,a);b=p140_bare(p,b);if(a==b)return true;
    uint32_t x,y;const bool ka=p140_known(p,a,&x),kb=p140_known(p,b,&y);if(ka||kb)return ka&&kb&&x==y;
    const uint32_t o=p140_op(p,a);if(!o||o!=p140_op(p,b)||deep>8)return false;
    if(o==S140_LOAD){
        uint32_t va,vb,ia[4],ib[4];unsigned na,nb;
        return p140_fixed(p,a,&va,ia,&na)&&p140_fixed(p,b,&vb,ib,&nb)&&va==vb&&na==nb&&!memcmp(ia,ib,na*4);
    }
    if(o!=S140_IADD&&o!=S140_ISUB&&o!=S140_IMUL&&o!=S140_SHR&&o!=S140_SHL&&o!=S140_AND)return false;
    return p140_same(p,p140_arg(p,a,3),p140_arg(p,b,3),deep+1)&&p140_same(p,p140_arg(p,a,4),p140_arg(p,b,4),deep+1);
}
static bool p140_split(const struct p140 *p,uint32_t id,bool neg,struct p140_sum *s,int deep){
    uint32_t v;id=p140_bare(p,id);
    if(p140_known(p,id,&v)){s->k+=neg?0u-v:v;return true;}
    const uint32_t o=p140_op(p,id);if(!o||deep>12)return false;
    if(o==S140_IADD||o==S140_ISUB)return p140_split(p,p140_arg(p,id,3),neg,s,deep+1)&&p140_split(p,p140_arg(p,id,4),neg!=(o==S140_ISUB),s,deep+1);
    if(s->n==P140_TERMS)return false;
    s->t[s->n]=id;s->neg[s->n++]=neg;return true;
}
static uint32_t p140_times(const struct p140 *p,uint32_t id){                       /* what the value is a multiple of, as far as it can be seen */
    uint32_t v;const uint32_t o=p140_op(p,id);
    if(o==S140_SHL&&p140_known(p,p140_arg(p,id,4),&v)&&v<31)return 1u<<v;
    if(o==S140_IMUL&&(p140_known(p,p140_arg(p,id,4),&v)||p140_known(p,p140_arg(p,id,3),&v))&&v&&v<(1u<<30))return v;
    if(o==S140_AND&&(p140_known(p,p140_arg(p,id,4),&v)||p140_known(p,p140_arg(p,id,3),&v))&&v)return v&(0u-v);
    return 1;
}
static bool p140_by(const struct p140 *p,uint32_t id,uint32_t op,uint32_t with,uint32_t *of){   /* id = of (op) with, with a known number */
    uint32_t v;id=p140_bare(p,id);
    if(p140_op(p,id)!=op||!p140_known(p,p140_arg(p,id,4),&v)||v!=with)return false;
    *of=p140_bare(p,p140_arg(p,id,3));return true;
}
/* Constant buffer: vec4 number (x >> 2) + n >> 2, part (x >> 2) + n & 3, with x the sum of multiples of 16 and a number. */
static bool p140_ubo(const struct p140 *p,uint32_t vec,uint32_t part,struct p140_group *g,uint32_t *c){
    uint32_t l,l2,n=0,x;if(!p140_by(p,vec,S140_SHR,2,&l)||!p140_by(p,part,S140_AND,3,&l2)||(l!=l2&&!p140_same(p,l,l2,0)))return false;
    if(p140_op(p,l)==S140_IADD){if(!p140_known(p,p140_arg(p,l,4),&n)||n>3)return false;l=p140_bare(p,p140_arg(p,l,3));}
    if(!p140_by(p,l,S140_SHR,2,&x))return false;
    memset(&g->s,0,sizeof g->s);if(!p140_split(p,x,false,&g->s,0)||!g->s.n)return false;
    for(unsigned i=0;i<g->s.n;i++)if(p140_times(p,g->s.t[i])%16)return false;
    if(g->s.k%4||(g->s.k&15)/4+n>3)return false;                                    /* (over 3: the next vec4, whose number this read has and the others do not) */
    *c=(g->s.k&15)/4+n;g->k=g->s.k&~15u;g->kind=P140_UBO;return true;
}
/* Storage buffer: value number x >> 2, x = element * size + k + b - (b & -a). */
static bool p140_ssbo(const struct p140 *p,uint32_t lane,bool records,struct p140_group *g,uint32_t *c){
    uint32_t x,v;if(!p140_by(p,lane,S140_SHR,2,&x))return false;
    memset(&g->s,0,sizeof g->s);if(!p140_split(p,x,false,&g->s,0)||g->s.n!=3)return false;
    const struct p140_sum *s=&g->s;int less=-1;
    for(int i=0;i<3;i++)if(s->neg[i]){if(less>=0)return false;less=i;}
    if(less<0||p140_op(p,s->t[less])!=S140_AND||!p140_known(p,p140_arg(p,s->t[less],4),&v)||!v||(~v&(~v+1))||~v<15||~v>4095)return false;
    const int i=(less+1)%3,j=(less+2)%3;const uint32_t q=p140_arg(p,s->t[less],3);
    const bool bi=p140_same(p,s->t[i],q,0),bj=p140_same(p,s->t[j],q,0);if(bi==bj)return false;
    g->m=s->t[bi?j:i];g->b=s->t[bi?i:j];g->mask=~v;g->size=p140_times(p,g->m);
    if(s->k%4||g->size<16||g->size%4)return false;
    *c=(s->k&15)/4;g->k=s->k&~15u;
    if(!(g->size%16)){g->kind=P140_VEC;return true;}
    if(!records||p140_op(p,g->m)!=S140_IMUL||g->size>P140_RECORD||g->k>=g->size||g->k+16>g->size)return false;   /* what is left past the last whole vec4 stays */
    g->kind=P140_REC;return true;
}
static bool p140_alike(const struct p140 *p,const struct p140_group *a,const struct p140_group *b){   /* the same place, the vec4 aside */
    if(a->kind!=b->kind||a->var!=b->var)return false;
    if(a->kind==P140_UBO){
        if(a->s.n!=b->s.n)return false;
        for(unsigned i=0;i<a->s.n;i++)if(a->s.neg[i]!=b->s.neg[i]||!p140_same(p,a->s.t[i],b->s.t[i],0))return false;
        return true;
    }
    return a->size==b->size&&a->mask==b->mask&&p140_same(p,a->b,b->b,0)&&p140_same(p,a->m,b->m,0);
}
/* Is every way from the beginning of the function (first) to block b through block a? */
static bool p140_before(const struct p140 *p,uint32_t first,uint32_t a,uint32_t b,uint8_t *seen,uint32_t *todo){
    if(a==b||a==first)return true;
    if(b==first)return false;
    memset(seen,0,p->bound);unsigned n=0;todo[n++]=first;seen[first]=1;
    while(n){
        const uint32_t l=todo[--n];size_t i=p->def[l];
#define P140_GO(x) do{const uint32_t t=(x);if(t<p->bound&&p140_op(p,t)==S140_LABEL&&t!=a&&!seen[t]){if(t==b)return false;seen[t]=1;todo[n++]=t;}}while(0)
        for(i+=p->w[i]>>16;i<p->n;i+=p->w[i]>>16){
            const uint32_t c=p->w[i]>>16,o=p->w[i]&65535u;
            if(o==S140_BR)P140_GO(p->w[i+1]);
            else if(o==S140_BRC){P140_GO(p->w[i+2]);P140_GO(p->w[i+3]);}
            else if(o==S140_SWITCH){P140_GO(p->w[i+2]);for(uint32_t j=4;j<c;j+=2)P140_GO(p->w[i+j]);}
            if(o==S140_LABEL||o==S140_FUNCTION_END)break;
        }
#undef P140_GO
    }
    return true;
}
static void p140_put(struct p140 *p,unsigned op,unsigned n,const uint32_t *a){
    if(p->bad)return;
    if(p->on+n+1>p->cap){const size_t c=(p->on+n+1)*2;uint32_t *o=realloc(p->o,c*4);if(!o){p->bad=true;return;}p->o=o;p->cap=c;}
    p->o[p->on++]=(n+1)<<16|op;if(n)memcpy(p->o+p->on,a,n*4);p->on+=n;
}
#define P140_PUT(p,op,...) do{const uint32_t a_[]={__VA_ARGS__};p140_put(p,op,sizeof a_/4,a_);}while(0)
static uint32_t p140_num(struct p140 *p,uint32_t v){                                /* the id of a number: one the module has, or one to make */
    for(unsigned i=0;i<p->nk;i++)if(p->k[i].v==v)return p->k[i].id;
    if(p->nk==P140_CONSTS){p->bad=true;return 1;}
    p->k[p->nk].v=v;p->k[p->nk].made=true;p->k[p->nk].id=p->next++;return p->k[p->nk++].id;
}
static struct p140_view *p140_view_of(struct p140 *p,const struct p140_group *g){
    const uint32_t size=g->kind==P140_REC?g->size:16;
    for(unsigned i=0;i<p->nv;i++)if(p->v[i].var==g->var&&p->v[i].size==size)return &p->v[i];
    if(p->nv==P140_VIEWS)return NULL;
    struct p140_view *v=&p->v[p->nv++];v->var=g->var;v->size=size;return v;
}
static uint32_t p140_vec4(const struct p140 *p,uint32_t elem){
    for(uint32_t i=1;i<p->bound;i++)if(p140_op(p,i)==S140_TVEC&&p->w[p->def[i]+2]==elem&&p->w[p->def[i]+3]==4)return i;
    return 0;
}
static bool p140_deco(const struct p140 *p,uint32_t id,uint32_t what,uint32_t *v){
    for(size_t i=5;i<p->n;i+=p->w[i]>>16){
        const uint32_t c=p->w[i]>>16,o=p->w[i]&65535u;if(o==S140_FUNCTION)break;
        if(o==S140_DECORATE&&c>=3&&p->w[i+1]==id&&p->w[i+2]==what){if(v&&c>3)*v=p->w[i+3];return true;}
    }
    return false;
}
/* What a variable is: 1 a constant buffer that is one array of vec4, 2 a storage buffer that is one array of 32-bit values. */
static uint8_t p140_class(const struct p140 *p,uint32_t var){
    const uint32_t pt=p140_arg(p,var,1),sc=p140_arg(p,var,3);if((sc!=2&&sc!=12)||p140_op(p,pt)!=S140_TPTR)return 0;
    const uint32_t st=p->w[p->def[pt]+3];if(p140_op(p,st)!=S140_TSTRUCT||p140_len(p,st)!=3)return 0;
    const uint32_t ar=p->w[p->def[st]+2],ao=p140_op(p,ar);if(ao!=S140_TARR&&ao!=S140_TRARR)return 0;
    const uint32_t el=p->w[p->def[ar]+2],eo=p140_op(p,el);uint32_t stride=0;if(!p140_deco(p,ar,D140_STRIDE,&stride))return 0;
    if(sc==2&&p140_deco(p,st,D140_BLOCK,NULL)){
        if(eo!=S140_TVEC||stride!=16||p->w[p->def[el]+3]!=4)return 0;
        const uint32_t e=p->w[p->def[el]+2],k=p140_op(p,e);return (k==S140_TFLOAT||k==S140_TINT)&&p->w[p->def[e]+2]==32?1:0;
    }
    if(p->w[1]>0x10300u)return 0;                                                   /* from 1.4 on the entry point lists every variable */
    if(!(sc==2?p140_deco(p,st,D140_BUFFER,NULL):p140_deco(p,st,D140_BLOCK,NULL)))return 0;
    uint32_t v;return (eo==S140_TINT||eo==S140_TFLOAT)&&p->w[p->def[el]+2]==32&&stride==4&&p140_deco(p,var,D140_BINDING,&v)&&p140_deco(p,var,D140_SET,&v)?2:0;
}
static void p140_free(struct p140 *p){free(p->def);free(p->cls);free(p->g);free(p->r);free(p->o);}
/* The read of a whole vec4, in front of the first of its values. */
static void p140_read_out(struct p140 *p,const struct p140_group *g){
    const uint32_t u=p->uint_t,q=p->next++;struct p140_view *v=NULL;
    if(g->kind==P140_UBO){
        const uint32_t t=p->w[p->def[p->w[p->def[p->w[p->def[p140_arg(p,g->var,1)]+3]]+2]]+2];   /* pointer, struct, array: vec4 */
        for(unsigned i=0;i<p->nv;i++)if(p->v[i].var==t&&!p->v[i].size)v=&p->v[i];
        if(!v){if(p->nv==P140_VIEWS){p->bad=true;return;}v=&p->v[p->nv++];*v=(struct p140_view){.var=t,.v4=t,.ptr=p->next++};}
        P140_PUT(p,S140_CHAIN,v->ptr,q,g->var,p140_num(p,0),g->index);
    }else{
        const uint32_t rest=p->next++,a=p->next++,e=p->next++;uint32_t b=g->b;if(!(v=p140_view_of(p,g))){p->bad=true;return;}
        if(p140_op(p,p140_arg(p,b,1))!=S140_TINT){b=p->next++;P140_PUT(p,S140_BITCAST,u,b,g->b);}   /* (constants are read as floats) */
        P140_PUT(p,S140_AND,u,rest,b,p140_num(p,g->mask));
        if(g->kind==P140_VEC){
            const uint32_t m=p->next++;P140_PUT(p,S140_IADD,u,m,g->m,rest);P140_PUT(p,S140_IADD,u,a,m,p140_num(p,g->k));P140_PUT(p,S140_SHR,u,e,a,p140_num(p,4));
            P140_PUT(p,S140_CHAIN,v->ptr,q,v->view,p140_num(p,0),e);
        }else{
            uint32_t k;P140_PUT(p,S140_SHR,u,a,rest,p140_num(p,4));P140_PUT(p,S140_IADD,u,e,a,p140_num(p,g->k/16));
            P140_PUT(p,S140_CHAIN,v->ptr,q,v->view,p140_num(p,0),p140_arg(p,g->m,p140_known(p,p140_arg(p,g->m,4),&k)?3:4),p140_num(p,0),e);   /* (element: what the size is multiplied by) */
        }
    }
    P140_PUT(p,S140_LOAD,v->v4,g->id,q);
}
/* Where everything is: results stand in word 2 of what makes a value, in word 1 of types and labels. stage: the one entry point's (0 vertex, 4 pixel, 5 compute). */
static bool p140_open(struct p140 *p,const uint32_t *w,size_t n,uint32_t stage,size_t *types,size_t *code){
    p->w=w;p->n=n;p->bound=p->next=w[3];p->def=calloc(p->bound,4);p->cls=calloc(p->bound,1);bool model=false;*types=*code=0;
    if(!p->def||!p->cls)return false;
    for(size_t i=5;i<n;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,o=w[i]&65535u;if(!c||c>n-i)return false;
        if(o==S140_ENTRY&&c>2){if(w[i+1]!=stage)return false;model=true;}
        const bool ty=o>=19&&o<=38;                                                 /* OpTypeVoid to OpTypePipe */
        if(!*types&&(ty||(o>=41&&o<=52)||o==S140_VAR||o==1))*types=i;
        if(o==S140_FUNCTION&&!*code)*code=i;
        if(ty||o==S140_LABEL){if(c<2||!w[i+1]||w[i+1]>=p->bound||p->def[w[i+1]])return false;p->def[w[i+1]]=(uint32_t)i;}
        else if((o>=41&&o<=S140_FUNCTION)||(o>=55&&o<=61&&o!=S140_FUNCTION_END)||(o>=65&&o<=70)||(o>=77&&o<=203&&o!=99)||(o>=207&&o<=216)||(o>=227&&o<=242&&o!=228)||o==S140_PHI||o==12||o==1){
            if(c<3||!w[i+2]||w[i+2]>=p->bound||p->def[w[i+2]])return false;               /* every id once */
            p->def[w[i+2]]=(uint32_t)i;}
        /* the operands looked at below are there */
        if(((o==S140_BITCAST||o==S140_COPY||o==S140_CONST||o==S140_LOAD||o==S140_VAR)&&c<4)||((o>=S140_IADD&&o<=S140_IMUL)&&c<5)||((o==S140_SHR||o==S140_SHL||o==S140_AND||o==S140_CHAIN||o==S140_CHAIN2)&&c<5)||
           ((o==S140_TPTR||o==S140_TVEC||o==S140_TARR)&&c<4)||((o==S140_TRARR||o==S140_TFLOAT)&&c<3)||(o==S140_TINT&&c<4)||(o==S140_BR&&c<2)||(o==S140_BRC&&c<4)||(o==S140_SWITCH&&c<3)||
           (o==S140_STORE&&c<3))return false;
        if(o==S140_COPYMEM||o==S140_COPYMEM2)return false;
        if(o==S140_TINT&&w[i+2]==32&&!w[i+3])p->uint_t=w[i+1];
    }
    if(!model||!*types||!*code||*types>*code||!p->uint_t)return false;
    for(size_t i=*types;i<*code;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,o=w[i]&65535u;
        if(o==S140_VAR&&w[i+2]<p->bound)p->cls[w[i+2]]=p140_class(p,w[i+2]);
        if(o==S140_CONST&&c==4&&w[i+1]==p->uint_t&&p->nk<P140_CONSTS/2){p->k[p->nk].v=w[i+3];p->k[p->nk++].id=w[i+2];}
    }
    return true;
}
/* A malloc'd module of *on words with its neighbouring reads joined; reads: values read, wide: the reads that are left for them. NULL: nothing to join, or not
 * understood. records: the device was made with scalarBlockLayout. whole (215): storage buffers alone, and of them only what the console itself reads as four values
 * at once, the first, second and third of a vec4 at least: such a read is at a multiple of 16 bytes or the console stops. */
static uint32_t *p140_join(const uint32_t *w,size_t n,uint32_t stage,bool records,bool whole,size_t *on,unsigned *reads,unsigned *wide){
    *on=0;*reads=*wide=0;
    if(!w||n<6||n>(1u<<24)||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return NULL;
    struct p140 *p=calloc(1,sizeof *p);if(!p)return NULL;
    uint32_t *out=NULL,*todo=NULL;uint8_t *seen=NULL;size_t types,code;uint32_t block=0;
    if(!p140_open(p,w,n,stage,&types,&code))goto done;
    p->g=calloc(P140_GROUPS,sizeof *p->g);p->r=calloc(P140_READS,sizeof *p->r);todo=calloc(p->bound,4);seen=calloc(p->bound,1);
    if(!p->g||!p->r||!todo||!seen)goto done;
    for(size_t i=code;i<n;i+=w[i]>>16){                                             /* does it write memory other shaders' reads may see? */
        const uint32_t o=w[i]&65535u;uint32_t q=0;
        if(o==S140_STORE)q=w[i+1];else if(o>=S140_AT0&&o<=S140_AT1)p->writes=true;else if(o==S140_BAR0||o==S140_BAR1)p->writes=true;
        for(int k=0;q&&k<8&&(p140_op(p,q)==S140_CHAIN||p140_op(p,q)==S140_CHAIN2);k++)q=p140_arg(p,q,3);
        if(q){const uint32_t sc=p140_op(p,q)==S140_VAR?p140_arg(p,q,3):0;if(sc==2||sc==12||sc==5349||!sc)p->writes=true;}
    }
    /* Which reads are neighbours. */
    uint32_t first=0,seg=0;
    for(size_t i=code;i<n;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,o=w[i]&65535u;
        if(o==S140_FUNCTION){first=0;seg++;}
        if(o==S140_LABEL){block=w[i+1];if(!first)first=block;seg++;}
        if(p->writes&&(o==S140_STORE||o==S140_CALL||(o>=S140_BAR0&&o<=S140_AT1)))seg++;
        if(o!=S140_LOAD||c!=4||w[i+3]>=p->bound||w[i+2]>=p->bound)continue;
        const uint32_t q=w[i+3];if(p140_op(p,q)!=S140_CHAIN&&p140_op(p,q)!=S140_CHAIN2)continue;
        const uint32_t var=p140_arg(p,q,3),qc=p140_len(p,q);uint32_t zero,part;if(var>=p->bound||!p->cls[var]||!p140_known(p,p140_arg(p,q,4),&zero)||zero)continue;
        struct p140_group g={.var=var,.blk=block,.seg=seg,.at=i};
        if(p->cls[var]==1){
            if(whole||qc!=7||!p140_ubo(p,p140_arg(p,q,5),p140_arg(p,q,6),&g,&part))continue;
            g.index=p140_arg(p,q,5);
        }else if(qc!=6||!p140_ssbo(p,p140_arg(p,q,5),records,&g,&part))continue;
        unsigned k=0;
        for(;k<p->ng;k++){
            const struct p140_group *a=&p->g[k];if(a->k!=g.k||!p140_alike(p,a,&g))continue;
            if(a->seg==seg)break;
            if(!p->writes&&p140_before(p,first,a->blk,block,seen,todo))break;       /* (another function's blocks are never before this one's: not reached, see below) */
        }
        if(k==P140_GROUPS||p->nr==P140_READS)break;                                 /* enough: the rest stays */
        if(k==p->ng)p->g[p->ng++]=g;
        p->g[k].reads++;p->g[k].used|=(uint8_t)(1u<<part);p->r[p->nr++]=(struct p140_read){i,k,part};
    }
    for(unsigned k=0;k<p->ng;k++){                                                  /* one read alone stays */
        struct p140_group *g=&p->g[k];if(g->reads<2||(whole&&(g->used&7u)!=7u)||(g->kind!=P140_UBO&&!p140_view_of(p,g))){g->out=true;continue;}
        g->id=p->next++;++*wide;*reads+=g->reads;
    }
    if(!*wide)goto done;
    for(unsigned i=0;i<p->nv;i++){
        struct p140_view *v=&p->v[i];const uint32_t ar=p->w[p->def[p->w[p->def[p140_arg(p,v->var,1)]+3]]+2];
        v->elem=p->w[p->def[ar]+2];v->v4=p140_vec4(p,v->elem);v->view=p->next++;v->ptr=p->next++;
        for(unsigned k=0;k<i&&!v->v4;k++)if(p->v[k].elem==v->elem)v->v4=p->v[k].v4;
        if(!v->v4){v->v4=p->next++;v->made=true;}
    }
    /* The body first (it says which numbers it needs), then the module around it. */
    unsigned rd=0;
    for(size_t i=code;i<n;i+=w[i]>>16){
        while(rd<p->nr&&p->r[rd].at<i)rd++;
        if(rd<p->nr&&p->r[rd].at==i&&!p->g[p->r[rd].group].out){
            const struct p140_group *g=&p->g[p->r[rd].group];if(g->at==i)p140_read_out(p,g);
            P140_PUT(p,S140_EXTRACT,w[i+1],w[i+2],g->id,p->r[rd].part);continue;
        }
        p140_put(p,w[i]&65535u,(w[i]>>16)-1,w+i+1);
    }
    if(p->bad)goto done;
    {
        uint32_t *body=p->o;const size_t bn=p->on;p->o=NULL;p->on=p->cap=0;
        p140_put(p,0,4,w+1);if(p->bad){free(body);goto done;}
        p->o[0]=w[0];
        for(size_t i=5;i<types;i+=w[i]>>16)p140_put(p,w[i]&65535u,(w[i]>>16)-1,w+i+1);
        /* decorations of the second views; their types come after the module's own */
        const uint32_t base=p->next;p->next+=5*p->nv;                               /* record, array, struct, pointer to it, the record's vec4s */
        for(unsigned i=0;i<p->nv;i++){
            const struct p140_view *v=&p->v[i];if(!v->size)continue;
            const uint32_t rec=base+5*i,arr=rec+1,st=rec+2;uint32_t set=0,bind=0;p140_deco(p,v->var,D140_SET,&set);p140_deco(p,v->var,D140_BINDING,&bind);
            if(v->size!=16){
                P140_PUT(p,S140_DECORATE,rec+4,D140_STRIDE,16);P140_PUT(p,S140_MEMBER,rec,0,D140_OFFSET,0);
                for(uint32_t b=v->size/16*16,m=1;b<v->size;b+=4)P140_PUT(p,S140_MEMBER,rec,m++,D140_OFFSET,b);
            }
            P140_PUT(p,S140_DECORATE,arr,D140_STRIDE,v->size);P140_PUT(p,S140_MEMBER,st,0,D140_OFFSET,0);P140_PUT(p,S140_MEMBER,st,0,D140_NOWRITE);
            P140_PUT(p,S140_DECORATE,st,p140_arg(p,v->var,3)==2?D140_BUFFER:D140_BLOCK);
            P140_PUT(p,S140_DECORATE,v->view,D140_SET,set);P140_PUT(p,S140_DECORATE,v->view,D140_BINDING,bind);
        }
        for(size_t i=types;i<code;i+=w[i]>>16)p140_put(p,w[i]&65535u,(w[i]>>16)-1,w+i+1);
        for(unsigned i=0;i<p->nv;i++)if(p->v[i].size&&p->v[i].size!=16)p140_num(p,p->v[i].size/16);
        for(unsigned i=0;i<p->nk;i++)if(p->k[i].made)P140_PUT(p,S140_CONST,p->uint_t,p->k[i].id,p->k[i].v);
        for(unsigned i=0;i<p->nv;i++){
            struct p140_view *v=&p->v[i];const uint32_t rec=base+5*i,arr=rec+1,st=rec+2,ps=rec+3;
            if(!v->size){P140_PUT(p,S140_TPTR,v->ptr,2,v->v4);continue;}
            const uint32_t sc=p140_arg(p,v->var,3);
            if(v->made)P140_PUT(p,S140_TVEC,v->v4,v->elem,4);
            if(v->size!=16){
                uint32_t a[5]={rec,rec+4},m=2;for(uint32_t b=v->size/16*16;b<v->size;b+=4)a[m++]=v->elem;
                P140_PUT(p,S140_TARR,rec+4,v->v4,p140_num(p,v->size/16));
                p140_put(p,S140_TSTRUCT,m,a);
            }
            P140_PUT(p,S140_TRARR,arr,v->size!=16?rec:v->v4);P140_PUT(p,S140_TSTRUCT,st,arr);P140_PUT(p,S140_TPTR,ps,sc,st);P140_PUT(p,S140_TPTR,v->ptr,sc,v->v4);
            P140_PUT(p,S140_VAR,ps,v->view,sc);
        }
        const size_t head=p->on;
        if(!p->bad&&(out=malloc((head+bn)*4))){memcpy(out,p->o,head*4);memcpy(out+head,body,bn*4);out[3]=p->next;*on=head+bn;}
        free(body);
    }
done:
    if(!out)*reads=*wide=0;
    free(todo);free(seen);p140_free(p);free(p);return out;
}
static inline uint32_t *p140_wide_reads(const uint32_t *w,size_t n,bool records,size_t *on,unsigned *reads,unsigned *wide){return p140_join(w,n,4,records,false,on,reads,wide);}
#endif
