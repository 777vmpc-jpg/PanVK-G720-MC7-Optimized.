/* P91: Peanuts Native 0.2.2.1 FC shader-pack ABI, single missing dual-source
 * variant. Never change the original pack. Bounds checked and fail closed. */
#ifndef MC7_P91_SHLIB_H
#define MC7_P91_SHLIB_H
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <zstd.h>
#define P91_KEY UINT64_C(0xbb5a9abd45b6e603)
#define P91_MAX (256u<<20)
typedef struct {
 uint32_t magic,version; char chain[16],vk_chain[16],game[16],inputs[16];
 uint32_t ec,eo,bc,bo,mc,mo; uint64_t off,size;
 uint16_t subgroup,align; char abi[12];
} p91_header;
typedef struct {
 uint64_t key,vin_types; uint8_t stage,count; uint16_t flags; uint32_t mod,bind;
 uint16_t binds,fout_types,local[3]; uint8_t fout_mask,uint_mask;
 uint32_t shared,c1_off,c1_len,vin_mask,c1_hi,reserved;
} p91_entry;
typedef struct {
 uint32_t off,size,stored; uint8_t variant,codec; uint16_t hi;
} p91_mod;
_Static_assert(sizeof(p91_header)==128,"pack header");
_Static_assert(sizeof(p91_entry)==64,"pack entry");
_Static_assert(sizeof(p91_mod)==16,"pack module");
typedef uint32_t *(*p91_transform)(const uint32_t *,size_t,size_t *);
static inline bool p91_range(uint64_t off,uint64_t n,uint64_t limit){
 return off<=limit&&n<=limit-off;
}
static inline size_t p91_align(size_t n){return (n+15u)&~(size_t)15;}
static inline bool p91_fullwrite(int fd,const void *b,size_t n){
 const uint8_t *p=b;
 while(n){ssize_t w=write(fd,p,n);if(w<0&&errno==EINTR)continue;
  if(w<=0)return false;
  p+=(size_t)w;n-=(size_t)w;}
 return true;
}
/* The version every host from 0.2.0 to 0.2.3 makes (its shader source's hash and its Vulkan translator's), or (210) any other with the same ABI: the hash of what a host
 * reads of a library and its modules, by which the host itself takes a library of another version. */
static inline bool p91_known(const p91_header *h){
 return (!memcmp(h->chain,"077302b21a05\0\0\0",16)&&!memcmp(h->vk_chain,"cbe3ef255d8a\0\0\0",16))||!memcmp(h->abi,"288a138fa7d1",12);
}
/* inputs: the profile digest P91 was reviewed with; P95 takes any (it edits by shape, not by key). game: whose pack it must be. */
static inline bool p91_valid_game(const uint8_t *p,size_t n,const p91_header **hh,bool inputs,const char *game){
 if(n<sizeof(p91_header)||n>P91_MAX)return false;
 const p91_header *h=(const p91_header *)p;
 if(h->magic!=0x4b56534du||h->version!=1||
    !p91_known(h)||
    memcmp(h->game,game,16)||
    (inputs&&memcmp(h->inputs,"b1fd2e007554\0\0\0",16))||
    h->eo<128||(h->eo&7u)||(h->mo&7u)||(h->bo&7u)||(h->off&15u)||
    !p91_range(h->eo,64ull*h->ec,h->bo)||
    !p91_range(h->bo,24ull*h->bc,h->mo)||
    !p91_range(h->mo,16ull*h->mc,h->off)||
    !p91_range(h->off,h->size,n))return false;
 const p91_entry *e=(const p91_entry *)(p+h->eo);
 const p91_mod *m=(const p91_mod *)(p+h->mo);
 for(uint32_t i=0;i<h->ec;i++){
  if((i&&e[i].key<=e[i-1].key)||e[i].stage>7||!e[i].count||
     !p91_range(e[i].mod,e[i].count,h->mc)||
     !p91_range(e[i].bind,e[i].binds,h->bc)||
     !p91_range(((uint64_t)e[i].c1_hi<<32)|e[i].c1_off,e[i].c1_len,h->size))return false;
 }
 for(uint32_t i=0;i<h->mc;i++){
  if(m[i].size<20||(m[i].size&3u)||!m[i].stored||m[i].codec>1||
     (m[i].codec==0&&m[i].stored!=m[i].size)||
     !p91_range(((uint64_t)m[i].hi<<32)|m[i].off,m[i].stored,h->size))return false;
 }
 *hh=h;return true;
}
static inline bool p91_valid_as(const uint8_t *p,size_t n,const p91_header **hh,bool inputs){return p91_valid_game(p,n,hh,inputs,"0100C49025D3E000");}
static inline bool p91_valid(const uint8_t *p,size_t n,const p91_header **hh){return p91_valid_as(p,n,hh,true);}
/* 1 = private library ready; 0 = target absent/already dual/not suitable;
 * -1 = IO or malformed pack; -2 = transform/validation refused. */
