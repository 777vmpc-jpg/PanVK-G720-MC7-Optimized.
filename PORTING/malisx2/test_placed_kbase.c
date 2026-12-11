/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "kbase/kbase.h"

static unsigned allocs, frees, maps;
static bool fail_alloc, fail_map, force_same, fail_reserve, fail_unmap, fail_query;
static int fake_ioctl(void *p, int fd, unsigned long req, void *arg) {
   (void)p; (void)fd;
   if (req == KB_IOCTL_MEM_ALLOC_EX) {
      if (fail_alloc) { errno = ENOMEM; return -1; }
      union kb_ioctl_mem_alloc_ex *a = arg;
      uint64_t flags = a->in.flags;
      assert(flags & KB_MEM_FIXABLE);
      assert(!(flags & KB_MEM_SAME_VA));
      a->out.gpu_va = 0x100000;
      a->out.flags = flags | (force_same ? KB_MEM_SAME_VA : 0);
      allocs++; return 0;
   }
   if (req == KB_IOCTL_MEM_FREE) { frees++; return 0; }
   if (req == KB_IOCTL_MEM_QUERY) {
      if(fail_query){errno=EINVAL;return -1;}
      union kb_ioctl_mem_query *q=arg;
      assert(q->in.gpu_addr==0x100000);
      q->out.value=2;return 0;
   }
   if (req == KB_IOCTL_MEM_SYNC) return 0;
   errno = ENOTTY; return -1;
}
static void *fake_map(void *p, size_t n, int prot, int fd, uint64_t off) {
   (void)p; return mmap(NULL,n,prot,MAP_SHARED,fd,(off_t)off);
}
static void *fake_at(void *p, void *at, size_t n, int prot, int flags, int fd, uint64_t off) {
   (void)p;
   if ((fail_map && fd >= 0) || (fail_reserve && at && fd < 0)) {
      errno=ENOMEM; return MAP_FAILED;
   }
   maps++; return mmap(at,n,prot,flags,fd,(off_t)off);
}
static int fake_unmap(void *p, void *at, size_t n) {
   (void)p;
   if (fail_unmap) {errno=EINVAL;return -1;}
   return munmap(at,n);
}
int main(void) {
   int fd=memfd_create("placed-test",MFD_CLOEXEC);
   assert(fd>=0 && !ftruncate(fd,2*1024*1024));
   struct mali_kbase_backend backend={.ioctl=fake_ioctl,.mmap=fake_map,
      .mmap_at=fake_at,.munmap=fake_unmap};
   struct mali_kbase kb={.backend=&backend,.fd=fd,.frontend=MALI_KBASE_FRONTEND_CSF};
   uint64_t flags=MALI_KBASE_FLAGS_DEVICE_UNCACHED;
   assert(mali_kbase_probe_placed(&kb,flags));
   assert(allocs==1 && frees==1);
   assert(mali_kbase_probe_placed(&kb,MALI_KBASE_FLAGS_DEVICE_CACHED));
   assert(allocs==2 && frees==2);
   fail_alloc=true; assert(!mali_kbase_probe_placed(&kb,flags)); fail_alloc=false;
   fail_map=true; assert(!mali_kbase_probe_placed(&kb,flags)); fail_map=false;
   fail_reserve=true; assert(!mali_kbase_probe_placed(&kb,flags)); fail_reserve=false;
   fail_query=true; assert(!mali_kbase_probe_placed(&kb,flags)); fail_query=false;
   assert(allocs==frees);
   /* The reason a failed probe gives (log line and driverInfo). */
   char why[128];
   assert(mali_kbase_probe_placed_why(&kb,flags,why,sizeof(why)) && !strcmp(why,"ok"));
   fail_alloc=true; assert(!mali_kbase_probe_placed_why(&kb,flags,why,sizeof(why)));
   assert(strstr(why,"FIXABLE alloc")); fail_alloc=false;
   fail_map=true; assert(!mali_kbase_probe_placed_why(&kb,flags,why,sizeof(why)));
   assert(strstr(why,"CPU map of GPU VA 0x100000") && strstr(why,"errno 12")); fail_map=false;
   force_same=true; assert(!mali_kbase_probe_placed_why(&kb,flags,why,sizeof(why)));
   assert(strstr(why,"came back SAME_VA")); force_same=false;
   frees++;   /* a SAME_VA region is freed by its munmap alone, no MEM_FREE */
   fail_reserve=true; assert(!mali_kbase_probe_placed_why(&kb,flags,why,sizeof(why)));
   assert(strstr(why,"reserve-unmap") && strstr(why,"errno 12")); fail_reserve=false;
   fail_query=true; assert(!mali_kbase_probe_placed_why(&kb,flags,why,sizeof(why)));
   assert(strstr(why,"MEM_QUERY after reserve")); fail_query=false;
   fail_alloc=true; assert(!mali_kbase_probe_placed_why(&kb,flags,why,4) && strlen(why)==3); fail_alloc=false;   /* cut, terminated */
   assert(allocs==frees);
   kb.frontend=MALI_KBASE_FRONTEND_JM;
   assert(!mali_kbase_probe_placed(&kb,flags)); kb.frontend=MALI_KBASE_FRONTEND_CSF;
   backend.mmap_at=NULL; assert(!mali_kbase_probe_placed(&kb,flags)); backend.mmap_at=fake_at;
   struct mali_kbase_alloc_info ai={.size=8192,.flags=flags|KB_MEM_FIXABLE};
   struct mali_kbase_bo bo;
   assert(mali_kbase_alloc(&kb,&ai,&bo)==MALI_KBASE_SUCCESS);
   uint64_t gpu=bo.gpu_va;
   /* Guard pages around the requested range must remain untouched. */
   unsigned char *area=mmap(NULL,16384,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
   assert(area!=MAP_FAILED); area[0]=0x12;area[12288]=0x34;
   void *at=area+4096;
   assert(mali_kbase_map_placed(&kb,&bo,(char *)at+1)==MALI_KBASE_ERROR_INVALID_ARGUMENT);
   assert(mali_kbase_map_placed(&kb,&bo,(void *)(UINTPTR_MAX-4095))==MALI_KBASE_ERROR_INVALID_ARGUMENT);
   bo.attrs|=MALI_KBASE_BO_SAME_VA;
   unsigned before=maps;
   assert(mali_kbase_map_placed(&kb,&bo,at)==MALI_KBASE_ERROR_INVALID_ARGUMENT);
   assert(maps==before);bo.attrs&=~MALI_KBASE_BO_SAME_VA;
   assert(mali_kbase_map_placed(&kb,&bo,at)==MALI_KBASE_SUCCESS);
   memset(at,0x5a,8192);
   assert(mali_kbase_map_placed(&kb,&bo,at)==MALI_KBASE_ERROR_INVALID_ARGUMENT);
   fail_unmap=true;
   assert(mali_kbase_unmap_placed(&kb,&bo,false)==MALI_KBASE_ERROR_MAP_FAILED);
   assert(bo.cpu==at && (bo.attrs&MALI_KBASE_BO_CPU_MAPPED));fail_unmap=false;
   fail_reserve=true;
   assert(mali_kbase_unmap_placed(&kb,&bo,true)==MALI_KBASE_ERROR_MAP_FAILED);
   assert(bo.cpu==at);fail_reserve=false;
   assert(mali_kbase_unmap_placed(&kb,&bo,true)==MALI_KBASE_SUCCESS);
   /* The address is still reserved, but no longer writable. */
   FILE *fp=fopen("/proc/self/maps","r");assert(fp);
   char line[512],perm[5];unsigned long lo,hi;bool reserved=false;
   while(fgets(line,sizeof line,fp))if(sscanf(line,"%lx-%lx %4s",&lo,&hi,perm)==3 &&
      lo<=(uintptr_t)at && hi>=(uintptr_t)at+8192)reserved=!strncmp(perm,"---",3);
   fclose(fp);assert(reserved);
   assert(mali_kbase_map_placed(&kb,&bo,at)==MALI_KBASE_SUCCESS);
   for(unsigned i=0;i<8192;i++)assert(((unsigned char *)at)[i]==0x5a);
   assert(bo.gpu_va==gpu && area[0]==0x12 && area[12288]==0x34);
   assert(mali_kbase_unmap_placed(&kb,&bo,false)==MALI_KBASE_SUCCESS);
   assert(!bo.cpu && !(bo.attrs&MALI_KBASE_BO_CPU_MAPPED));
   mali_kbase_free(&kb,&bo);assert(allocs==frees);
   munmap(area,16384);close(fd);
   puts("PASS: placed maps, retained data/reservation, stable GPU address, guards and failures");
}
