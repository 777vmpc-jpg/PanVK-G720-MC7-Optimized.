/* SPDX-License-Identifier: GPL-3.0-or-later
 * P95 (118.40.173): every FC 27 pixel shader that can be blended with a second
 * source gets its dual-source module.
 *
 * NVN feeds colour output 1 to target 0's SRC1 blend factors. The host does it
 * only for shaders in the game profile's dual_want.tsv (8 for FC 27); for any
 * other it reads SRC1 as zero before Vulkan sees the blend: SRC1_COLOR becomes
 * ZERO, ONE_MINUS_SRC1_COLOR becomes ONE. Light is then added without
 * attenuating, or replaces, what is behind. The host's own profile of another
 * game records that defect as "the match scene washed out to white" and fixes
 * it by listing all shaders of this shape. P91 supplied one shader; the host
 * stops naming missing ones after 16 lines, so others cannot be ruled out.
 *
 * Here: a private copy of the pack's library in which every pixel shader that
 * writes exactly float colours 0 and 1 also has MOD_DUAL. The host picks that
 * module only when target 0 really blends with a SRC1 factor, so a shader
 * never blended this way only costs library size. The original is never
 * written. Any doubt: the original library stays in use.
 *
 * P96 (118.40.174): the same copy can carry a compute shader's base module with
 * its 32-lane warps kept (mc7_p96_warp32.h): FC's luminance histogram and its
 * reduction by default, every compute shader with subgroup operations on request.
 */
