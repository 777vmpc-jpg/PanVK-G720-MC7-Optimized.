/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p134_keep.h (118.40.204). First over a memory of its own whose pages are put away and brought in at will: which pages count as come back, which are
 * touched, how far ahead is read, on three threads. Then over the real kernel: pages of a file mapping are put away (MADV_PAGEOUT) and read in ahead, unchanged. */
#define _GNU_SOURCE
#include "mc7_p134_keep.h"
#define CHECK(c) do{if(!(c)){printf("FAIL %s:%d: %s (errno %d)\n",__FILE__,__LINE__,#c,errno);exit(1);}}while(0)
enum{N=40960};
static uint8_t in[N];static uint8_t *const at=(uint8_t *)0x4000000000;static atomic_size_t calls,got;static size_t hole=N;
static int look(void *a,size_t n,unsigned char *v){const size_t p=(size_t)((uint8_t *)a-at)/4096;CHECK(p+n/4096<=N);if(hole>=p&&hole<p+n/4096){errno=ENOMEM;return -1;}for(size_t i=0;i<n/4096;i++)v[i]=__atomic_load_n(&in[p+i],__ATOMIC_RELAXED)|(uint8_t)(i<<1);return 0;}
static int fetch(void *a,size_t n,int what){const size_t p=(size_t)((uint8_t *)a-at)/4096;CHECK(what==MADV_POPULATE_READ&&n&&n<=64*4096&&p+n/4096<=N);calls++;for(size_t i=0;i<n/4096;i++)if(!__atomic_exchange_n(&in[p+i],1,__ATOMIC_RELAXED))got++;return 0;}
static char said[500];static void say(const char *s){snprintf(said,sizeof said,"%s",s);}
int main(void){
    struct p134 k;memset(&k,0,sizeof k);CHECK(p134_open(&k,at,(size_t)N*4096));k.look=look;k.fetch=fetch;
    for(size_t i=0;i<20000;i++)in[i]=1;
    CHECK(!p134_scan(&k)&&k.in==20000&&!k.out&&!k.back);
    CHECK(!p134_fetch(&k,0,N,P134_BACK,P134_BACK,P134_KEEP)&&!calls);  /* nothing came back: nothing is touched */
    /* pages the game uses for the first time are not pages that came back */
    for(size_t i=20000;i<21000;i++)in[i]=1;
    CHECK(!p134_scan(&k)&&k.in==21000);
    /* 6400 to 12799 are put away; the game comes back for a few of them */
    for(size_t i=6400;i<12800;i++)in[i]=0;
    CHECK(!p134_scan(&k)&&k.out==6400&&k.in==14600);
    for(size_t i=0;i<10;i++)in[7680+i*3]=1;                              /* block 120 */
    in[9601]=1;                                                         /* one page alone: no sign of more */
    CHECK(p134_scan(&k)==11&&k.back==11&&k.out==6389);
    CHECK(p134_ahead(&k)==54+64&&got==118);                             /* the rest of that block and the one after it */
    for(size_t i=7680;i<7808;i++)CHECK(in[i]);
    CHECK(!in[7679]&&!in[7808]&&!in[9600]&&!in[9602]);
    CHECK(p134_scan(&k)==118&&k.back==129);
    /* what came back is touched, and nothing else; a page put away since is brought in with it */
    in[7700]=0;p134_scan(&k);const size_t c=calls;
    CHECK(p134_fetch(&k,0,N,P134_BACK,P134_BACK,P134_KEEP)==129&&calls==c+3&&in[7700]&&!in[7808]);
    CHECK(p134_fetch(&k,0,N,P134_BACK,P134_BACK,64)==64);               /* the most there may be */
    /* a stretch that is not mapped stays as it was known */
    hole=5000;for(size_t i=4096;i<4196;i++)in[i]=0;
    CHECK(!p134_scan(&k)&&!(k.st[4100]&P134_OUT));hole=N;p134_scan(&k);CHECK(k.st[4100]&P134_OUT);
    free(k.st);free(k.vec);
    /* the kernel's own */
    char name[]="/tmp/p134-XXXXXX";const int fd=mkstemp(name);CHECK(fd>=0&&!unlink(name));
    enum{R=2048};static uint8_t pg[4096];for(int i=0;i<R;i++){memset(pg,i&255,4096);CHECK(write(fd,pg,4096)==4096);}
    CHECK(!fsync(fd));
    uint8_t *m=mmap(NULL,(size_t)R*4096,PROT_READ,MAP_PRIVATE,fd,0);CHECK(m!=MAP_FAILED);
    if(madvise(m,4096,MADV_POPULATE_READ)){printf("P134: this kernel has no MADV_POPULATE_READ\n");return errno==EINVAL?0:1;}
    memset(&k,0,sizeof k);CHECK(p134_open(&k,m,(size_t)R*4096));
    unsigned sum=0;for(int i=0;i<R;i++)sum+=m[(size_t)i*4096];
    CHECK(!p134_scan(&k)&&k.in==R);
    CHECK(!madvise(m,(size_t)R*4096,21));p134_scan(&k);const size_t away=k.out;      /* MADV_PAGEOUT */
    if(away>R/2){
        CHECK(!madvise(m+1024*4096,8*4096,MADV_POPULATE_READ));const size_t came=p134_scan(&k);CHECK(came>=2);
        const size_t n=p134_ahead(&k);CHECK(n>=32);p134_scan(&k);for(size_t i=1024;i<1088;i++)CHECK(k.st[i]&P134_BACK);
        CHECK(p134_fetch(&k,0,k.pages,P134_BACK,P134_BACK,P134_KEEP)>=64);
        printf("P134 with the kernel: %zu of %d pages put away, %zu came back, %zu read in ahead\n",away,R,came,n);
    }else printf("P134 with the kernel: only %zu pages could be put away here\n",away);
    unsigned again=0;for(int i=0;i<R;i++)again+=m[(size_t)i*4096];CHECK(sum==again);
    CHECK(!mprotect(m,4096,PROT_NONE)&&k.fetch(m,4096,MADV_POPULATE_READ));          /* no page to read: an error, no signal */
    free(k.st);free(k.vec);
    /* the block is found by its place */
    uint8_t *b=MAP_FAILED,*base=NULL;size_t bytes=0;uintptr_t place=0x4000000000;
    for(;b==MAP_FAILED&&place<0x7f0000000000;place+=0x1000000000)b=mmap((void *)place,2ull<<30,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0);
    CHECK(b!=MAP_FAILED);
    CHECK(!mprotect(b+(1<<20),1<<20,PROT_READ|PROT_WRITE)&&p134_find(&base,&bytes)&&base==b&&bytes>=2ull<<30);
    p134_say=say;setenv("MC7_KEEP","0",1);p134_start();CHECK(strstr(said,"P134 off"));
    puts("P134 PASS");return 0;
}
