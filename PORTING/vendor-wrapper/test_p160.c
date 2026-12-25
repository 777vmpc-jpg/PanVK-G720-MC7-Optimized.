/* SPDX-License-Identifier: GPL-3.0-or-later
 * P160 (mc7_p160_room.h) on the kernel's own maps: what the host looks for after a give-back (the range one mapping nobody can read or write, vka_mem.c sw_hole_check), its pages over it,
 * and a late free of the driver's memory that leaves them alone. argv[1]: "off" with MC7_POOL_ROOM=0 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <pthread.h>
#include "mc7_p160_room.h"
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d) errno %d\n",#x,__LINE__,errno);exit(1);}}while(0)
enum{N=8<<20};
/* 1 the whole range in one PROT_NONE mapping, 0 nothing there, -1 anything else */
static int look(uintptr_t lo,uintptr_t hi){
 FILE *f=fopen("/proc/self/maps","r");char l[600];int r=0;CHECK(f);
 while(fgets(l,sizeof l,f)){unsigned long a,b;char p[8];if(sscanf(l,"%lx-%lx %7s",&a,&b,p)!=3||b<=lo||a>=hi)continue;r=a<=lo&&b>=hi&&!strncmp(p,"---p",4)?1:-1;break;}
 fclose(f);return r;}
static void *helper(void *a){
 const int was=getpriority(PRIO_PROCESS,0);CHECK(!p160_thread());   /* another name: left alone, and never asked again */
 CHECK(getpriority(PRIO_PROCESS,0)==was);return a;}
static void *giver(void *a){
 CHECK(!prctl(PR_SET_NAME,"dm-giveback",0,0,0));const int r=p160_thread();CHECK(r==1||r==-1);CHECK(r<0||getpriority(PRIO_PROCESS,0)==-8);CHECK(!p160_thread());return a;}
int main(int c,char **v){
 const bool off=c>1&&!strcmp(v[1],"off");CHECK(p160_on()==!off);
 const int fd=memfd_create("pool",0);CHECK(fd>=0&&!ftruncate(fd,N));
 char *own=mmap(NULL,N,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);CHECK(own!=MAP_FAILED);   /* the driver's map of the memory */
 char *heap=mmap(NULL,3*N,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);CHECK(heap!=MAP_FAILED);char *at=heap+N;at[-1]=1;at[N]=2;
 for(int k=0;k<4;k++){   /* the four the host looks at, one after the other at the same place */
  CHECK(mmap(at,N,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_FIXED,fd,0)==at);memset(at,k+3,N);
  CHECK(!mprotect(at+4096,8192,PROT_READ));   /* the host's own watch on written pages splits the map */
  CHECK(p160_close(at,N,p160_on()));
  CHECK(look((uintptr_t)at,(uintptr_t)at+N)==(off?0:1));CHECK(at[-1]==1&&at[N]==2);
  void *in=mmap(at,N,PROT_READ,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0);   /* somebody else's map without an address of its own cannot land there */
  if(off){CHECK(in==at);CHECK(!munmap(in,N));}else CHECK(in==MAP_FAILED&&errno==EEXIST);
  CHECK(mmap(at,N,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==at);memset(at,99,N);
  for(int i=0;i<N;i+=4096)CHECK(own[i]==k+3);   /* the GPU may still read the memory: as it was */
 }
 CHECK(!munmap(own,N)&&!close(fd));for(int i=0;i<N;i+=4096)CHECK(at[i]==99);   /* the late free: the game's pages stay */
 pthread_t t;CHECK(!pthread_create(&t,NULL,helper,NULL)&&!pthread_join(t,NULL)&&!pthread_create(&t,NULL,giver,NULL)&&!pthread_join(t,NULL));
 printf("P160 %s PASS\n",off?"off":"on");return 0;}
