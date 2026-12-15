#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "mc7_p1_host.h"
static const char *keys[]={"DM_VK_IMG_LIMIT_MB","MC7_IMG_LIMIT_MB","DM_VK_IMG_RESERVE_MB","DM_VK_IMG_PSI","DM_VK_IMG_GPU_ONCE","DM_VK_UB_INC","DM_VK_REUP_SAME"};
static void clear(void){for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);i++)assert(!unsetenv(keys[i]));}
static void eq(const char *k,const char *v){const char *p=getenv(k);assert(p&&!strcmp(p,v));}
int main(void){
    const char *newer="7ee9f0c957e9",*older="8d8214e74b60";
    assert(!setenv("DM_TEMP","/t/0100C49025D3E000",1));
    clear();assert(!mc7_b12_fc_engine(older));assert(!getenv("DM_VK_IMG_LIMIT_MB"));
    assert(!mc7_b12_fc_engine("7ee9f0c957e8"));
    assert(mc7_b12_fc_engine(newer));
    eq("DM_VK_IMG_LIMIT_MB","0");eq("DM_VK_IMG_RESERVE_MB","1536");eq("DM_VK_IMG_PSI","1");eq("DM_VK_IMG_GPU_ONCE","1");eq("DM_VK_UB_INC","1");
    assert(!getenv("DM_VK_REUP_SAME"));
    assert(mc7_b12_fc_engine(newer));eq("DM_VK_IMG_LIMIT_MB","0");
    clear();assert(!setenv("MC7_IMG_LIMIT_MB","1600",1));assert(mc7_b12_fc_engine(newer));assert(!getenv("DM_VK_IMG_LIMIT_MB")&&!getenv("DM_VK_IMG_GPU_ONCE"));eq("DM_VK_UB_INC","1");
    clear();assert(!setenv("DM_VK_IMG_LIMIT_MB","1700",1));assert(mc7_b12_fc_engine(newer));eq("DM_VK_IMG_LIMIT_MB","1700");assert(!getenv("DM_VK_IMG_GPU_ONCE"));
    clear();assert(!setenv("DM_VK_IMG_LIMIT_MB","0",1));assert(!setenv("DM_VK_IMG_RESERVE_MB","2048",1));assert(!setenv("DM_VK_IMG_PSI","0",1));assert(!setenv("DM_VK_IMG_GPU_ONCE","0",1));assert(!setenv("DM_VK_UB_INC","0",1));assert(mc7_b12_fc_engine(newer));eq("DM_VK_IMG_RESERVE_MB","2048");eq("DM_VK_IMG_PSI","0");eq("DM_VK_IMG_GPU_ONCE","0");eq("DM_VK_UB_INC","0");
    clear();assert(!setenv("DM_TEMP","/t/0100F7E00C70E000",1));assert(!mc7_b12_fc_engine(newer));assert(!getenv("DM_VK_IMG_LIMIT_MB")&&!getenv("DM_VK_UB_INC"));
    assert(!setenv("DM_TEMP","/t/01003D100E9C6000",1));assert(!mc7_b12_fc_engine(newer));assert(!getenv("DM_VK_IMG_LIMIT_MB"));
    puts("B12 exact FC 0.2.2 adaptive cache and clean uniform shadow policy, overrides and title isolation PASS");
    return 0;
}
