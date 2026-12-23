/* SPDX-License-Identifier: GPL-3.0-or-later
 * P96 (118.40.174): the Switch's 32-lane warps on a 16-lane GPU, for compute.
 *
 * The host's library is built for 64-lane subgroups. Mali has 16, so the host
 * rewrites subgroup shaders as subgroups of ONE invocation: a shuffle returns
 * the lane's own value, the lane number is 0. Compiler-made reductions survive
 * that; code that derives its warp from the thread number does not, because 32
 * threads then all claim to be lane 0 of the same warp. FC 27 builds its
 * luminance histogram (a1181f933d1a660e, 256 threads a group) and reduces it
 * (595d7a47ad27b74b, one group of 256 threads, once a frame) with such shaders.
 *
 * Here a compute module is made independent of the device's subgroup size:
 * lane = LocalInvocationIndex & 63, and shuffles and ballots go through
 * workgroup memory between workgroup barriers. A workgroup barrier hangs the
 * GPU unless every thread of the group reaches it, so each operation must be
 * PROVEN to sit in workgroup-uniform control flow (p96_flow); otherwise the
 * whole module is refused and the host does what it did before.
 */
#ifndef MC7_P96_WARP32_H
#define MC7_P96_WARP32_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define P96_SHARED_MAX 32768u
#define P96_FNS 256
typedef struct { uint32_t *w; size_t n,cap; bool bad; } p96_vec;
static inline void p96_put(p96_vec *v,const uint32_t *x,size_t n){
 if(v->bad)return;
 if(v->n+n>v->cap){
  size_t c=(v->n+n)*2+256;uint32_t *p=realloc(v->w,c*4);
  if(!p){v->bad=true;return;}
  v->w=p;v->cap=c;
 }
 memcpy(v->w+v->n,x,n*4);v->n+=n;
}
#define P96_EMIT(v,op,...) do{const uint32_t x_[]={0,__VA_ARGS__};const size_t n_=sizeof x_/4;\
 uint32_t y_[16];memcpy(y_,x_,sizeof x_);y_[0]=(uint32_t)n_<<16|(op);p96_put(v,y_,n_);}while(0)
