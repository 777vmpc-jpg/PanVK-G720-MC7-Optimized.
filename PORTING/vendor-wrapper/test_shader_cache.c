/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_shader_cache.h"
int main(void){
    char dir[]="/tmp/mc7-spv-cache-XXXXXX";
    assert(mkdtemp(dir));
    int fd=open(dir,O_RDONLY|O_DIRECTORY|O_CLOEXEC);assert(fd>=0);
    uint32_t input[256]={0x07230203u,0x00010300u},output[128]={0x07230203u,0x00010300u};
    uint32_t *result=NULL;size_t n=0;
    assert(!r64_cache_get(fd,input,256,&result,&n)&&!result);
    assert(r64_cache_put(fd,input,256,output,128));
    assert(r64_cache_get(fd,input,256,&result,&n)&&n==128&&!memcmp(result,output,sizeof(output)));free(result);
    /* Equal slot, different source must miss, even with a valid existing entry. */
    uint32_t other[256];memcpy(other,input,sizeof(other));
    while(1){other[255]++;if((r64_hash(other,256)&2047u)==(r64_hash(input,256)&2047u))break;}
    assert(!r64_cache_get(fd,other,256,&result,&n));
    assert(r64_cache_put(fd,other,256,output,128));
    assert(r64_cache_get(fd,other,256,&result,&n)&&n==128);free(result);
    assert(r64_cache_get(fd,input,256,&result,&n)&&n==128);free(result);
    char alt[24];r105_slot2(alt,r64_hash(other,256));
    assert(r64_cache_put(fd,other,256,NULL,0));
    /* Positive cache wins even when a negative file shares its input. */
    assert(r64_cache_get(fd,other,256,&result,&n)==1&&n==128);free(result);
    assert(!unlinkat(fd,alt,0));
    assert(r64_cache_get(fd,other,256,&result,&n)==2&&!result&&!n);
    r108_negative_slot(alt,r64_hash(other,256));
    assert(r64_cache_get(fd,input,256,&result,&n)==1&&n==128);free(result);
    /* Negative entries also require exact input and valid metadata. */
    int neg=openat(fd,alt,O_RDWR|O_CLOEXEC);assert(neg>=0);
    uint64_t bad_hash=1;assert(pwrite(neg,&bad_hash,sizeof(bad_hash),offsetof(struct r64_cache_header,output_hash))==sizeof(bad_hash));close(neg);
    assert(!r64_cache_get(fd,other,256,&result,&n));
    assert(!unlinkat(fd,alt,0));
    /* Force a second-bank collision without millions of brute-force hashes.
     * Store the valid primary entry's bytes under other's secondary name. */
    char primary[24];r64_slot(primary,r64_hash(input,256));
    r105_slot2(alt,r64_hash(other,256));
    assert(!linkat(fd,primary,fd,alt,0));
    assert(r64_cache_put(fd,other,256,output,128));
    assert(r64_cache_get(fd,other,256,&result,&n)==1&&n==128);free(result);
    assert(r64_cache_get(fd,input,256,&result,&n)==1&&n==128);free(result);
    char third[24];r114_slot3(third,r64_hash(other,256));
    assert(!unlinkat(fd,third,0));
    assert(!unlinkat(fd,alt,0));

    char name[24];r64_slot(name,r64_hash(input,256));
    int f=openat(fd,name,O_RDWR|O_CLOEXEC);assert(f>=0);
    uint32_t bad=123;assert(pwrite(f,&bad,4,sizeof(struct r64_cache_header)+sizeof(input)+8)==4);close(f);
    assert(!r64_cache_get(fd,input,256,&result,&n));
    assert(r64_cache_put(fd,input,256,output,128));
    assert(!unlinkat(fd,name,0));assert(!symlinkat("/dev/null",fd,name));
    assert(!r64_cache_get(fd,input,256,&result,&n));
    assert(r64_cache_put(fd,input,256,output,128));
    assert(r64_cache_get(fd,input,256,&result,&n));free(result);
    /* RAM cache copies outputs, verifies original bytes and can remember
     * that an eligible shader had no useful optimization. */
    assert(!r103_ram_get(input,256,&result,&n)&&!result);
    r103_ram_put(input,256,output,128);
    assert(r103_ram_get(input,256,&result,&n)==1&&n==128&&!memcmp(result,output,sizeof(output)));
    result[1]=0;free(result);
    assert(r103_ram_get(input,256,&result,&n)==1&&result[1]==output[1]);free(result);
    assert(!r103_ram_get(other,256,&result,&n));
    r103_ram_put(other,256,NULL,0);
    assert(r103_ram_get(other,256,&result,&n)==2&&!result&&!n);
    uint32_t collision[256];memcpy(collision,input,sizeof(collision));
    uint64_t h=r64_hash(input,256);
    do{collision[255]++;}while(((r64_hash(collision,256)^(r64_hash(collision,256)>>32))&63u)!=((h^(h>>32))&63u));
    r103_ram_put(input,256,output,128);
    r103_ram_put(collision,256,NULL,0);
    assert(!r103_ram_get(input,256,&result,&n));
    assert(r103_ram_get(collision,256,&result,&n)==2);
    assert(!unlinkat(fd,name,0));close(fd);assert(!rmdir(dir));
    int app=r64_open_cache();if(app>=0)close(app);
    puts("R64 cache hit, exact-input collision rejection, corruption and symlink tests passed");
    return 0;
}
