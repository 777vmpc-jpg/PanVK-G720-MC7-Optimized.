/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P155 (118.40.216): FC 27's heavy vertex shaders ask each question once.
 *
 * The players of a scene are moved by their bones in the vertex shader itself, in every pass. The console's code does that with instructions that may each be switched
 * off, and the host's translator writes every one of them as an `if` of its own: 169 to 242 of them in a shader, 113 with the very same condition, and a hundred more
 * whose condition is the opposite of it but goes through a half-precision -1 or 0 packed into a word, where a compiler cannot see it. Two ways to read the bones (both
 * never needed at once) lie shuffled between them. ARM's compiler for this GPU keeps them as they stand: it runs out of registers, puts up to 128 bytes a vertex aside
 * in memory, and works out the addresses of both ways.
 *
 * These shaders have no loops and write nothing but what they hand on, so each is one graph of values. It is read as that; conditions that another one decides are
 * found by the bits that are known when it holds and when it does not; and it is written out again with one `if` and one `else` for every condition under which memory
 * is read, everything else being a choice between two values. Memory is read under the conditions it was read under before (FC reads past the ends of buffers), every
 * sum is the same sum on the same operands, and Position keeps its Invariant.
 *
 * malioc, Mali-G720, a vertex of the picture's pass: memory unit 60 -> 39, arithmetic 10.3 -> 6.5, 88 bytes aside -> 0; of a depth pass 38 -> 25, 5.4 -> 1.6.
 * Only shaders with FEW ifs or more that read storage buffers (the crowd's have fewer and read none: they stay as the host made them). MC7_FC_ONE_IF=0 off. */
#ifndef MC7_P155_ONE_IF_H
#define MC7_P155_ONE_IF_H
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
enum { P155_FEW=40,P155_NODES=60000,P155_BIG=24,P155_ROUNDS=40,P155_DEEP=24,P155_CELLS=512 };
enum { P155_ID=0,P155_NONE=0xffffffffu };                                                /* op 0: something of the module that stays (constant, variable), its id in lit */
struct p155_node { uint32_t ty,at;uint16_t op;uint8_t n,m;uint32_t next;bool dear,hot; };    /* n operands (nodes) and m literals at `at`; next: of the same hash; dear: a read that
                                                                                           * stays under its condition; hot: that, or made of one */
struct p155_cell { uint32_t root,member,type;bool out; };                                /* a local or handed-on variable, or one member of it */
struct p155 {
    const uint32_t *w;size_t n,types,code,main_at,main_end;uint32_t bound,next;uint32_t *def;   /* by id: where the module makes it */
    struct p155_node *g;uint32_t ng,cg,*args,na,ca,*hash,mask;
    uint32_t *val;                                                                       /* by id: node + 1 */
    struct p155_cell c[P155_CELLS];unsigned nc;uint32_t *cell_of;                         /* by id of a variable: its first cell + 1 */
    uint32_t *path;                                                                      /* by id of a chain into a cell: cell + 1; the literals are in the chain */
    uint32_t bool_t,int_t,uint_t,glsl;
    uint32_t *made;size_t nmade,cmade;                                                   /* constants and types to add */
    uint32_t *o;size_t on,co;bool bad;
    uint32_t *end;                                                                       /* cells at the end */
    uint32_t big[P155_BIG];unsigned nbig;unsigned ifs,reads,deep;
};
static inline uint32_t p155_op(const struct p155 *p,uint32_t id){return id<p->bound&&p->def[id]?p->w[p->def[id]]&65535u:0;}
static inline uint32_t p155_c(const struct p155 *p,uint32_t id){return id<p->bound&&p->def[id]?p->w[p->def[id]]>>16:0;}
static inline uint32_t p155_w(const struct p155 *p,uint32_t id,unsigned i){return i<p155_c(p,id)?p->w[p->def[id]+i]:0;}
static void p155_add(struct p155 *p,uint32_t **o,size_t *on,size_t *co,unsigned op,unsigned n,const uint32_t *a){
    if(p->bad)return;
    if(*on+n+1>*co){const size_t c=(*on+n+1)*2+256;uint32_t *q=realloc(*o,c*4);if(!q){p->bad=true;return;}*o=q;*co=c;}
    (*o)[(*on)++]=(n+1)<<16|op;if(n)memcpy(*o+*on,a,n*4);*on+=n;
}
#define P155_PUT(op,...) do{const uint32_t a_[]={__VA_ARGS__};p155_add(p,&p->o,&p->on,&p->co,op,sizeof a_/4,a_);}while(0)
#define P155_MAKE(op,...) do{const uint32_t a_[]={__VA_ARGS__};p155_add(p,&p->made,&p->nmade,&p->cmade,op,sizeof a_/4,a_);}while(0)
/* ---- the graph: every value once; an operand always has a lower number than what uses it ---- */
static bool p155_is_dear(const struct p155 *p,const struct p155_node *k);
static uint32_t p155_put_node(struct p155 *p,unsigned op,uint32_t ty,unsigned n,const uint32_t *a,unsigned m,const uint32_t *lit){
    if(p->bad||n>250||m>250){p->bad=true;return 0;}
    uint32_t h=op*0x9e3779b1u^ty*0x85ebca6bu^n;for(unsigned i=0;i<n;i++)h=(h^a[i])*0x01000193u+(h>>15);
    for(unsigned i=0;i<m;i++)h=(h^lit[i]^0x5bd1e995u)*0x01000193u+(h>>13);
    h&=p->mask;
    for(uint32_t k=p->hash[h];k;k=p->g[k-1].next){
        const struct p155_node *x=&p->g[k-1];
        if(x->op==op&&x->ty==ty&&x->n==n&&x->m==m&&(!n||!memcmp(p->args+x->at,a,n*4u))&&(!m||!memcmp(p->args+x->at+n,lit,m*4u)))return k-1;
    }
    if(p->ng==P155_NODES){p->bad=true;return 0;}
    if(p->ng==p->cg){const uint32_t c=p->cg*2;struct p155_node *q=realloc(p->g,c*sizeof *q);if(!q){p->bad=true;return 0;}p->g=q;p->cg=c;}
    if(p->na+n+m>p->ca){const uint32_t c=(p->na+n+m)*2;uint32_t *q=realloc(p->args,c*4u);if(!q){p->bad=true;return 0;}p->args=q;p->ca=c;}
    if(n)memcpy(p->args+p->na,a,n*4u);
    if(m)memcpy(p->args+p->na+n,lit,m*4u);
    struct p155_node *x=&p->g[p->ng];*x=(struct p155_node){ty,p->na,(uint16_t)op,(uint8_t)n,(uint8_t)m,p->hash[h],false,false};p->na+=n+m;p->hash[h]=++p->ng;
    x->dear=x->hot=p155_is_dear(p,x);for(unsigned i=0;i<n;i++)x->hot|=p->g[a[i]].hot;
    return p->ng-1;
}
static inline uint32_t p155_arg(const struct p155 *p,uint32_t n,unsigned i){return p->args[p->g[n].at+i];}
static inline uint32_t p155_lit(const struct p155 *p,uint32_t n,unsigned i){return p->args[p->g[n].at+p->g[n].n+i];}
static uint32_t p155_of_id(struct p155 *p,uint32_t id){
    if(!id||id>=p->next){p->bad=true;return 0;}
    uint32_t ty=0;if(id<p->bound){const uint32_t o=p155_op(p,id);if(!o){p->bad=true;return 0;}ty=p155_w(p,id,1);}
    return p155_put_node(p,P155_ID,ty,0,NULL,1,&id);
}
static uint32_t p155_find(struct p155 *p,unsigned op,uint32_t ty,uint32_t v,bool with){         /* a constant or an undefined value of the module, or one more */
    for(size_t i=5;i<p->code;i+=p->w[i]>>16)if((p->w[i]&65535u)==op&&p->w[i+1]==ty&&(!with||((p->w[i]>>16)==4&&p->w[i+3]==v)))return p->w[i+2];
    for(size_t i=0;i<p->nmade;i+=p->made[i]>>16)if((p->made[i]&65535u)==op&&p->made[i+1]==ty&&(!with||p->made[i+3]==v))return p->made[i+2];
    const uint32_t id=p->next++;if(with)P155_MAKE(op,ty,id,v);else P155_MAKE(op,ty,id);
    return id;
}
static uint32_t p155_made_id(struct p155 *p,uint32_t id,uint32_t ty){return p155_put_node(p,P155_ID,ty,0,NULL,1,&id);}
static uint32_t p155_num(struct p155 *p,uint32_t ty,uint32_t v){return p155_made_id(p,p155_find(p,43,ty,v,true),ty);}
static uint32_t p155_truth(struct p155 *p,bool v){return p155_made_id(p,p155_find(p,v?41:42,p->bool_t,0,false),p->bool_t);}
static uint32_t p155_undef(struct p155 *p,uint32_t ty){return p155_made_id(p,p155_find(p,1,ty,0,false),ty);}
/* A number of 32 bits (0) or a truth (1, 2: false, true) the module knows; -1: not. */
static int p155_known(const struct p155 *p,uint32_t n,uint32_t *v){
    if(p->g[n].op!=P155_ID)return -1;
    const uint32_t id=p155_lit(p,n,0);const uint32_t *q=NULL;
    if(id<p->bound)q=p->w+p->def[id];
    else for(size_t i=0;i<p->nmade;i+=p->made[i]>>16)if(p->made[i+2]==id&&(p->made[i]&65535u)!=23&&(p->made[i]&65535u)!=32){q=p->made+i;break;}
    if(!q)return -1;
    switch(*q&65535u){
    case 41:return 2;case 42:return 1;
    case 46:{const uint32_t t=p155_op(p,q[1]);if((t==21||t==22)&&p155_w(p,q[1],2)==32){*v=0;return 0;}return -1;}
    case 43:if((*q>>16)==4&&p155_w(p,q[1],2)==32){*v=q[3];return 0;}return -1;
    default:return -1;}
}
static uint32_t p155_node(struct p155 *p,unsigned op,uint32_t ty,unsigned n,const uint32_t *a,unsigned m,const uint32_t *lit){
    if(p->bad)return 0;
    uint32_t v,u;
    if(op==124&&n==1){                                                                   /* the same bits under another name */
        uint32_t x=a[0];if(p->g[x].op==124)x=p155_arg(p,x,0);
        if(p->g[x].ty==ty)return x;
        const uint32_t t=p155_op(p,ty);
        if((t==21||t==22)&&p155_w(p,ty,2)==32&&p155_known(p,x,&v)==0)return p155_num(p,ty,v);
        return p155_put_node(p,124,ty,1,&x,0,NULL);
    }
    if(op==168&&n==1){
        const int k=p155_known(p,a[0],&v);if(k>0)return p155_truth(p,k==1);
        if(p->g[a[0]].op==168)return p155_arg(p,a[0],0);
    }
    if(op==169&&n==3){
        if(a[1]==a[2])return a[1];
        const int k=p155_known(p,a[0],&v);if(k>0)return a[k==2?1:2];
        if(p->g[a[0]].op==168){const uint32_t b[3]={p155_arg(p,a[0],0),a[2],a[1]};return p155_node(p,169,ty,3,b,0,NULL);}
        if(ty==p->bool_t){const int x=p155_known(p,a[1],&v),y=p155_known(p,a[2],&u);
            if(x==2&&y==1)return a[0];
            if(x==1&&y==2)return p155_node(p,168,ty,1,a,0,NULL);}
    }
    if((op==170||op==171)&&n==2){                                                        /* a choice between known numbers against a known number */
        const bool sw=p155_known(p,a[0],&v)==0;const uint32_t x=a[sw?1:0],y=a[sw?0:1];
        if(p155_known(p,y,&v)==0){
            if(p155_known(p,x,&u)==0)return p155_truth(p,(u==v)==(op==170));
            if(p->g[x].op==169&&(p155_known(p,p155_arg(p,x,1),&u)==0||p155_known(p,p155_arg(p,x,2),&u)==0)){
                const uint32_t c=p155_arg(p,x,0),f=p155_arg(p,x,2),t2[2]={p155_arg(p,x,1),y},f2[2]={f,y};
                const uint32_t b1=p155_node(p,op,ty,2,t2,0,NULL),b2=p155_node(p,op,ty,2,f2,0,NULL),b[3]={c,b1,b2};return p155_node(p,169,ty,3,b,0,NULL);}
        }
    }
    return p155_put_node(p,op,ty,n,a,m,lit);
}
/* What a value depends on alone: an operation on numbers, all of whose operands are ids. */
static bool p155_plain(uint32_t o){
    return (o>=109&&o<=115)||o==77||o==80||o==83||o==86||o==100||(o>=103&&o<=107)||o==124||(o>=126&&o<=152)||(o>=154&&o<=157)||(o>=164&&o<=191)||(o>=194&&o<=205);
}
/* 1 pixel offset and the like: how many ids stand before the word that says which image operands follow; 0: not one of these. */
static unsigned p155_image(uint32_t o){return o==87||o==88||o==95||o==98?2:o==89||o==90||o==96||o==97?3:0;}
static bool p155_handle(const struct p155 *p,uint32_t ty){const uint32_t o=p155_op(p,ty);return o>=25&&o<=27;}
static bool p155_buffer(const struct p155 *p,uint32_t id){                                  /* a storage buffer in the old spelling: Uniform, its block a BufferBlock */
    const uint32_t t=p155_w(p,p155_w(p,id,1),3);
    for(size_t i=5;i<p->types;i+=p->w[i]>>16)if((p->w[i]&65535u)==71&&p->w[i+1]==t&&p->w[i+2]==3)return true;
    return false;
}
static uint32_t p155_part(const struct p155 *p,uint32_t ty,const uint32_t *ix,unsigned n){       /* the type of a part; 0: not known */
    for(unsigned i=0;i<n;i++){const uint32_t o=p155_op(p,ty);
        if(o==30){if(ix[i]+2>=p155_c(p,ty))return 0;ty=p155_w(p,ty,2+ix[i]);}
        else if(o==23||o==24||o==28)ty=p155_w(p,ty,2);else return 0;}
    return ty;
}
/* Reads that stay under their condition: memory at a place worked out, and textures. */
static bool p155_is_dear(const struct p155 *p,const struct p155_node *k){
    if(p155_image(k->op))return true;
    if(k->op!=61)return false;
    const struct p155_node *q=&p->g[p->args[k->at]];if(q->op!=65&&q->op!=66)return false;
    const uint32_t v=p->args[q->at];if(p->g[v].op!=P155_ID)return true;
    const uint32_t id=p155_lit(p,v,0),sc=id<p->bound&&p155_op(p,id)==59?p155_w(p,id,3):0;if(sc==1)return false;
    if(sc!=2||p155_buffer(p,id))return true;
    uint32_t x;for(unsigned i=1;i<q->n;i++)if(p155_known(p,p->args[q->at+i],&x)!=0)return true;
    return false;
}
/* ---- reading the module ---- */
static bool p155_open(struct p155 *p){
    const uint32_t *w=p->w;const size_t n=p->n;uint32_t entry=0;size_t fn=0;bool ssbo=false;unsigned ifs=0;
    for(size_t i=5;i<n;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,o=w[i]&65535u;if(!c||c>n-i)return false;
        if(o==15){if(c<4||w[i+1]!=0||entry)return false;entry=w[i+2];}
        const bool ty=(o>=19&&o<=33)||o==248;uint32_t id=0;
        if(ty){if(c<2)return false;id=w[i+1];}
        else if(o==1||o==11||o==12||(o>=41&&o<=52&&o!=47)||o==54||o==55||o==57||o==59||o==61||o==65||o==66||o==68||p155_plain(o)||p155_image(o)||o==79||o==81||o==82||(o>=224&&o<=242&&o!=228&&o!=224&&o!=225)||o==245||o==70){
            if(o==11)id=w[i+1];else{if(c<3)return false;id=w[i+2];}}
        if(id){if(id>=p->bound||p->def[id])return false;p->def[id]=(uint32_t)i;}
        if(!p->types&&(ty||(o>=41&&o<=52)||o==59||o==1))p->types=i;
        if(o==54){if(!p->code)p->code=i;fn=i;if(c<5)return false;}
        if(o==56&&fn&&w[fn+2]==entry){p->main_at=fn;p->main_end=i+1;}
        if(o==250)ifs++;
        if(o==11&&!memcmp(w+i+2,"GLSL.std.450",12))p->glsl=w[i+1];
        /* the operands looked at are there */
        if((o==22&&c<3)||(o==21&&c<4)||((o==23||o==24||o==28)&&c<4)||(o==32&&c<4)||(o==59&&c<4)||(o==43&&c<4)||(o==61&&c!=4)||((o==65||o==66)&&c<4)||(o==62&&c!=3)||(o==250&&c<4)||
           (o==249&&c<2)||(o==247&&c<2)||(o==12&&c<5)||(o==57&&c<4)||(o==81&&c<5)||((o==79||o==82)&&c<6)||(p155_image(o)&&c<3+p155_image(o)))return false;
        if(o==20)p->bool_t=w[i+1];
        if(o==21&&w[i+2]==32){if(w[i+3])p->int_t=w[i+1];else p->uint_t=w[i+1];}
        if(o==59&&(w[i+3]==12))ssbo=true;
        if(o==71&&c==3&&w[i+2]==3)ssbo=true;                                             /* BufferBlock */
    }
    if(!entry||!p->main_at||!p->types||!p->bool_t||!p->int_t||!p->uint_t||p->types>p->code||!ssbo)return false;
    p->ifs=ifs;return ifs>=P155_FEW;
}
/* A function that only works something out: no stores but to its own variables, nothing called. */
static bool p155_pure(const struct p155 *p,uint32_t id){
    if(p155_op(p,id)!=54)return false;
    const uint32_t *w=p->w;
    for(size_t i=p->def[id];i<p->n;i+=w[i]>>16){
        const uint32_t o=w[i]&65535u;if(o==56)return true;
        if(o==62){uint32_t q=w[i+1];for(int k=0;k<8&&(p155_op(p,q)==65||p155_op(p,q)==66);k++)q=p155_w(p,q,3);if(p155_op(p,q)!=59||p155_w(p,q,3)!=7)return false;}
        else if(!(o==54||o==55||o==59||o==61||o==65||o==66||o==12||p155_plain(o)||p155_image(o)||o==79||o==81||o==82||o==245||(o>=246&&o<=251)||o==253||o==254||o==8||o==317||o==1))return false;
        if(o==55&&p155_op(p,w[i+1])==32)return false;
    }
    return false;
}
static int p155_cell(struct p155 *p,uint32_t root,uint32_t member){                          /* the cell of a variable, or of a member of a block */
    const uint32_t k=p->cell_of[root];if(!k)return -1;
    const struct p155_cell *c=&p->c[k-1];if(c->member==P155_NONE)return (int)k-1;
    for(unsigned i=k-1;i<p->nc&&p->c[i].root==root;i++)if(p->c[i].member==member)return (int)i;
    return -1;
}
static bool p155_cells(struct p155 *p,uint32_t id,bool out){
    const uint32_t pt=p155_w(p,id,1);if(p155_op(p,pt)!=32)return false;
    const uint32_t t=p155_w(p,pt,3),o=p155_op(p,t);p->cell_of[id]=p->nc+1;
    if(o==30){for(uint32_t m=2;m<p155_c(p,t);m++){if(p->nc==P155_CELLS)return false;p->c[p->nc++]=(struct p155_cell){id,m-2,p155_w(p,t,m),out};}return true;}
    if(p->nc==P155_CELLS)return false;
    p->c[p->nc++]=(struct p155_cell){id,P155_NONE,t,out};return true;
}
static uint32_t p155_val(struct p155 *p,uint32_t id){
    if(id>=p->bound){p->bad=true;return 0;}
    if(p->val[id])return p->val[id]-1;
    const uint32_t o=p155_op(p,id);
    if(!((o>=41&&o<=52)||o==1||(o==59&&p->def[id]<p->code))){p->bad=true;return 0;}         /* only what the module makes before its functions */
    const uint32_t n=p155_of_id(p,id);p->val[id]=n+1;return n;
}
/* Everything from block b on, up to block stop; st: what the cells hold (P155_NONE: nothing yet). */
static bool p155_run(struct p155 *p,uint32_t b,uint32_t stop,uint32_t *st,int deep){
    const uint32_t *w=p->w;uint32_t a[256];if(deep>P155_DEEP*4)return false;
    unsigned guard=0;
    while(b!=stop){
        if(p155_op(p,b)!=248||p->def[b]<p->main_at||p->def[b]>=p->main_end||++guard>4096)return false;
        uint32_t merge=0,nxt=0;bool over=false;
        for(size_t i=p->def[b]+2;!over;i+=w[i]>>16){
            const uint32_t c=w[i]>>16,o=w[i]&65535u;if(p->bad||i>=p->main_end)return false;
            if(o==8||o==317||o==0)continue;
            if(o==59){if(w[i+3]!=7||!p155_cells(p,w[i+2],false))return false;for(unsigned k=p->cell_of[w[i+2]]-1;k<p->nc;k++)st[k]=P155_NONE;
                if(c>4){if(p->c[p->nc-1].member!=P155_NONE)return false;st[p->nc-1]=p155_val(p,w[i+4]);}
                continue;}
            if(o==65||o==66){
                const uint32_t root=w[i+3];if(root>=p->bound)return false;
                if(p->path[root])return false;                                           /* a chain on a chain into a variable */
                if(p->cell_of[root]){
                    uint32_t v;for(uint32_t k=4;k<c;k++)if(p155_known(p,p155_val(p,w[i+k]),&v)!=0)return false;
                    if(p->bad||p155_known(p,p155_val(p,w[i+4]),&v)!=0)return false;
                    const int k=p155_cell(p,root,v);if(k<0)return false;
                    p->path[w[i+2]]=(uint32_t)k+1;continue;}
                if(c-3>250)return false;
                for(uint32_t k=3;k<c;k++)a[k-3]=p155_val(p,w[i+k]);
                p->val[w[i+2]]=p155_node(p,o,w[i+1],c-3,a,0,NULL)+1;continue;}
            if(o==61||o==62){                                                            /* a variable, a part of it, or memory */
                const uint32_t q=w[i+(o==61?3:1)];if(q>=p->bound)return false;
                if(p->cell_of[q]||p->path[q]){
                    const bool chain=!p->cell_of[q];const int k=chain?(int)p->path[q]-1:p155_cell(p,q,P155_NONE);if(k<0||(!chain&&p->c[k].member!=P155_NONE))return false;
                    uint32_t ix[8];unsigned nx=0;
                    if(chain){const uint32_t from=p->c[k].member!=P155_NONE?5:4,cc=p155_c(p,q);if(cc-from>8)return false;
                        for(uint32_t j=from;j<cc;j++)if(p155_known(p,p155_val(p,p155_w(p,q,j)),&ix[nx++])!=0)return false;}
                    const uint32_t part=p155_part(p,p->c[k].type,ix,nx);if(!part)return false;
                    if(st[k]==P155_NONE&&(o==61||nx))st[k]=p155_undef(p,p->c[k].type);
                    if(o==61){if(part!=w[i+1])return false;p->val[w[i+2]]=(nx?p155_node(p,81,part,1,&st[k],nx,ix):st[k])+1;}
                    else{const uint32_t v=p155_val(p,w[i+2]);if(p->bad||p->g[v].ty!=part)return false;
                        if(nx){const uint32_t two[2]={v,st[k]};st[k]=p155_node(p,82,p->c[k].type,2,two,nx,ix);}else st[k]=v;}
                    continue;}
                if(o==62)return false;                                                   /* writes memory */
                a[0]=p155_val(p,q);p->val[w[i+2]]=p155_node(p,61,w[i+1],1,a,0,NULL)+1;continue;}
            if(o==57){if(!p155_pure(p,w[i+3])||c-4>250)return false;for(uint32_t k=4;k<c;k++)a[k-4]=p155_val(p,w[i+k]);
                p->val[w[i+2]]=p155_node(p,57,w[i+1],c-4,a,1,&w[i+3])+1;continue;}
            if(o==12){if(w[i+3]!=p->glsl||c-5>250||w[i+4]==35||w[i+4]==51||(w[i+4]>=76&&w[i+4]<=78)||w[i+4]>81)return false;for(uint32_t k=5;k<c;k++)a[k-5]=p155_val(p,w[i+k]);
                p->val[w[i+2]]=p155_node(p,12,w[i+1],c-5,a,2,&w[i+3])+1;continue;}
            if(p155_image(o)){const unsigned f=p155_image(o);unsigned k=0;if(c>40)return false;for(;k<f;k++)a[k]=p155_val(p,w[i+3+k]);
                const bool more=c>3+f;for(uint32_t j=4+f;j<c;j++)a[k++]=p155_val(p,w[i+j]);
                p->val[w[i+2]]=p155_node(p,o,w[i+1],k,a,more?1:0,more?&w[i+3+f]:NULL)+1;continue;}
            if(o==79||o==82){if(c-5>250)return false;a[0]=p155_val(p,w[i+3]);a[1]=p155_val(p,w[i+4]);p->val[w[i+2]]=p155_node(p,o,w[i+1],2,a,c-5,&w[i+5])+1;continue;}
            if(o==81){a[0]=p155_val(p,w[i+3]);p->val[w[i+2]]=p155_node(p,81,w[i+1],1,a,c-4,&w[i+4])+1;continue;}
            if(o==83){if(c!=4)return false;p->val[w[i+2]]=p155_val(p,w[i+3])+1;continue;}
            if(p155_plain(o)){if(c-3>250)return false;for(uint32_t k=3;k<c;k++)a[k-3]=p155_val(p,w[i+k]);p->val[w[i+2]]=p155_node(p,o,w[i+1],c-3,a,0,NULL)+1;continue;}
            if(o==247){merge=w[i+1];continue;}
            if(o==249){nxt=w[i+1];over=true;continue;}
            if(o==253){if(stop!=P155_NONE)return false;return !p->bad;}
            if(o==250){
                const uint32_t cond=p155_val(p,w[i+1]);if(!merge||p->bad)return false;
                uint32_t *s=malloc(2*sizeof(uint32_t)*P155_CELLS);if(!s)return false;
                const unsigned had=p->nc;memcpy(s,st,sizeof(uint32_t)*P155_CELLS);memcpy(s+P155_CELLS,st,sizeof(uint32_t)*P155_CELLS);
                bool ok=(w[i+2]==merge||p155_run(p,w[i+2],merge,s,deep+1))&&(w[i+3]==merge||p155_run(p,w[i+3],merge,s+P155_CELLS,deep+1))&&p->nc==had;
                for(unsigned k=0;ok&&k<had;k++){uint32_t x=s[k],y=s[P155_CELLS+k];
                    /* written on one side alone: nothing to choose from, but what is read there is read under that condition */
                    if(x==P155_NONE&&y!=P155_NONE&&p->g[y].hot)x=p155_undef(p,p->c[k].type);
                    if(y==P155_NONE&&x!=P155_NONE&&p->g[x].hot)y=p155_undef(p,p->c[k].type);
                    if(x==P155_NONE||y==P155_NONE||x==y)st[k]=x==P155_NONE?y:x;
                    else{const uint32_t three[3]={cond,x,y};st[k]=p155_node(p,169,p->c[k].type,3,three,0,NULL);}}
                free(s);if(!ok)return false;
                nxt=merge;over=true;continue;}
            return false;
        }
        b=nxt;
    }
    return !p->bad;
}
/* ---- which conditions are one ---- */
/* What is known of a value: of a number the bits in m, which are v; of a truth t, 1 no, 2 yes; of two halves unpacked both numbers, each known or not. */
struct p155_bits { uint32_t m,v,m2,v2;uint8_t t; };
static bool p155_half(uint32_t f,uint32_t *h){                                              /* a float a half holds exactly: zero and what is neither too small nor too big */
    const uint32_t s=f>>16&0x8000u,e=f>>23&255u,x=f&0x7fffffu;
    if(!(f<<1)){*h=s;return true;}
    if(e<113||e>142||(x&0x1fffu))return false;
    *h=s|(e-112)<<10|x>>13;return true;
}
static bool p155_float(uint32_t h,uint32_t *f){
    const uint32_t s=(h&0x8000u)<<16,e=h>>10&31u,x=h&1023u;
    if(!(h&0x7fffu)){*f=s;return true;}
    if(!e||e==31)return false;
    *f=s|(e+112)<<23|x<<13;return true;
}
static void p155_bits_of(const struct p155 *p,const uint8_t *live,uint32_t c,bool holds,struct p155_bits *b){
    for(uint32_t n=0;n<p->ng;n++){
        struct p155_bits r={0};const struct p155_node *k=&p->g[n];const uint32_t *a=p->args+k->at;
        if(!live[n]){b[n]=r;continue;}
        if(n==c){r.t=holds?2:1;b[n]=r;continue;}
        const uint32_t to=p155_op(p,k->ty);const bool number=(to==21||to==22)&&p155_w(p,k->ty,2)==32;
#define A b[a[0]]
#define B b[a[1]]
#define P155_ALL(x) ((x).m==0xffffffffu)
        switch(k->op){
        case P155_ID:{uint32_t v;const int q=p155_known(p,n,&v);if(q>0)r.t=(uint8_t)q;else if(!q){r.m=0xffffffffu;r.v=v;}break;}
        case 169:{const struct p155_bits x=b[a[1]],y=b[a[2]];if(A.t){r=A.t==2?x:y;break;}
            if(x.t&&x.t==y.t)r.t=x.t;
            r.m=x.m&y.m&~(x.v^y.v);r.v=x.v&r.m;break;}
        case 124:if(number){const uint32_t f=p155_op(p,p->g[a[0]].ty);if(f==21||f==22){r.m=A.m;r.v=A.v;}}break;
        case 168:r.t=A.t?3-A.t:0;break;
        case 167:r.t=A.t==1||B.t==1?1:A.t==2&&B.t==2?2:0;break;
        case 166:r.t=A.t==2||B.t==2?2:A.t==1&&B.t==1?1:0;break;
        case 199:if(number){const uint32_t one=A.v&A.m&B.v&B.m;r.m=(A.m&~A.v)|(B.m&~B.v)|one;r.v=one;}break;
        case 197:if(number){const uint32_t one=(A.v&A.m)|(B.v&B.m);r.m=((A.m&~A.v)&(B.m&~B.v))|one;r.v=one;}break;
        case 196:if(number&&P155_ALL(B)&&B.v<32){r.m=A.m<<B.v|((1u<<B.v)-1);r.v=(A.v&A.m)<<B.v;}break;
        case 194:if(number&&P155_ALL(B)&&B.v<32){r.m=A.m>>B.v|~(0xffffffffu>>B.v);r.v=(A.v&A.m)>>B.v;}break;
        case 128:case 130:if(number){const uint32_t low=A.m&B.m;const uint32_t lm=~low?((~low&(low+1))-1):0xffffffffu;r.m=lm;r.v=(k->op==128?A.v+B.v:A.v-B.v)&lm;}break;   /* the bits below the first unknown one */
        case 170:case 171:{const uint32_t t=p->g[a[0]].ty;if(p155_op(p,t)!=21||p155_w(p,t,2)!=32)break;
            if((A.v^B.v)&A.m&B.m)r.t=k->op==171?2:1;else if(P155_ALL(A)&&P155_ALL(B))r.t=k->op==170?2:1;
            break;}
        case 12:{const uint32_t f=a[k->n+1];uint32_t x;
            if(f==58){if(A.m==0xffffffffu&&p155_half(A.v,&x)){r.m|=0xffffu;r.v|=x;}
                if(A.m2==0xffffffffu&&p155_half(A.v2,&x)){r.m|=0xffff0000u;r.v|=x<<16;}}
            if(f==62){if((A.m&0xffffu)==0xffffu&&p155_float(A.v&0xffffu,&x)){r.m=0xffffffffu;r.v=x;}
                if(A.m>>16==0xffffu&&p155_float(A.v>>16,&x)){r.m2=0xffffffffu;r.v2=x;}}
            break;}
        case 80:if(k->n==2&&to==23&&p155_w(p,k->ty,3)==2&&p155_op(p,p155_w(p,k->ty,2))==22&&p155_w(p,p155_w(p,k->ty,2),2)==32){       /* two numbers side by side */
            if(P155_ALL(A)){r.m=A.m;r.v=A.v;}
            if(P155_ALL(B)){r.m2=B.m;r.v2=B.v;}}
            break;
        case 81:{const uint32_t t=p->g[a[0]].ty;const uint32_t o=p->g[a[0]].op;
            if(k->m==1&&number&&p155_op(p,t)==23&&p155_w(p,t,3)==2&&(o==80||(o==12&&p155_lit(p,a[0],1)==62))){if(!a[1]){r.m=A.m;r.v=A.v;}else{r.m=A.m2;r.v=A.v2;}}
            break;}
        case 180:case 181:case 182:case 183:if(P155_ALL(A)&&P155_ALL(B)&&p155_op(p,p->g[a[0]].ty)==22){       /* == and != of two known floats */
            const bool nan=(A.v<<1)>0xff000000u||(B.v<<1)>0xff000000u,same=A.v==B.v||!((A.v|B.v)<<1);if(nan)break;
            r.t=(same==(k->op<=181))?2:1;}
            break;
        default:break;
        }
#undef A
#undef B
#undef P155_ALL
        r.v&=r.m;r.v2&=r.m2;b[n]=r;
    }
}
static void p155_live(const struct p155 *p,uint8_t *live){                                   /* what the end needs */
    memset(live,0,p->ng);for(unsigned k=0;k<p->nc;k++)if(p->c[k].out&&p->end[k]!=P155_NONE)live[p->end[k]]=1;
    for(uint32_t n=p->ng;n--;)if(live[n])for(unsigned i=0;i<p->g[n].n;i++)live[p155_arg(p,n,i)]=1;
}
static unsigned p155_conditions(const struct p155 *p,const uint8_t *live,uint32_t *c,uint32_t *how,unsigned max){       /* by how many choices they make, the most first */
    unsigned nc=0;
    for(uint32_t n=0;n<p->ng;n++)if(live[n]&&p->g[n].op==169){const uint32_t x=p155_arg(p,n,0);unsigned i=0;for(;i<nc&&c[i]!=x;i++){}
        if(i==nc){if(nc==max)continue;c[nc]=x;how[nc++]=0;}
        how[i]++;}
    for(unsigned i=1;i<nc;i++)for(unsigned j=i;j&&how[j]>how[j-1];j--){uint32_t t=how[j];how[j]=how[j-1];how[j-1]=t;t=c[j];c[j]=c[j-1];c[j-1]=t;}
    return nc;
}
/* The first ng nodes of the graph again with rep[n] - 1 in place of node n where it is not 0. */
static void p155_again(struct p155 *p,uint32_t ng,const uint8_t *live,const uint32_t *rep,uint32_t *now){
    uint32_t a[256];
    for(uint32_t n=0;n<ng&&!p->bad;n++){
        now[n]=n;if(!live[n])continue;
        if(rep[n]){const uint32_t r=rep[n]-1;now[n]=r<n?now[r]:r;continue;}
        const struct p155_node k=p->g[n];bool same=true;for(unsigned i=0;i<k.n;i++){a[i]=now[p->args[k.at+i]];same&=a[i]==p->args[k.at+i];}
        if(!same){uint32_t lit[256];memcpy(lit,p->args+k.at+k.n,k.m*4u);now[n]=p155_node(p,k.op,k.ty,k.n,a,k.m,lit);}
    }
    for(unsigned k=0;k<p->nc;k++)if(p->end[k]!=P155_NONE&&p->end[k]<ng)p->end[k]=now[p->end[k]];
}
static bool p155_unify(struct p155 *p){
    enum { MAX=512,TRY=12 };bool ok=false;
    uint32_t *c=malloc(2*MAX*sizeof *c);uint8_t *live=NULL;struct p155_bits *x=NULL,*y=NULL;uint32_t *rep=NULL;
    if(!c)return false;
    for(int round=0;round<8;round++){
        const uint32_t ng=p->ng;free(live);free(x);free(y);free(rep);live=malloc(ng);x=malloc(ng*sizeof *x);y=malloc(ng*sizeof *y);rep=calloc(2*(size_t)ng,4);if(!live||!x||!y||!rep)goto out;
        p155_live(p,live);const unsigned nc=p155_conditions(p,live,c,c+MAX,MAX);bool any=false;
        for(unsigned i=0;i<nc&&i<TRY&&!any;i++){
            if(p->g[c[i]].op==P155_ID)continue;
            p155_bits_of(p,live,c[i],true,x);p155_bits_of(p,live,c[i],false,y);
            for(unsigned j=0;j<nc;j++){const uint32_t d=c[j];if(d==c[i]||p->g[d].op==P155_ID||!x[d].t||!y[d].t)continue;
                /* (d may stand in front of c: what it becomes is of c alone, and nothing of c is of d, or the bits would not have told) */
                if(x[d].t==y[d].t)rep[d]=p155_truth(p,x[d].t==2)+1;else if(d>c[i])rep[d]=(x[d].t==2?c[i]:p155_node(p,168,p->bool_t,1,&c[i],0,NULL))+1;else continue;
                any=true;}
        }
        if(p->bad)goto out;
        if(!any){ok=true;goto out;}
        p155_again(p,ng,live,rep,rep+ng);if(p->bad)goto out;
    }
    ok=true;
out:
    free(c);free(live);free(x);free(y);free(rep);return ok;
}
/* ---- one if each ---- */
static bool p155_is_big(const struct p155 *p,uint32_t n){
    if(p->g[n].op!=169)return false;
    for(unsigned i=0;i<p->nbig;i++)if(p->big[i]==p155_arg(p,n,0))return true;
    return false;
}
static bool p155_simple(const struct p155 *p,uint32_t ty){const uint32_t o=p155_op(p,ty);return o==20||o==21||o==22;}
/* The conditions that some read stands under (and those that choose between more than single numbers), the one with the most first. */
static bool p155_weigh(struct p155 *p){
    enum { MAX=512 };uint32_t *c=malloc(2*MAX*sizeof *c);uint8_t *live=malloc(p->ng),*s=malloc(p->ng);p->nbig=0;bool ok=false;
    if(c&&live&&s){
        p155_live(p,live);const unsigned nc=p155_conditions(p,live,c,c+MAX,MAX);unsigned dear=0,had[P155_BIG];ok=nc<MAX;
        for(uint32_t n=0;n<p->ng;n++)if(live[n]&&p->g[n].dear)dear++;
        for(unsigned i=0;i<nc&&ok;i++){
            if(p->g[c[i]].ty!=p->bool_t)continue;                                          /* (a choice number by number was never an if) */
            memset(s,0,p->ng);for(unsigned k=0;k<p->nc;k++)if(p->c[k].out&&p->end[k]!=P155_NONE)s[p->end[k]]=1;
            unsigned left=0;bool wide=false;
            for(uint32_t n=p->ng;n--;)if(s[n]){const bool of=p->g[n].op==169&&p155_arg(p,n,0)==c[i];if(of&&!p155_simple(p,p->g[n].ty))wide=true;
                if(p->g[n].dear)left++;
                if(of)s[c[i]]=1;else for(unsigned j=0;j<p->g[n].n;j++)s[p155_arg(p,n,j)]=1;}
            const unsigned under=dear-left;if(!under&&!wide)continue;
            if(p->nbig==P155_BIG){ok=false;break;}
            unsigned at=p->nbig++;while(at&&had[at-1]<under){had[at]=had[at-1];p->big[at]=p->big[at-1];at--;}
            had[at]=under;p->big[at]=c[i];
        }
        /* a read under this condition or that one is under neither alone: both, until no read is left that is not needed in any case */
        for(bool more=ok;more;){
            more=false;uint8_t *any=calloc(2,p->ng),*up=any+p->ng;if(!any){ok=false;break;}
            for(int pass=0;pass<2;pass++){uint8_t *t=pass?s:any;
                memset(t,0,p->ng);for(unsigned k=0;k<p->nc;k++)if(p->c[k].out&&p->end[k]!=P155_NONE)t[p->end[k]]=1;
                for(uint32_t n=p->ng;n--;)if(t[n]){if(pass?p155_is_big(p,n):p->g[n].op==169&&p->g[p155_arg(p,n,0)].ty==p->bool_t)t[p155_arg(p,n,0)]=1;
                    else for(unsigned j=0;j<p->g[n].n;j++)t[p155_arg(p,n,j)]=1;}}
            for(uint32_t n=0;n<p->ng&&!more;n++)if(s[n]){
                up[n]=p->g[n].dear&&!any[n];
                if(p155_is_big(p,n)){up[n]|=up[p155_arg(p,n,0)];continue;}
                for(unsigned j=0;j<p->g[n].n;j++)up[n]|=up[p155_arg(p,n,j)];
                if(up[n]&&p->g[n].op==169&&p->g[p155_arg(p,n,0)].ty==p->bool_t&&(up[p155_arg(p,n,1)]||up[p155_arg(p,n,2)])){
                    if(p->nbig==P155_BIG){ok=false;break;}
                    p->big[p->nbig++]=p155_arg(p,n,0);more=true;}}
            free(any);if(!ok)break;
        }
    }
    free(c);free(live);free(s);return ok;
}
/* In what is chosen when c holds nothing is chosen by c again: three graphs, of when it holds, when not, and either. */
static bool p155_special(struct p155 *p,uint32_t c){
    const uint32_t ng=p->ng;uint8_t *need=calloc(ng,1);uint32_t *now=malloc(3*(size_t)ng*4),a[256],lit[256];bool ok=false;if(!need||!now)goto out;
    for(unsigned k=0;k<p->nc;k++)if(p->c[k].out&&p->end[k]!=P155_NONE)need[p->end[k]]|=4;
    for(uint32_t n=ng;n--;){const uint8_t m=need[n];if(!m)continue;
        if(p->g[n].op==169&&p155_arg(p,n,0)==c){if(m&4)need[c]|=4;
            if(m&6)need[p155_arg(p,n,1)]|=2;
            if(m&5)need[p155_arg(p,n,2)]|=1;}
        else for(unsigned i=0;i<p->g[n].n;i++)need[p155_arg(p,n,i)]|=m;}
    for(uint32_t n=0;n<ng&&!p->bad;n++)for(unsigned m=3;m--;)if(need[n]>>m&1u){
        const struct p155_node k=p->g[n];uint32_t *z=&now[n*3u+m];
        if(k.op==P155_ID){*z=n;continue;}
        if(k.op==169&&p->args[k.at]==c){
            const uint32_t t=p->args[k.at+1],f=p->args[k.at+2];
            if(m==2){const uint32_t b[3]={now[c*3u+2],now[t*3u+1],now[f*3u]};*z=p155_node(p,169,k.ty,3,b,0,NULL);}else *z=m?now[t*3u+1]:now[f*3u];
            continue;}
        if(m<2&&need[n]>>2){*z=now[n*3u+2];continue;}                       /* there in any case */
        bool same=true;for(unsigned i=0;i<k.n;i++){a[i]=now[p->args[k.at+i]*3u+m];same&=a[i]==p->args[k.at+i];}
        if(same)*z=n;else{memcpy(lit,p->args+k.at+k.n,k.m*4u);*z=p155_node(p,k.op,k.ty,k.n,a,k.m,lit);}
    }
    if(p->bad)goto out;
    for(unsigned k=0;k<p->nc;k++)if(p->c[k].out&&p->end[k]!=P155_NONE)p->end[k]=now[p->end[k]*3u+2];
    ok=true;
out:
    free(need);free(now);return ok;
}
/* ---- writing it out ---- */
/* From the marked ones (1) down to all they need, stopping at what is there already; with `arms` through the choices of the conditions above, else only to their condition. */
static void p155_reach(const struct p155 *p,const uint32_t *have,uint8_t *s,bool arms){
    for(uint32_t n=p->ng;n--;)if(s[n]){
        if(have[n]||p->g[n].op==P155_ID){s[n]=0;continue;}
        if(!arms&&p155_is_big(p,n))s[p155_arg(p,n,0)]=1;else for(unsigned i=0;i<p->g[n].n;i++)s[p155_arg(p,n,i)]=1;}
}
static inline uint32_t p155_name(const struct p155 *p,const uint32_t *have,uint32_t n){return p->g[n].op==P155_ID?p155_lit(p,n,0):have[n];}
static void p155_emit(struct p155 *p,uint32_t *have,uint32_t n){
    const struct p155_node *k=&p->g[n];uint32_t a[512];unsigned m=0;a[m++]=k->ty;const uint32_t id=p->next++;a[m++]=id;const unsigned im=p155_image(k->op);
    if(k->op==57||k->op==12)for(unsigned i=0;i<k->m;i++)a[m++]=p155_lit(p,n,i);
    for(unsigned i=0;i<k->n;i++){
        if(im&&i==im)a[m++]=p155_lit(p,n,0);
        const uint32_t x=p155_name(p,have,p155_arg(p,n,i));if(!x)p->bad=true;
        a[m++]=x;}
    if(im&&k->n==im&&k->m)a[m++]=p155_lit(p,n,0);
    if(!im&&k->op!=57&&k->op!=12)for(unsigned i=0;i<k->m;i++)a[m++]=p155_lit(p,n,i);
    p155_add(p,&p->o,&p->on,&p->co,k->op,m,a);have[n]=id;if(p->g[n].dear)p->reads++;
}
/* Works out `roots` (their ids go to ids) in block *blk, which may end as another one. have: by node, the id of what is there already. */
static bool p155_region(struct p155 *p,const uint32_t *roots,unsigned nr,uint32_t *have,uint32_t *blk,uint32_t *ids,unsigned deep){
    const uint32_t ng=p->ng;if(deep>P155_DEEP)return false;
    uint8_t *all=calloc(5,ng),*t=all+ng,*f=t+ng,*s=f+ng,*wait=s+ng;uint32_t *list=NULL,*inner=NULL;bool ok=false;if(!all)return false;
    for(unsigned i=0;i<nr;i++)all[roots[i]]=1;
    p155_reach(p,have,all,false);
    for(;;){                                                                               /* what both sides of one condition need is needed in any case */
        bool more=false;
        for(unsigned b=0;b<p->nbig;b++){
            memset(t,0,ng);memset(f,0,ng);bool any=false;
            for(uint32_t n=0;n<ng;n++)if(all[n]&&p->g[n].op==169&&p155_arg(p,n,0)==p->big[b]){t[p155_arg(p,n,1)]=1;f[p155_arg(p,n,2)]=1;any=true;}
            if(!any)continue;
            p155_reach(p,have,t,false);p155_reach(p,have,f,false);
            for(uint32_t n=0;n<ng;n++)if(t[n]&&f[n]&&!all[n])all[n]=1,more=true;
        }
        if(!more)break;
        p155_reach(p,have,all,false);
    }
    list=malloc((size_t)ng*3*4);inner=malloc((size_t)ng*4);if(!list||!inner)goto out;
    for(;;){
        /* which choices wait for no other one of this place */
        unsigned pending=0;
        for(uint32_t n=0;n<ng;n++){wait[n]=0;if(have[n]||p->g[n].op==P155_ID)continue;
            for(unsigned i=0;i<p->g[n].n;i++){const uint32_t x=p155_arg(p,n,i);if(wait[x]||(all[x]&&!have[x]&&p155_is_big(p,x)))wait[n]=1;}
            if(all[n]&&p155_is_big(p,n))pending++;}
        if(!pending)break;
        uint32_t c=P155_NONE;                                                             /* the condition all of whose choices are ready, or the first that has one */
        for(unsigned b=0;b<p->nbig;b++){unsigned r=0,l=0;for(uint32_t n=0;n<ng;n++)if(all[n]&&!have[n]&&p->g[n].op==169&&p155_arg(p,n,0)==p->big[b]){if(wait[n])l++;else r++;}
            if(r&&(!l||c==P155_NONE)){c=p->big[b];if(!l)break;}}
        if(c==P155_NONE)goto out;
        unsigned k=0;for(uint32_t n=0;n<ng;n++)if(all[n]&&!have[n]&&!wait[n]&&p->g[n].op==169&&p155_arg(p,n,0)==c)list[k++]=n;
        uint32_t *lt=list+ng,*lf=lt+ng;                                                    /* (k values each: k is far below ng) */
        memset(s,0,ng);s[c]=1;for(unsigned i=0;i<k;i++){s[lt[i]=p155_arg(p,list[i],1)]=1;s[lf[i]=p155_arg(p,list[i],2)]=1;}
        p155_reach(p,have,s,true);
        /* what this place needs as well comes first, and all of it that that needs */
        for(uint32_t n=ng;n--;){if(s[n]&&!(all[n]&&!wait[n]&&!p155_is_big(p,n)&&!p155_handle(p,p->g[n].ty))&&n!=c)s[n]=0;}
        p155_reach(p,have,s,true);
        for(uint32_t n=0;n<ng;n++)if(s[n]){if(p155_is_big(p,n))goto out;p155_emit(p,have,n);}
        const uint32_t cond=p155_name(p,have,c),L1=p->next++,L2=p->next++,L3=p->next++;if(!cond)goto out;
        uint32_t *got=malloc((size_t)k*2*4+4);if(!got)goto out;
        P155_PUT(247,L3,0);P155_PUT(250,cond,L1,L2);p->ifs++;
        uint32_t ends[2]={L1,L2};bool fine=true;
        for(int side=0;side<2&&fine;side++){
            memcpy(inner,have,(size_t)ng*4);for(uint32_t n=0;n<ng;n++)if(inner[n]&&p155_handle(p,p->g[n].ty))inner[n]=0;
            P155_PUT(248,ends[side]);fine=p155_region(p,side?lf:lt,k,inner,&ends[side],got+side*k,deep+1);P155_PUT(249,L3);}
        P155_PUT(248,L3);*blk=L3;
        for(uint32_t n=0;n<ng;n++)if(have[n]&&p155_handle(p,p->g[n].ty))have[n]=0;
        for(unsigned i=0;i<k&&fine;i++){const uint32_t id=p->next++;P155_PUT(245,p->g[list[i]].ty,id,got[i],ends[0],got[k+i],ends[1]);have[list[i]]=id;}
        free(got);if(!fine||p->bad)goto out;
    }
    memset(s,0,ng);for(unsigned i=0;i<nr;i++)s[roots[i]]=1;
    p155_reach(p,have,s,true);
    for(uint32_t n=0;n<ng;n++)if(s[n]){if(p155_is_big(p,n))goto out;p155_emit(p,have,n);}
    for(unsigned i=0;i<nr;i++)if(!(ids[i]=p155_name(p,have,roots[i])))goto out;
    ok=!p->bad;
out:
    free(all);free(list);free(inner);return ok;
}
static uint32_t p155_pointer(struct p155 *p,uint32_t ty){                                    /* to what is handed on */
    for(size_t i=p->types;i<p->code;i+=p->w[i]>>16)if((p->w[i]&65535u)==32&&p->w[i+2]==3&&p->w[i+3]==ty)return p->w[i+1];
    for(size_t i=0;i<p->nmade;i+=p->made[i]>>16)if((p->made[i]&65535u)==32&&p->made[i+3]==ty)return p->made[i+1];
    const uint32_t id=p->next++;P155_MAKE(32,id,3,ty);return id;
}
static void p155_free(struct p155 *p){free(p->def);free(p->g);free(p->args);free(p->hash);free(p->val);free(p->cell_of);free(p->path);free(p->made);free(p->o);free(p->end);}
/* A malloc'd module of *on words; was, now: ifs before and after. NULL: not one of these shaders, or something in it this does not know. */
static uint32_t *p155_one_if(const uint32_t *w,size_t n,size_t *on,unsigned *was,unsigned *now){
    *on=0;*was=*now=0;
    if(!w||n<6||n>(1u<<20)||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<20))return NULL;
    struct p155 *p=calloc(1,sizeof *p);if(!p)return NULL;
    uint32_t *out=NULL,*st=NULL,*have=NULL,*roots=NULL,first;p->w=w;p->n=n;p->bound=p->next=w[3];
    p->def=calloc(p->bound,4);if(!p->def||!p155_open(p))goto done;
    p->cg=8192;p->ca=32768;p->mask=16383;p->g=malloc(p->cg*sizeof *p->g);p->args=malloc(p->ca*4u);p->hash=calloc(p->mask+1u,4);p->val=calloc(p->bound,4);p->cell_of=calloc(p->bound,4);p->path=calloc(p->bound,4);
    st=malloc(P155_CELLS*4u);if(!p->g||!p->args||!p->hash||!p->val||!p->cell_of||!p->path||!st)goto done;
    memset(st,0xff,P155_CELLS*4u);
    const unsigned ifs=p->ifs;p->ifs=0;
    for(size_t i=5;i<p->code;i+=w[i]>>16){                                                 /* what is handed on; and nothing may be said of a value of the body (its precision, say) */
        const uint32_t o=w[i]&65535u;
        if(o==59&&w[i+3]==3&&!p155_cells(p,w[i+2],true))goto done;
        if(o==59&&w[i+3]==3&&(w[i]>>16)>4)goto done;
        if((o==71||o==72||o==332||o==5632)&&w[i+1]<p->bound&&p->def[w[i+1]]>=p->main_at&&p->def[w[i+1]]<p->main_end&&o!=72)goto done;
        if((o==73||o==74||o==75||o==5633))goto done;
    }
    first=w[p->main_at+(w[p->main_at]>>16)];if(first!=(2u<<16|248u))goto done;
    first=w[p->main_at+(w[p->main_at]>>16)+1];
    if(!p155_run(p,first,P155_NONE,st,0)||p->bad)goto done;
    p->end=st;st=NULL;
    unsigned before=0;{uint8_t *l=malloc(p->ng);if(!l)goto done;p155_live(p,l);for(uint32_t k=0;k<p->ng;k++)before+=l[k]&&p->g[k].dear;free(l);}
    if(!p155_unify(p))goto done;
    {
        uint32_t did[P155_ROUNDS];unsigned nd=0;
        for(;;){
            if(!p155_weigh(p))goto done;
            unsigned i=0;for(;i<p->nbig;i++){unsigned j=0;for(;j<nd&&did[j]!=p->big[i];j++){}
                if(j==nd)break;}
            if(i==p->nbig)break;
            if(nd==P155_ROUNDS)goto done;
            did[nd++]=p->big[i];if(!p155_special(p,p->big[i]))goto done;
        }
    }
    have=calloc(p->ng,4);roots=malloc(2*P155_CELLS*4u);if(!have||!roots)goto done;
    {
        unsigned nr=0;uint32_t blk=first,ids[P155_CELLS],cell[P155_CELLS];
        for(unsigned k=0;k<p->nc;k++)if(p->c[k].out&&p->end[k]!=P155_NONE){cell[nr]=k;roots[nr++]=p->end[k];}
        if(!nr||!p155_region(p,roots,nr,have,&blk,ids,0))goto done;
        for(unsigned k=0;k<nr;k++){const struct p155_cell *c=&p->c[cell[k]];uint32_t q=c->root;
            if(c->member!=P155_NONE){q=p->next++;const uint32_t pt=p155_pointer(p,c->type),ix=p155_find(p,43,p->int_t,c->member,true);P155_PUT(65,pt,q,c->root,ix);}
            P155_PUT(62,q,ids[k]);}
        P155_PUT(253);P155_PUT(56);
    }
    if(p->bad||p->reads>before*4||p->ifs*2>ifs)goto done;                                      /* not one read more, and far fewer questions */
    {
        const size_t fn=p->main_at,fnw=w[fn]>>16,cap=n+p->nmade+p->on+16;size_t k=0;if(!(out=malloc(cap*4)))goto done;
        memcpy(out,w,5*4);k=5;
        for(size_t i=5;i<p->code;i+=w[i]>>16){                                              /* (names of what is gone go with it) */
            const uint32_t o=w[i]&65535u;if((o==5||o==6)&&w[i+1]<p->bound&&p->def[w[i+1]]>=p->main_at&&p->def[w[i+1]]<p->main_end&&p->def[w[i+1]]!=fn)continue;
            memcpy(out+k,w+i,(w[i]>>16)*4u);k+=w[i]>>16;}
        if(p->nmade)memcpy(out+k,p->made,p->nmade*4);
        k+=p->nmade;
        memcpy(out+k,w+p->code,(fn-p->code)*4);k+=fn-p->code;
        memcpy(out+k,w+fn,(fnw+2)*4);k+=fnw+2;memcpy(out+k,p->o,p->on*4);k+=p->on;
        memcpy(out+k,w+p->main_end,(n-p->main_end)*4);k+=n-p->main_end;
        out[3]=p->next;*on=k;*was=ifs;*now=p->ifs;
    }
done:
    free(st);free(have);free(roots);p155_free(p);free(p);return out;
}
#endif
