/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_any_cmd.h: every kind of argument (registers, floats, the stack) and the return value reach the command unchanged, after the first function saw the command buffer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mc7_any_cmd.h"
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
static VkCommandBuffer seen;static int order;
static __attribute__((noinline)) double spoil(double a,double b,double c,double d,double e,double f,double g,double h,long i,long j,long k,long l,long m,long n){return a*b+c*d+e*f+g*h+(double)(i^j^k^l^m^n);}
static void first(VkCommandBuffer cb){CHECK(order==0);order=1;seen=cb;volatile double r=spoil(9,8,7,6,5,4,3,2,11,12,13,14,15,16);(void)r;}
static void other(VkCommandBuffer cb){CHECK(order==0);order=1;seen=cb;}
typedef double (*many)(VkCommandBuffer,long,long,long,long,long,long,long,long,long,int,float,double,float,double,float,double,float,double,float,double);
static double got_many(VkCommandBuffer cb,long a,long b,long c,long d,long e,long f,long g,long h,long i,int j,float p,double q,float r,double s,float t,double u,float v,double w,float x,double y){
    CHECK(order==1);order=2;CHECK(cb==seen);
    CHECK(a==1&&b==2&&c==3&&d==4&&e==5&&f==6&&g==7&&h==8&&i==9&&j==10);
    CHECK(p==.5f&&q==1.5&&r==2.5f&&s==3.5&&t==4.5f&&u==5.5&&v==6.5f&&w==7.5&&x==8.5f&&y==9.5);return 42.25;}
static VkResult got_one(VkCommandBuffer cb){CHECK(order==1);order=2;CHECK(cb==seen);return VK_ERROR_DEVICE_LOST;}
#define N(i) static uint32_t n_##i(VkCommandBuffer cb,uint32_t v){(void)cb;return v+i##u;}
#define R8(m,b) m(b##0) m(b##1) m(b##2) m(b##3) m(b##4) m(b##5) m(b##6) m(b##7)
R8(N,1) R8(N,2) R8(N,3) R8(N,4)
int main(void){
    VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x123456789abcdef0ull;
    for(int k=0;k<2;k++){
        order=0;many f=(many)mc7_any_cmd(k?other:first,(PFN_vkVoidFunction)got_many);CHECK(f);
        CHECK(f(cb,1,2,3,4,5,6,7,8,9,10,.5f,1.5,2.5f,3.5,4.5f,5.5,6.5f,7.5,8.5f,9.5)==42.25&&order==2&&seen==cb);
        order=0;PFN_vkEndCommandBuffer g=(PFN_vkEndCommandBuffer)mc7_any_cmd(k?other:first,(PFN_vkVoidFunction)got_one);CHECK(g);
        CHECK(g(cb)==VK_ERROR_DEVICE_LOST&&order==2);
        CHECK((PFN_vkVoidFunction)g==mc7_any_cmd(k?other:first,(PFN_vkVoidFunction)got_one)&&(void *)g!=(void *)f);
    }
    typedef uint32_t (*u)(VkCommandBuffer,uint32_t);
    static const struct {u f;uint32_t v;} t[]={
#define T(i) {n_##i,i},
        R8(T,1) R8(T,2) R8(T,3) R8(T,4)};
    u w[32];for(unsigned i=0;i<32;i++)CHECK((w[i]=(u)mc7_any_cmd(other,(PFN_vkVoidFunction)t[i].f)));
    for(unsigned i=0;i<32;i++){order=0;CHECK(w[i](cb,1000)==1000+t[i].v&&order==1);}
    /* the last place works, the one after it is refused */
    unsigned n=36;for(;n<MC7_ANY_MAX;n++)CHECK(mc7_any_cmd(first,(PFN_vkVoidFunction)(uintptr_t)(0x1000+n*8)));
    CHECK(!mc7_any_cmd(first,(PFN_vkVoidFunction)(uintptr_t)0x8)&&!mc7_any_cmd(first,NULL));
    mc7_any_slot[MC7_ANY_MAX-1]=(struct mc7_any){other,(PFN_vkVoidFunction)n_17};order=0;
    PFN_vkVoidFunction l;const char *at=mc7_any_code+(size_t)(MC7_ANY_MAX-1)*MC7_ANY_STEP;memcpy(&l,&at,sizeof l);CHECK(((u)l)(cb,3)==20&&order==1);
    puts("any command: ok");return 0;
}
