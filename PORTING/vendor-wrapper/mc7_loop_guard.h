/* SPDX-License-Identifier: GPL-3.0-or-later
 * P64 (118.40.115): shader loop guard.
 *
 * TOTKDroid (MIT) bounds every shader loop on Mali (LARECOMP_LOOP_GUARD,
 * default 100000 passes), as yuzu's shader recompiler did with its loop
 * safety checks: a loop that runs on data it was not meant to see may never
 * end, and the GPU stays in it until the kernel driver ends the job, about
 * 4 s on this Mali (Sparking! ZERO stopped 4.05-4.13 s in 105, 106, 108 and
 * 113, FC 27 4.7 s in 96). This is our own pass on the SPIR-V the host hands
 * to vkCreateShaderModule, not TOTKDroid code.
 *
 * Each loop (OpLoopMerge with one back edge) gets its own Function-scope
 * counter, set to 0 on every edge into the loop from outside it. One
 * conditional branch of the loop that already leaves it, to the merge block
 * or to a block that only branches there, gets a counter test in its
 * condition. That branch runs once in every pass: it dominates the back
 * edge and is in no loop inside this one (the dominators and the loops come
 * from the control flow, not from the block order, which spirv-opt changes).
 * The counter grows by one each time the branch runs, and the branch leaves
 * the loop once the counter reaches the cap. No block, edge or phi is added
 * or removed: the control flow and its dominance stay as they were. The
 * caller still validates the result. Loops with no such branch (left only
 * through a return, or only from a nested selection) and loops marked
 * Unroll are left as they are.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    LG_OP_LINE=8,LG_OP_CAPABILITY=17,LG_OP_TYPE_BOOL=20,LG_OP_TYPE_INT=21,
    LG_OP_TYPE_POINTER=32,LG_OP_CONSTANT=43,LG_OP_FUNCTION=54,LG_OP_FUNCTION_END=56,
    LG_OP_VARIABLE=59,LG_OP_LOAD=61,LG_OP_STORE=62,LG_OP_IADD=128,
    LG_OP_LOGICAL_OR=166,LG_OP_LOGICAL_AND=167,LG_OP_UGE=174,LG_OP_ULT=176,
    LG_OP_LOOP_MERGE=246,LG_OP_SELECTION_MERGE=247,LG_OP_LABEL=248,
    LG_OP_BRANCH=249,LG_OP_BRANCH_COND=250,LG_OP_SWITCH=251,LG_OP_KILL=252,
    LG_OP_RETURN=253,LG_OP_RETURN_VALUE=254,LG_OP_UNREACHABLE=255,LG_OP_NO_LINE=317,
    LG_OP_TERMINATE_INVOCATION=4416,LG_OP_IGNORE_INTERSECTION=4448,
    LG_OP_TERMINATE_RAY=4449,LG_OP_EMIT_MESH_TASKS=5294
};
enum { LG_SC_FUNCTION=7,LG_CAP_LINKAGE=5,LG_CAP_KERNEL=6,LG_LOOP_UNROLL=1u };
#define LG_NONE UINT32_MAX

/* loops: OpLoopMerge seen = guarded + skipped; guarded = by_back_edge +
 * by_header + by_break; skipped counts unroll too */
struct mc7_lg_stats { unsigned loops,guarded,by_back_edge,by_header,by_break,unroll,skipped; };

static bool mc7_lg_is_term(uint32_t op){
    switch(op){
    case LG_OP_BRANCH:case LG_OP_BRANCH_COND:case LG_OP_SWITCH:case LG_OP_KILL:
    case LG_OP_RETURN:case LG_OP_RETURN_VALUE:case LG_OP_UNREACHABLE:
    case LG_OP_TERMINATE_INVOCATION:case LG_OP_IGNORE_INTERSECTION:
    case LG_OP_TERMINATE_RAY:case LG_OP_EMIT_MESH_TASKS:return true;
    default:return false;
    }
}

