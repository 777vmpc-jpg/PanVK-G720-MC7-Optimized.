/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_shader_cache.h"
int main(void){
    char dir[]="/tmp/mc7-spv-cache-XXXXXX";
    assert(mkdtemp(dir));
    int fd=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);assert(fd>=0);
    uint32_t input[256]={0x07230203u,0x00010300u},output[128]={0x07230203u,0x00010300u};
    assert(!r89_noopt_get(input,256,false));
    r89_noopt_put(input,256,false);
    assert(r89_noopt_get(input,256,false));
    assert(!r89_noopt_get(input,256,true));
    uint32_t collision[256];memcpy(collision,input,sizeof(collision));
    do{collision[255]++;}while((r64_hash(collision,256)&31u)!=(r64_hash(input,256)&31u));
    assert(!r89_noopt_get(collision,256,false));
    r89_noopt_put(collision,256,false);
    assert(!r89_noopt_get(input,256,false)&&r89_noopt_get(collision,256,false));
    uint32_t *result=NULL;size_t n=0;
    assert(!r64_cache_get(fd,input,256,&result,&n)&&!result);
    assert(r64_cache_put(fd,input,256,output,128));
    assert(r64_cache_get(fd,input,256,&result,&n)&&n==128&&!memcmp(result,output,sizeof(output)));free(result);
    /* Equal slot, different source must miss, even with a valid existing entry. */
    uint32_t other[256];memcpy(other,input,sizeof(other));
    while(1){other[255]++;if((r64_hash(other,256)&2047u)==(r64_hash(input,256)&2047u))break;}
    assert(!r64_cache_get(fd,other,256,&result,&n));
    char name[24];r64_slot(name,r64_hash(input,256));
    int f=openat(fd,name,O_RDWR|O_CLOEXEC);assert(f>=0);
    uint32_t bad=123;assert(pwrite(f,&bad,4,sizeof(struct r64_cache_header)+sizeof(input)+8)==4);close(f);
    assert(!r64_cache_get(fd,input,256,&result,&n));
    assert(r64_cache_put(fd,input,256,output,128));
    assert(!unlinkat(fd,name,0));assert(!symlinkat("/dev/null",fd,name));
    assert(!r64_cache_get(fd,input,256,&result,&n));
    assert(r64_cache_put(fd,input,256,output,128));
    assert(r64_cache_get(fd,input,256,&result,&n));free(result);
    assert(!unlinkat(fd,name,0));
    /* Verify old slot lookup after expanding from 2048 to 4096 slots. */
    while(!(r64_hash(input,256)&R74_LEGACY_CACHE_SLOTS))input[255]++;
    assert(r64_cache_put(fd,input,256,output,128));
    r64_slot(name,r64_hash(input,256));
    char legacy[24];
    snprintf(legacy,sizeof(legacy),"s%04x.bin",(unsigned)(r64_hash(input,256)&(R74_LEGACY_CACHE_SLOTS-1)));
    assert(strcmp(name,legacy)&&!renameat(fd,name,fd,legacy));
    assert(r64_cache_get(fd,input,256,&result,&n)&&n==128&&!memcmp(result,output,sizeof(output)));free(result);
    assert(!unlinkat(fd,legacy,0));close(fd);assert(!rmdir(dir));
    int app=r64_open_cache(false);if(app>=0)close(app);
    app=r64_open_cache(true);if(app>=0)close(app);
    puts("R74 cache legacy compatibility, hit, exact-input collision rejection, corruption and symlink tests passed");
    return 0;
}
