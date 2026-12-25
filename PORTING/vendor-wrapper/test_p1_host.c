/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include "mc7_p1_host.h"
int main(void){
    /* 210: any revision after 0.2.2 is taken for the newest version known; none before it, no fork's, nothing that is not a revision. */
    {
        static const char *const later[]={"7ee9f0c957e9","b208b0cc8ca4","cd676cc6d68d","89abcdef0123","89abcdef0123-dirty","89abcdef0123+","0123456789abcdef0123456789abcdef01234567","7ee9f0c957e8","b208b0cc8ca5"};
        static const char *const not[]={NULL,"","unknown","unreviewed","89abcdef","89abcdef012","89abcdef012g","89ABCDEF0123","89abcdef0123 x","0123456789abcdef0123456789abcdef012345678",
            "0f4aecf611e7","adc1aea7b414","c9a89a14086d","0552f848679f","20d058a34b63","04cad56b9165","fd018617eb96","719d4f7b6ffd","6eb10e52955e","21d8242068b9","ee7947e016f6","e446caefbb24","663e598b3c93","24f42e1b109d",
            "8d8214e74b60","8d8214e74b60-dirty","24f42e1b109d0123456789abcdef0123456789ab"};
        for(unsigned i=0;i<sizeof later/sizeof *later;i++){
            const char *b=later[i];const bool named=i<3;
            assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
            assert(p1_host_0221(b)&&p1_host_022(b)&&p1_host_portable(b)&&p1_host_recognized(b)&&p1_021_profile(b)&&p1_host_newer(b)==!named);
            assert(!p1_host_021(b)&&!p1_host_20(b)&&!p1_is_0111_exact(b)&&!p1_new_host(b)&&!p1_reviewed_host(b));
            assert(!setenv("MC7_HOST_NEW","0",1)&&p1_host_0221(b)==named&&p1_host_recognized(b)==named);
            assert(!setenv("MC7_HOST_NEW","1",1)&&p1_host_0221(b)&&!unsetenv("MC7_HOST_NEW"));
            p1_fork_host=true;assert(p1_host_0221(b)==named);p1_fork_host=false;   /* a fork's revision; one that carries the name itself is it */
            p1_mc7_host=true;assert(p1_host_0221(b)==named);p1_mc7_host=false;
            assert(!setenv("DM_TEMP","/data/game/0100000000010000",1)&&!p1_host_recognized(b)&&!unsetenv("DM_TEMP"));
        }
        for(unsigned i=0;i<sizeof not/sizeof *not;i++)assert(!p1_host_0221(not[i])&&!p1_host_022(not[i])&&!p1_host_newer(not[i]));
        assert(p1_host_021("8d8214e74b60")&&p1_host_20("24f42e1b109d")&&p1_is_0111_exact("663e598b3c93"));
        assert(!setenv("MC7_HOST_NEW","0",1));   /* from here on as before */
        puts("P1 later versions of the host: PASS");
    }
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
    /* 211, P146: any game on 0.2.2 and later, once its path is known */
    {
        static const char *const yes[]={"/data/game/0100C49025D3E000","/data/game/0100F2C0115B6000","/data/x/01007EF00011E000/tmp","/0100ABCDEF012000"};
        static const char *const no[]={"","/data/game","/data/game/0100F2C0115B600","/data/game/0100F2C0115B60000","/data/game/0100F2C0115B600x","/data/game/9100F2C0115B6000","0100F2C0115B6000"};
        assert(!setenv("DM_TEMP",yes[1],1)&&mc7_every_game("cd676cc6d68d")&&!mc7_every_game("89abcdef0123")&&!unsetenv("MC7_HOST_NEW"));
        for(unsigned i=0;i<sizeof yes/sizeof *yes;i++){
            assert(!setenv("DM_TEMP",yes[i],1));
            assert(mc7_every_game("7ee9f0c957e9")&&mc7_every_game("b208b0cc8ca4")&&mc7_every_game("cd676cc6d68d")&&mc7_every_game("89abcdef0123"));
            assert(!mc7_every_game("663e598b3c93")&&!mc7_every_game("8d8214e74b60")&&!mc7_every_game("unknown")&&!mc7_every_game(NULL));
            assert(!setenv("MC7_ALL_GAMES","0",1)&&!mc7_every_game("cd676cc6d68d")&&!unsetenv("MC7_ALL_GAMES"));
        }
        for(unsigned i=0;i<sizeof no/sizeof *no;i++)assert(!setenv("DM_TEMP",no[i],1)&&!mc7_every_game("cd676cc6d68d"));
        assert(!unsetenv("DM_TEMP")&&!mc7_every_game("cd676cc6d68d")&&!setenv("MC7_HOST_NEW","0",1));
    }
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
            assert(p63_etc_title_host(h0111)==(i!=3)&&p63_etc_title_host(h20)==(i!=3));   /* ETC2/EAC: the family */
            assert(!p63_etc_title_host(other)&&!p63_etc_title_host(NULL));
            bool fc=i==0;   /* loop guard: the family, FC 27 apart */
            assert(p64_guard_title_host(h0111)==(!fc&&i!=3)&&p64_guard_title_host(h20)==(!fc&&i!=3));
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
        puts("P87 host 2.0: DB 114 decoder, ETC2/EAC for other reviewed titles, loop guard excluding FC and DB: PASS");
    }
    {
        const char *h21="8d8214e74b60";
        static const char *const titles[]={"/data/game/0100C49025D3E000","/data/game/0100F2C0115B6000",
            "/data/game/0100F7E00C70E000","/data/game/010035F022078000"};
        assert(p1_host_021(h21)&&!p1_host_021(NULL)&&!p1_host_021("8d8214e74b61"));
        for(unsigned i=0;i<4;i++){
            assert(!setenv("DM_TEMP",titles[i],1));
            assert(p1_021_profile(h21)&&p1_host_recognized(h21)&&p63_etc_title_host(h21)==(i!=3));
            assert(p64_guard_title_host(h21)==(i!=0&&i!=3));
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
    assert(p82_position_profile("b208b0cc8ca4"));
    assert(!p82_position_profile("8d8214e74b60"));
    assert(!p82_position_profile("unknown"));
    assert(!setenv("MC7_NAN_KEEP","0",1));
    assert(!setenv("MC7_NAN_BITS","0",1));
    assert(mc7_cv6_performance("b208b0cc8ca4"));
    assert(!strcmp(getenv("MC7_NAN_KEEP"),"0")&&!strcmp(getenv("MC7_NAN_BITS"),"0"));
    assert(!unsetenv("MC7_NAN_BITS"));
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
    assert(!strcmp(getenv("MC7_NAN_HOLD"),"1"));
    assert(!strcmp(getenv("DM_VK_POOL_FB"),"1"));
    assert(!strcmp(getenv("DM_VK_TABLE_PREMAKE"),"1"));
    assert(!strcmp(getenv("DM_VK_PRUNE_MS"),"2"));
    assert(mc7_mali_tbuf_writeback_default(true,false));
    assert(mc7_mali_tbuf_writeback_default(false,true));
    assert(!mc7_mali_tbuf_writeback_default(false,false));
    puts("CV2P11 exact-host stability policy PASS");
    assert(!unsetenv("DM_VK_PCACHE"));
    assert(!unsetenv("DM_VK_PREWARM_FILE"));
    assert(!unsetenv("DM_VK_PSO_SLOTS"));
    assert(!unsetenv("DM_VK_PREWARM_MEM_MB"));
    assert(!unsetenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"));
    assert(!unsetenv("MC7_ALT021_PERF"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(!setenv("DM_VK_PSO_ASYNC","2",1));
    assert(!mc7_alt021_start("b1a76da6d0a9",1600));
    assert(!getenv("DM_VK_PCACHE"));
    assert(!setenv("DM_VK_PREWARM","4",1));
    assert(mc7_alt021_start("8d8214e74b60",1600));
    assert(!strcmp(getenv("DM_VK_PREWARM"),"2"));
    assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),"1"));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"/data/game/0100C49025D3E000/vk_pipelines-MC7_b5-light-r1-fp0.bin"));
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"2"));
    assert(!setenv("DM_VK_PCACHE","0",1));
    assert(!setenv("DM_VK_PSO_SLOTS","4",1));
    assert(!setenv("DM_VK_PREWARM","0",1));
    assert(mc7_alt021_start("8d8214e74b60",3200));
    assert(!strcmp(getenv("DM_VK_PREWARM"),"0"));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"0"));
    assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),"4"));
    assert(!unsetenv("DM_VK_PCACHE"));
    assert(!unsetenv("DM_VK_PSO_SLOTS"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(!setenv("DM_VK_PREWARM","4",1));
    assert(mc7_alt021_start("8d8214e74b60",3200));
    assert(!strcmp(getenv("DM_VK_PREWARM"),"2"));
    assert(!strcmp(getenv("DM_VK_IMG_RESERVE_MB"),"1024"));
    assert(mc7_b2_tm_budget("8d8214e74b60")==3000);
    assert(!strcmp(getenv("DM_VK_PSO_SLOTS"),"2"));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"/data/game/01003D100E9C6000/vk_pipelines-MC7_b2-fp0.bin"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000x",1));
    assert(!mc7_alt021_start("8d8214e74b60",3200));
    assert(mc7_b2_tm_budget("8d8214e74b60")==3000);
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(mc7_b2_tm_budget("8d8214e74b60")==1500);
    assert(mc7_b2_tm_budget("unreviewed")==3000);
    puts("MC7 b2 exact-title cache, prewarm and mirror search policy PASS");
    assert(mc7_b5_fc_upload("8d8214e74b60"));
    assert(!mc7_b5_fc_upload("unknown"));
    assert(!setenv("DM_TEMP","/data/game/01003D100E9C6000",1));
    assert(!mc7_b5_fc_upload("8d8214e74b60"));
    puts("MC7 b5 FC upload policy scope PASS");
    const char *titles[]={"/data/game/01003D100E9C6000","/data/game/0100F7E00C70E000","/data/game/0100C49025D3E000","/data/game/010035F022078000","/data/game/01003D100E9C6000x"};
    const char *scales[]={"0.5","0.75","1","1.25","1.5","2","invalid",NULL};
    for(unsigned i=0;i<sizeof(titles)/sizeof(titles[0]);i++){
        assert(!setenv("DM_TEMP",titles[i],1));
        for(unsigned j=0;j<sizeof(scales)/sizeof(scales[0]);j++){
            assert(!unsetenv("DM_RES_SCALE"));
            if(scales[j])assert(!setenv("DM_RES_SCALE",scales[j],1));
            assert(!setenv("DM_VK_TEX_SOFT","1",1));
            assert(!setenv("DM_VK_NDSR","4",1));
            assert(!setenv("DM_VK_PRESENT_SGSR","1",1));
            assert(!mc7_b7_native_detail("unknown"));
            assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1"));
            assert(mc7_b7_native_detail("8d8214e74b60")==(i<2));
            if(i<2){
                assert(!strcmp(getenv("DM_RES_SCALE"),(j>=3&&j<=5)?scales[j]:"1"));
                assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"0"));
            }else{
                assert(!strcmp(getenv("DM_VK_TEX_SOFT"),"1"));
                if(scales[j])assert(!strcmp(getenv("DM_RES_SCALE"),scales[j]));
                else assert(!getenv("DM_RES_SCALE"));
            }
            assert(!strcmp(getenv("DM_VK_NDSR"),"4")&&!strcmp(getenv("DM_VK_PRESENT_SGSR"),"1"));
        }
    }
    puts("MC7 b7 exact-title native detail policy PASS");
    const char *lightkeys[]={"MC7_NAN_KEEP","MC7_NAN_BITS","MC7_NAN_GUARD","DM_VK_POOL_FB","DM_VK_TABLE_PREMAKE","DM_VK_UPLOAD_MT","DM_VK_UPLOAD_MT_MIN","MC7_TBUF_ATOMIC","MC7_NAN_HOLD"};
    for(unsigned i=0;i<sizeof(titles)/sizeof(titles[0]);i++){
        assert(!setenv("DM_TEMP",titles[i],1));
        for(unsigned j=0;j<sizeof(lightkeys)/sizeof(lightkeys[0]);j++)assert(!unsetenv(lightkeys[j]));
        assert(!mc7_b8_lighting("unknown"));
        assert(mc7_b8_lighting("8d8214e74b60")==(i<2));
        if(i<2){
            assert(!strcmp(getenv("MC7_NAN_KEEP"),"1")&&!strcmp(getenv("MC7_NAN_BITS"),"1"));
            assert(!strcmp(getenv("MC7_NAN_GUARD"),"0"));
            assert(!strcmp(getenv("DM_VK_POOL_FB"),"1")&&!strcmp(getenv("DM_VK_TABLE_PREMAKE"),"1"));
        }else assert(!getenv("MC7_NAN_KEEP"));
        assert(!getenv("DM_VK_UPLOAD_MT")&&!getenv("DM_VK_UPLOAD_MT_MIN")&&!getenv("MC7_TBUF_ATOMIC")&&!getenv("MC7_NAN_HOLD"));
    }
    assert(!setenv("DM_TEMP","/data/game/0100F7E00C70E000",1));
    assert(!setenv("DM_VK_PREWARM","4",1));
    assert(!setenv("DM_VK_PSO_PREP_THREADS","4",1));
    assert(mc7_alt021_start("8d8214e74b60",2400));
    assert(!strcmp(getenv("DM_VK_PREWARM"),"2")&&!strcmp(getenv("DM_VK_PSO_PREP_THREADS"),"2"));
    assert(!setenv("DM_VK_PSO_PREP_THREADS","1",1));
    assert(mc7_alt021_start("8d8214e74b60",2400));
    assert(!strcmp(getenv("DM_VK_PSO_PREP_THREADS"),"1"));
    assert(!setenv("DM_TEMP","/data/game/0100C49025D3E000",1));
    assert(!setenv("DM_VK_PSO_PREP_THREADS","4",1));
    assert(mc7_alt021_start("8d8214e74b60",2400));
    assert(!strcmp(getenv("DM_VK_PSO_PREP_THREADS"),"4"));
    puts("MC7 b8 lighting and startup scope PASS");
    for(unsigned i=0;i<3;i++){
        assert(!setenv("DM_TEMP",titles[i],1));
        assert(!unsetenv("DM_VK_PREWARM_MEM_MB"));
        assert(!unsetenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"));
        assert(mc7_alt021_start("8d8214e74b60",3200));
        assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),i==1?"2560":"2048"));
        assert(!strcmp(getenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"),i==1?"2560":"2048"));
    }
    assert(!setenv("DM_TEMP",titles[1],1));
    assert(!setenv("DM_VK_PREWARM_MEM_MB","3072",1));
    assert(!setenv("DM_VK_PSO_PREP_MIN_AVAIL_MB","3072",1));
    assert(mc7_alt021_start("8d8214e74b60",3200));
    assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),"3072"));
    assert(!strcmp(getenv("DM_VK_PSO_PREP_MIN_AVAIL_MB"),"3072"));
    puts("MC7 b8 Hogwarts 114 prewarm floor and title isolation PASS");
    assert(!setenv("DM_TEMP",titles[2],1));
    assert(!unsetenv("DM_VK_PCACHE"));
    assert(!setenv("DM_VK_PREWARM_FILE","/data/explicit.keys",1));
    assert(mc7_alt021_start("8d8214e74b60",3200));
    assert(!getenv("DM_VK_PCACHE"));
    assert(!strcmp(getenv("DM_VK_PREWARM_FILE"),"/data/explicit.keys"));
    assert(!unsetenv("DM_VK_PREWARM_FILE"));
    assert(mc7_alt021_start("8d8214e74b60",3200));
    assert(!strcmp(getenv("DM_VK_PCACHE"),"/data/game/0100C49025D3E000/vk_pipelines-MC7_b5-light-r1-fp0.bin"));
    puts("B10 isolated FC cache; explicit settings retained PASS");
    return 0;
}