struct mc7_lg_blk { uint32_t label; size_t at,merge,term; };   /* word indices; merge 0: none */
/* Words inserted before instruction 'at'; prio 0 (counter variables) first. */
struct mc7_lg_ins { size_t at; unsigned prio,seq; size_t off,n; };
struct mc7_lg_cond { size_t term; uint32_t cond; };

struct mc7_lg_buf {
    struct mc7_lg_ins *ins;size_t nins,cins;
    struct mc7_lg_cond *cond;size_t ncond,ccond;
    uint32_t *pool;size_t npool,cpool;
    bool fail;
};
struct mc7_lg_ctx {
    const uint32_t *w;size_t nw;uint32_t bound;
    uint32_t *lidx;            /* label id -> block index in the current function */
    uint8_t *wide,*ty64;       /* bit per id: a 64-bit integer value, a 64-bit integer type */
    uint32_t t_uint,t_bool,t_ptr,c0,c1,ccap,next;
    struct mc7_lg_buf b;
    struct mc7_lg_blk *bl;size_t cbl;
    uint32_t *fa;size_t cfa;   /* the current function's control flow arrays */
    struct mc7_lg_stats s;
};

static bool mc7_lg_grow(void **p,size_t *cap,size_t need,size_t size){
    if(need<=*cap)return true;
    size_t c=*cap?*cap:64;
    while(c<need){if(c>((size_t)1<<26))return false;c*=2;}
    void *q=realloc(*p,c*size);
    if(!q)return false;
    *p=q;*cap=c;return true;
}
static void mc7_lg_insert(struct mc7_lg_buf *b,size_t at,unsigned prio,const uint32_t *words,size_t n){
    if(b->fail)return;
    if(!mc7_lg_grow((void **)&b->ins,&b->cins,b->nins+1,sizeof(*b->ins))||
       !mc7_lg_grow((void **)&b->pool,&b->cpool,b->npool+n,sizeof(*b->pool))){b->fail=true;return;}
    b->ins[b->nins]=(struct mc7_lg_ins){at,prio,(unsigned)b->nins,b->npool,n};b->nins++;
    memcpy(b->pool+b->npool,words,n*sizeof(uint32_t));b->npool+=n;
}
static int mc7_lg_ins_cmp(const void *x,const void *y){
    const struct mc7_lg_ins *a=(const struct mc7_lg_ins *)x,*b=(const struct mc7_lg_ins *)y;
    if(a->at!=b->at)return a->at<b->at?-1:1;
    if(a->prio!=b->prio)return a->prio<b->prio?-1:1;
    return a->seq<b->seq?-1:a->seq>b->seq;
}
static int mc7_lg_cond_cmp(const void *x,const void *y){
    const struct mc7_lg_cond *a=(const struct mc7_lg_cond *)x,*b=(const struct mc7_lg_cond *)y;
    return a->term<b->term?-1:a->term>b->term;
}
static bool mc7_lg_bit(const uint8_t *m,uint32_t id,uint32_t bound){
    return m&&id<bound&&((m[id>>3]>>(id&7))&1u);
}
/* The blocks the terminator at w[t] branches to, into s when s is not NULL,
 * duplicates kept; -1: a target that is not a block of this function. An
 * OpSwitch literal takes two words when its selector is a 64-bit integer. */
