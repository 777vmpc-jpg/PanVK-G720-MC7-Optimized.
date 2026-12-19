/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct { uint64_t srcOffset,dstOffset,size; } VkBufferCopy;
typedef struct { uint64_t bufferOffset; } VkBufferImageCopy;
#include "mc7_copy_coalesce.h"
#include "mc7_db150_pack.h"
int main(void){
    VkBufferCopy c[256]={{0,0,64},{64,320,64},{0},{144,704,8}};
    VkBufferImageCopy d[256]={{64},{384},{384},{768}};
    bool r[256]={false,false,true,false};
    assert(!db150_pack(c,d,r,0,1024)&&!db150_pack(c,d,r,257,1024));
    assert(!db150_pack(c,d,r,4,768)&&!db150_pack(c,d,r,4,UINT64_MAX));
    assert(c[1].dstOffset==320&&d[0].bufferOffset==64);
    assert(db150_pack(c,d,r,4,1024));
    assert(c[1].dstOffset==64&&c[3].dstOffset==128);
    assert(d[0].bufferOffset==192&&d[1].bufferOffset==448&&d[2].bufferOffset==448&&d[3].bufferOffset==768);
    c[2]=c[3];assert(mc7_coalesce_copies(c,3)==2&&c[0].size==128&&c[1].srcOffset==144);
    for(uint32_t n=2;n<=256;n++){
        uint64_t size=0,expected=0;
        for(uint32_t i=0;i<n;i++){
            r[i]=i%7==3||i%7==4;
            if(r[i]){d[i]=d[i-1];continue;}
            uint64_t bytes=(1+i%24)*8;
            c[i]=(VkBufferCopy){i*512,size,bytes};
            size+=(bytes+63)&~63ull;
            d[i].bufferOffset=size;
            size+=(1+i%13)*64;
        }
        assert(db150_pack(c,d,r,n,size));
        for(uint32_t i=0;i<n;i++)if(!r[i]){
            assert(c[i].dstOffset==expected&&c[i].srcOffset==i*512);
            expected+=(c[i].size+63)&~63ull;
        }
        for(uint32_t i=0;i<n;i++){
            if(r[i]){assert(d[i].bufferOffset==d[i-1].bufferOffset);continue;}
            assert(d[i].bufferOffset==expected);
            expected+=(1+i%13)*64;
        }
        assert(expected==size);
    }
    puts("DB150 expanded BC layout, coalescing and fallback PASS");
}
