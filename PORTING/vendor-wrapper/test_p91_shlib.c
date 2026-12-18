#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p91_shlib.h"
static uint32_t *convert(const uint32_t *w,size_t n,size_t *on){
 assert(n==5&&w[0]==0x07230203u);
 uint32_t *p=malloc(24);assert(p);memcpy(p,w,20);p[5]=42;*on=6;return p;
}
static uint32_t *reject(const uint32_t *w,size_t n,size_t *on){
 (void)w;(void)n;(void)on;return NULL;
}
int main(void){
 char dir[]="/tmp/p91-test-XXXXXX";assert(mkdtemp(dir));
 char src[256],dst[256];snprintf(src,sizeof src,"%s/src",dir);snprintf(dst,sizeof dst,"%s/dst",dir);
 p91_header h={.magic=0x4b56534d,.version=1,.chain="077302b21a05",
  .vk_chain="cbe3ef255d8a",.game="0100C49025D3E000",.inputs="b1fd2e007554",
  .ec=2,.eo=128,.bc=1,.bo=256,.mc=2,.mo=280,.off=320};
 p91_entry e[2]={{.key=1,.count=1,.mod=0,.binds=1},{.key=P91_KEY,.stage=4,.count=1,.mod=1,.fout_mask=3}};
 uint32_t raw[5]={0x07230203u,0,0,0,0};uint8_t b[128]={0};memcpy(b,raw,sizeof raw);
 uint8_t bind[24]={7},pad[8]={0};
 for(int codec=0;codec<2;codec++){
  size_t sz=sizeof raw;if(codec)sz=ZSTD_compress(b+32,sizeof b-32,raw,sizeof raw,1);
  else memcpy(b+32,raw,sizeof raw);
  assert(!ZSTD_isError(sz));h.size=32+sz;
  p91_mod mods[2]={{.size=20,.stored=20},{.off=32,.size=20,.stored=(uint32_t)sz,.codec=(uint8_t)codec}};
  int fd=open(src,O_CREAT|O_TRUNC|O_WRONLY,0600);assert(fd>=0);
  assert(p91_fullwrite(fd,&h,sizeof h)&&p91_fullwrite(fd,e,sizeof e)&&p91_fullwrite(fd,bind,sizeof bind)&&
    p91_fullwrite(fd,mods,sizeof mods)&&p91_fullwrite(fd,pad,sizeof pad)&&p91_fullwrite(fd,b,h.size));close(fd);
  assert(p91_rewrite(src,dst,reject)==-2);
  assert(p91_rewrite(src,dst,convert)==1);
  fd=open(dst,O_RDONLY);assert(fd>=0);struct stat st;assert(!fstat(fd,&st));
  uint8_t *p=mmap(NULL,(size_t)st.st_size,PROT_READ,MAP_PRIVATE,fd,0);assert(p!=MAP_FAILED);
  const p91_header *nh;assert(p91_valid(p,(size_t)st.st_size,&nh));
  const p91_entry *ne=(const p91_entry *)(p+nh->eo);
  const p91_mod *nm=(const p91_mod *)(p+nh->mo);
  assert(nh->mc==4&&ne[1].mod==2&&ne[1].count==2&&nm[3].variant==3);
  assert(!memcmp(ne,e,sizeof e[0])&&!memcmp(p+nh->bo,bind,sizeof bind)&&!memcmp(p+nh->off,b,h.size));
  assert(!memcmp(nm,mods,sizeof mods));
  uint32_t last=0;memcpy(&last,p+nh->off+nm[3].off+20,4);assert(last==42);
  munmap(p,(size_t)st.st_size);close(fd);
  assert(p91_rewrite(src,dst,convert)==1);
  assert(p91_rewrite(dst,src,convert)==0); /* variant already supplied */
  fd=open(src,O_WRONLY);assert(fd>=0);uint32_t bad=0;assert(write(fd,&bad,4)==4);close(fd);
  assert(p91_rewrite(src,dst,convert)==-1);
  unlink(dst);
 }
 unlink(src);rmdir(dir);puts("P91 pack raw/zstd, variant, reuse, reject and malformed source PASS");
}