static inline int p91_rewrite(const char *src,const char *dst,p91_transform transform){
 int rc=-1,fd=-1,out=-1; struct stat st,after;
 uint8_t *p=MAP_FAILED; uint32_t *base=NULL,*dual=NULL;
 p91_entry *entries=NULL; char tmp[4096]=""; size_t n=0,dn=0;
 const p91_header *h=NULL;
 fd=open(src,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
 if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<128||st.st_size>P91_MAX)goto done;
 n=(size_t)st.st_size;p=mmap(NULL,n,PROT_READ,MAP_PRIVATE,fd,0);
 if(p==MAP_FAILED||!p91_valid(p,n,&h))goto done;
 const p91_entry *e=(const p91_entry *)(p+h->eo);
 const p91_mod *m=(const p91_mod *)(p+h->mo);
 uint32_t k=0;while(k<h->ec&&e[k].key<P91_KEY)k++;
 rc=0;
 if(k==h->ec||e[k].key!=P91_KEY||e[k].stage!=4||e[k].fout_mask!=3||
    (e[k].fout_types&15u)||!e[k].count||e[k].count==255)goto done;
 const p91_mod *b=NULL;
 for(unsigned i=0;i<e[k].count;i++){
  const p91_mod *q=&m[e[k].mod+i];
  if(q->variant==3)goto done;
  if(q->variant==0)b=q;
 }
 if(!b||b->size>(16u<<20)||b->size<20)goto done;
 rc=-1;base=malloc(b->size);if(!base)goto done;
 const void *raw=p+h->off+((uint64_t)b->hi<<32)+b->off;
 if(b->codec==0)memcpy(base,raw,b->size);
 else if(ZSTD_decompress(base,b->size,raw,b->stored)!=b->size)goto done;
 rc=-2;dual=transform(base,b->size/4,&dn);
 if(!dual||dn<5||dn>(16u<<20)/4||dual[0]!=0x07230203u)goto done;
 p91_header nh=*h;
 nh.eo=128;nh.bo=nh.eo+nh.ec*64;nh.mo=nh.bo+nh.bc*24;
 nh.mc+=e[k].count+1u;nh.off=p91_align(nh.mo+(size_t)nh.mc*16);
 size_t d_off=p91_align((size_t)h->size);
 nh.size=d_off+dn*4;
 if(nh.off+nh.size>P91_MAX)goto done;
 p91_mod dm={.off=(uint32_t)d_off,.size=(uint32_t)(dn*4),.stored=(uint32_t)(dn*4),.variant=3};
 rc=-1;
 /* Verify exact cached header, target entry and generated variant bytes before
  * reusing; the timestamp must also be no earlier than the source. */
 int old=open(dst,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
 if(old>=0){
  struct stat os; p91_header oh; p91_entry oe; p91_mod om;
  uint32_t *check=malloc(dn*4);
  p91_entry expected=e[k];expected.mod=h->mc;expected.count++;
  bool valid=check&&!fstat(old,&os)&&S_ISREG(os.st_mode)&&
   (uint64_t)os.st_size==nh.off+nh.size&&
   (os.st_mtim.tv_sec>st.st_mtim.tv_sec||
    (os.st_mtim.tv_sec==st.st_mtim.tv_sec&&os.st_mtim.tv_nsec>=st.st_mtim.tv_nsec))&&
   pread(old,&oh,sizeof oh,0)==sizeof oh&&!memcmp(&oh,&nh,sizeof nh)&&
   pread(old,&oe,sizeof oe,nh.eo+(off_t)k*64)==sizeof oe&&!memcmp(&oe,&expected,sizeof oe)&&
   pread(old,&om,sizeof om,nh.mo+(off_t)(nh.mc-1)*16)==sizeof om&&!memcmp(&om,&dm,sizeof om)&&
   pread(old,check,dn*4,(off_t)(nh.off+d_off))==(ssize_t)(dn*4)&&!memcmp(check,dual,dn*4);
  free(check);close(old);if(valid){rc=1;goto done;}
 }
 entries=malloc((size_t)h->ec*64);if(!entries)goto done;
 memcpy(entries,e,(size_t)h->ec*64);entries[k].mod=h->mc;entries[k].count++;
 int z=snprintf(tmp,sizeof tmp,"%s.tmp.XXXXXX",dst);if(z<0||(size_t)z>=sizeof tmp){tmp[0]=0;goto done;}
 out=mkstemp(tmp);if(out<0){tmp[0]=0;goto done;}
 static const uint8_t zero[16]={0};
 size_t tables=nh.mo+(size_t)nh.mc*16;
 if(!p91_fullwrite(out,&nh,sizeof nh)||!p91_fullwrite(out,entries,(size_t)h->ec*64)||
    !p91_fullwrite(out,p+h->bo,(size_t)h->bc*24)||
    !p91_fullwrite(out,m,(size_t)h->mc*16)||
    !p91_fullwrite(out,m+e[k].mod,(size_t)e[k].count*16)||
    !p91_fullwrite(out,&dm,sizeof dm)||!p91_fullwrite(out,zero,(size_t)nh.off-tables)||
    !p91_fullwrite(out,p+h->off,(size_t)h->size)||
    !p91_fullwrite(out,zero,d_off-(size_t)h->size)||!p91_fullwrite(out,dual,dn*4)||
    fstat(fd,&after)||after.st_size!=st.st_size||after.st_mtim.tv_sec!=st.st_mtim.tv_sec||
    after.st_mtim.tv_nsec!=st.st_mtim.tv_nsec||fsync(out))goto done;
 if(close(out)){out=-1;goto done;}out=-1;
 if(rename(tmp,dst))goto done;
 tmp[0]=0;rc=1;
done:
 if(out>=0)close(out);
 if(*tmp)unlink(tmp);
 if(p!=MAP_FAILED)munmap(p,n);
 if(fd>=0)close(fd);
 free(base);free(dual);free(entries);return rc;
}
#endif
