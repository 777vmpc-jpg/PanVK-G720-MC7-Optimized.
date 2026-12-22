#include <assert.h>
#include <stdio.h>
#include "mc7_image_memo.h"
static atomic_uint_fast64_t gen[MC7_IMAGE_MEMO_BUCKETS];
static struct mc7_image_memo_entry a[MC7_IMAGE_MEMO_SLOTS],b[MC7_IMAGE_MEMO_SLOTS];
int main(void){
    uint32_t f,n; uint64_t x=1,y=2,z=1025;
    assert(!mc7_image_memo_get(a,gen,x,&f,&n));
    mc7_image_memo_put(a,gen,x,133,149);
    mc7_image_memo_put(b,gen,x,133,149);
    mc7_image_memo_put(a,gen,y,139,153);
    mc7_image_memo_invalidate(gen,mc7_image_memo_bucket(y));
    assert(mc7_image_memo_get(a,gen,x,&f,&n)&&f==133&&n==149);
    assert(!mc7_image_memo_get(a,gen,y,&f,&n));
    mc7_image_memo_invalidate(gen,mc7_image_memo_bucket(x));
    assert(!mc7_image_memo_get(a,gen,x,&f,&n));
    assert(!mc7_image_memo_get(b,gen,x,&f,&n));
    mc7_image_memo_put(a,gen,x,0,0);
    assert(mc7_image_memo_get(a,gen,x,&f,&n)&&!f&&!n);
    mc7_image_memo_invalidate(gen,mc7_image_memo_bucket(x));
    assert(!mc7_image_memo_get(a,gen,x,&f,&n));
    mc7_image_memo_put(a,gen,x,137,151);
    /* 164: four different buckets that previously aliased one slot. */
    for(unsigned k=1;k<=3;k++){
        uint64_t key=x+256u*k;
        mc7_image_memo_put(a,gen,key,139+k,153+k);
        assert(mc7_image_memo_get(a,gen,x,&f,&n)&&f==137&&n==151);
    }
    for(unsigned k=1;k<=3;k++){
        uint64_t key=x+256u*k;
        assert(mc7_image_memo_get(a,gen,key,&f,&n)&&f==139+k&&n==153+k);
    }
    mc7_image_memo_put(a,gen,z,139,153);
    assert(!mc7_image_memo_get(a,gen,x,&f,&n));
    assert(mc7_image_memo_get(a,gen,z,&f,&n)&&f==139&&n==153);
    puts("R67 image memo: unrelated mutation, multi-cache invalidation, negative cache, handle reuse and slot collision passed");
    return 0;
}