enum { P96_F_CONST=1,P96_F_DIV=2 };
typedef struct { uint32_t id,first,count; bool called,div; } p96_fn;   /* blocks [first,first+count) */
typedef struct {
 uint32_t label,merge,cont,fn; size_t at,term; bool div,reach,joined;
} p96_block;
typedef struct {
 const uint32_t *w; size_t n; uint32_t bound;
 uint32_t *def;      /* word offset of an id's definition */
 uint32_t *val;      /* its known value when flag P96_F_CONST */
 uint8_t *flag;
 uint32_t *blk;      /* label id -> block + 1 */
 uint8_t *vdiv;      /* function variable holding a value that differs between threads */
 uint8_t *mark;
 p96_block *b; uint32_t nb; p96_fn f[P96_FNS]; uint32_t nf;
 uint32_t *stack; uint32_t entry,local; uint32_t bi[8];
 size_t first_fn; bool oom;
} p96_mod;
enum { P96_LANE,P96_SIZE,P96_EQ,P96_GE,P96_GT,P96_LE,P96_LT,P96_INDEX };
#define P96_OP(m,i) ((m)->w[i]&0xffffu)
#define P96_LEN(m,i) ((m)->w[i]>>16)
static inline int p96_builtin(uint32_t b){
 switch(b){case 41:return P96_LANE;case 36:return P96_SIZE;case 4416:return P96_EQ;case 4417:return P96_GE;
  case 4418:return P96_GT;case 4419:return P96_LE;case 4420:return P96_LT;case 29:return P96_INDEX;default:return -1;}
}
static inline uint32_t p96_opof(const p96_mod *m,uint32_t id){return id<m->bound&&m->def[id]?P96_OP(m,m->def[id]):0;}
/* Word k of an id's definition (0 when there is none), and whether an id may differ between threads: safe for any number. */
static inline uint32_t p96_word(const p96_mod *m,uint32_t id,uint32_t k){
 return id<m->bound&&m->def[id]&&k<P96_LEN(m,m->def[id])?m->w[m->def[id]+k]:0;
}
static inline bool p96_var(const p96_mod *m,uint32_t id){return id>=m->bound||(m->flag[id]&P96_F_DIV);}
/* Variable at the root of a pointer, 0 if it is not a plain chain. *flat: no id-indexed step that differs between threads. */
static inline uint32_t p96_root(const p96_mod *m,uint32_t id,bool *flat){
 for(int k=0;k<16;k++){
  uint32_t op=p96_opof(m,id);size_t d=id<m->bound?m->def[id]:0;
  if(op==59)return id;
  if(op==83)id=m->w[d+3];
  else if(op==65||op==66){
   for(uint32_t j=4;j<P96_LEN(m,d);j++)if(p96_var(m,m->w[d+j]))*flat=false;
   id=m->w[d+3];
  }else return 0;
 }
 return 0;
}
static inline bool p96_known(const p96_mod *m,uint32_t id,uint32_t *v){
 if(id>=m->bound||!(m->flag[id]&P96_F_CONST))return false;
 *v=m->val[id];return true;
}
static inline void p96_know(p96_mod *m,uint32_t id,uint32_t v){m->flag[id]|=P96_F_CONST;m->val[id]=v;}
/* Integer and boolean folding, only what the translator puts around a ballot. */
static inline void p96_fold(p96_mod *m,size_t i,const p96_block *b){
 const uint32_t *x=m->w+i;uint32_t op=x[0]&0xffff,len=x[0]>>16,a,c,s;
 if(op==339){   /* ballot(true) with only whole subgroups in the group: every lane votes */
  if(!b->div&&p96_known(m,x[4],&a)&&a&&!(m->local&63u))m->flag[x[2]]|=P96_F_CONST,m->val[x[2]]=~0u;
  return;
 }
 if(op==81&&len==5&&p96_opof(m,x[3])==339){
  if(p96_known(m,x[3],&a)&&x[4]<2)p96_know(m,x[2],a);
  return;
 }
 if(op==83||op==124){if(p96_known(m,x[3],&a))p96_know(m,x[2],a);return;}
 if(op==168){if(p96_known(m,x[3],&a))p96_know(m,x[2],!a);return;}
 if(op==169){
  bool t=p96_known(m,x[4],&a),f=p96_known(m,x[5],&c);
  if(p96_known(m,x[3],&s)){if(s?t:f)p96_know(m,x[2],s?a:c);}
  else if(t&&f&&a==c)p96_know(m,x[2],a);
  return;
 }
 if(op==199&&len==5&&m->local<=32){   /* lane & 32 in a group of one warp */
  for(int k=0;k<2;k++)if(p96_known(m,x[3+k],&a)&&a==32&&p96_opof(m,x[4-k])==61&&m->bi[P96_LANE]&&
     p96_word(m,x[4-k],3)==m->bi[P96_LANE])p96_know(m,x[2],0);
 }
 if(len!=5||!p96_known(m,x[3],&a)||!p96_known(m,x[4],&c))return;
 switch(op){
 case 128:p96_know(m,x[2],a+c);break;
 case 164:case 170:p96_know(m,x[2],a==c);break;
 case 165:case 171:p96_know(m,x[2],a!=c);break;
 case 166:p96_know(m,x[2],a||c);break;
 case 167:p96_know(m,x[2],a&&c);break;
 case 197:p96_know(m,x[2],a|c);break;
 case 198:p96_know(m,x[2],a^c);break;
 case 199:p96_know(m,x[2],a&c);break;
 }
}
/* Loads of a whole local variable (class Function, 32-bit or bool, no initializer) that only ever gets one known value. */
static inline bool p96_locals(p96_mod *m){
 bool ch=false;
 for(uint32_t v=0;v<m->bound;v++){
  if(p96_opof(m,v)!=59||m->def[v]<m->first_fn||P96_LEN(m,m->def[v])!=4)continue;
  uint32_t c=0,x;bool any=false,ok=true;
  for(size_t i=m->first_fn;i<m->n&&ok;i+=P96_LEN(m,i)){
   uint32_t op=P96_OP(m,i),len=P96_LEN(m,i);
   if(op==62&&m->w[i+1]==v){ok=p96_known(m,m->w[i+2],&x)&&(!any||x==c);c=x;any=true;}
   else if(!(op==61&&len>3&&m->w[i+3]==v)&&!(op==59&&m->w[i+2]==v)&&op!=248&&(op<246||op>255))
    for(uint32_t j=1;j<len;j++)if(m->w[i+j]==v){ok=false;break;}   /* a chain, a call, or a literal of that number */
  }
  if(!any||!ok)continue;
  for(size_t i=m->first_fn;i<m->n;i+=P96_LEN(m,i))
   if(P96_OP(m,i)==61&&m->w[i+3]==v&&!(m->flag[m->w[i+2]]&P96_F_CONST))p96_know(m,m->w[i+2],c),ch=true;
 }
 return ch;
}
/* May the result differ between the threads of a group? Anything not listed does. */
static inline bool p96_differs(p96_mod *m,size_t i,const p96_block *b){
 const uint32_t *x=m->w+i;uint32_t op=x[0]&0xffff,len=x[0]>>16,from=3,to=len;
 if(m->flag[x[2]]&P96_F_CONST)return false;
 if(b->div)return true;
 if(op==339)return m->local>64;   /* one subgroup: all threads get the same words */
 if(op==1)return false;
 if(op==61){
  bool flat=true;uint32_t v=p96_root(m,x[3],&flat);
  if(!v||!flat)return true;
  switch(p96_word(m,v,3)){
  case 0:case 9:return false;                       /* UniformConstant, PushConstant */
  case 2:{                                          /* Uniform, unless it is a writable BufferBlock */
   uint32_t t=p96_word(m,p96_word(m,v,1),3);
   for(int k=0;k<8&&(p96_opof(m,t)==28||p96_opof(m,t)==29);k++)t=p96_word(m,t,2);
   return p96_opof(m,t)!=30||m->mark[t]&1;}
  case 1:return !(m->mark[v]&2);                    /* Input: WorkgroupId and the like */
  case 7:return m->vdiv[v];
  default:return true;
  }
 }
 if(op==245){   /* phi */
  if(b->joined)return true;
  for(uint32_t k=3;k<len;k+=2)if(p96_var(m,x[k]))return true;
  return false;
 }
 if(op==12)from=5;
 else if(op==81)to=4;
 else if(op==82||op==79)to=5;
 else if(op==65||op==66||op==80||op==83||(op>=109&&op<=119)||op==124||(op>=126&&op<=152)||
         (op>=154&&op<=191)||(op>=194&&op<=205)||op==86||op==100){}
 else if(op==88||op==95||(op>=103&&op<=107)){       /* explicit-lod sample, fetch, size queries of read-only images */
  if(op==103||op==104||op==106||op==107){}          /* (no operand mask) */
  else{
   if(len<5||p96_var(m,x[3])||p96_var(m,x[4]))return true;
   from=6;
  }
 }else return true;
 for(uint32_t k=from;k<to&&k<len;k++)if(p96_var(m,x[k]))return true;
 return false;
}
static inline uint32_t p96_succ(const p96_mod *m,const p96_block *b,uint32_t k,bool taken){
 /* k-th successor label, 0 past the last; taken: only the edge a known condition takes */
 const uint32_t *x=m->w+b->term;uint32_t op=x[0]&0xffff,len=x[0]>>16,v;
 if(op==249)return k?0:x[1];
 if(op==250){
  if(taken&&p96_known(m,x[1],&v))return k?0:x[v?2:3];
  return k<2?x[2+k]:0;
 }
 if(op==251)return k==0?x[2]:2+2*k<len?x[2+2*k]:0;   /* 32-bit selectors only, checked in p96_parse */
 return 0;
}
/* Everything reachable from a block's successors without passing `stop` is run
 * by some threads only. *leaves: a thread can get away without reaching stop,
 * by returning or, for a selection, by coming round the enclosing loop again. */
