/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <unistd.h>
#include "mc7_p1_host.h"
#include "mc7_witcher.h"
static void test_witcher_cache(void){
    char tmp[]="/tmp/mc7-witcher-cache-XXXXXX";
    char actual[1024],legacy[1024],stamp[1028],keys[1024];
    assert(mkdtemp(tmp));
    assert(mc7_witcher_cache_path(actual,tmp)&&strstr(actual,"MC7-Witcher3-ID9-fp0.bin"));
    snprintf(legacy,sizeof(legacy),"%s/vk_pipelines-MC7_Mali_Vendor_Bridge_118.40.132_Witcher_3_4.04b_-fp0.bin",tmp);
    snprintf(stamp,sizeof(stamp),"%s.lib",legacy);
    FILE *f=fopen(legacy,"wb");
    assert(f&&fwrite((char[33]){0},33,1,f)==1&&!fclose(f));
    assert(mc7_witcher_cache_path(actual,tmp)&&strcmp(actual,legacy));  /* unfinished save */
    f=fopen(stamp,"wb");
    assert(f&&fputs("stamp",f)>=0&&!fclose(f));
    assert(mc7_witcher_cache_path(actual,tmp)&&!strcmp(actual,legacy));
    assert(!setenv("DM_VK_PCACHE","0",1));
    assert(!unsetenv("DM_VK_PREWARM_FILE"));
    assert(!mc7_witcher_cache_defaults(tmp,true,false)&&!strcmp(getenv("DM_VK_PCACHE"),"0")&&!getenv("DM_VK_PREWARM_FILE"));
    assert(!unsetenv("DM_VK_PCACHE"));
    assert(mc7_witcher_cache_defaults(tmp,false,false)&&!strcmp(getenv("DM_VK_PCACHE"),legacy));
    snprintf(keys,sizeof(keys),"%s/vk_pipelines.keys",tmp);
    assert(!strcmp(getenv("DM_VK_PREWARM_FILE"),keys));
    assert(!unsetenv("DM_VK_PCACHE")&&!unsetenv("DM_VK_PREWARM_FILE"));
    assert(mc7_witcher_cache_defaults(tmp,true,false)&&strstr(getenv("DM_VK_PCACHE"),"MC7-Witcher3-r63-fp0.bin"));
    assert(!strcmp(getenv("DM_VK_PREWARM_FILE"),keys));
    assert(!unsetenv("DM_VK_PCACHE")&&!unsetenv("DM_VK_PREWARM_FILE"));
    assert(mc7_witcher_cache_defaults(tmp,true,true)&&strstr(getenv("DM_VK_PCACHE"),"MC7-Witcher3-r63-deep-v1-fp0.bin"));
    assert(!unlink(stamp)&&!unlink(legacy)&&!rmdir(tmp));
}
int main(void){
    assert(setenv("DM_TEMP","/data/game/0100F2C0115B6000",1)==0);
    assert(p1_new_host("e446caefbb24"));
    assert(p1_new_host("ee7947e016f6"));
    assert(p1_new_host("663e598b3c93"));
    assert(!p40_fc_etc_host("663e598b3c93"));
    assert(p1_reviewed_host("21d8242068b9"));
    assert(!p1_reviewed_host("unreviewed"));
    assert(!p1_reviewed_host(NULL));
    assert(!p5_push_allowed("663e598b3c93",NULL));
    assert(!p5_push_allowed("unreviewed","1"));
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(p40_push_requested("663e598b3c93","1"));
    assert(setenv("DM_TEMP","/data/game/0100C49025D3E000/cache",1)==0);
    assert(p1_new_host("663e598b3c93"));
    assert(p40_fc_etc_host("663e598b3c93"));
    assert(!p40_fc_etc_host("21d8242068b9"));
    assert(!p40_fc_etc_host("ee7947e016f6"));
    assert(!p40_fc_etc_host(NULL));
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(p40_push_requested("663e598b3c93","1"));
    assert(!p40_push_requested("663e598b3c93","0"));
    assert(!p40_push_requested("663e598b3c93","2"));
    assert(!p40_push_requested("ee7947e016f6",NULL));
    assert(!p40_push_requested(NULL,NULL));
    assert(setenv("DM_TEMP","/data/game/0100F7E00C70E000",1)==0);
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(!p40_push_requested("663e598b3c93","1"));
    assert(setenv("DM_TEMP","/data/game/0100C49025D3E000x",1)==0);
    assert(!p1_new_host("663e598b3c93"));
    assert(!p40_fc_etc_host("663e598b3c93"));
    assert(unsetenv("DM_TEMP")==0);
    assert(!p1_new_host("663e598b3c93"));
    assert(!p40_push_requested("663e598b3c93",NULL));
    assert(!p40_fc_etc_host("663e598b3c93"));
    assert(p30_mali_package("dev.nxnative.peanutmali.gpt"));
    assert(p30_mali_package("dev.nxnative.peanutmali.mc7"));
    assert(p30_mc7_package("dev.nxnative.peanutmali.mc7"));
    assert(p30_mali_reviewed("89d89b63ae39"));
    assert(p30_mali_reviewed("89d89b63ae395dd6c7026756c9035d98166a74cf"));
    assert(p30_mali_reviewed("a42f0a17fb1a"));
    assert(!p30_mali_reviewed("663e598b3c93"));
    assert(p30_mali_package("dev.nxnative.peanutmali.gpt:game"));
    assert(p30_mali_package("dev.nxnative.peanutmali.lab"));
    assert(p30_mali_package("dev.nxnative.peanutmali.lab:renderer"));
    assert(!p30_mali_package("dev.nxnative.android.peanuts"));
    /* 118.40.84: every dev.nxnative.peanutmali.<name> package is a MaliPeanutGPT build (the prefix needs its dot: the bare name and look-alikes stay out) */
    assert(p30_mali_package("dev.nxnative.peanutmali.gpt.other"));
    assert(p30_mali_package("dev.nxnative.peanutmali.cp1:game"));
    assert(!p30_mali_package("dev.nxnative.peanutmali"));
    assert(!p30_mali_package("dev.nxnative.peanutmalix.gpt"));
    assert(p30_mali_reviewed("08647d5c")&&p30_mali_reviewed("ac0804e0")&&p30_mali_reviewed("d62c93af"));
    assert(!p30_mali_package("other.dev.nxnative.peanutmali.gpt"));
    assert(!p30_mali_package(NULL));
    assert(p30_mali_reviewed("723fe0b3e8f9"));
    assert(p30_mali_reviewed("723fe0b3e8f9f29fbc22143031ea562be8e27860"));
    assert(!p30_mali_reviewed("723fe0b3e8f9-other"));
    assert(!p1_reviewed_host("723fe0b3e8f9"));
    puts("P30 host revision, package boundary and profile separation tests passed");
    p1_mc7_host=true;
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(p40_fc_etc_host(NULL)&&p40_fc_etc_host("89abcdef0123")&&p1_new_host(NULL)&&p1_reviewed_host("89abcdef0123"));
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    assert(p40_hogwarts_host("89abcdef0123")&&!p40_fc_etc_host("89abcdef0123"));
    p1_mc7_host=false;
    /* 118.40.117: Peanuts Native 0.2.0 (24f42e1b109d) takes the 0.1.11 profile
     * (family gates on); the loop guard (P64) follows the family.
     * 118.40.118: ETC2/EAC (P63) follows the family too.
     * 118.40.119: the loop guard leaves FC 27 out (the others keep it). */
    {
        const char *h20="24f42e1b109d",*h0111="663e598b3c93",*other="89abcdef0123";
        static const char *const titles[]={"/data/game/0100C49025D3E000","/data/game/0100F2C0115B6000",
            "/data/game/0100F7E00C70E000","/data/game/010035F022078000"};
        assert(p1_host_20(h20)&&!p1_host_20(h0111)&&!p1_host_20(other)&&!p1_host_20(NULL));
        assert(p1_is_0111(h20)&&p1_is_0111(h0111)&&!p1_is_0111(other)&&!p1_is_0111(NULL));
        assert(p1_is_0111_exact(h0111)&&!p1_is_0111_exact(h20)&&!p1_is_0111_exact(NULL));
        for(unsigned i=0;i<4;i++){
            assert(!setenv("DM_TEMP",titles[i],1));
            assert(p63_etc_title_host(h0111)&&p63_etc_title_host(h20));   /* ETC2/EAC: the family */
            assert(!p63_etc_title_host(other)&&!p63_etc_title_host(NULL));
            bool fc=i==0;   /* loop guard: the family, FC 27 apart */
            assert(p64_guard_title_host(h0111)==!fc&&p64_guard_title_host(h20)==!fc);
            assert(!p64_guard_title_host(other)&&!p64_guard_title_host(NULL));
        }
        assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
        assert(p40_fc_etc_host(h20)&&p1_new_host(h20)&&p1_reviewed_host(h20)&&p40_frame_host(h20));
        assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
        assert(p40_hogwarts_host(h20)&&!p40_fc_etc_host(h20));
        assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000x",1));   /* a look-alike title id: nothing */
        assert(!p64_guard_title_host(h20)&&!p63_etc_title_host(h0111)&&!p40_fc_etc_host(h20));
        assert(!unsetenv("DM_TEMP"));
        assert(!p64_guard_title_host(h20)&&!p1_new_host(h20)&&!p1_reviewed_host(h20));
        p1_mc7_host=true;     /* the Peanut Mali MC7 package still counts as the exact 0.1.11 */
        assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
        assert(p63_etc_title_host(NULL)&&p63_etc_title_host(other)&&!p64_guard_title_host(other));
        assert(!setenv("DM_TEMP","/data/game/0100F2C0115B6000",1));
        assert(p64_guard_title_host(NULL)&&p64_guard_title_host(other));
        p1_mc7_host=false;
        puts("118.40.119 host 2.0 profile: family gates on, ETC2/EAC on the family, loop guard on the family but FC 27: PASS");
    }
    {
        const char *host="24f42e1b109d";
        const char *main_id="4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000";
        assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
        assert(p72_witcher_host(host,main_id));
        assert(!unsetenv("MC7_WITCHER_SHADER_OPT"));
        assert(!p75_witcher_shader_opt(host,main_id));
        assert(!setenv("MC7_WITCHER_SHADER_OPT","0",1));
        assert(!p75_witcher_shader_opt(host,main_id));
        assert(!setenv("MC7_WITCHER_SHADER_OPT","1",1));
        assert(p75_witcher_shader_opt(host,main_id));
        assert(!p75_witcher_shader_opt(host,NULL));
        assert(!p75_witcher_shader_opt("663e598b3c93",main_id));
        assert(p72_witcher_host(host,"4bc4a8a814fd46a4831b3aa8e689886b0104c339000000000000000000000000"));
        assert(!p72_witcher_host("663e598b3c93",main_id));
        assert(!p72_witcher_host(host,NULL));
        assert(!p72_witcher_host(host,"4BC4A8A814FD46A4831B3AA8E689886B0"));
        assert(!p72_witcher_host(host,"4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000001"));
        assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000x",1));
        assert(!p72_witcher_host(host,main_id));
        assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
        assert(!p72_witcher_host(host,main_id));
        assert(!p75_witcher_shader_opt(host,main_id));
        assert(!unsetenv("MC7_WITCHER_SHADER_OPT"));
        assert(!unsetenv("DM_TEMP"));
        assert(!p72_witcher_host(host,main_id));

        assert(!unsetenv("MC7_WITCHER_SYNC"));
        assert(!unsetenv("MC7_WITCHER_TRACE"));
        assert(!unsetenv("DM_VK_BIND_LOG"));
        assert(!setenv("DM_VK_PSO_ASYNC","2",1));
        p72_witcher_defaults();
        assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"0"));
        assert(!getenv("DM_VK_BIND_LOG"));
        assert(!setenv("DM_VK_PSO_ASYNC","2",1));
        assert(!setenv("MC7_WITCHER_SYNC","0",1));
        assert(!setenv("MC7_WITCHER_TRACE","1",1));
        p72_witcher_defaults();
        assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"2"));
        assert(!strcmp(getenv("DM_VK_BIND_LOG"),"7e064573d2f24090,095c5da84264dd65"));
        assert(!setenv("DM_VK_BIND_LOG","1234567890abcdef",1));
        p72_witcher_defaults();
        assert(!strcmp(getenv("DM_VK_BIND_LOG"),"1234567890abcdef"));
        puts("Witcher 3 4.04b profile, rollback and binding diagnosis: PASS");
    }
    test_witcher_cache();
    puts("Witcher 3 cache reuse, stamp and explicit override: PASS");
    assert(!unsetenv("MC7_FC_ASYNC_GIVEBACK"));
    assert(!unsetenv("DM_VK_GIVEBACK_ASYNC"));
    p74_fc27_loading_defaults();
    assert(!strcmp(getenv("DM_VK_GIVEBACK_ASYNC"),"1"));
    assert(!setenv("DM_VK_GIVEBACK_ASYNC","0",1));
    p74_fc27_loading_defaults();
    assert(!strcmp(getenv("DM_VK_GIVEBACK_ASYNC"),"0"));
    assert(!unsetenv("MC7_WITCHER_TEXTURE_FILEBACK"));
    assert(!unsetenv("DM_MEM_FILEBACK_KINDS"));
    p74_witcher_loading_defaults();
    assert(!strcmp(getenv("DM_MEM_FILEBACK_KINDS"),"shader"));
    assert(!setenv("DM_MEM_FILEBACK_KINDS","shader,texture",1));
    p74_witcher_loading_defaults();
    assert(!strcmp(getenv("DM_MEM_FILEBACK_KINDS"),"shader,texture"));
    puts("FC27 async give-back and Witcher 3 loading policies preserve explicit choices: PASS");
    return 0;
}