static long mc7_lg_succ(const struct mc7_lg_ctx *c,size_t t,uint32_t *s){
    const uint32_t *w=c->w;
    const uint32_t op=w[t]&0xffffu,len=w[t]>>16;
    long n=0;
#define LG_ADD(L) do{const uint32_t l_=(L);if(l_>=c->bound||c->lidx[l_]==LG_NONE)return -1;if(s)s[n]=c->lidx[l_];n++;}while(0)
    if(op==LG_OP_BRANCH&&len>=2)LG_ADD(w[t+1]);
    else if(op==LG_OP_BRANCH_COND&&len>=4){LG_ADD(w[t+2]);LG_ADD(w[t+3]);}
    else if(op==LG_OP_SWITCH&&len>=3){
        const size_t step=mc7_lg_bit(c->wide,w[t+1],c->bound)?3:2;
        if((len-3)%step)return -1;
        LG_ADD(w[t+2]);
        for(size_t k=t+2+step;k<t+len;k+=step)LG_ADD(w[k]);
    }
#undef LG_ADD
    return n;
}
/* Block k only branches to m: OpLabel, debug lines, OpBranch m. */
static bool mc7_lg_trampoline(const uint32_t *w,const struct mc7_lg_blk *k,uint32_t m){
    if(!k->term||k->merge||(w[k->term]&0xffffu)!=LG_OP_BRANCH||(w[k->term]>>16)<2||w[k->term+1]!=m)return false;
    for(size_t i=k->at+2;i<k->term;i+=w[i]>>16){
        uint32_t op=w[i]&0xffffu;
        if(op!=LG_OP_LINE&&op!=LG_OP_NO_LINE)return false;
    }
    return true;
}
static bool mc7_lg_is_loop(const uint32_t *w,const struct mc7_lg_blk *k){
    return k->merge&&(w[k->merge]&0xffffu)==LG_OP_LOOP_MERGE&&(w[k->merge]>>16)>=4&&k->term;
}
/* a dominates b; both reached from the entry block (rnum: reverse postorder) */
static bool mc7_lg_dom(const uint32_t *rnum,const uint32_t *idom,uint32_t a,uint32_t b){
    if(rnum[a]==LG_NONE||rnum[b]==LG_NONE)return false;
    while(rnum[b]>rnum[a])b=idom[b];
    return b==a;
}
/* The loop of header h with back edge be->h: h, then every block that
 * reaches be without passing h; marked gen in mark[], listed in mem[].
 * 0: a block h does not dominate reaches be (not a structured loop). */
static size_t mc7_lg_body(uint32_t h,uint32_t be,uint32_t gen,const uint32_t *poff,const uint32_t *pred,
                          const uint32_t *rnum,const uint32_t *idom,uint32_t *mark,uint32_t *mem){
    size_t n=0;
    mark[h]=gen;mem[n++]=h;
    if(be!=h){mark[be]=gen;mem[n++]=be;}
    for(size_t k=1;k<n;k++)
        for(uint32_t e=poff[mem[k]];e<poff[mem[k]+1];e++){
            const uint32_t p=pred[e];
            if(rnum[p]==LG_NONE||mark[p]==gen)continue;
            if(!mc7_lg_dom(rnum,idom,h,p))return 0;
            mark[p]=gen;mem[n++]=p;
        }
    return n;
}
/* label l leaves the loop marked gen for merge block M */
static bool mc7_lg_exit(const struct mc7_lg_ctx *c,uint32_t l,uint32_t M,const uint32_t *mark,uint32_t gen){
    if(l==M)return true;
    const uint32_t q=l<c->bound?c->lidx[l]:LG_NONE;
    return q!=LG_NONE&&mark[q]!=gen&&mc7_lg_trampoline(c->w,&c->bl[q],M);
}

/* Guards the loops of the function at w[f] (OpFunction). Returns the word
 * after its OpFunctionEnd; 0: no OpFunctionEnd. */