static inline bool p96_spread(p96_mod *m,uint32_t from,uint32_t stop,bool *leaves){
 const bool round=m->b[from].merge&&!m->b[from].cont;
 uint32_t sp=0;bool ch=false;
 uint8_t *seen=calloc(m->nb,1);if(!seen){m->oom=true;return false;}
 for(uint32_t k=0,s;(s=p96_succ(m,&m->b[from],k,true));k++)if(s!=stop&&!seen[m->blk[s]-1])seen[m->blk[s]-1]=1,m->stack[sp++]=m->blk[s]-1;
 while(sp){
  p96_block *b=&m->b[m->stack[--sp]];
  if(round&&b==&m->b[from])*leaves=true;
  if(!b->div)b->div=ch=true;
  uint32_t op=P96_OP(m,b->term);
  if(op!=249&&op!=250&&op!=251)*leaves=true;
  for(uint32_t k=0,s;(s=p96_succ(m,b,k,true));k++)if(s!=stop&&!seen[m->blk[s]-1])seen[m->blk[s]-1]=1,m->stack[sp++]=m->blk[s]-1;
 }
 free(seen);return ch;
}
/* The merge block of the smallest loop around block k (0: none). */
static inline uint32_t p96_loop_merge(p96_mod *m,uint32_t k){
 uint32_t best=0,size=UINT32_MAX;
 const p96_fn *f=&m->f[m->b[k].fn];
 uint8_t *seen=malloc(m->nb);if(!seen){m->oom=true;return 0;}
 for(uint32_t h=f->first;h<f->first+f->count;h++)if(m->b[h].cont){
  uint32_t sp=0,n=0;memset(seen,0,m->nb);seen[h]=1;m->stack[sp++]=h;
  while(sp){const p96_block *b=&m->b[m->stack[--sp]];n++;
   for(uint32_t j=0,s;(s=p96_succ(m,b,j,false));j++)if(s!=m->b[h].merge&&!seen[m->blk[s]-1])seen[m->blk[s]-1]=1,m->stack[sp++]=m->blk[s]-1;}
  if(seen[k]&&n<size){size=n;best=m->b[h].merge;}
 }
 free(seen);return best;
}
/* Which blocks do all threads of the group run together? Starts from "all" and
 * only ever takes blocks away, until nothing changes. */
