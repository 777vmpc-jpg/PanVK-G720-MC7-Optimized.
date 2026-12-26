/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P176 in the driver's own lines (taken from mc7_vendor_hal.c by the build: from "NXNative's segment allocator creates" to the end of bridge_allocate) over a made-up driver: the memory given ahead
 * must be what the same request gets the old way, bound to its buffer; nothing is lost or freed twice whatever the host does in between. */
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#define LOGI(...) (void)snprintf(NULL,0,__VA_ARGS__)
#define MC7_MIB 1048576ull
#define nx_compat_mode() true
#define nx_process true
struct tracked_device{VkDevice device;VkPhysicalDevice physical;VkPhysicalDeviceMemoryProperties memory;bool ahb_enabled,map2_enabled,heap_telemetry;unsigned r54_export_known,r54_export_ok;uint64_t allocation_calls,heap_used[VK_MAX_MEMORY_HEAPS],heap_samples,heap_untracked;struct tracked_device *next;};
struct tracked_memory{VkDevice device;VkDeviceMemory memory;VkDeviceSize size;void *alias;size_t alias_size;int alias_fd;bool ahb_export,placed_eligible,heap_accounted;uint32_t heap_index;struct tracked_memory *next;};
static struct tracked_device the,*devices=&the;static struct tracked_memory *memories[4096];static pthread_mutex_t memory_lock=PTHREAD_MUTEX_INITIALIZER;
static atomic_int export_stage,export_result,standalone_stage,standalone_result;static atomic_uint standalone_caps,export_count;
static int ahb_handle=1,ahb_release=1,ahb_describe=1;static pthread_once_t android_once=PTHREAD_ONCE_INIT;static void init_android(void){}
static _Atomic(PFN_vkGetPhysicalDeviceExternalBufferProperties) native_extbuf;
static unsigned memory_bucket(VkDevice d,VkDeviceMemory m){(void)d;return (unsigned)((uintptr_t)m>>3)&4095u;}
static bool mc7_heap_add(uint64_t *u,uint64_t n){*u+=n;return true;}static uint64_t mc7_shared_heap_budget(uint64_t a,uint64_t b,uint64_t c,uint64_t d){(void)a;(void)b;(void)c;return d;}
static unsigned r105_available_mib(void){return 4000;}
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *n);
#include "p176_driver.inc"
#define MOST 20000
static struct{atomic_int state;VkDeviceSize size;VkBufferUsageFlags usage;bool external;atomic_uint memory;}buf[MOST];   /* 1 there, 2 gone */
static struct{atomic_int state;unsigned buffer;VkDeviceSize size;uint32_t type;bool address,exported;}mem_[MOST];
static atomic_uint bufs,mems;static atomic_bool full;
#define B(h) ((unsigned)((uintptr_t)(h)/16))
static VKAPI_ATTR VkResult VKAPI_CALL n_cb(VkDevice d,const VkBufferCreateInfo *i,const VkAllocationCallbacks *a,VkBuffer *o){(void)d;assert(!a);const unsigned n=atomic_fetch_add(&bufs,1)+1;assert(n<MOST);buf[n].size=i->size;buf[n].usage=i->usage;buf[n].external=i->pNext&&((const VkExternalMemoryBufferCreateInfo*)i->pNext)->handleTypes==VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID;atomic_store(&buf[n].state,1);*o=(VkBuffer)(uintptr_t)(n*16ull);return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL n_db(VkDevice d,VkBuffer b,const VkAllocationCallbacks *a){(void)d;(void)a;assert(atomic_exchange(&buf[B(b)].state,2)==1);}
static VKAPI_ATTR void VKAPI_CALL n_rq(VkDevice d,VkBuffer b,VkMemoryRequirements *o){(void)d;*o=(VkMemoryRequirements){buf[B(b)].size,4096,3};}
static VKAPI_ATTR VkResult VKAPI_CALL n_al(VkDevice d,const VkMemoryAllocateInfo *i,const VkAllocationCallbacks *a,VkDeviceMemory *o){(void)d;(void)a;if(atomic_load(&full))return VK_ERROR_OUT_OF_DEVICE_MEMORY;const unsigned n=atomic_fetch_add(&mems,1)+1;assert(n<MOST);
 mem_[n].size=i->allocationSize;mem_[n].type=i->memoryTypeIndex;for(const VkBaseInStructure *p=i->pNext;p;p=p->pNext){if(p->sType==VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO)mem_[n].buffer=B(((const VkMemoryDedicatedAllocateInfo*)p)->buffer);
  else if(p->sType==VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO)mem_[n].exported=true;
  else if(p->sType==VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO)mem_[n].address=((const VkMemoryAllocateFlagsInfo*)p)->flags==VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;}
 atomic_store(&mem_[n].state,1);*o=(VkDeviceMemory)(uintptr_t)(n*16ull);return VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL n_fr(VkDevice d,VkDeviceMemory m,const VkAllocationCallbacks *a){(void)d;(void)a;assert(atomic_exchange(&mem_[B(m)].state,2)==1);}
static VKAPI_ATTR void VKAPI_CALL n_ext(VkPhysicalDevice p,const VkPhysicalDeviceExternalBufferInfo *i,VkExternalBufferProperties *o){(void)p;(void)i;o->externalMemoryProperties.externalMemoryFeatures=VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT|VK_EXTERNAL_MEMORY_FEATURE_DEDICATED_ONLY_BIT;}
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *n){(void)d;
#define N(a,b) if(!strcmp(n,a))return (PFN_vkVoidFunction)b
 N("vkCreateBuffer",n_cb);N("vkDestroyBuffer",n_db);N("vkGetBufferMemoryRequirements",n_rq);N("vkAllocateMemory",n_al);N("vkFreeMemory",n_fr);return NULL;}
static VkDevice D;
static VkBuffer buffer(VkDeviceSize s,VkBufferUsageFlags u){VkBuffer b;VkBufferCreateInfo i={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=s,.usage=u};assert(!bridge_create_buffer(D,&i,NULL,&b));return b;}
static VkDeviceMemory memory(VkBuffer b,uint32_t type,bool address){VkMemoryRequirements q;bridge_buffer_req(D,b,&q);VkMemoryAllocateFlagsInfo f={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO,.flags=VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT};
 VkMemoryAllocateInfo i={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.pNext=address?&f:NULL,.allocationSize=q.size,.memoryTypeIndex=type};VkDeviceMemory m;assert(!bridge_allocate(D,&i,NULL,&m));
 const unsigned n=B(m),k=B(b);assert(atomic_load(&mem_[n].state)==1&&atomic_load(&buf[k].state)==1&&mem_[n].size==q.size&&mem_[n].type==type&&mem_[n].address==address&&mem_[n].exported&&mem_[n].buffer==k&&buf[k].external);
 bool found=false;for(struct tracked_memory *t=memories[memory_bucket(D,m)];t;t=t->next)if(t->memory==m){assert(!found&&t->ahb_export&&t->placed_eligible&&t->heap_accounted&&t->alias_fd==-1&&t->size==q.size);found=true;}assert(found);return m;}
int main(void){
 setenv("MC7_POOL_STOCK","48",1);
 D=(VkDevice)&the;the.device=D;the.ahb_enabled=the.map2_enabled=the.heap_telemetry=true;the.memory.memoryTypeCount=2;the.memory.memoryHeapCount=1;
 for(int i=0;i<2;i++)the.memory.memoryTypes[i].propertyFlags=7;
 atomic_store(&native_extbuf,n_ext);
 const VkBufferUsageFlags u=guest_usage|VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;const VkDeviceSize s=4u<<20;
 for(int i=0;i<40;i++){VkBuffer b=buffer(s,u);memory(b,0,true);usleep(300);}
 assert(p176.taken>25);usleep(20000);
 unsigned t=p176.taken;VkBuffer b=buffer(s,u);bridge_destroy_buffer(D,b,NULL);assert(p176.taken==t);            /* made and thrown away: its memory goes too */
 usleep(5000);b=buffer(s,u);VkBuffer c=buffer(s,u);memory(c,0,true);assert(p176.taken==t+1);bridge_destroy_buffer(D,b,NULL);   /* another before the memory was asked for */
 usleep(5000);b=buffer(s,u);memory(b,1,true);assert(p176.taken==t+1);                                            /* another type: the old way, on the same buffer */
 usleep(5000);b=buffer(s,u);memory(b,0,false);assert(p176.taken==t+1);
 usleep(5000);b=buffer(s,u);atomic_store(&full,true);memory(b,0,true);assert(p176.taken==t+2);atomic_store(&full,false);   /* there even when no more is to be had */
 b=buffer(s+4096,u);memory(b,0,true);b=buffer(512,u);b=buffer(s,VK_BUFFER_USAGE_TRANSFER_DST_BIT);assert(!buf[B(b)].external);
 usleep(5000);b=buffer(s,u);pending_end(D);assert(!p176.dev&&!p176.held);
 unsigned open_=0,given=0;for(unsigned i=1;i<=atomic_load(&mems);i++)open_+=atomic_load(&mem_[i].state)==1;
 for(unsigned i=0;i<4096;i++)for(struct tracked_memory *q=memories[i];q;q=q->next)given++;
 assert(open_==given);   /* what is left is the host's */
 for(unsigned i=0;i<4096;i++)while(memories[i]){struct tracked_memory *q=memories[i];memories[i]=q->next;free(q);}
 printf("P176 in the driver: %u given at once, %u the old way; PASS\n",p176.taken,p176.missed);return 0;}
