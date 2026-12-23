#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include "mc7_display.h"
int main(int argc,char **argv){
    const char *host=argc>1?argv[1]:"7ee9f0c957e9",*old="8d8214e74b60",*unknown="7ee9f0c957e8";
    assert(p1_host_0221("b208b0cc8ca4")&&!p1_host_0221("7ee9f0c957e9"));
    assert(!p1_host_portable("b208b0cc8ca5")&&!p1_host_portable("b208b0cc8ca"));
    assert(p1_host_022(host)&&!p1_host_021(host)&&p1_host_portable(host));
    assert(p1_host_021(old)&&!p1_host_022(old)&&p1_host_portable(old));
    assert(!p1_host_portable(unknown)&&!p1_host_portable(NULL)&&!p1_host_022("7ee9f0c957e9d"));
    const char *titles[]={"/t/0100C49025D3E000","/t/01003D100E9C6000","/t/0100F7E00C70E000","/t/0100F2C0115B6000","/t/010035F022078000","/t/0000000000000000"};
    const char *keys[]={"DM_VK_UPLOAD_MT","DM_VK_UPLOAD_MT_MIN","DM_VK_PCACHE","DM_VK_PREWARM_FILE","DM_VK_PREWARM_MEM_MB","DM_VK_PSO_PREP_MIN_AVAIL_MB","DM_VK_PREWARM","DM_VK_PSO_PREP_THREADS","DM_VK_TEX_SOFT","DM_RES_SCALE","MC7_NAN_KEEP","MC7_NAN_BITS","MC7_NAN_GUARD","MC7_TBUF_ATOMIC","DM_VK_REUP_SAME","DM_VK_IMG_GPU_ONCE","DM_VK_GAR_MEMO","DM_VK_IMG_DEAD","DM_VK_RT_LOG","DM_VK_RT_LOG_LINES","DM_VK_TEX_PEEK","DM_VK_SB_PEEK","DM_VK_SB_WATCH","DM_VK_UB_PEEK","DM_VK_LOG_FROM","DM_VK_LOG_LINES","DM_VK_ZSHARE","MC7_NAN_HOLD","DM_VK_POOL_FB","DM_VK_TABLE_PREMAKE","DM_VK_PRUNE_MS","DM_VK_SB_GW","DM_VK_UBM_HASH","DM_VK_GMEM_BYPASS","MC7_TBUF_GW"};
    for(unsigned i=0;i<6;i++){
        for(unsigned k=0;k<sizeof(keys)/sizeof(keys[0]);k++)assert(!unsetenv(keys[k]));
        assert(!setenv("DM_TEMP",titles[i],1));
        assert(!setenv("DM_BUILD_COMMIT",host,1));
        assert(!p1_new_host(host)&&!p1_reviewed_host(host)&&!p1_is_0111_exact(host));
        assert(!p1_021_profile(unknown)&&!mc7_cv6_performance(unknown));
        assert(p1_021_profile(host)==(i==0||i==2||i==3||i==4));
        assert(mc7_b5_fc_upload(host)==(i==0));
        assert(!unsetenv("MC7_FC_FILL_ISOLATE"));
        assert(!mc7_b19_menu_variant_only(host));
        assert(!setenv("MC7_FC_FILL_ISOLATE","1",1));
        assert(mc7_b19_menu_variant_only(host)==(i==0&&p1_host_0221(host)));
        assert(!unsetenv("MC7_FC_FILL_ISOLATE"));
        assert(!mc7_b19_menu_variant_only(old));
        assert(!mc7_b19_menu_variant_only(unknown));
        assert(!mc7_b19_menu_variant_only("7011ebca382d"));
        assert(!mc7_b19_menu_variant_only("b208b0cc8ca5"));
        assert(mc7_cv6_performance(host)==(i==0||i==1||i==2||i==4));
        /* B22: B5 FC policy, host defaults for these three switches. */
        assert(!getenv("DM_VK_IMG_DEAD")&&!getenv("DM_VK_ZSHARE"));
        if(i==0&&p1_host_0221(host)){
            assert(!strcmp(getenv("DM_VK_RT_LOG"),"256x1"));
            assert(!strcmp(getenv("DM_VK_RT_LOG_LINES"),"240"));
            assert(!strcmp(getenv("DM_VK_SB_PEEK"),"595d7a47ad27b74b,a1181f933d1a660e")&&!strcmp(getenv("DM_VK_SB_WATCH"),"1"));
            assert(!getenv("DM_VK_TEX_PEEK")&&!strcmp(getenv("DM_VK_LOG_FROM"),"2500")&&!strcmp(getenv("DM_VK_LOG_LINES"),"1500")&&!strcmp(getenv("DM_VK_UB_PEEK"),"595d7a47ad27b74b"));
        }else assert(!getenv("DM_VK_RT_LOG")&&!getenv("DM_VK_RT_LOG_LINES")&&!getenv("DM_VK_TEX_PEEK")&&!getenv("DM_VK_SB_PEEK")&&!getenv("DM_VK_SB_WATCH")&&!getenv("DM_VK_UB_PEEK")&&!getenv("DM_VK_LOG_FROM")&&!getenv("DM_VK_LOG_LINES"));
        if(i==0){
            assert(!strcmp(getenv("MC7_NAN_GUARD"),"0")&&!strcmp(getenv("MC7_NAN_HOLD"),"1"));
            assert(!strcmp(getenv("DM_VK_POOL_FB"),"1")&&!strcmp(getenv("DM_VK_TABLE_PREMAKE"),"1"));
        }
        if(i==0||i==1||i==2||i==4){
            assert(!strcmp(getenv("DM_VK_UPLOAD_MT"),"3"));
            assert(!strcmp(getenv("DM_VK_UPLOAD_MT_MIN"),"262144"));
        }
        if(i==1||i==2){
            assert(!strcmp(getenv("DM_RES_SCALE"),"1")&&!strcmp(getenv("DM_VK_TEX_SOFT"),"0"));
            assert(!strcmp(getenv("MC7_NAN_KEEP"),"1")&&!strcmp(getenv("MC7_NAN_BITS"),"1"));
        }
        assert(mc7_alt021_start(host,3200)==(i<5));
        if(i<5){
            assert(strstr(getenv("DM_VK_PCACHE"),i==0?"b5-light-r1-022-fp0.bin":"MC7_022-fp0.bin"));
            assert(!strcmp(getenv("DM_VK_PREWARM_MEM_MB"),i==2?"2560":"2048"));
        }else assert(!getenv("DM_VK_PCACHE"));
        assert(!getenv("DM_VK_REUP_SAME")&&!getenv("DM_VK_IMG_GPU_ONCE"));
        /* B23: FC on 0.2.2/0.2.2.1 only: no whole-index texel-buffer walk
         * and 0.2.1 parity for the new data-path memos. */
        if(i==0){
            assert(!strcmp(getenv("DM_VK_SB_GW"),"0"));
            assert(!strcmp(getenv("DM_VK_GAR_MEMO"),p1_host_0221(host)?"1":"0")&&!strcmp(getenv("DM_VK_UBM_HASH"),p1_host_0221(host)?"1":"0"));
            assert(!strcmp(getenv("DM_VK_GMEM_BYPASS"),"0"));
        }else{
            assert(!getenv("DM_VK_SB_GW")&&!getenv("DM_VK_GAR_MEMO"));
            assert(!getenv("DM_VK_UBM_HASH")&&!getenv("DM_VK_GMEM_BYPASS"));
        }
    }
    /* B23 keys: never on 0.2.1 or unknown hosts, never over a user value. */
    {
        const char *b23[]={"DM_VK_SB_GW","DM_VK_GAR_MEMO","DM_VK_UBM_HASH","DM_VK_GMEM_BYPASS","MC7_TBUF_GW"};
        assert(!setenv("DM_TEMP",titles[0],1));
        for(unsigned k=0;k<5;k++)assert(!unsetenv(b23[k]));
        assert(mc7_cv6_performance(old));
        for(unsigned k=0;k<5;k++)assert(!getenv(b23[k]));
        assert(!mc7_cv6_performance(unknown));
        for(unsigned k=0;k<5;k++)assert(!getenv(b23[k]));
        assert(!setenv("DM_VK_SB_GW","1",1)&&!setenv("DM_VK_GAR_MEMO","1",1));
        assert(mc7_cv6_performance(host));
        assert(!strcmp(getenv("DM_VK_SB_GW"),"1")&&!strcmp(getenv("DM_VK_GAR_MEMO"),"1"));
        assert(!strcmp(getenv("DM_VK_UBM_HASH"),p1_host_0221(host)?"1":"0")&&!strcmp(getenv("DM_VK_GMEM_BYPASS"),"0"));
        for(unsigned k=0;k<5;k++)assert(!unsetenv(b23[k]));
        /* Texel-buffer write-back asked for: the store marks keep a reader. */
        assert(!setenv("MC7_TBUF_GW","1",1));
        assert(mc7_cv6_performance(host)&&!getenv("DM_VK_SB_GW"));
        assert(!strcmp(getenv("DM_VK_GAR_MEMO"),p1_host_0221(host)?"1":"0"));
        for(unsigned k=0;k<5;k++)assert(!unsetenv(b23[k]));
        assert(!setenv("MC7_TBUF_GW","0",1));
        assert(!setenv("DM_VK_GAR_MEMO","0",1)&&!setenv("DM_VK_UBM_HASH","0",1));
        assert(mc7_cv6_performance(host));
        assert(!strcmp(getenv("DM_VK_GAR_MEMO"),"0")&&!strcmp(getenv("DM_VK_UBM_HASH"),"0"));
        assert(mc7_cv6_performance(host)&&!strcmp(getenv("DM_VK_SB_GW"),"0"));
        for(unsigned k=0;k<5;k++)assert(!unsetenv(b23[k]));
    }
    assert(!setenv("DM_TEMP",titles[0],1));
    assert(!setenv("DM_VK_PCACHE","/t/user.cache",1));
    assert(mc7_alt021_start(host,3200)&&!strcmp(getenv("DM_VK_PCACHE"),"/t/user.cache"));
    assert(!unsetenv("DM_VK_IMG_DEAD"));
    assert(mc7_cv6_performance(old)&&!getenv("DM_VK_IMG_DEAD"));
    assert(!mc7_cv6_performance(unknown)&&!getenv("DM_VK_IMG_DEAD"));
    assert(!setenv("DM_VK_IMG_DEAD","0",1));
    assert(mc7_cv6_performance(host)&&!strcmp(getenv("DM_VK_IMG_DEAD"),"0"));
    assert(!setenv("DM_VK_ZSHARE","1",1));
    assert(mc7_cv6_performance(host)&&!strcmp(getenv("DM_VK_ZSHARE"),"1"));
    assert(!setenv("DM_VK_ZSHARE","0",1));
    assert(mc7_cv6_performance(host)&&!strcmp(getenv("DM_VK_ZSHARE"),"0"));
    assert(!unsetenv("DM_VK_ZSHARE"));
    assert(!unsetenv("DM_VK_IMG_DEAD"));
    assert(mc7_fc27_docked_655360(host,MC7_FC_BUILD_655360,NULL));
    assert(mc7_display_prepare()==MC7_DISPLAY_FC);
    assert(!setenv("DM_TEMP",titles[1],1));
    assert(!setenv("PN_BUILD_ID","4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000",1));
    assert(mc7_display_prepare()==MC7_DISPLAY_SHADER);
    assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9"));
    assert(!setenv("DM_TEMP",titles[2],1));
    assert(!unsetenv("DM_ASPECT_PLAN"));
    assert(!setenv("MC7_UW","1",1));
    assert(!setenv("DM_VK_STRETCH","1",1));
    assert(!setenv("DM_VK_PICTURE_ASPECT","20:9",1));
    assert(!setenv("DM_RES_SCALE","1",1));
    assert(mc7_display_prepare()==(p1_host_0221(host)?MC7_DISPLAY_HOST:MC7_DISPLAY_SHADER));
    assert(!strcmp(getenv("DM_RES_SCALE"),"1"));
    if(p1_host_0221(host)){
        assert(!strcmp(getenv("MC7_UW"),"0")&&!strcmp(getenv("DM_VK_STRETCH"),"0"));
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"16:9"));
        assert(!setenv("DM_ASPECT_PLAN","4bc4a8a814fd46a4831b3aa8e689886b,ratio_f32,m0x0,00000000",1));
        assert(mc7_display_prepare()==MC7_DISPLAY_NATIVE);
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9")&&!strcmp(getenv("MC7_UW"),"0"));
        assert(!unsetenv("DM_ASPECT_PLAN"));
        assert(!setenv("DM_TEMP",titles[0],1));
        assert(mc7_display_prepare()==MC7_DISPLAY_FC);
        assert(!strcmp(getenv("DM_VK_PICTURE_ASPECT"),"20:9"));
        assert(!setenv("DM_TEMP",titles[1],1));
        assert(mc7_display_prepare()==MC7_DISPLAY_SHADER);
    }
    puts("B23 FC 0.2.2 draw path (SB_GW, MC7_TBUF_GW guard) and 0.2.1 parity switches PASS");
    puts("B20-r3 Hogwarts projection isolation, native-plan retention, FC/Witcher and resolution PASS");
    puts("B11 official 0.2.2 portable profiles, title isolation, legacy gate, cache, stock uploads and camera PASS");
    return 0;
}
