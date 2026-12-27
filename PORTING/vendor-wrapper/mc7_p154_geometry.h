/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P154 (118.40.215, 216): FC 27's vertex shaders, and the two that move its players, reach their buffers in fewer steps.
 *
 * A close scene or a replay costs almost the same at 1000x568 as at 1920x1080: its weight is not the pixels but the players and the crowd, up to 1.3 million indices in
 * each of three passes. Before that two compute shaders move every vertex by its four bones: 3883 groups of 64 in a heavy picture, 2.7 ms, which is what their 73
 * reads and writes a vertex take when the memory unit does nothing else. ARM's compiler for this GPU counts 73 -> 25 for them, 18 -> 9 for a mesh with its matrix in
 * a buffer (that is every pass of it: depth, shadow, picture), and a fifth to a third off their arithmetic, most of which works out addresses.
 *
 * What stands side by side (a row of a matrix, a position of three values, a tangent of two, and what is written back) says so. The host writes the address of every
 * value on its own, (x + 4 - (b & -64)) >> 2 beside (x - (b & -64)) >> 2, and a compiler may not know that one follows the other. Here the second becomes the
 * first + 1; the compiler then makes one access of them. Nothing is moved and nothing is assumed about where a buffer begins: the same places as before are read
 * and written, in the same order.
 *
 * 216: the user saw glitches in the crowd with 215. Nothing in the run points here, but two things of 215 rested on more than this and are gone. Rows of four were read
 * through a second view of the buffer as P140 does it for pixel shaders, which needs the buffer to begin at a multiple of 16 and says nothing of what is written in between
 * (offline the rows alone give 97 % of the gain: 14374 -> 8139 cycles of the memory unit over 228 vertex shaders, 7924 with both). And every compute shader went through here,
 * the lists of what is drawn among them: now only those with P154_MOVES or more reads and writes in rows, the two that move the players (73 and 67).
 *
 * The values are the same to the bit, and positions stay the same between the passes (P82's Invariant is kept). MC7_FC_GEOMETRY=0 off. */
#ifndef MC7_P154_GEOMETRY_H
#define MC7_P154_GEOMETRY_H
#include "mc7_p140_wide_reads.h"
enum { P154_MOVES=60,P154_GROUPS=512,P154_USES=2048,P154_SPAN=12,P154_TERMS=8 };
struct p154_sum { uint32_t t[P154_TERMS],by[P154_TERMS];unsigned n;uint32_t k; };                  /* each t times its by, added up, and k: all of it modulo 2^32, as the shader counts */
struct p154_group { uint32_t var,blk,fn,lane;struct p154_sum s;uint32_t lo,hi;unsigned uses;size_t at;uint32_t base;bool twice; };   /* lane: the id of the first one's number; lo, hi: bytes */
struct p154_use { size_t at;uint32_t group,k; };
/* (a + 1) * 12 is a * 12 + 12, and a << 2 is a * 4: whatever way it is written down, the same place gives the same terms. */
static bool p154_split(const struct p140 *p,uint32_t id,uint32_t by,struct p154_sum *s,int deep){
    uint32_t v;id=p140_bare(p,id);if(!by)return true;
    if(p140_known(p,id,&v)){s->k+=v*by;return true;}
    const uint32_t o=p140_op(p,id);if(!o||deep>12)return false;
    if(o==S140_IADD||o==S140_ISUB)return p154_split(p,p140_arg(p,id,3),by,s,deep+1)&&p154_split(p,p140_arg(p,id,4),o==S140_ISUB?0u-by:by,s,deep+1);
    if(o==S140_SHL&&p140_known(p,p140_arg(p,id,4),&v)&&v<32)return p154_split(p,p140_arg(p,id,3),by<<v,s,deep+1);
    if(o==S140_IMUL&&p140_known(p,p140_arg(p,id,4),&v))return p154_split(p,p140_arg(p,id,3),by*v,s,deep+1);
    if(o==S140_IMUL&&p140_known(p,p140_arg(p,id,3),&v))return p154_split(p,p140_arg(p,id,4),by*v,s,deep+1);
    for(unsigned i=0;i<s->n;i++)if(p140_same(p,s->t[i],id,0)){
        if(!(s->by[i]+=by)){s->n--;s->t[i]=s->t[s->n];s->by[i]=s->by[s->n];}
        return true;}
    if(s->n==P154_TERMS)return false;
    s->t[s->n]=id;s->by[s->n++]=by;return true;
}
/* Are they made of the same terms? */
static bool p154_alike(const struct p140 *p,const struct p154_sum *a,const struct p154_sum *b){
    if(a->n!=b->n)return false;
    unsigned took=0;
    for(unsigned i=0;i<a->n;i++){
        unsigned j=0;for(;j<b->n;j++)if(!(took>>j&1u)&&a->by[i]==b->by[j]&&p140_same(p,a->t[i],b->t[j],0))break;
        if(j==b->n)return false;
        took|=1u<<j;
    }
    return true;
}
/* A malloc'd module of *on words in which neighbours are counted from the first of them; uses: reads and writes that are, groups: of how many rows. NULL: none, or not understood. */
static uint32_t *p154_rows(const uint32_t *w,size_t n,uint32_t stage,size_t *on,unsigned *uses,unsigned *groups){
    *on=0;*uses=*groups=0;
    if(!w||n<6||n>(1u<<24)||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return NULL;
    struct p140 *p=calloc(1,sizeof *p);if(!p)return NULL;
    struct p154_group *g=calloc(P154_GROUPS,sizeof *g);struct p154_use *u=calloc(P154_USES,sizeof *u);
    uint32_t *out=NULL,*todo=NULL;uint8_t *seen=NULL;size_t types,code;unsigned ng=0,nu=0;uint32_t block=0,first=0,fn=0;
    if(!g||!u||!p140_open(p,w,n,stage,&types,&code))goto done;
    todo=calloc(p->bound,4);seen=calloc(p->bound,1);if(!todo||!seen)goto done;
    for(size_t i=code;i<n;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,o=w[i]&65535u;
        if(o==S140_FUNCTION){first=0;fn++;}
        if(o==S140_LABEL){block=w[i+1];if(!first)first=block;}
        if((o!=S140_CHAIN&&o!=S140_CHAIN2)||c!=6||w[i+3]>=p->bound||p->cls[w[i+3]]!=2)continue;
        uint32_t zero,x;if(!p140_known(p,w[i+4],&zero)||zero||!p140_by(p,w[i+5],S140_SHR,2,&x))continue;
        const uint32_t ty=p140_op(p,w[i+5])?p140_arg(p,w[i+5],1):0;if(p140_op(p,ty)!=S140_TINT||p140_len(p,ty)<4||p->w[p->def[ty]+2]!=32)continue;
        struct p154_sum s={0};if(!p154_split(p,x,1,&s,0)||!s.n)continue;
        unsigned k=0;
        for(;k<ng;k++){
            struct p154_group *a=&g[k];if(a->var!=w[i+3]||a->fn!=fn||((s.k-a->s.k)&3u)||!p154_alike(p,&a->s,&s))continue;
            const int32_t d=(int32_t)(s.k-a->s.k),lo=(int32_t)(a->lo-a->s.k),hi=(int32_t)(a->hi-a->s.k);
            if(d>P154_SPAN||d<-P154_SPAN||(d>hi?d:hi)-(d<lo?d:lo)>P154_SPAN)continue;
            if(!p140_before(p,first,a->blk,block,seen,todo))continue;
            if(d>hi)a->hi=s.k;
            if(d<lo)a->lo=s.k;
            if(w[i+5]!=a->lane)a->twice=true;
            break;
        }
        if(k==P154_GROUPS||nu==P154_USES)break;                                      /* enough: the rest stays */
        if(k==ng)g[ng++]=(struct p154_group){.var=w[i+3],.blk=block,.fn=fn,.lane=w[i+5],.s=s,.lo=s.k,.hi=s.k,.at=i};
        g[k].uses++;u[nu++]=(struct p154_use){i,k,s.k};
    }
    for(unsigned k=0;k<ng;k++)if(g[k].twice){g[k].base=p->next++;++*groups;*uses+=g[k].uses;}
    if(!*groups)goto done;
    unsigned d=0;
    for(size_t i=code;i<n&&!p->bad;i+=w[i]>>16){
        while(d<nu&&u[d].at<i)d++;
        if(d<nu&&u[d].at==i&&g[u[d].group].base){
            const struct p154_group *a=&g[u[d].group];uint32_t t=p->uint_t;
            if(a->at==i){                                                               /* the number of the lowest one: of the first, less how far it stands from it */
                uint32_t l=a->lane;if(p140_arg(p,l,1)!=t){l=p->next++;P140_PUT(p,S140_BITCAST,t,l,a->lane);}
                P140_PUT(p,S140_ISUB,t,a->base,l,p140_num(p,(a->s.k-a->lo)/4));
            }
            uint32_t e=a->base;if(u[d].k!=a->lo){e=p->next++;P140_PUT(p,S140_IADD,t,e,a->base,p140_num(p,(u[d].k-a->lo)/4));}
            P140_PUT(p,w[i]&65535u,w[i+1],w[i+2],w[i+3],w[i+4],e);continue;
        }
        p140_put(p,w[i]&65535u,(w[i]>>16)-1,w+i+1);
    }
    if(p->bad)goto done;
    {
        uint32_t *body=p->o;const size_t bn=p->on;p->o=NULL;p->on=p->cap=0;
        for(unsigned i=0;i<p->nk;i++)if(p->k[i].made)P140_PUT(p,S140_CONST,p->uint_t,p->k[i].id,p->k[i].v);
        if(!p->bad&&(out=malloc((code+p->on+bn)*4))){
            memcpy(out,w,code*4);if(p->on)memcpy(out+code,p->o,p->on*4);
            memcpy(out+code+p->on,body,bn*4);out[3]=p->next;*on=code+p->on+bn;}
        free(body);
    }
done:
    if(!out)*uses=*groups=0;
    free(todo);free(seen);free(g);free(u);p140_free(p);free(p);return out;
}
/* 240: the two compute kernels were identified in FC only. */
enum { P154_OFF, P154_FC, P154_DB };
static inline bool p154_stage(int game,int stage){
    return (game==P154_FC&&(stage==0||stage==5))||(game==P154_DB&&stage==0);
}
/* For a vertex (0) or compute (5) shader; NULL: it stays as it is. */
static uint32_t *p154_geometry(const uint32_t *w,size_t n,uint32_t stage,size_t *on,unsigned *uses,unsigned *rows){
    *on=0;*uses=*rows=0;if(stage!=0&&stage!=5)return NULL;
    uint32_t *o=p154_rows(w,n,stage,on,uses,rows);
    if(o&&stage==5&&*uses<P154_MOVES){free(o);*on=0;*uses=*rows=0;return NULL;}
    return o;
}
#endif