#ifndef MC7_P95_DUAL_ALL_H
#define MC7_P95_DUAL_ALL_H
#include "mc7_p91_shlib.h"
#include <pthread.h>
#include <stdatomic.h>
#include "mc7_p101_tone.h"
#include <sys/statvfs.h>
#define P95_MAGIC UINT64_C(0x3131353950434d37)
#define P95_THREADS 4
/* FC 27's exposure: the 256-bin histogram of 16x16 tiles, and its reduction */
#define P96_KEY_HIST UINT64_C(0xa1181f933d1a660e)
#define P96_KEY_REDUCE UINT64_C(0x595d7a47ad27b74b)
#define P98_KEY_BINS UINT64_C(0x0e63b702d529782e)
typedef uint32_t *(*p96_transform)(const uint32_t *,size_t,size_t *,uint32_t shared,uint32_t *added);
typedef struct {
 uint64_t magic,src_size,src_ino; int64_t src_sec,src_nsec;
 uint32_t made,refused; uint64_t tables; uint32_t warped,mode;
} p95_stamp;
_Static_assert(sizeof(p95_stamp)==64,"stamp");
typedef struct { uint32_t entry; uint8_t *data; uint32_t size,stored,added; uint8_t codec,variant; } p95_job;
typedef struct {
 const uint8_t *blob; const p91_entry *e; const p91_mod *m;
 p95_job *jobs; uint32_t n; atomic_uint next; atomic_bool oom; p91_transform transform,tone; p96_transform warp;
} p95_work;
static inline uint64_t p95_hash(const uint8_t *p,size_t n){
 uint64_t h=UINT64_C(1469598103934665603);size_t i=0;
 for(;i+8<=n;i+=8){uint64_t w;memcpy(&w,p+i,8);h=(h^w)*UINT64_C(0x9E3779B97F4A7C15);h^=h>>29;}
 for(;i<n;i++)h=(h^p[i])*UINT64_C(1099511628211);
 return h;
}
/* The base module of an entry that needs MOD_DUAL, or NULL. */
static inline const p91_mod *p95_base(const p91_entry *e,const p91_mod *m){
 if(e->stage!=4||e->fout_mask!=3||(e->fout_types&15u)||e->count==255)return NULL;
 const p91_mod *b=NULL;
 for(unsigned i=0;i<e->count;i++){
  if(m[e->mod+i].variant==3)return NULL;
  if(m[e->mod+i].variant==0)b=&m[e->mod+i];
 }
 return b&&b->size<=(4u<<20)?b:NULL;
}
/* The base module of a compute entry P96 rewrites. mode: 0 none, 1 the exposure pair, 2 all with subgroup operations. */
static inline const p91_mod *p96_base(const p91_entry *e,const p91_mod *m,uint32_t mode){
 if(!mode||e->stage!=5||!(e->flags&4u)||(mode==1&&e->key!=P96_KEY_HIST&&e->key!=P96_KEY_REDUCE&&e->key!=P98_KEY_BINS))return NULL;
 for(unsigned i=0;i<e->count;i++)if(m[e->mod+i].variant==0)return m[e->mod+i].size<=(4u<<20)?&m[e->mod+i]:NULL;
 return NULL;
}
/* P101 (mc7_p101_tone.h): the base module of the pixel shader that ends the HDR picture, with P101_MODE in mode. */
#define P101_MODE 0x10u
static inline const p91_mod *p101_base(const p91_entry *e,const p91_mod *m,uint32_t mode){
 if(!(mode&P101_MODE)||e->stage!=4||e->key!=P101_KEY_TONE)return NULL;
 for(unsigned i=0;i<e->count;i++)if(m[e->mod+i].variant==0)return m[e->mod+i].size<=(4u<<20)?&m[e->mod+i]:NULL;
 return NULL;
}
/* The module that is replaced in place: P96's or P101's. */
static inline const p91_mod *p95_swap(const p91_entry *e,const p91_mod *m,uint32_t mode){
 const p91_mod *b=p96_base(e,m,mode&0xfu);return b?b:p101_base(e,m,mode);
}
/* A module's words (malloc'd), or NULL. */
static inline uint32_t *p95_words(const uint8_t *blob,const p91_mod *b,bool *oom){
 const uint8_t *raw=blob+(((uint64_t)b->hi<<32)|b->off);uint32_t *w=malloc(b->size);
 if(!w){*oom=true;return NULL;}
 if(b->codec==0)memcpy(w,raw,b->size);
 else if(ZSTD_decompress(w,b->size,raw,b->stored)!=b->size){free(w);return NULL;}
 return w;
}
static void *p95_worker(void *arg){
 p95_work *w=arg;
 for(;;){
  uint32_t i=atomic_fetch_add(&w->next,1);
  if(i>=w->n)return NULL;
  p95_job *j=&w->jobs[i];
  const p91_entry *e=&w->e[j->entry];
  const p91_mod *b=j->variant?p95_base(e,w->m):p95_swap(e,w->m,2|P101_MODE);
  if(!b)continue;
  bool oom=false;size_t dn=0;uint8_t *z=NULL;uint32_t *base=p95_words(w->blob,b,&oom),*dual;
  if(!base){if(oom)atomic_store(&w->oom,true);continue;}
  dual=j->variant?w->transform(base,b->size/4,&dn):e->stage==4?w->tone(base,b->size/4,&dn):w->warp(base,b->size/4,&dn,e->shared,&j->added);free(base);
  if(!dual)continue;   /* not this shape after all, or refused by the validator: as before */
  if(dn<5||dn>(4u<<20)/4+16||dual[0]!=0x07230203u){free(dual);continue;}
  size_t cap=ZSTD_compressBound(dn*4);z=malloc(cap);
  size_t zn=z?ZSTD_compress(z,cap,dual,dn*4,3):0;
  j->size=(uint32_t)(dn*4);
  if(z&&!ZSTD_isError(zn)&&zn&&zn<dn*4){
   uint8_t *fit=realloc(z,zn);j->data=fit?fit:z;j->stored=(uint32_t)zn;j->codec=1;free(dual);
  }else{free(z);j->data=(uint8_t *)dual;j->stored=j->size;j->codec=0;}
 }
}
/* A finished library made from exactly this source file? */
static inline bool p95_reuse(const char *dst,const struct stat *st,uint32_t mode,uint32_t *made,uint32_t *warped){
 int fd=open(dst,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return false;
 struct stat os;bool ok=false;uint8_t *p=MAP_FAILED;const p91_header *h=NULL;p95_stamp s;size_t n=0;
 if(fstat(fd,&os)||!S_ISREG(os.st_mode)||os.st_size<(off_t)(128+sizeof s)||os.st_size>P91_MAX)goto done;
 n=(size_t)os.st_size;p=mmap(NULL,n,PROT_READ,MAP_PRIVATE,fd,0);
 if(p==MAP_FAILED||!p91_valid_as(p,n,&h,false)||h->off+h->size!=n||h->size<sizeof s)goto done;
 memcpy(&s,p+n-sizeof s,sizeof s);
 ok=s.magic==P95_MAGIC&&s.mode==mode&&s.src_size==(uint64_t)st->st_size&&s.src_ino==(uint64_t)st->st_ino&&
  s.src_sec==(int64_t)st->st_mtim.tv_sec&&s.src_nsec==(int64_t)st->st_mtim.tv_nsec&&
  s.tables==p95_hash(p,(size_t)h->off);
 if(ok)*made=s.made,*warped=s.warped;
done:
 if(p!=MAP_FAILED)munmap(p,n);
 close(fd);return ok;
}
/* say(entry, words, n) for the base module of each of these compute (or P101 pixel) shaders the pack has; how many, or -1. */
static inline int p96_visit(const char *src,const uint64_t *keys,unsigned nk,void (*say)(const p91_entry *,const uint32_t *,size_t)){
 int seen=0;struct stat st;const int fd=open(src,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return -1;
 uint8_t *p=MAP_FAILED;const p91_header *h=NULL;
 if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>=128&&st.st_size<=P91_MAX)p=mmap(NULL,(size_t)st.st_size,PROT_READ,MAP_PRIVATE,fd,0);
 close(fd);if(p==MAP_FAILED)return -1;
 if(p91_valid_as(p,(size_t)st.st_size,&h,false)){
  const p91_entry *e=(const p91_entry *)(p+h->eo);const p91_mod *m=(const p91_mod *)(p+h->mo);
  for(uint32_t i=0;i<h->ec;i++){
   unsigned k=0;while(k<nk&&keys[k]!=e[i].key)k++;
   if(k==nk)continue;
   const p91_mod *b=p95_swap(&e[i],m,2|P101_MODE);bool oom=false;if(!b)continue;
   uint32_t *w=p95_words(p+h->off,b,&oom);if(!w)continue;
   say(&e[i],w,b->size/4);free(w);seen++;
  }
 }else seen=-1;
 munmap(p,(size_t)st.st_size);return seen;
}
/* 1 = private library ready (*made dual modules added, *warped compute modules
 * replaced, *fresh when built now);
 * 0 = nothing to add; -1 = IO, memory, space or an unexpected pack;
 * -2 = every candidate refused. */
static inline int p95_rewrite(const char *src,const char *dst,p91_transform transform,
 p91_transform tone,p96_transform warp,uint32_t mode,uint32_t *made,uint32_t *refused,uint32_t *warped,bool *fresh){
 int rc=-1,fd=-1,out=-1;struct stat st,after;uint8_t *p=MAP_FAILED;size_t n=0;
 const p91_header *h=NULL;p91_entry *en=NULL;p91_mod *nm=NULL;p95_job *jobs=NULL;uint8_t *head=NULL;
 uint32_t cand=0;char tmp[4096]="";
 const uint32_t stamp=mode;mode&=0xffu;   /* higher bits only tell libraries apart */
 *made=*refused=*warped=0;*fresh=false;
 fd=open(src,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
 if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<128||st.st_size>P91_MAX)goto done;
 if(p95_reuse(dst,&st,stamp,made,warped)){rc=1;goto done;}
 n=(size_t)st.st_size;p=mmap(NULL,n,PROT_READ,MAP_PRIVATE,fd,0);
 if(p==MAP_FAILED||!p91_valid_as(p,n,&h,false))goto done;
 const p91_entry *e=(const p91_entry *)(p+h->eo);const p91_mod *m=(const p91_mod *)(p+h->mo);
 uint32_t extra=0;
 for(uint32_t i=0;i<h->ec;i++)if(p95_base(&e[i],m)||p95_swap(&e[i],m,mode)){cand++;extra+=e[i].count+1u;}
 if(!cand){rc=0;goto done;}
 jobs=calloc(cand,sizeof *jobs);if(!jobs)goto done;
 for(uint32_t i=0,k=0;i<h->ec;i++){
  const bool dual=p95_base(&e[i],m)!=NULL;
  if(dual||p95_swap(&e[i],m,mode))jobs[k++]=(p95_job){.entry=i,.variant=dual?3:0};
 }
 p95_work w={.blob=p+h->off,.e=e,.m=m,.jobs=jobs,.n=cand,.transform=transform,.tone=tone,.warp=warp};
 pthread_t t[P95_THREADS];unsigned nt=0;
 while(nt<P95_THREADS-1&&!pthread_create(&t[nt],NULL,p95_worker,&w))nt++;
 p95_worker(&w);
 for(unsigned i=0;i<nt;i++)pthread_join(t[i],NULL);
 if(atomic_load(&w.oom))goto done;
 for(uint32_t i=0;i<cand;i++){
  if(jobs[i].variant){if(jobs[i].data)++*made;else ++*refused;}else if(jobs[i].data)++*warped;
 }
 if(!*made&&!*warped){rc=-2;goto done;}
 /* New module runs go after the old table, so every untouched entry, binding
  * and blob offset keeps its value. */
 en=malloc((size_t)h->ec*64);nm=calloc((size_t)h->mc+extra,16);if(!en||!nm)goto done;
 memcpy(en,e,(size_t)h->ec*64);memcpy(nm,m,(size_t)h->mc*16);
 uint32_t mc=h->mc;uint64_t off=p91_align((size_t)h->size);
 for(uint32_t i=0;i<cand;i++){
  p95_job *j=&jobs[i];if(!j->data)continue;
  const p91_entry *o=&e[j->entry];
  const p91_mod add={.off=(uint32_t)off,.size=j->size,.stored=j->stored,.variant=j->variant,.codec=j->codec};
  en[j->entry].mod=mc;
  memcpy(nm+mc,m+o->mod,(size_t)o->count*16);
  if(j->variant){mc+=o->count;nm[mc++]=add;en[j->entry].count++;}
  else{nm[mc+(uint32_t)(p95_swap(o,m,2|P101_MODE)-(m+o->mod))]=add;mc+=o->count;en[j->entry].shared+=j->added;}
  off=p91_align((size_t)off+j->stored);
  if(off>P91_MAX)goto done;
 }
 p91_header nh=*h;
 nh.eo=128;nh.bo=nh.eo+nh.ec*64;nh.mo=nh.bo+nh.bc*24;nh.mc=mc;
 const size_t tables=(size_t)nh.mo+(size_t)mc*16;
 nh.off=p91_align(tables);nh.size=off+sizeof(p95_stamp);
 const uint64_t total=nh.off+nh.size;
 if(total>P91_MAX)goto done;
 head=calloc(1,(size_t)nh.off);if(!head)goto done;
 memcpy(head,&nh,128);memcpy(head+nh.eo,en,(size_t)nh.ec*64);
 memcpy(head+nh.bo,p+h->bo,(size_t)h->bc*24);memcpy(head+nh.mo,nm,(size_t)mc*16);
 int z=snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",dst);if(z<0||(size_t)z>=sizeof tmp){tmp[0]=0;goto done;}
 out=mkstemp(tmp);if(out<0){tmp[0]=0;goto done;}
 struct statvfs vs;   /* leave the phone at least 512 MiB */
 if(fstatvfs(out,&vs)||(uint64_t)vs.f_bavail*vs.f_frsize<total+(UINT64_C(512)<<20))goto done;
 static const uint8_t zero[16]={0};
 if(!p91_fullwrite(out,head,(size_t)nh.off)||!p91_fullwrite(out,p+h->off,(size_t)h->size)||
    !p91_fullwrite(out,zero,p91_align((size_t)h->size)-(size_t)h->size))goto done;
 for(uint32_t i=0;i<cand;i++)if(jobs[i].data&&
    (!p91_fullwrite(out,jobs[i].data,jobs[i].stored)||
     !p91_fullwrite(out,zero,p91_align(jobs[i].stored)-jobs[i].stored)))goto done;
 p95_stamp s={.magic=P95_MAGIC,.src_size=(uint64_t)st.st_size,.src_ino=(uint64_t)st.st_ino,
  .src_sec=st.st_mtim.tv_sec,.src_nsec=st.st_mtim.tv_nsec,.made=*made,.refused=*refused,.warped=*warped,.mode=stamp,
  .tables=p95_hash(head,(size_t)nh.off)};
 if(!p91_fullwrite(out,&s,sizeof s)||fstat(fd,&after)||after.st_size!=st.st_size||
    after.st_mtim.tv_sec!=st.st_mtim.tv_sec||after.st_mtim.tv_nsec!=st.st_mtim.tv_nsec||fsync(out))goto done;
 if(close(out)){out=-1;goto done;}
 out=-1;
 if(rename(tmp,dst))goto done;
 tmp[0]=0;
 /* Read back through the same checks a later start uses. */
 uint32_t back=0,wback=0;
 if(!p95_reuse(dst,&st,stamp,&back,&wback)||back!=*made||wback!=*warped){unlink(dst);goto done;}
 *fresh=true;rc=1;
done:
 if(out>=0)close(out);
 if(*tmp)unlink(tmp);
 if(jobs)for(uint32_t i=0;i<cand;i++)free(jobs[i].data);
 free(jobs);free(en);free(nm);free(head);
 if(p!=MAP_FAILED)munmap(p,n);
 if(fd>=0)close(fd);
 return rc;
}
#endif
