#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#define LOGI(...) ((void)0)
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include "mc7_dual_spv.h"
#include "mc7_p95_dual_all.h"
/* Real SPIR-V: argv[1] writes colours 0 and 1, argv[2] colours 0, 1 and 2;
 * argv[3] receives the dual module taken from the finished library. */
static uint32_t *load(const char *f,size_t *n){
 FILE *h=fopen(f,"rb");assert(h);fseek(h,0,SEEK_END);*n=(size_t)ftell(h);rewind(h);
 uint32_t *w=malloc(*n);assert(w&&fread(w,1,*n,h)==*n);fclose(h);return w;
}
static uint32_t *patch(const uint32_t *w,size_t n,size_t *on){return mc7_ds_patch(w,n,on);}
static uint32_t *none(const uint32_t *w,size_t n,size_t *on){(void)w;(void)n;(void)on;return NULL;}
/* stands for P96's rewrite: one more word (an OpNop), 40 bytes more shared memory */
static uint32_t *warp(const uint32_t *w,size_t n,size_t *on,uint32_t shared,uint32_t *added){
 assert(shared==1280);uint32_t *o=malloc((n+1)*4);assert(o);memcpy(o,w,n*4);o[n]=1u<<16;*on=n+1;*added=40;return o;
}
static uint32_t *nowarp(const uint32_t *w,size_t n,size_t *on,uint32_t shared,uint32_t *added){(void)w;(void)n;(void)on;(void)shared;(void)added;return NULL;}
static int seen;static void say(const p91_entry *e,const uint32_t *w,size_t n){assert(e->stage==5&&w[0]==0x07230203u&&n>5);seen++;}
static size_t toned;static void sayt(const p91_entry *e,const uint32_t *w,size_t n){assert(e->stage==4&&w[0]==0x07230203u);toned=n;}
static uint32_t *tone(const uint32_t *w,size_t n,size_t *on){uint32_t *o=malloc((n+1)*4);assert(o);memcpy(o,w,n*4);o[n]=1u<<16;*on=n+1;return o;}   /* one OpNop more */
static void save(const char *f,const void *b,size_t n){int fd=open(f,O_CREAT|O_TRUNC|O_WRONLY,0600);assert(fd>=0&&p91_fullwrite(fd,b,n));close(fd);}
int main(int argc,char **argv){
 assert(argc==4);size_t two,three;uint32_t *w2=load(argv[1],&two),*w3=load(argv[2],&three);
 char dir[]="/tmp/p95-test-XXXXXX";assert(mkdtemp(dir));
 char src[256],dst[256];snprintf(src,sizeof src,"%s/src",dir);snprintf(dst,sizeof dst,"%s/dst",dir);
 enum{E=64};   /* enough candidates to use every worker */
 p91_entry e[E+5]={0};p91_mod m[E+7]={0};uint8_t bind[24]={7};
 size_t cap=(E+7)*(two+three+64),at=0;uint8_t *blob=calloc(1,cap);assert(blob);unsigned want=0,mi=0;
 for(unsigned i=0;i<E;i++){
  e[i]=(p91_entry){.key=100+i,.stage=4,.count=1,.mod=mi,.fout_mask=3,.binds=1};
  const uint32_t *w=w2;size_t n=two;uint8_t codec=i&1;
  if(i==3)e[i].stage=0;                    /* a vertex shader */
  else if(i==4)e[i].fout_mask=7;           /* three colours */
  else if(i==5)e[i].fout_types=2u<<2;      /* an integer output */
  else if(i==6){w=w3;n=three;}             /* the table says two, the module writes three */
  else want++;
  size_t s=n;if(codec){s=ZSTD_compress(blob+at,cap-at,w,n,1);assert(!ZSTD_isError(s));}else memcpy(blob+at,w,n);
  m[mi++]=(p91_mod){.off=(uint32_t)at,.size=(uint32_t)n,.stored=(uint32_t)s,.codec=codec};at=p91_align(at+s);
  if(i==7){m[mi]=m[mi-1];m[mi++].variant=3;e[i].count=2;want--;} /* already dual */
 }
 /* compute shaders: the exposure pair, one more with subgroup operations, one without */
 static const uint64_t ck[4]={0x1000,P96_KEY_REDUCE,0x6000000000000000,P96_KEY_HIST};
 for(unsigned i=E;i<E+4;i++){
  e[i]=(p91_entry){.key=ck[i-E],.stage=5,.count=1,.mod=mi,.flags=i==E?0:4,.binds=1,.shared=1280,.local={256,1,1}};
  memcpy(blob+at,w2,two);m[mi++]=(p91_mod){.off=(uint32_t)at,.size=(uint32_t)two,.stored=(uint32_t)two};at=p91_align(at+two);
  if(i==E+3){m[mi]=m[mi-1];m[mi++].variant=4;e[i].count=2;}   /* also has the shuffle module */
 }
 /* P101's, one colour; the table is in the order of the keys */
 e[E+4]=(p91_entry){.key=P101_KEY_TONE,.stage=4,.count=1,.mod=mi,.fout_mask=1,.binds=1};
 memcpy(blob+at,w2,two);m[mi++]=(p91_mod){.off=(uint32_t)at,.size=(uint32_t)two,.stored=(uint32_t)two};at=p91_align(at+two);
 p91_header h={.magic=0x4b56534d,.version=1,.chain="077302b21a05",.vk_chain="cbe3ef255d8a",.game="0100C49025D3E000",
  .inputs="another-pack",.ec=E+5,.eo=128,.bc=1,.bo=128+64*(E+5),.mc=mi,.mo=128+64*(E+5)+24,.size=at};
 h.off=p91_align(h.mo+16u*mi);
 size_t n=h.off+at;uint8_t *f=calloc(1,n);assert(f);
 memcpy(f,&h,128);memcpy(f+h.eo,e,sizeof e);memcpy(f+h.bo,bind,24);memcpy(f+h.mo,m,16u*mi);memcpy(f+h.off,blob,at);
 save(src,f,n);
 uint32_t made=9,refused=9,warped=9;bool fresh=true;
 assert(p95_rewrite(src,dst,none,tone,nowarp,1,&made,&refused,&warped,&fresh)==-2&&made==0&&refused==want+1&&access(dst,F_OK));
 assert(p95_rewrite(src,dst,patch,tone,warp,1,&made,&refused,&warped,&fresh)==1&&fresh&&made==want&&refused==1&&warped==2);
 struct stat ds;assert(!stat(dst,&ds));
 int fd=open(dst,O_RDONLY);uint8_t *p=mmap(NULL,(size_t)ds.st_size,PROT_READ,MAP_PRIVATE,fd,0);close(fd);assert(p!=MAP_FAILED);
 const p91_header *nh;assert(p91_valid_as(p,(size_t)ds.st_size,&nh,false));
 const p91_entry *ne=(const p91_entry *)(p+nh->eo);const p91_mod *nm=(const p91_mod *)(p+nh->mo);
 size_t pn=0;uint32_t *exp=mc7_ds_patch(w2,two/4,&pn);assert(exp);
 assert(!memcmp(p+nh->off,blob,at)&&!memcmp(p+nh->bo,bind,24)&&!memcmp(nm,m,16u*mi));
 unsigned duals=0;
 for(unsigned i=0;i<E;i++){
  if(i>=3&&i<=7){assert(!memcmp(&ne[i],&e[i],64));continue;}
  p91_entry c=ne[i];assert(c.count==2);c.count=e[i].count;c.mod=e[i].mod;assert(!memcmp(&c,&e[i],64));
  const p91_mod *b=&nm[ne[i].mod],*d=b+1;
  assert(!memcmp(b,&m[e[i].mod],16)&&d->variant==3&&d->size==pn*4&&!(d->off&15u));
  uint32_t *o=malloc(d->size);
  if(d->codec)assert(ZSTD_decompress(o,d->size,p+nh->off+d->off,d->stored)==d->size);else memcpy(o,p+nh->off+d->off,d->size);
  assert(!memcmp(o,exp,d->size));if(!duals++)save(argv[3],o,d->size);
  free(o);
 }
 for(unsigned i=E;i<E+4;i++){
  if(i==E||i==E+2){assert(!memcmp(&ne[i],&e[i],64));continue;}
  p91_entry c=ne[i];assert(c.shared==1320);c.shared=1280;c.mod=e[i].mod;assert(!memcmp(&c,&e[i],64));
  const p91_mod *b=&nm[ne[i].mod];uint32_t *o=malloc(b->size);assert(b->variant==0&&b->size==two+4);
  if(b->codec)assert(ZSTD_decompress(o,b->size,p+nh->off+b->off,b->stored)==b->size);else memcpy(o,p+nh->off+b->off,b->size);
  assert(!memcmp(o,w2,two)&&o[two/4]==1u<<16);free(o);
  if(i==E+3)assert(!memcmp(b+1,&m[e[i].mod+1],16));
 }
 /* 176: the histogram module is taken in the default mode too */
 {p91_entry k={.key=P98_KEY_BINS,.stage=5,.flags=4,.count=1};p91_mod one={.size=64};
  assert(p96_base(&k,&one,1)==&one&&!p96_base(&k,&one,0));k.key^=1;assert(!p96_base(&k,&one,1)&&p96_base(&k,&one,2)==&one);}
 static const uint64_t watch[3]={P96_KEY_REDUCE,42,P96_KEY_HIST};
 assert(p96_visit(src,watch,3,say)==2&&seen==2);
 assert(duals==want);munmap(p,(size_t)ds.st_size);
 struct stat a,b2;stat(dst,&a);
 assert(p95_rewrite(src,dst,none,tone,nowarp,1,&made,&refused,&warped,&fresh)==1&&!fresh&&made==want);stat(dst,&b2);assert(a.st_ino==b2.st_ino);
 /* another mode is another library: off, then all of them, then a refused rewrite leaves the entries alone */
 assert(p95_rewrite(src,dst,patch,tone,warp,0,&made,&refused,&warped,&fresh)==1&&fresh&&made==want&&warped==0);
 assert(p95_rewrite(src,dst,patch,tone,warp,2,&made,&refused,&warped,&fresh)==1&&fresh&&warped==3);
 assert(p95_rewrite(src,dst,none,tone,nowarp,2,&made,&refused,&warped,&fresh)==1&&!fresh&&made==want&&warped==3);
 /* 177: a higher bit picks no other shaders, but is a library of its own */
 assert(p95_rewrite(src,dst,patch,tone,warp,1|0x100,&made,&refused,&warped,&fresh)==1&&fresh&&made==want&&warped==2);
 assert(p95_rewrite(src,dst,none,tone,nowarp,1|0x100,&made,&refused,&warped,&fresh)==1&&!fresh&&made==want&&warped==2);
 assert(p95_rewrite(src,dst,none,tone,warp,1,&made,&refused,&warped,&fresh)==1&&fresh&&made==0&&warped==2);
 /* P101: one more module replaced, and the pack still in order */
 assert(p95_rewrite(src,dst,patch,tone,warp,1|P101_MODE|80u<<16,&made,&refused,&warped,&fresh)==1&&fresh&&made==want&&warped==3);
 static const uint64_t mk[]={P101_KEY_TONE};size_t before;assert(p96_visit(src,mk,1,sayt)==1);before=toned;
 assert(p96_visit(dst,mk,1,sayt)==1&&toned==before+1);
 assert(p95_rewrite(src,dst,patch,tone,nowarp,2,&made,&refused,&warped,&fresh)==1&&fresh&&made==want&&refused==1&&warped==0);
 /* damaged tables and a new source are both built again */
 fd=open(dst,O_WRONLY);uint32_t bad=77;assert(pwrite(fd,&bad,4,128+64+40)==4);close(fd);
 assert(p95_rewrite(src,dst,patch,tone,warp,1,&made,&refused,&warped,&fresh)==1&&fresh);
 struct timespec ts[2]={{.tv_sec=5},{.tv_sec=5}};assert(!utimensat(AT_FDCWD,src,ts,0));
 assert(p95_rewrite(src,dst,patch,tone,warp,1,&made,&refused,&warped,&fresh)==1&&fresh);
 /* another chain, a cut file, no file: refused, nothing written */
 unlink(dst);memcpy(f+24,"x",1);save(src,f,n);assert(p95_rewrite(src,dst,patch,tone,warp,1,&made,&refused,&warped,&fresh)==-1&&access(dst,F_OK));
 memcpy(f,&h,128);save(src,f,n-1);assert(p96_visit(src,watch,3,say)==-1);assert(p95_rewrite(src,dst,patch,tone,warp,1,&made,&refused,&warped,&fresh)==-1);
 unlink(src);assert(p95_rewrite(src,dst,patch,tone,warp,1,&made,&refused,&warped,&fresh)==-1&&access(dst,F_OK));
 assert(!rmdir(dir));   /* no temporary left */
 free(exp);free(blob);free(f);free(w2);free(w3);
 printf("P95 dual-source library: %u of %u entries added, P96 compute modules replaced, reuse, rebuild and refusals PASS\n",want,(unsigned)E);
}
