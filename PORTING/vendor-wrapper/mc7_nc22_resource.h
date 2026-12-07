#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Keep the decoder's existing hard size and aggregate limits. FC's
 * expanded BC work can use a 3/2 class between powers of two instead of
 * rounding every request to the next power of two. All sizes page aligned. */
static inline uint64_t nc22_scratch_capacity(uint64_t size,uint64_t limit,bool compact){
    if(size>limit||limit<4096)return 0;
    uint64_t c=4096;
    while(c<size){
        if(c>limit/2){c=limit;break;}
        uint64_t half=c+c/2;
        if(compact&&c>=65536&&size<=half)return half;
        c*=2;
    }
    return c>=size?c:0;
}
/* Retain a small working pool at safe completed resets, rather than
 * reserving every pool that a transient loading burst ever needed. */
static inline unsigned nc22_push_keep(unsigned count,unsigned pressure,bool retain){
    if(!retain)return 0;
    unsigned cap=pressure>=2?1u:pressure==1?2u:count;
    return count<cap?count:cap;
}
static inline bool nc22_pool_candidate(uint64_t have,uint64_t want,unsigned used){
    return have==want&&used<256u;
}
