/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include "mc7_p1_host.h"
#include "mc7_cv12_copy.h"
#include <assert.h>

static void formats(void){
    const VkFormat fallback[]={
        VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_SRGB,
        VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_SRGB,
        VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_SRGB,
        VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_SRGB,
        VK_FORMAT_R8_UNORM,VK_FORMAT_R8_SNORM,VK_FORMAT_R8G8_UNORM,VK_FORMAT_R8G8_SNORM,
        VK_FORMAT_R16G16B16A16_SFLOAT,VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_FORMAT_R8G8B8A8_UNORM,VK_FORMAT_R8G8B8A8_SRGB
    };
    for(unsigned i=0;i<16;i++){
        VkFormat f=VK_FORMAT_BC1_RGB_UNORM_BLOCK+i;
        bool dual=i<8||i>=14,decoded=i==9||i==11||i==12||i==13;
        VkFormat astc=dual&&(i&1)?VK_FORMAT_ASTC_4x4_SRGB_BLOCK:VK_FORMAT_ASTC_4x4_UNORM_BLOCK;
        assert(mc7_bc_fallback_format(f)==fallback[i]);
        assert(mc7_bc_route(f,astc,false,false)==fallback[i]);
        assert(mc7_bc_route(f,VK_FORMAT_UNDEFINED,true,false)==fallback[i]);
        assert(mc7_bc_route(f,astc,true,true)==fallback[i]);
        assert(mc7_bc_route(f,astc,true,false)==(decoded?fallback[i]:astc));
        for(unsigned j=0;j<16;j++){
            VkFormat g=VK_FORMAT_BC1_RGB_UNORM_BLOCK+j;
            bool twin=dual&&(i^1u)==j;
            assert(mc7_bc_decoded_copy(f,g,0,0)==(i==j||twin));
            assert(!mc7_bc_decoded_copy(f,g,astc,0));
            assert(!mc7_bc_decoded_copy(f,g,0,astc));
            assert((mc7_bc_other_format(f)==g)==twin);
        }
    }
    assert(!mc7_bc_route(VK_FORMAT_R8_UNORM,VK_FORMAT_ASTC_4x4_UNORM_BLOCK,true,false));
    assert(!mc7_bc_decoded_copy(0,0,0,0));
}
static void titles(void){
    const char *hosts[]={"8d8214e74b60","7ee9f0c957e9","b208b0cc8ca4"};
    const char *excluded[]={"","/x/0100DEAD00000000_","/x/0100G00000000000",
        "/x/0000000000000000","/x/0100DEAD00000000/0100DEAD00000001",
        "/x/010035F022078000","/x/0100C49025D3E000","/x/0100F7E00C70E000",
        "/x/01003D100E9C6000","/x/0100F2C0115B6000","/x/01007EF00011E000",
        "/x/010075101EF84000","/x/0100AD80208A8000"};
    for(unsigned k=0;k<3;k++){
        const char *host=hosts[k];
        for(unsigned i=0;i<sizeof(excluded)/sizeof(excluded[0]);i++){
            assert(!setenv("DM_TEMP",excluded[i],1));
            assert(!mc7_generic_title(host));
        }
        for(unsigned i=0;i<64;i++){
            char path[64];
            snprintf(path,sizeof(path),"/games/0100DEAD%08X/cache",i);
            assert(!setenv("DM_TEMP",path,1));
            assert(!mc7_generic_title(NULL)&&!mc7_generic_title("b208b0cc8ca4x"));
            assert(mc7_generic_title(host)&&!p1_host_recognized(host));
            assert(!p82_position_profile(host)&&!mc7_db114());
            assert(!unsetenv("DM_VK_PSO_SLOTS"));
            assert(!unsetenv("DM_VK_TABLE_PREMAKE"));
            assert(!unsetenv("DM_VK_POOL_FB"));
            assert(!mc7_cv6_performance(host));
            assert(!mc7_alt021_start(host,i&1?2047:2048));
            assert(!strcmp(getenv("DM_RES_SCALE"),"1"));
            assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"0"));
            assert(!strcmp(getenv("DM_VK_TEX_MEMO"),"1"));
            assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),i&1?"1":"2"));
            assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),"2048"));
            assert(!strcmp(getenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"),"2048"));
            assert(!!getenv("DM_VK_TABLE_PREMAKE")== (k==2));
            assert(!!getenv("DM_VK_POOL_FB")== (k==2));
            assert(!getenv("DM_VK_PCACHE")&&!getenv("DM_OPMODE")&&!getenv("DM_ASPECT"));
            assert(!getenv("MC7_NAN_HOLD")&&!getenv("MC7_TBUF_ATOMIC")&&!getenv("DM_VK_SB_GW"));
        }
    }
    assert(!setenv("DM_VK_TEX_SOFT","1",1)&&!setenv("DM_VK_PSO_SLOTS","3",1));
    assert(!setenv("DM_VK_PREWARM_MEM_MB","3072",1));
    assert(!mc7_cv6_performance(hosts[2])&&!mc7_alt021_start(hosts[2],1536));
    assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1")&&!strcmp(getenv("DM_VK_PSO_SLOTS"),"3"));
    assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),"3072"));
}
int main(void){
    formats();
    titles();
    puts("PASS 16 BC variants, 256 decoded copy pairs, 64 synthetic title IDs across 3 NXNative builds");
    return 0;
}
