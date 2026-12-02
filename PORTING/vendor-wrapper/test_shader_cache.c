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
    /* Force five distinct keys into the same four-way set, verify LRU
     * eviction, exact-key hits and positive-over-negative protection. */
    assert(mc7_mesa_hash(input,0)==UINT64_C(0xef46db3751d8e999));
    uint32_t coll[5][256];
    for(unsigned i=0;i<R103_RAM_SLOTS;i++){
        free(r103_ram[i].payload);r103_ram[i]=(struct r103_ram_entry){0};
    }
    uint32_t suffix=1;
    unsigned base=mc7_ram_set(mc7_mesa_hash(input,256));
    for(unsigned i=0;i<5;i++){
        memcpy(coll[i],input,sizeof(input));
        do{
            assert(suffix<100000u); /* Fail explicitly, never loop forever. */
            coll[i][255]=suffix++;
        }while(mc7_ram_set(mc7_mesa_hash(coll[i],256))!=base);
    }
    for(unsigned i=0;i<4;i++)r103_ram_put(coll[i],256,output,128);
    assert(r103_ram_get(coll[0],256,&result,&n)==1);free(result);
    r103_ram_put(coll[4],256,NULL,0);
    assert(!r103_ram_get(coll[1],256,&result,&n));
    assert(r103_ram_get(coll[0],256,&result,&n)==1);free(result);
    r103_ram_put(coll[0],256,NULL,0);
    assert(r103_ram_get(coll[0],256,&result,&n)==1);free(result);
    assert(r103_ram_get(coll[4],256,&result,&n)==2);
    for(unsigned i=0;i<R103_RAM_SLOTS;i++)free(r103_ram[i].payload);
    /* Existing disk files stay readable; absent slots skip syscalls.
     * New publications mark their slot, and stale positives are harmless. */
    assert(p12_slot_index("s0000.bin")==0);
    assert(p12_slot_index("t07ff.bin")==4095);
    assert(p12_slot_index("u03ff.bin")==5119);
    assert(p12_slot_index("n07ff.bin")==7167);
    assert(p12_slot_index("u0400.bin")==-1);
    assert(p12_slot_index("x0000.bin")==-1);
    assert(p12_index_init(fd));
    assert(p12_index_possible(fd,name));
    assert(r64_cache_get(fd,input,256,&result,&n)==1);free(result);
    r105_slot2(alt,r64_hash(other,256));
    assert(!p12_index_possible(fd,alt));
    assert(!r64_cache_get(fd,other,256,&result,&n));
    assert(r64_cache_put(fd,other,256,output,128));
    assert(p12_index_possible(fd,alt));
    assert(r64_cache_get(fd,other,256,&result,&n)==1);free(result);
    assert(!unlinkat(fd,alt,0));
    assert(p12_index_possible(fd,alt)); /* stale positive only */
    assert(!r64_cache_get(fd,other,256,&result,&n));
    assert(p12_index_skipped>0);
    assert(!unlinkat(fd,name,0));close(fd);assert(!rmdir(dir));
    int app=r64_open_cache();if(app>=0)close(app);
    puts("R64 cache hit, exact-input collision rejection, corruption and symlink tests passed");
    return 0;
}
