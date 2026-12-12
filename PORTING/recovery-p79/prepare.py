#!/usr/bin/env python3
"""Apply P79 after the 138 and 139 source patches. Fail on context drift."""
from pathlib import Path
def replace(s,old,new):
    if s.count(old)!=1: raise ValueError("Unexpected source context: "+old[:120])
    return s.replace(old,new,1)
d=Path("PORTING/vendor-wrapper")
p=d/"mc7_narrow_rt.h"
p.write_text(replace(p.read_text(),'''    if((!pack||!*pack)&&(p1_title("/01003D100E9C6000")||
        (p1_title("/0100C49025D3E000")&&!atomic_load(&mc7_fc27_verified_pack))))return 0;''','''    if((!pack||!*pack)&&(p1_title("/01003D100E9C6000")||
        (p1_title("/0100C49025D3E000")&&(mc7_host_021(build)||
            !atomic_load(&mc7_fc27_verified_pack)))))return 0;'''))
p=d/"test_render_pass_diag.c"
p.write_text(replace(p.read_text(),'''    setenv("DM_TEMP","/tmp/0100C49025D3E000",1);
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    setenv("DM_OPMODE","1",1);
    assert(mc7_hdr_profile()==MC7_HDR_FC);''','''    setenv("DM_TEMP","/tmp/0100C49025D3E000",1);
    setenv("DM_BUILD_COMMIT","8d8214e74b60",1);
    setenv("DM_OPMODE","1",1);
    unsetenv("PN_BUILD_ID");
    atomic_store(&mc7_fc27_verified_pack,true);
    assert(mc7_hdr_profile()==MC7_HDR_OFF);
    assert(atomic_load(&mc7_hdr_state)==-1);
    setenv("PN_BUILD_ID",MC7_FC_BUILD_655360,1);
    assert(mc7_hdr_profile()==MC7_HDR_FC);
    atomic_store(&mc7_fc27_verified_pack,false);'''))
p=d/"mc7_p1_host.h"
marker='static inline bool p40_frame_host(const char *build){'
helper='''/* Exact title and pack startup policy, before the host caches settings. */
static inline unsigned mc7_021_early_defaults(const char *build,const char *pack,const char *mode){
    if(!mc7_host_021(build))return 0;
    if(mc7_fc27_docked_655360(build,pack,mode)){
        p74_fc27_loading_defaults();
        return 1;
    }
    if(p72_witcher_host(build,pack)){
        p72_witcher_defaults();
        p74_witcher_loading_defaults();
        return 2;
    }
    return 0;
}
'''
p.write_text(replace(p.read_text(),marker,helper+marker))
p=d/"mc7_vendor_hal.c"
s=replace(p.read_text(),"118.40.138 | native ID9 bridge","118.40.140 | native ID9 bridge")
marker='    LOGI("Vendor HAL R118-P40 MAX Hybrid; NXNative compatibility=%d Mali fork native dispatch=%d",nx_compat_mode(),p30_mali_process);'
call='''    if(nx_compat_mode()){
        const unsigned early=mc7_021_early_defaults(getenv("DM_BUILD_COMMIT"),getenv("PN_BUILD_ID"),getenv("DM_OPMODE"));
        if(early==1){
            const char *v=getenv("DM_VK_GIVEBACK_ASYNC");
            LOGI("P79 early FC loading policy: give-back async=%s",v?v:"host");
        }else if(early==2){
            const char *v=getenv("DM_VK_PSO_ASYNC"),*f=getenv("DM_MEM_FILEBACK_KINDS");
            LOGI("P79 early Witcher loading policy: pipelines async=%s fileback=%s",v?v:"host",f?f:"host");
        }
    }
'''
p.write_text(replace(s,marker,call+marker))
p=d/"test_p1_host.c"
s=p.read_text()
marker='    return 0;\n}'
test='''    unsetenv("MC7_FC_ASYNC_GIVEBACK");
    unsetenv("DM_VK_GIVEBACK_ASYNC");
    setenv("DM_TEMP","/t/0100C49025D3E000",1);
    assert(!mc7_021_early_defaults("unknown",MC7_FC_BUILD_655360,"1"));
    assert(!mc7_021_early_defaults("8d8214e74b60",NULL,"1"));
    assert(!mc7_021_early_defaults("8d8214e74b60",MC7_FC_BUILD_655360,"0"));
    assert(mc7_021_early_defaults("8d8214e74b60",MC7_FC_BUILD_655360,"1")==1);
    assert(!strcmp(getenv("DM_VK_GIVEBACK_ASYNC"),"1"));
    unsetenv("MC7_WITCHER_SYNC");
    setenv("DM_TEMP","/t/01003D100E9C6000",1);
    setenv("DM_VK_PSO_ASYNC","2",1);
    assert(mc7_021_early_defaults("8d8214e74b60","4BC4A8A814FD46A4831B3AA8E689886B0104C339000000000000000000000000","1")==2);
    assert(!strcmp(getenv("DM_VK_PSO_ASYNC"),"0"));
'''
p.write_text(replace(s,marker,test+marker))
# Initialize the HDR test's output lengths on every branch, and reject empty
# or incomplete SPIR-V results before passing them to the next transform.
p=d/"test_bg_lvp.c"
s=p.read_text()
s=replace(s,"    size_t vn,fn,mn,bn;","    size_t vn=0,fn=0,mn=0,bn=0;")
s=replace(s,"    unsigned checked,sites,rewrites;","    unsigned checked=0,sites=0,rewrites=0;")
s=replace(s,"    if(!m||checked!=1)return 1;","    if(!m||mn<5||checked!=1){free(v);free(f);free(m);return 1;}")
s=replace(s,"    if(!b||rewrites!=2)return 1;","    if(!b||bn<5||rewrites!=2){free(v);free(f);free(m);free(b);return 1;}")
p.write_text(s)
print("P79 source and regression tests prepared")
