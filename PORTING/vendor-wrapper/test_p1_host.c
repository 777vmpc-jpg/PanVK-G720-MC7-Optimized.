/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include "mc7_p1_host.h"
int main(void){
    assert(mc7_core2_candidate("dev.peanuts.app"));
    assert(mc7_core2_candidate("dev.peanuts.app:game"));
    assert(mc7_core2_candidate("dev.peanuts.app:pack"));
    assert(!mc7_core2_candidate("dev.peanuts.application"));
    assert(!mc7_core2_candidate("dev.peanuts.app.fake"));
    assert(!mc7_core2_candidate("dev.nxnative.android.peanuts:game"));
    assert(!mc7_core2_candidate(NULL));
    assert(!p1_host_021("core-v2"));
    puts("CV2P1 package isolation PASS");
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
        const char *h21="8d8214e74b60";
        static const char *const titles[]={"/data/game/0100C49025D3E000","/data/game/0100F2C0115B6000",
            "/data/game/0100F7E00C70E000","/data/game/010035F022078000"};
        assert(p1_host_021(h21)&&!p1_host_021(NULL)&&!p1_host_021("8d8214e74b61"));
        for(unsigned i=0;i<4;i++){
            assert(!setenv("DM_TEMP",titles[i],1));
            assert(p1_021_profile(h21)&&p1_host_recognized(h21)&&p63_etc_title_host(h21));
            assert(p64_guard_title_host(h21)==(i!=0));
            assert(!p1_new_host(h21)&&!p1_reviewed_host(h21)&&!p40_push_requested(h21,"1"));
            assert(!p1_021_profile("8d8214e74b61"));
        }
        assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
        assert(!p1_021_profile(h21)&&!p1_host_recognized(h21)&&!p63_etc_title_host(h21));
        assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000x",1));
        assert(!p1_021_profile(h21));
        assert(!unsetenv("DM_TEMP"));
        assert(!p1_021_profile(h21)&&!p40_frame_host(h21));
        puts("123 Native 0.2.1: exact revision, scoped title profiles, legacy hooks excluded: PASS");
    }
    {
        const char *h21="8d8214e74b60";
        assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
        assert(!unsetenv("MC7_WITCHER_W5"));
        assert(!unsetenv("DM_VK_IMG_DEAD"));
        assert(!unsetenv("DM_VK_ADPF_SPAN"));
        assert(!unsetenv("MC7_WITCHER_W6"));
        assert(!unsetenv("MC7_NAN_KEEP"));
        assert(!unsetenv("MC7_NAN_BITS"));
        assert(!unsetenv("DM_VK_GPU_FLOOR"));
        assert(!unsetenv("DM_VK_GPU_FLOOR_ADPF"));
        assert(!unsetenv("DM_VK_GPU_FLOOR_VIA"));
        assert(!unsetenv("MC7_BOOST"));
        assert(!unsetenv("DM_VK_EAGER_TEX"));
        assert(!unsetenv("DM_VK_POOL_FB"));
        assert(!unsetenv("MC7_SERIAL_DISPATCH"));
        assert(!mc7_w5_witcher_defaults("24f42e1b109d"));
        assert(mc7_w5_witcher_defaults(h21));
        assert(!strcmp(getenv("MC7_UW"),"0")&&!strcmp(getenv("DM_VK_STRETCH"),"0"));
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"16:9"));
        assert(!strcmp(getenv("MC7_AUTO_20_9"),"1"));
        assert(!setenv("DM_VK_PICTURE_ASPECT","20:9",1));
        assert(!setenv("MC7_AUTO_20_9","0",1));
        assert(mc7_w5_witcher_defaults(h21));
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"16:9"));
        assert(!strcmp(getenv("MC7_AUTO_20_9"),"1"));
        assert(!strcmp(getenv("MC7_TBUF_ATOMIC"),"0")&&!strcmp(getenv("DM_VK_IMG_DEAD"),"0"));
        assert(!strcmp(getenv("DM_VK_ADPF_SPAN"),"100"));
        assert(mc7_w6_witcher(h21));
        assert(!strcmp(getenv("DM_VK_EAGER_TEX"),"1"));
        assert(!strcmp(getenv("DM_VK_POOL_FB"),"1"));
        assert(!strcmp(getenv("MC7_SERIAL_DISPATCH"),"0"));
        assert(!getenv("DM_VK_SB_PEEK")&&!getenv("DM_VK_UB_PEEK")&&!getenv("DM_VK_TEX_STATS"));
        assert(!getenv("DM_VK_NANSCAN")&&!getenv("MC7_SHADER_DUMP"));
        assert(!strcmp(getenv("MC7_NAN_KEEP"),"1")&&!strcmp(getenv("MC7_NAN_BITS"),"1"));
        assert(!strcmp(getenv("DM_VK_GPU_FLOOR"),"100")&&!strcmp(getenv("DM_VK_GPU_FLOOR_VIA"),"adpf"));
        assert(!setenv("MC7_NAN_KEEP","0",1));
        assert(mc7_w5_witcher_defaults(h21));
        assert(!strcmp(getenv("MC7_NAN_KEEP"),"0"));
        assert(!setenv("MC7_WITCHER_W6","0",1));
        assert(!mc7_w6_witcher(h21));
        assert(!unsetenv("MC7_WITCHER_W6"));
        assert(!setenv("MC7_WITCHER_W5","0",1));
        assert(!mc7_w5_witcher_defaults(h21));
        assert(!unsetenv("MC7_WITCHER_W5"));
        assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
        assert(!mc7_w5_witcher(h21));
        assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000x",1));
        assert(!mc7_w5_witcher(h21));
        puts("W5 Witcher 0.2.1 scoped defaults PASS");
    }
    /* CV2P6 opt-in host paths and exact revision/title isolation. */
    assert(!unsetenv("DM_VK_GIVEBACK_ASYNC"));
    assert(!unsetenv("MC7_NAN_KEEP"));
    assert(!unsetenv("MC7_NAN_BITS"));
    assert(!unsetenv("MC7_TBUF_ATOMIC"));
    assert(!setenv("DM_TEMP","/data/game/010035F022078000",1));
    assert(!mc7_cv6_performance("unknown"));
    assert(!getenv("DM_VK_GIVEBACK_ASYNC"));
    assert(mc7_cv6_performance("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_GIVEBACK_ASYNC"),"1"));
    assert(!strcmp(getenv("MC7_NAN_KEEP"),"0"));
    assert(!strcmp(getenv("MC7_NAN_BITS"),"0"));
    assert(!strcmp(getenv("MC7_TBUF_ATOMIC"),"0"));
    assert(!unsetenv("DM_VK_GIVEBACK_ASYNC"));
    assert(!unsetenv("MC7_NAN_KEEP"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(mc7_cv6_performance("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_GIVEBACK_ASYNC"),"1"));
    assert(!getenv("MC7_NAN_KEEP"));
    assert(!strcmp(getenv("DM_VK_TEX_MEMO"),"1"));
    assert(!strcmp(getenv("DM_VK_VIN_SKIP"),"1"));
    assert(!unsetenv("DM_VK_GIVEBACK_ASYNC"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(mc7_cv6_performance("8d8214e74b60"));
    assert(!getenv("DM_VK_GIVEBACK_ASYNC"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000x",1));
    assert(!mc7_cv6_performance("8d8214e74b60"));
    assert(!unsetenv("DM_VK_GIVEBACK_ASYNC"));
    assert(!unsetenv("MC7_TBUF_ATOMIC"));
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    assert(mc7_cv6_performance("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_GIVEBACK_ASYNC"),"1"));
    assert(!strcmp(getenv("MC7_TBUF_ATOMIC"),"1"));
    assert(!unsetenv("MC7_TBUF_ATOMIC"));
    assert(!unsetenv("MC7_NAN_GUARD"));
    assert(!unsetenv("MC7_NAN_HOLD"));
    assert(!unsetenv("DM_VK_POOL_FB"));
    assert(!unsetenv("DM_VK_TABLE_PREMAKE"));
    assert(!unsetenv("DM_VK_PRUNE_MS"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(mc7_cv6_performance("8d8214e74b60"));
    assert(!strcmp(getenv("MC7_NAN_GUARD"),"0"));
    assert(!strcmp(getenv("MC7_NAN_HOLD"),"0"));
    assert(!strcmp(getenv("DM_VK_POOL_FB"),"1"));
    assert(!strcmp(getenv("DM_VK_TABLE_PREMAKE"),"1"));
    assert(!strcmp(getenv("DM_VK_PRUNE_MS"),"2"));
    assert(mc7_mali_tbuf_writeback_default(true,false));
    assert(mc7_mali_tbuf_writeback_default(false,true));
    assert(!mc7_mali_tbuf_writeback_default(false,false));
    puts("CV2P11 exact-host stability policy PASS");
    /* Cherry-inspired policy applies only to low-memory FC/W3
     * startup, not unknown hosts, missing measurements or other games. */
    assert(!unsetenv("DM_VK_PSO_SLOTS"));
    assert(!unsetenv("DM_VK_PREWARM_MEM_MB"));
    assert(!mc7_cherry_compile_budget("8d8214e74b60",0));
    assert(!mc7_cherry_compile_budget("8d8214e74b60",3072));
    assert(!mc7_cherry_compile_budget("unknown",2000));
    assert(!getenv("DM_VK_PSO_SLOTS"));
    assert(mc7_cherry_compile_budget("8d8214e74b60",2590));
    assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),"1"));
    assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),"2560"));
    assert(!setenv("DM_VK_PSO_SLOTS","2",1));
    assert(mc7_cherry_compile_budget("8d8214e74b60",2000));
    assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),"2"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(mc7_cherry_compile_budget("8d8214e74b60",2000));
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    assert(!mc7_cherry_compile_budget("8d8214e74b60",2000));
    puts("MC7 b3 Cherry-inspired low-memory compile policy PASS");
    assert(!unsetenv("DM_VK_ENC_SPIN"));
    assert(!unsetenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"));
    assert(!unsetenv("DM_VK_PREWARM_MEM_MB"));
    assert(!unsetenv("MC7_G5B_SPLIT"));
    assert(!setenv("DM_VK_CHUNK_PASS","0",1));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(!mc7_b8_portable("unknown")&&!getenv("DM_VK_ENC_SPIN"));
    assert(mc7_b8_portable("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_ENC_SPIN"),"20"));
    assert(!strcmp(getenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"),"2560"));
    assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),"2560"));
    assert(!strcmp(getenv("DM_VK_CHUNK_PASS"),"0"));
    assert(!setenv("DM_VK_ENC_SPIN","25",1));
    assert(!setenv("MC7_G5B_SPLIT","1",1));
    assert(mc7_b8_portable("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_ENC_SPIN"),"25"));
    assert(!strcmp(getenv("DM_VK_CHUNK_PASS"),"600"));
    assert(!unsetenv("MC7_G5B_SPLIT"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(mc7_b8_portable("8d8214e74b60"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000x",1));
    assert(!mc7_b8_portable("8d8214e74b60"));
    puts("MC7 b8 portable G5B / Cherry profile PASS");
    assert(mc7_b9_compiler_role("vk-prewarm")&&mc7_b9_compiler_role("vk-psoasync")&&mc7_b9_compiler_role("vk-psopt"));
    assert(!mc7_b9_compiler_role("vk-replay")&&!mc7_b9_compiler_role("vk-enc")&&!mc7_b9_compiler_role(NULL));
    assert(!unsetenv("DM_VK_CLASSIC_RP"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(mc7_b9_compiler_scope("8d8214e74b60")&&!mc7_b9_compiler_scope("unknown"));
    assert(mc7_b8_portable("8d8214e74b60")&&!getenv("DM_VK_CLASSIC_RP"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(mc7_b9_compiler_scope("8d8214e74b60")&&mc7_b8_portable("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_CLASSIC_RP"),"1"));
    assert(!setenv("DM_VK_CLASSIC_RP","0",1));
    assert(mc7_b8_portable("8d8214e74b60")&&!strcmp(getenv("DM_VK_CLASSIC_RP"),"0"));
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    assert(!mc7_b9_compiler_scope("8d8214e74b60"));
    puts("MC7 b9 compiler role and FC classic render pass policy PASS");
    assert(!unsetenv("DM_VK_PCACHE"));
    assert(!unsetenv("DM_VK_PREWARM_FILE"));
    assert(!unsetenv("DM_VK_PSO_PREP_COVER"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(!mc7_b10_pipeline_cache("unknown"));
    assert(mc7_b10_pipeline_cache("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"/data/game/0100C49025D3E000/vk_pipelines-MC7-ID9-stock021-b9-fp0.bin"));
    assert(!mc7_b10_pipeline_cache("8d8214e74b60"));
    assert(!setenv("DM_VK_PCACHE","0",1));
    assert(!mc7_b10_pipeline_cache("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"0"));
    assert(!unsetenv("DM_VK_PCACHE"));
    assert(!setenv("DM_VK_PREWARM_FILE","/custom/keys",1));
    assert(!mc7_b10_pipeline_cache("8d8214e74b60"));
    assert(!unsetenv("DM_VK_PREWARM_FILE"));
    assert(mc7_b8_portable("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_PSO_PREP_COVER"),"0"));
    assert(!setenv("DM_VK_PSO_PREP_COVER","1",1));
    assert(mc7_b8_portable("8d8214e74b60")&&!strcmp(getenv("DM_VK_PSO_PREP_COVER"),"1"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(mc7_b10_pipeline_cache("8d8214e74b60"));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"/data/game/01003D100E9C6000/vk_pipelines-MC7-ID9-stock021-b9-fp0.bin"));
    puts("MC7 b10 stable cache and memory startup policy PASS");
    return 0;
}
