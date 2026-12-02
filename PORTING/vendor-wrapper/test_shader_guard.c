#include <assert.h>
#include <stdio.h>
#include "mc7_shader_guard.h"
#define H 0x07230203u,0x00010000u,0,16,0
int main(void){
    uint32_t plain[]={H,(4u<<16)|15u,4,1,0};
    uint32_t dual[]={H,(4u<<16)|15u,4,1,0,(4u<<16)|71u,2,32,1};
    uint32_t member[]={H,(4u<<16)|15u,4,1,0,(5u<<16)|72u,2,0,32,1};
    uint32_t compute[]={H,(4u<<16)|15u,5,1,0};
    uint32_t malformed[]={H,(7u<<16)|15u,4,1,0};
    uint32_t multi[]={H,(4u<<16)|15u,4,1,0,(4u<<16)|15u,4,2,0};
    assert(mc7_shader_safe_candidate(plain,sizeof(plain)/4));
    assert(!mc7_shader_safe_candidate(dual,sizeof(dual)/4));
    assert(!mc7_shader_safe_candidate(member,sizeof(member)/4));
    assert(!mc7_shader_safe_candidate(compute,sizeof(compute)/4));
    assert(!mc7_shader_safe_candidate(malformed,sizeof(malformed)/4));
    assert(!mc7_shader_safe_candidate(multi,sizeof(multi)/4));
    puts("R127 shader guard passed");
}
