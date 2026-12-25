/* SPDX-License-Identifier: GPL-3.0-or-later
 * P160 (118.40.220): the game no longer stands still while the GPU finishes with memory it has given back.
 *
 * In both FC 27 logs of the 219 runs every hitch of 40 to 80 ms in play says "waited for give-backs 17 to 60 ms": 46 in 142 s of one, 124 in the other. The game ends a memory pool
 * of 4 to 8 MiB and gives its pages back; the host first waits until the GPU has done everything handed to it (16 ms on the average of the 64 in the log, up to three pictures),
 * then copies the bytes (10 ms), and a job of the game waits for both. The host has a way without that wait, DM_VK_DEFER_FREE=1: it copies at once and frees the Vulkan memory when
 * the GPU is past it. It takes it only with a driver that leaves the range reserved after vkUnmapMemory2 and vkFreeMemory, looked at in the first four give-backs. Ours unmapped the
 * range, as the host does not ask for the reservation from a driver that does not name VK_EXT_map_memory_placed.
 *
 * So an address a placed map was made at stays reserved (PROT_NONE) after the unmap, asked for or not. The address belongs to the application, which had it reserved before the map;
 * this host puts its own pages over it (MAP_FIXED) or unmaps it in every place it calls the unmap from. Nothing is freed early: the host's own wait for the GPU decides, as before.
 * The thread that copies ("dm-giveback") gets the priority of the threads that wait for it.
 *
 * 221: in 220 the switch was never set on the user's host (0.2.3): it stood among the settings of the reviewed hosts. The device log has the host learn that the range stays, and 92
 * hitches with 3.7 s of waiting as before. It is set in p59_gpu_prof now; test_p162_env.sh runs those lines.
 *
 * MC7_POOL_ROOM=0 turns it off. An older host does not know the switch and waits as before. */
#ifndef MC7_P160_ROOM_H
#define MC7_P160_ROOM_H
#include <sys/prctl.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdatomic.h>
static inline bool p160_on(void){
 static atomic_int on=-1;int v=atomic_load_explicit(&on,memory_order_relaxed);
 if(v<0){const char *e=getenv("MC7_POOL_ROOM");v=!(e&&!strcmp(e,"0"));atomic_store_explicit(&on,v,memory_order_relaxed);}
 return v;
}
/* a placed map's address given up: reserved still (keep), as one piece nobody can read or write, or free for anyone */
static inline bool p160_close(void *at,size_t n,bool keep){
 return keep?mmap(at,n,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)!=MAP_FAILED:!munmap(at,n);
}
/* 1 the first time the giving-back thread comes here and its priority could be set, -1 when not, 0 else */
static inline int p160_thread(void){
 static _Thread_local int seen;char name[17]="";
 if(seen)return 0;
 seen=1;
 if(prctl(PR_GET_NAME,name,0,0,0)||strcmp(name,"dm-giveback"))return 0;
 return setpriority(PRIO_PROCESS,0,-8)?-1:1;
}
#endif