static size_t mc7_lg_function(struct mc7_lg_ctx *c,size_t f){
    const uint32_t *w=c->w;
    size_t nb=0,j,cur=0;bool open=false,bad=false;unsigned nloops=0;
    for(j=f+(w[f]>>16);j<c->nw;j+=w[j]>>16){
        const uint32_t op=w[j]&0xffffu,len=w[j]>>16;
        if(op==LG_OP_FUNCTION_END)break;
        if(op==LG_OP_LABEL&&len==2){
            if(open)bad=true;   /* a block without a terminator */
            if(!mc7_lg_grow((void **)&c->bl,&c->cbl,nb+1,sizeof(*c->bl))){c->b.fail=true;return 0;}
            c->bl[nb]=(struct mc7_lg_blk){w[j+1],j,0,0};cur=nb++;open=true;
        }else if(open&&(op==LG_OP_LOOP_MERGE||op==LG_OP_SELECTION_MERGE)){
            c->bl[cur].merge=j;
            if(op==LG_OP_LOOP_MERGE)nloops++;
        }else if(open&&mc7_lg_is_term(op)){
            c->bl[cur].term=j;open=false;
        }
    }
    if(j>=c->nw)return 0;
    const size_t end=j+1;
    if(!nloops)return end;
    if(open||nb>=((size_t)1<<24))bad=true;
    struct mc7_lg_blk *bl=c->bl;
    size_t nl=0;   /* labels entered in lidx */
    for(;nl<nb&&!bad;nl++){
        if(bl[nl].label>=c->bound||c->lidx[bl[nl].label]!=LG_NONE){bad=true;break;}
        c->lidx[bl[nl].label]=(uint32_t)nl;
    }
    size_t ne=0;
    for(size_t k=0;k<nb&&!bad;k++){
        const long n=mc7_lg_succ(c,bl[k].term,NULL);
        if(n<0)bad=true;else ne+=(size_t)n;
    }
    if(!bad&&!mc7_lg_grow((void **)&c->fa,&c->cfa,12*nb+2*ne+4,sizeof(uint32_t))){c->b.fail=true;bad=true;}
    if(bad){c->s.skipped+=nloops;goto out;}
    {
    uint32_t *soff=c->fa,*succ=soff+nb+1,*poff=succ+ne,*pred=poff+nb+1,*ord=pred+ne,*rnum=ord+nb,
             *idom=rnum+nb,*inner=idom+nb,*mark=inner+nb,*beb=mark+nb,*mem=beb+nb,*stk=mem+nb;
    soff[0]=0;
    for(size_t k=0;k<nb;k++)soff[k+1]=soff[k]+(uint32_t)mc7_lg_succ(c,bl[k].term,succ+soff[k]);
    memset(poff,0,(nb+1)*sizeof(uint32_t));
    for(size_t e=0;e<ne;e++)poff[succ[e]+1]++;
    for(size_t k=0;k<nb;k++)poff[k+1]+=poff[k];
    for(size_t k=0;k<nb;k++)mark[k]=poff[k];
    for(size_t k=0;k<nb;k++)                    /* each list in block order: duplicates adjacent */
        for(uint32_t e=soff[k];e<soff[k+1];e++)pred[mark[succ[e]]++]=(uint32_t)k;
    /* reverse postorder from the entry block */
    memset(mark,0,nb*sizeof(uint32_t));
    size_t sp=1,np=0;
    stk[0]=0;stk[1]=soff[0];mark[0]=1;
    while(sp){
        uint32_t *top=stk+2*(sp-1);
        if(top[1]<soff[top[0]+1]){
            const uint32_t q=succ[top[1]++];
            if(!mark[q]){mark[q]=1;stk[2*sp]=q;stk[2*sp+1]=soff[q];sp++;}
        }else{ord[np++]=top[0];sp--;}
    }
    for(size_t k=0;k<np/2;k++){const uint32_t x=ord[k];ord[k]=ord[np-1-k];ord[np-1-k]=x;}
    for(size_t k=0;k<nb;k++){rnum[k]=LG_NONE;idom[k]=LG_NONE;inner[k]=LG_NONE;beb[k]=LG_NONE;mark[k]=0;}
    for(size_t k=0;k<np;k++)rnum[ord[k]]=(uint32_t)k;
    /* immediate dominators (Cooper, Harvey, Kennedy) */
    idom[ord[0]]=ord[0];
    for(bool ch=true;ch;){
        ch=false;
        for(size_t k=1;k<np;k++){
            const uint32_t q=ord[k];uint32_t nd=LG_NONE;
            for(uint32_t e=poff[q];e<poff[q+1];e++){
                uint32_t x=pred[e];
                if(rnum[x]==LG_NONE||idom[x]==LG_NONE)continue;
                if(nd==LG_NONE){nd=x;continue;}
                uint32_t y=nd;
                while(x!=y){while(rnum[x]>rnum[y])x=idom[x];while(rnum[y]>rnum[x])y=idom[y];}
                nd=x;
            }
            if(idom[q]!=nd){idom[q]=nd;ch=true;}
        }
    }
    /* the loops, outer before inner: inner[] ends as each block's innermost loop */
    uint32_t gen=0;
    for(size_t k=0;k<np;k++){
        const uint32_t h=ord[k];
        if(!mc7_lg_is_loop(w,&bl[h]))continue;
        uint32_t be=LG_NONE;unsigned nbe=0;
        for(uint32_t e=poff[h];e<poff[h+1];e++)
            if(pred[e]!=be&&mc7_lg_dom(rnum,idom,h,pred[e])){be=pred[e];nbe++;}
        if(nbe!=1)continue;
        const size_t n=mc7_lg_body(h,be,++gen,poff,pred,rnum,idom,mark,mem);
        if(!n)continue;
        beb[h]=be;
        for(size_t q=0;q<n;q++)inner[mem[q]]=h;
    }
    for(uint32_t h=0;h<nb&&!c->b.fail;h++){
        if(!bl[h].merge||(w[bl[h].merge]&0xffffu)!=LG_OP_LOOP_MERGE)continue;
        if(beb[h]==LG_NONE){c->s.skipped++;continue;}
        if(w[bl[h].merge+3]&LG_LOOP_UNROLL){c->s.unroll++;c->s.skipped++;continue;}
        const uint32_t H=bl[h].label,M=w[bl[h].merge+1],be=beb[h];
        const uint32_t mi=M<c->bound?c->lidx[M]:LG_NONE;
        const size_t n=mc7_lg_body(h,be,++gen,poff,pred,rnum,idom,mark,mem);
        if(!n||mi==LG_NONE||mark[mi]==gen){c->s.skipped++;continue;}
        /* the site: a conditional branch of this loop (not of one inside it)
         * with one target leaving it, run in every pass; nearest the header */
        uint32_t site=LG_NONE;bool exit_on_true=false;
        for(size_t k=0;k<n;k++){
            const uint32_t q=mem[k];const size_t t=bl[q].term;
            if(inner[q]!=h||(w[t]&0xffffu)!=LG_OP_BRANCH_COND||(w[t]>>16)<4)continue;
            if(site!=LG_NONE&&rnum[q]>rnum[site])continue;
            const bool x2=mc7_lg_exit(c,w[t+2],M,mark,gen),x3=mc7_lg_exit(c,w[t+3],M,mark,gen);
            if(x2==x3||!mc7_lg_dom(rnum,idom,q,be))continue;
            site=q;exit_on_true=x2;
        }
        /* the edges into the loop: from outside it, reached */
        unsigned nentry=0;
        for(uint32_t e=poff[h];e<poff[h+1];e++){
            const uint32_t p=pred[e];
            if(rnum[p]!=LG_NONE&&mark[p]!=gen&&!(e>poff[h]&&pred[e-1]==p))nentry++;
        }
        if(site==LG_NONE||!nentry){c->s.skipped++;continue;}
        const size_t t=bl[site].term;
        bool taken=false;
        for(size_t q=0;q<c->b.ncond;q++)if(c->b.cond[q].term==t)taken=true;
        if(taken){c->s.skipped++;continue;}
        if(c->next>(1u<<22)-8){c->b.fail=true;break;}
        const uint32_t var=c->next++,ld=c->next++,inc=c->next++,cmp=c->next++,nc=c->next++;
        /* the counter: declared first in the entry block, 0 on every way in */
        const uint32_t decl[4]={4u<<16|LG_OP_VARIABLE,c->t_ptr,var,LG_SC_FUNCTION};
        mc7_lg_insert(&c->b,bl[0].at+2,0,decl,4);
        const uint32_t reset[3]={3u<<16|LG_OP_STORE,var,c->c0};
        for(uint32_t e=poff[h];e<poff[h+1];e++){
            const uint32_t p=pred[e];
            if(rnum[p]==LG_NONE||mark[p]==gen||(e>poff[h]&&pred[e-1]==p))continue;
            mc7_lg_insert(&c->b,bl[p].merge?bl[p].merge:bl[p].term,1,reset,3);
        }
        const uint32_t guard[22]={
            4u<<16|LG_OP_LOAD,c->t_uint,ld,var,
            5u<<16|LG_OP_IADD,c->t_uint,inc,ld,c->c1,
            3u<<16|LG_OP_STORE,var,inc,
            5u<<16|(exit_on_true?LG_OP_UGE:LG_OP_ULT),c->t_bool,cmp,inc,c->ccap,
            5u<<16|(exit_on_true?LG_OP_LOGICAL_OR:LG_OP_LOGICAL_AND),c->t_bool,nc,w[t+1],cmp};
        mc7_lg_insert(&c->b,bl[site].merge?bl[site].merge:t,1,guard,22);
        if(!mc7_lg_grow((void **)&c->b.cond,&c->b.ccond,c->b.ncond+1,sizeof(*c->b.cond))){c->b.fail=true;break;}
        c->b.cond[c->b.ncond++]=(struct mc7_lg_cond){t,nc};
        c->s.guarded++;
        const bool back=site==be&&((w[t+2]==H&&w[t+3]==M)||(w[t+2]==M&&w[t+3]==H));
        if(back)c->s.by_back_edge++;else if(site==h)c->s.by_header++;else c->s.by_break++;
    }
    }
out:
    for(size_t k=0;k<nl;k++)c->lidx[bl[k].label]=LG_NONE;
    return end;
}

