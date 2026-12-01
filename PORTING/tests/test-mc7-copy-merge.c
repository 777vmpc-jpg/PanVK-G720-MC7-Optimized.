#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "mc7_copy_merge.h"
static VkDeviceMemoryCopyKHR region(uint64_t s,uint64_t d,uint64_t n) {
 return (VkDeviceMemoryCopyKHR){.srcRange={s,n},.dstRange={d,n}};
}
int main(void){
 VkDeviceMemoryCopyKHR a=region(0,4096,32),b=region(32,4128,64);
 assert(mc7_try_merge_copy(&a,&b)&&a.srcRange.size==96&&a.dstRange.size==96);
 a=region(0,4096,32);b=region(32,4129,64);assert(!mc7_try_merge_copy(&a,&b));
 b=region(32,4128,64);b.srcFlags=1;assert(!mc7_try_merge_copy(&a,&b));
 b.srcFlags=0;b.pNext=&a;assert(!mc7_try_merge_copy(&a,&b));
 a=region(UINT64_MAX-8,4096,8);b=region(UINT64_MAX,4104,8);assert(!mc7_try_merge_copy(&a,&b));
 a=region(0,16,16);b=region(16,32,16);assert(!mc7_try_merge_copy(&a,&b));
 unsigned char src[1024],ref[1024],out[1024];
 for(unsigned i=0;i<1024;i++)src[i]=(unsigned char)(i*37u);
 unsigned seed=123;
 for(unsigned t=0;t<10000;t++){
  VkDeviceMemoryCopyKHR r[16];unsigned s=0,d=0,k=0;
  memset(ref,0xcc,sizeof ref);memset(out,0xcc,sizeof out);
  for(unsigned i=0;i<16;i++){
   seed=seed*1664525u+1013904223u;unsigned n=1+(seed>>28);
   r[i]=region(s,4096+d,n);memcpy(ref+d,src+s,n);
   s+=n+(seed&1);d+=n+((seed>>1)&1);
  }
  for(unsigned i=0;i<16;i++){
   VkDeviceMemoryCopyKHR cur=r[i];while(i+1<16&&mc7_try_merge_copy(&cur,&r[i+1]))i++;
   memcpy(out+cur.dstRange.address-4096,src+cur.srcRange.address,cur.srcRange.size);k++;
  }
  assert(k<=16&&!memcmp(ref,out,sizeof ref));
 }
 puts("10000 randomized byte-for-byte copy cases passed; flags, gaps, overflow and overlap checked");
}