static inline void p96_flow(p96_mod *m){
 for(bool again=true;again;){
  again=false;
  for(uint32_t i=0;i<m->bound;i++)if(m->def[i]>=m->first_fn)m->flag[i]=0;
  memset(m->vdiv,0,m->bound);
  /* known values first; a local whose every store is the same known value has it too */
  for(bool ch=true;ch;){
   ch=false;
   for(uint32_t k=0;k<m->nb;k++)for(size_t i=m->b[k].at;i<=m->b[k].term;i+=P96_LEN(m,i)){
    uint32_t len=P96_LEN(m,i);
    if(P96_OP(m,i)==62||P96_OP(m,i)==57||len<3||m->w[i+2]>=m->bound||m->def[m->w[i+2]]!=i||m->flag[m->w[i+2]]&P96_F_CONST)continue;
    p96_fold(m,i,&m->b[k]);
    if(m->flag[m->w[i+2]]&P96_F_CONST)ch=true;
   }
   if(!ch&&p96_locals(m))ch=true;
  }
  /* then which values differ, to a fixed point (loops carry them backwards) */
  for(bool ch=true;ch;){
   ch=false;
   for(uint32_t k=0;k<m->nb;k++){
    const p96_block *b=&m->b[k];
    for(size_t i=b->at;i<=b->term;i+=P96_LEN(m,i)){
     uint32_t op=P96_OP(m,i),len=P96_LEN(m,i);
     if(op==62){   /* store */
      bool flat=true;uint32_t v=p96_root(m,m->w[i+1],&flat);
      if(v&&!m->vdiv[v]&&(b->div||!flat||p96_var(m,m->w[i+2])))m->vdiv[v]=1,ch=true;
     }else if(op==57){
      for(uint32_t j=4;j<len;j++){bool flat=true;uint32_t v=p96_root(m,m->w[i+j],&flat);if(v&&!m->vdiv[v])m->vdiv[v]=1,ch=true;}
      if(!(m->flag[m->w[i+2]]&P96_F_DIV))m->flag[m->w[i+2]]|=P96_F_DIV,ch=true;
     }else if(len>2&&m->w[i+2]<m->bound&&m->def[m->w[i+2]]==i){
      uint8_t *g=&m->flag[m->w[i+2]];uint8_t was=*g;
      if(!(*g&P96_F_DIV)&&p96_differs(m,i,b))*g|=P96_F_DIV;
      if(*g!=was)ch=true;
     }
    }
   }
  }
  /* what can run at all (a fast path taken by whole warps leaves the slow one dead) */
  for(uint32_t k=0;k<m->nb;k++)m->b[k].reach=false;
  for(uint32_t k=0;k<m->nf;k++)m->f[k].called=m->f[k].id==m->entry;
  for(bool ch=true;ch;){
   ch=false;
   for(uint32_t q=0;q<m->nf;q++){
    if(!m->f[q].called||m->b[m->f[q].first].reach)continue;
    uint32_t sp=0;ch=true;m->b[m->f[q].first].reach=true;m->stack[sp++]=m->f[q].first;
    while(sp){
     const p96_block *b=&m->b[m->stack[--sp]];
     for(size_t i=b->at;i<=b->term;i+=P96_LEN(m,i))if(P96_OP(m,i)==57)
      for(uint32_t g=0;g<m->nf;g++)if(m->f[g].id==m->w[i+3])m->f[g].called=true;
     for(uint32_t j=0,s;(s=p96_succ(m,b,j,true));j++)if(!m->b[m->blk[s]-1].reach)m->b[m->blk[s]-1].reach=true,m->stack[sp++]=m->blk[s]-1;
    }
   }
  }
  for(uint32_t k=0;k<m->nb;k++){
   p96_block *b=&m->b[k];uint32_t op=P96_OP(m,b->term);
   if(!b->reach)continue;
   if((op==250||op==251)&&(m->flag[m->w[b->term+1]]&P96_F_DIV)&&!(m->flag[m->w[b->term+1]]&P96_F_CONST)){
    uint32_t stop=b->merge?b->merge:p96_loop_merge(m,k);bool leaves=false;
    if(p96_spread(m,k,stop,&leaves))again=true;
    if(stop&&!m->b[m->blk[stop]-1].joined)m->b[m->blk[stop]-1].joined=again=true;
    if(leaves&&stop){   /* some threads may have returned: nothing after is run by all */
     p96_block *s=&m->b[m->blk[stop]-1];bool x=false;
     if(!s->div)s->div=again=true;
     if(p96_spread(m,m->blk[stop]-1,0,&x))again=true;
    }
   }
   if(b->div)for(size_t i=b->at;i<=b->term;i+=P96_LEN(m,i))if(P96_OP(m,i)==57)
    for(uint32_t g=0;g<m->nf;g++)if(m->f[g].id==m->w[i+3]&&!m->f[g].div){
     m->f[g].div=again=true;
     for(uint32_t j=0;j<m->f[g].count;j++)m->b[m->f[g].first+j].div=true;
    }
  }
 }
}
static inline void p96_free(p96_mod *m){
 free(m->def);free(m->val);free(m->flag);free(m->blk);free(m->vdiv);free(m->mark);free(m->b);free(m->stack);
}
static inline const char *p96_parse(p96_mod *m,const uint32_t *w,size_t n){
 if(n<5||n>(8u<<20)||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return "not SPIR-V";
 m->w=w;m->n=n;m->bound=w[3];
 m->def=calloc(m->bound,4);m->val=calloc(m->bound,4);m->flag=calloc(m->bound,1);m->blk=calloc(m->bound,4);
 m->vdiv=calloc(m->bound,1);m->mark=calloc(m->bound,1);
 if(!m->def||!m->val||!m->flag||!m->blk||!m->vdiv||!m->mark)return "memory";
 uint32_t entries=0,size_id=0;
 for(size_t i=5;i<n;){
  uint32_t op=w[i]&0xffff,len=w[i]>>16;
  if(!len||len>n-i)return "bad instruction";
  if(op==15){entries++;if(len<4||w[i+1]!=5)return "not compute";m->entry=w[i+2];}
  else if(op==16&&len>=6&&w[i+2]==17){
   uint64_t l=(uint64_t)w[i+3]*w[i+4]*w[i+5];if(!l||l>4096)return "group size";
   m->local=(uint32_t)l;
  }else if(op==331)return "group size by id";
  else if(op==71&&len>=3){
   if(w[i+1]>=m->bound)return "bad id";
   if(w[i+2]==3)m->mark[w[i+1]]|=1;                                    /* BufferBlock */
   if(w[i+2]==11&&len>=4){
    if(w[i+3]>=24&&w[i+3]<=26){if(w[i+3]==25)size_id=w[i+1];else m->mark[w[i+1]]|=2;}
    if(w[i+3]==38||w[i+3]==40)return "addresses whole subgroups";
    int k=p96_builtin(w[i+3]);if(k>=0)m->bi[k]=w[i+1];
   }
  }else if(op==54){
   if(!m->first_fn)m->first_fn=i;
   if(m->nf==P96_FNS)return "too many functions";
   if(len!=5||w[i+2]>=m->bound)return "bad id";
   m->f[m->nf++]=(p96_fn){.id=w[i+2],.first=m->nb};
   if(m->def[w[i+2]])return "id defined twice";
   m->def[w[i+2]]=(uint32_t)i;
  }else if(op==248){if(len!=2||w[i+1]>=m->bound||!m->nf)return "bad label";m->nb++;}
  else if(m->first_fn&&((op>=349&&op<=366)||(op>=340&&op<=344)||(op>=333&&op<=338)||(op>=4421&&op<=4432)))return "subgroup operation";
  i+=len;
 }
 if(entries!=1||!m->local||!m->nf||!m->nb)return "shape";
 m->b=calloc(m->nb,sizeof *m->b);m->stack=malloc((size_t)m->nb*4+4);
 if(!m->b||!m->stack)return "memory";
 uint32_t k=0,fn=0;p96_block *b=NULL;bool in=false;
 for(size_t i=5;i<n;i+=w[i]>>16){
  uint32_t op=w[i]&0xffff,len=w[i]>>16;
  if(op==54){in=true;fn=0;while(m->f[fn].id!=w[i+2])fn++;continue;}
  if(op==56){if(b)return "open block";in=false;continue;}
  if(!in){   /* global: types, constants, variables */
   uint32_t id=0;
   if((op>=19&&op<=39))id=len>1?w[i+1]:0;
   else if(((op>=41&&op<=52)||op==59||op==1)&&len>2)id=w[i+2];
   if(id>=m->bound)return "bad id";
   if(id&&m->def[id])return "id defined twice";
   if(id)m->def[id]=(uint32_t)i;
   if(op==41)p96_know(m,id,1);else if(op==42)p96_know(m,id,0);
   else if(op==43&&len==4)p96_know(m,id,w[i+3]);
   else if(op==46&&len==3)p96_know(m,id,0);
   continue;
  }
  if(op==55){if(len!=3||w[i+2]>=m->bound||m->def[w[i+2]])return "bad id";m->def[w[i+2]]=5;continue;}   /* (parameter: flagged below) */
  if(op==248){
   if(b)return "open block";
   if(m->blk[w[i+1]]||m->def[w[i+1]])return "id defined twice";
   b=&m->b[k];b->label=w[i+1];b->at=i;b->fn=fn;m->blk[w[i+1]]=++k;m->f[fn].count++;continue;
  }
  if(op==8||op==317)continue;
  if(!b)return "outside a block";
  if(op==247){if(len<3)return "bad merge";b->merge=w[i+1];}
  else if(op==246){if(len<4)return "bad merge";b->merge=w[i+1];b->cont=w[i+2];}
  else if((op>=249&&op<=255)||op==4416||op==5380){b->term=i;b=NULL;}
  else{
   static const uint8_t none[]={62,63,64};bool res=len>2&&op!=99&&op!=224&&op!=225&&op!=228&&op!=256&&op!=257&&op!=0;
   for(unsigned j=0;j<sizeof none;j++)if(op==none[j])res=false;
   if(res){
    if(w[i+2]>=m->bound||w[i+1]>=m->bound)return "bad id";
    if(m->def[w[i+2]])return "id defined twice";
    m->def[w[i+2]]=(uint32_t)i;
    if(op==57)for(uint32_t j=3;j<len;j++)if(w[i+j]>=m->bound)return "bad id";
   }
  }
 }
 if(size_id){   /* WorkgroupSize overrides LocalSize: a plain constant is read, a specialized one is not known here */
  size_t d=m->def[size_id];uint64_t l=1;
  if(!d||(w[d]&0xffff)!=44||(w[d]>>16)!=6)return "group size by id";
  for(int j=3;j<6;j++){uint32_t v;if(w[d+j]>=m->bound||!p96_known(m,w[d+j],&v)||!v||v>4096)return "group size by id";l*=v;}
  if(l>4096)return "group size";
  m->local=(uint32_t)l;
 }
 for(uint32_t j=0;j<m->nf;j++)if(!m->f[j].count)return "a function without a body";
 /* every id the analysis follows is inside the table; every edge has a block */
 for(uint32_t j=0;j<m->nb;j++){
  const uint32_t *t=w+m->b[j].term;uint32_t op=t[0]&0xffff,len=t[0]>>16;
  if(!m->b[j].term)return "open block";
  if((op==249&&len<2)||(op==250&&len<4)||(op==251&&(len<3||!(len&1u))))return "bad branch";
  if((op==250||op==251)&&t[1]>=m->bound)return "bad id";
  if(op==251){
   uint32_t ty=p96_word(m,t[1],1);
   if(p96_opof(m,ty)!=21||p96_word(m,ty,2)!=32)return "wide switch";
  }
  for(uint32_t q=0,s;(s=p96_succ(m,&m->b[j],q,false));q++)if(s>=m->bound||!m->blk[s])return "bad branch";
  if((m->b[j].merge&&(m->b[j].merge>=m->bound||!m->blk[m->b[j].merge]))||
     (m->b[j].cont&&(m->b[j].cont>=m->bound||!m->blk[m->b[j].cont])))return "bad merge";
 }
 for(size_t i=m->first_fn;i<n;i+=w[i]>>16){
  uint32_t op=w[i]&0xffff,len=w[i]>>16;
  static const struct{uint16_t op;uint8_t len;}need[]={{61,4},{62,3},{65,4},{66,4},{83,4},{124,4},{168,4},{169,6},{339,5},{345,6},{346,6},{347,6},{348,6},{81,4},{82,5},{79,5},{88,7},{95,5},{12,5},{57,4}};
  for(unsigned q=0;q<sizeof need/sizeof *need;q++)if(op==need[q].op&&len<need[q].len)return "short instruction";
  if((op==61&&w[i+3]>=m->bound)||(op==62&&(w[i+1]>=m->bound||w[i+2]>=m->bound)))return "bad id";
  if(op==224&&len!=4)return "short instruction";
  if(op==65||op==66)for(uint32_t j=3;j<len;j++)if(w[i+j]>=m->bound)return "bad id";
  if(op==245)for(uint32_t j=3;j<len;j+=2)if(w[i+j]>=m->bound)return "bad id";
  if(op==83||op==124||op==168||op==169||op==81||op==88||op==95||(op>=339&&op<=348)||(len==5&&op>=126&&op<=205))
   for(uint32_t j=3;j<(op==81?4u:op==88||op==95?5u:len);j++)if(w[i+j]>=m->bound)return "bad id";
 }
 for(uint32_t i=0;i<m->bound;i++)if(m->def[i]==5)m->def[i]=0,m->flag[i]|=P96_F_DIV;   /* parameters: unknown */
 return NULL;
}
/* id of a type instruction equal to {op,a,b}, or 0 */
static inline uint32_t p96_type(const p96_mod *m,uint32_t op,uint32_t a,uint32_t b,uint32_t len){
 for(size_t i=5;i<m->first_fn;i+=P96_LEN(m,i))
  if(P96_OP(m,i)==op&&P96_LEN(m,i)==len&&(len<3||m->w[i+2]==a)&&(len<4||m->w[i+3]==b))return m->w[i+1];
 return 0;
}
/* The rewritten module (malloc'd), or NULL with *why. shared: workgroup bytes the module has; *added: bytes more. */
static inline uint32_t *p96_warp(const uint32_t *w,size_t n,size_t *on,uint32_t shared,uint32_t *added,const char **why){
 p96_mod *m=calloc(1,sizeof *m);p96_vec o={0};uint32_t *ret=NULL;const char *e="memory";
 *on=0;*added=0;
 if(!m)goto done;
 if((e=p96_parse(m,w,n)))goto done;
 uint32_t sites=0;
 for(int k=0;k<P96_INDEX;k++)sites+=m->bi[k]!=0;
 for(size_t i=m->first_fn;i<n;i+=P96_LEN(m,i))sites+=P96_OP(m,i)==339||(P96_OP(m,i)>=345&&P96_OP(m,i)<=348);
 e="no subgroup operation";if(!sites)goto done;
 const uint32_t u32=p96_type(m,21,32,0,4);uint32_t v4=u32?p96_type(m,23,u32,4,4):0,bt=p96_type(m,20,0,0,2);
 e="no uint";if(!u32)goto done;
 p96_flow(m);
 e="memory";if(m->oom)goto done;
 /* each operation: run by the whole group, or never */
 for(uint32_t k=0;k<m->nb;k++){
  const p96_block *b=&m->b[k];
  if(!b->reach)continue;
  for(size_t i=b->at;i<=b->term;i+=P96_LEN(m,i)){
   uint32_t op=P96_OP(m,i),c;bool sg=op==339||(op>=345&&op<=348);
   if(op==224&&p96_known(m,w[i+1],&c)&&c==3)sg=true;
   if(!sg)continue;
   if(b->div){e=op==339?"a ballot some threads skip":op==224?"a subgroup barrier some threads skip":"a shuffle some threads skip";goto done;}
   if(op>=345){
    uint32_t t=p96_opof(m,w[i+1]);
    if((t!=21&&t!=22)||p96_word(m,w[i+1],2)!=32){e="a shuffle of another type";goto done;}
   }
  }
 }
 for(size_t i=m->first_fn;i<n;i+=P96_LEN(m,i)){   /* uses of the lane inputs: plain loads, one mask word at a time */
  uint32_t op=P96_OP(m,i),len=P96_LEN(m,i);
  if(op==15||op==5||op==71||(op>=249&&op<=251)||op==246||op==247||op==248)continue;
  for(int k=0;k<P96_INDEX;k++)if(m->bi[k])for(uint32_t j=1;j<len;j++)if(w[i+j]==m->bi[k]){
   uint32_t c;
   if(op==61&&j==3&&k<P96_EQ&&w[i+1]==u32)continue;
   if((op==65||op==66)&&j==3&&k>=P96_EQ&&len==5&&p96_known(m,w[i+4],&c)){m->mark[w[i+2]]|=4;continue;}
   if((op==43)||(j>3&&op!=62&&op!=57&&op!=80)||(op==81&&j>3))continue;   /* a literal that happens to have the number */
   e="an unusual use of a lane input";goto done;
  }
 }
 for(int k=0;k<P96_INDEX;k++)if(m->bi[k])m->mark[m->bi[k]]|=8;
 const uint32_t groups=(m->local+63u)/64u,words=groups*66u;   /* a row of 64 values and the two ballot words, by subgroup */
 e="shared memory";if(shared>P96_SHARED_MAX||words*4u>P96_SHARED_MAX-shared)goto done;
 uint32_t nb=m->bound;
 const uint32_t mk_v4=v4?0:nb++,mk_b=bt?0:nb++;if(!v4)v4=mk_v4;if(!bt)bt=mk_b;
 uint32_t pi=p96_type(m,32,1,u32,4),pw=p96_type(m,32,4,u32,4);
 const uint32_t mk_pi=pi?0:nb++,mk_pw=pw?0:nb++;if(!pi)pi=mk_pi;if(!pw)pw=mk_pw;
 const uint32_t c0=nb,c1=nb+1,c2=nb+2,c5=nb+3,c31=nb+4,c63=nb+5,cn63=nb+6,cff=nb+7,csem=nb+8,crow=nb+9,cbal=nb+10,c64=nb+11,
  arr=nb+12,parr=nb+13,xs=nb+14,full=nb+15;nb+=16;
 uint32_t lii=m->bi[P96_INDEX];const bool mk_lii=!lii;if(mk_lii)lii=nb++;
 const bool all_iface=w[1]>=0x00010400u;
 p96_put(&o,w,5);
 bool deco=false;uint32_t blk=0;
#define ID() (nb++)
#define BAR() P96_EMIT(&o,224,c2,c2,csem)
 for(size_t i=5;i<n;i+=P96_LEN(m,i)){
  const uint32_t *x=w+i;const uint32_t op=x[0]&0xffff,len=x[0]>>16;
  if(op==15){
   size_t at=o.n;uint32_t j=3;
   while(j<len&&(x[j]>>24&&x[j]>>16&255&&x[j]>>8&255&&x[j]&255))j++;   /* the name, to its last word */
   if(++j>len)j=len;
   p96_put(&o,x,j);
   for(;j<len;j++)if(x[j]>=m->bound||!(m->mark[x[j]]&8))p96_put(&o,x+j,1);   /* without the lane inputs, unused from here on */
   if(mk_lii)p96_put(&o,&lii,1);
   if(all_iface)p96_put(&o,&xs,1);
   if(!o.bad)o.w[at]=(uint32_t)(o.n-at)<<16|15u;
   continue;
  }
  if((op==5||op==71)&&len>1&&x[1]<m->bound&&m->mark[x[1]]&12)continue;   /* names of what is dropped below */
  if(op==59&&i<m->first_fn&&len>2&&m->mark[x[2]]&8)continue;
  if(!deco&&op>=19&&op<=39){deco=true;if(mk_lii)P96_EMIT(&o,71,lii,11,29);}
  if(i==m->first_fn){
   if(mk_b)P96_EMIT(&o,20,bt);
   if(mk_v4)P96_EMIT(&o,23,v4,u32,4);
   if(mk_pi)P96_EMIT(&o,32,pi,1,u32);
   if(mk_pw)P96_EMIT(&o,32,pw,4,u32);
   const uint32_t cs[][2]={{c0,0},{c1,1},{c2,2},{c5,5},{c31,31},{c63,63},{cn63,~63u},{cff,~0u},{csem,0x108},{crow,words},{cbal,groups*64u},{c64,64}};
   for(unsigned k=0;k<sizeof cs/sizeof *cs;k++)P96_EMIT(&o,43,u32,cs[k][0],cs[k][1]);
   P96_EMIT(&o,28,arr,u32,crow);P96_EMIT(&o,32,parr,4,arr);P96_EMIT(&o,59,parr,xs,4);
   P96_EMIT(&o,44,v4,full,cff,cff,c0,c0);
   if(mk_lii)P96_EMIT(&o,59,pi,lii,1);
  }
  if(op==248)blk=m->blk[x[1]];
  if(i<m->first_fn||!blk){p96_put(&o,x,len);continue;}
  const p96_block *b=&m->b[blk-1];
  uint32_t c;
  if(op==224&&p96_known(m,x[1],&c)&&c==3){if(b->reach)BAR();else p96_put(&o,x,len);continue;}
  if((op==65||op==66)&&len==5){
   int k=P96_EQ;while(k<P96_INDEX&&!(m->bi[k]&&x[3]==m->bi[k]))k++;
   if(k<P96_INDEX)continue;   /* its loads are computed below */
  }
  if(op==61){
   uint32_t root=x[3],word=0;int k=0;
   if((p96_opof(m,root)==65||p96_opof(m,root)==66)&&P96_LEN(m,m->def[root])==5&&p96_known(m,p96_word(m,root,4),&c))word=c,root=p96_word(m,root,3);
   while(k<P96_INDEX&&!(m->bi[k]&&root==m->bi[k]))k++;
   if(k==P96_SIZE){P96_EMIT(&o,83,x[1],x[2],c64);continue;}
   if(k<P96_INDEX){
    const uint32_t l=ID();P96_EMIT(&o,61,u32,l,lii);
    if(k==P96_LANE){P96_EMIT(&o,199,u32,x[2],l,c63);continue;}
    if(word>1){P96_EMIT(&o,83,x[1],x[2],c0);continue;}
    /* lane bit, its word (0/1), the bits below it in that word */
    const uint32_t s=ID(),h=ID(),bit=ID(),low=ID(),same=ID(),eq=ID(),above=ID(),lt0=ID(),lt=ID(),le=ID(),cw=word?c1:c0;
    P96_EMIT(&o,199,u32,s,l,c31);
    const uint32_t l6=ID();P96_EMIT(&o,199,u32,l6,l,c63);
    P96_EMIT(&o,194,u32,h,l6,c5);
    P96_EMIT(&o,196,u32,bit,c1,s);P96_EMIT(&o,130,u32,low,bit,c1);
    P96_EMIT(&o,170,bt,same,h,cw);P96_EMIT(&o,169,u32,eq,same,bit,c0);
    P96_EMIT(&o,172,bt,above,h,cw);P96_EMIT(&o,169,u32,lt0,above,cff,c0);
    P96_EMIT(&o,169,u32,lt,same,low,lt0);P96_EMIT(&o,197,u32,le,lt,eq);
    if(k==P96_EQ)P96_EMIT(&o,83,x[1],x[2],eq);
    else if(k==P96_LT)P96_EMIT(&o,83,x[1],x[2],lt);
    else if(k==P96_LE)P96_EMIT(&o,83,x[1],x[2],le);
    else P96_EMIT(&o,200,x[1],x[2],k==P96_GE?lt:le);
    continue;
   }
  }
  if(op==339){
   if(!b->reach){   /* never run: any value will do, without a barrier */
    P96_EMIT(&o,83,x[1],x[2],full);continue;}
   if(m->flag[x[2]]&P96_F_CONST){P96_EMIT(&o,83,x[1],x[2],full);continue;}
   const uint32_t l=ID(),wi=ID(),wa=ID(),p=ID(),s=ID(),bit=ID(),vote=ID(),old=ID(),sg=ID(),two=ID(),a0=ID(),a1=ID(),p0=ID(),p1=ID(),r0=ID(),r1=ID();
   P96_EMIT(&o,61,u32,l,lii);P96_EMIT(&o,194,u32,wi,l,c5);P96_EMIT(&o,128,u32,wa,cbal,wi);
   P96_EMIT(&o,65,pw,p,xs,wa);
   P96_EMIT(&o,228,p,c2,c0,c0);BAR();
   P96_EMIT(&o,199,u32,s,l,c31);P96_EMIT(&o,196,u32,bit,c1,s);P96_EMIT(&o,169,u32,vote,x[4],bit,c0);
   P96_EMIT(&o,241,u32,old,p,c2,c0,vote);BAR();
   P96_EMIT(&o,194,u32,sg,wi,c1);P96_EMIT(&o,196,u32,two,sg,c1);   /* the subgroup's first word */
   P96_EMIT(&o,128,u32,a0,cbal,two);P96_EMIT(&o,128,u32,a1,a0,c1);
   P96_EMIT(&o,65,pw,p0,xs,a0);P96_EMIT(&o,65,pw,p1,xs,a1);
   P96_EMIT(&o,61,u32,r0,p0);P96_EMIT(&o,61,u32,r1,p1);BAR();
   P96_EMIT(&o,80,x[1],x[2],r0,r1,c0,c0);
   continue;
  }
  if(op>=345&&op<=348){
   if(!b->reach){P96_EMIT(&o,83,x[1],x[2],x[4]);continue;}
   const uint32_t l=ID(),p=ID(),row=ID(),q=ID(),r=ID();uint32_t v=x[4],src=x[5];
   P96_EMIT(&o,61,u32,l,lii);
   if(x[1]!=u32){v=ID();P96_EMIT(&o,124,u32,v,x[4]);}
   P96_EMIT(&o,65,pw,p,xs,l);P96_EMIT(&o,62,p,v);BAR();
   if(op!=345){const uint32_t t=ID();P96_EMIT(&o,op==346?198:op==347?130:128,u32,t,l,x[5]);src=t;}
   const uint32_t in=ID(),at=ID();
   P96_EMIT(&o,199,u32,in,src,c63);P96_EMIT(&o,199,u32,row,l,cn63);P96_EMIT(&o,197,u32,at,row,in);
   P96_EMIT(&o,65,pw,q,xs,at);P96_EMIT(&o,61,u32,r,q);BAR();
   P96_EMIT(&o,x[1]==u32?83:124,x[1],x[2],r);
   continue;
  }
  p96_put(&o,x,len);
 }
#undef ID
#undef BAR
 e="memory";if(o.bad)goto done;
 o.w[3]=nb;*added=words*4u;*on=o.n;ret=o.w;o.w=NULL;e=NULL;
done:
 free(o.w);if(m)p96_free(m);
 free(m);
 *why=e;return ret;
}
#endif