/* malloc'd guarded module (*out_n words), or NULL: nothing to guard, not a
 * module this pass reads, or no memory. cap: passes per loop entry (>= 2). */
static uint32_t *mc7_lg_apply(const uint32_t *w,size_t nw,uint32_t cap,size_t *out_n,struct mc7_lg_stats *st){
    struct mc7_lg_ctx c;
    memset(&c,0,sizeof(c));
    uint32_t *out=NULL;
    *out_n=0;
    if(st)memset(st,0,sizeof(*st));
    if(!w||nw<6||w[0]!=0x07230203u||cap<2)return NULL;
    c.w=w;c.nw=nw;c.bound=w[3];
    if(!c.bound||c.bound>(1u<<22)||nw>((size_t)1<<24))return NULL;
    size_t first_fn=0;
    for(size_t i=5;i<nw;){
        const uint32_t op=w[i]&0xffffu,len=w[i]>>16;
        if(!len||len>nw-i)goto done;
        if(op==LG_OP_CAPABILITY&&len>=2&&(w[i+1]==LG_CAP_KERNEL||w[i+1]==LG_CAP_LINKAGE))goto done;
        if(!first_fn){
            if(op==LG_OP_TYPE_INT&&len==4&&w[i+2]==32&&w[i+3]==0&&!c.t_uint)c.t_uint=w[i+1];
            if(op==LG_OP_TYPE_BOOL&&len==2&&!c.t_bool)c.t_bool=w[i+1];
            if(op==LG_OP_TYPE_POINTER&&len==4&&w[i+2]==LG_SC_FUNCTION&&c.t_uint&&w[i+3]==c.t_uint&&!c.t_ptr)c.t_ptr=w[i+1];
            if(op==LG_OP_FUNCTION)first_fn=i;
        }
        /* 64-bit integer values: their OpSwitch literals take two words */
        if(op==LG_OP_TYPE_INT&&len==4&&w[i+2]==64&&w[i+1]<c.bound){
            if(!c.ty64){
                const size_t nbytes=(size_t)(c.bound>>3)+1;
                c.ty64=(uint8_t *)calloc(nbytes,1);c.wide=(uint8_t *)calloc(nbytes,1);
                if(!c.ty64||!c.wide)goto done;
            }
            c.ty64[w[i+1]>>3]|=(uint8_t)(1u<<(w[i+1]&7));
        }else if(c.ty64&&len>=3&&mc7_lg_bit(c.ty64,w[i+1],c.bound)&&w[i+2]<c.bound){
            c.wide[w[i+2]>>3]|=(uint8_t)(1u<<(w[i+2]&7));
        }
        if(op==LG_OP_LOOP_MERGE)c.s.loops++;
        i+=len;
    }
    if(!c.s.loops||!first_fn)goto done;
    c.lidx=(uint32_t *)malloc((size_t)c.bound*sizeof(uint32_t));
    if(!c.lidx)goto done;
    memset(c.lidx,0xff,(size_t)c.bound*sizeof(uint32_t));
    c.next=c.bound;
    const bool new_uint=!c.t_uint,new_bool=!c.t_bool,new_ptr=!c.t_ptr;
    if(new_uint)c.t_uint=c.next++;
    if(new_bool)c.t_bool=c.next++;
    if(new_ptr)c.t_ptr=c.next++;
    c.c0=c.next++;c.c1=c.next++;c.ccap=c.next++;
    for(size_t i=first_fn;i<nw&&!c.b.fail;){
        if((w[i]&0xffffu)!=LG_OP_FUNCTION){i+=w[i]>>16;continue;}
        const size_t e=mc7_lg_function(&c,i);
        if(!e)break;
        i=e;
    }
    if(c.b.fail||!c.b.ncond)goto done;
    qsort(c.b.ins,c.b.nins,sizeof(*c.b.ins),mc7_lg_ins_cmp);
    qsort(c.b.cond,c.b.ncond,sizeof(*c.b.cond),mc7_lg_cond_cmp);
    {
        const size_t extra=4+2+4+12+c.b.npool;
        out=(uint32_t *)malloc((nw+extra)*sizeof(uint32_t));
        if(!out)goto done;
        memcpy(out,w,5*sizeof(uint32_t));out[3]=c.next;
        size_t o=5,ii=0,ci=0;
        for(size_t i=5;i<nw;){
            const uint32_t len=w[i]>>16;
            if(i==first_fn){
                if(new_uint){out[o++]=4u<<16|LG_OP_TYPE_INT;out[o++]=c.t_uint;out[o++]=32;out[o++]=0;}
                if(new_bool){out[o++]=2u<<16|LG_OP_TYPE_BOOL;out[o++]=c.t_bool;}
                if(new_ptr){out[o++]=4u<<16|LG_OP_TYPE_POINTER;out[o++]=c.t_ptr;out[o++]=LG_SC_FUNCTION;out[o++]=c.t_uint;}
                const uint32_t k[3][2]={{c.c0,0},{c.c1,1},{c.ccap,cap}};
                for(int q=0;q<3;q++){out[o++]=4u<<16|LG_OP_CONSTANT;out[o++]=c.t_uint;out[o++]=k[q][0];out[o++]=k[q][1];}
            }
            for(;ii<c.b.nins&&c.b.ins[ii].at==i;ii++){
                memcpy(out+o,c.b.pool+c.b.ins[ii].off,c.b.ins[ii].n*sizeof(uint32_t));o+=c.b.ins[ii].n;
            }
            memcpy(out+o,w+i,len*sizeof(uint32_t));
            if(ci<c.b.ncond&&c.b.cond[ci].term==i){out[o+1]=c.b.cond[ci].cond;ci++;}
            o+=len;i+=len;
        }
        /* every insertion at an instruction start, every guarded branch found */
        if(ii!=c.b.nins||ci!=c.b.ncond){free(out);out=NULL;goto done;}
        *out_n=o;
    }
done:
    if(st)*st=c.s;
    free(c.b.ins);free(c.b.cond);free(c.b.pool);free(c.bl);free(c.fa);free(c.lidx);free(c.ty64);free(c.wide);
    return out;
}
