/* SPDX-License-Identifier: GPL-3.0-or-later
 * P67 (118.40.121): FC 27's camera rows found in a pack's main
 * (mc7_fc_camera_scan.h). Synthetic files only: NOPs with the plan's words
 * (already in mc7_fc_native_camera.h) or the same shape put where a case
 * needs them. */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc_camera_scan.h"

#define NOP 0xd503201fu
static char dir[256];
static const char B731[]="731ae9feaa0c8856657f5123951cf2d2";
/* PN_BUILD_ID as the launcher gives it: upper case, 64 characters */
static const char PN731[]="731AE9FEAA0C8856657F5123951CF2D200000000000000000000000000000000";
/* FDIV S3,S1,S2; MOVZ W9,#0x8e39; MOVK W9,#0x3fe3,LSL #16; the same with W10 */
static const uint32_t shape_w[5]={0x1e221823u,0x5291c729u,0x72a7fc69u,0x5291c72au,0x72a7fc6au};
/* LDR S0,[X1,#0x40] and the X-register pairs */
static const uint32_t shape_x[5]={0xbd404020u,0xd291c728u,0xf2a7fc68u,0xd291c728u,0xf2a7fc68u};

static void put(uint32_t *w,size_t at,const uint32_t v[5]){
    for(unsigned k=0;k<5;k++)w[at+mc7_fcs_pos[k]]=v[k];
}
static void write_pack(const char *build,unsigned long long text_end,const uint32_t *w,size_t nw){
    char p[512];
    snprintf(p,sizeof p,"%s/main.fixups.tsv",dir);
    FILE *f=fopen(p,"w");assert(f);
    fprintf(f,"# PATCH_OFF 10000000\n# IMAGE_SIZE 10000000\n# TEXT_END %llx\n# BUILD_ID %s\n# RO_OFF 8000000\n",text_end,build);
    fclose(f);
    snprintf(p,sizeof p,"%s/main.patched.bin",dir);
    if(!w){unlink(p);return;}
    f=fopen(p,"wb");assert(f);
    assert(fwrite(w,4,nw,f)==nw);
    fclose(f);
}
static void clean_env(void){
    unsetenv("DM_TEMP");unsetenv("DM_ASPECT_PLAN");unsetenv("MC7_FC_CAMERA_ROWS");unsetenv("DM_VK_PICTURE_ASPECT");
    unsetenv("DM_VK_STRETCH");unsetenv("MC7_UW");unsetenv("MC7_FC_NATIVE_CAMERA");
    unsetenv("DM_FPS_LOCK_ROWS");unsetenv("DM_PATCH_VARIANT");
    atomic_store(&mc7_fc27_verified_pack,false);
    setenv("PN_BUILD_ID",PN731,1);setenv("MC7_FC_PACK",dir,1);
}
static int run(struct mc7_fcs_report *r){clean_env();return mc7_fcs_prepare(r);}
static bool env_is(const char *k,const char *v){const char *e=getenv(k);return e&&!strcmp(e,v);}
/* the rows as the host reads them: build, the kinds in order, each word one
 * its kind takes (aspect_plan.h asp_word), at the place's offsets */
static void check_rows(const char *spec,const char *build,unsigned long long at){
    static const char *const kind[5]={"ratio_fmov","ratio_movz","ratio_movk","ratio_movz","ratio_movk"};
    char buf[1024];assert(strlen(spec)<sizeof buf);strcpy(buf,spec);
    unsigned n=0;char *save=NULL;
    for(char *row=strtok_r(buf,";",&save);row;row=strtok_r(NULL,";",&save),n++){
        char b[40],k[24],x[16];unsigned long long off;
        assert(n<5&&sscanf(row,"%39[^,],%23[^,],m0x%llx,%15s",b,k,&off,x)==4);
        assert(!strcmp(b,build)&&!strcmp(k,kind[n])&&off==at+mc7_fcs_pos[n]*4u&&strlen(x)==8);
        uint32_t w=0;
        for(unsigned i=0;i<4;i++){unsigned v;assert(sscanf(x+2*i,"%2x",&v)==1);w|=(uint32_t)v<<(8*i);}
        assert(n==0?mc7_fcs_ratio_src(w):n&1?mc7_fcs_movz(w):mc7_fcs_movk(w));
    }
    assert(n==5);
}

int main(void){
    /* the 464512b3 place gives exactly the rows the plan holds */
    char plan[512];
    assert(mc7_fcs_plan(MC7_FC_CAMERA_BUILD,0x9969014u/4u,mc7_fcs_old,plan,sizeof plan)>0);
    assert(!strcmp(plan,mc7_fc_camera_plan));
    check_rows(plan,MC7_FC_CAMERA_BUILD,0x9969014u);
    assert(mc7_fcs_plan(B731,1,mc7_fcs_old,plan,40)<0);
    for(unsigned k=0;k<5;k++)assert(k?(k&1?mc7_fcs_movz(mc7_fcs_old[k]):mc7_fcs_movk(mc7_fcs_old[k])):mc7_fcs_ratio_src(mc7_fcs_old[k]));
    assert(mc7_fcs_pkg_ok("dev.nxnative.android.peanuts")&&!mc7_fcs_pkg_ok("")&&!mc7_fcs_pkg_ok("a/b")&&!mc7_fcs_pkg_ok("..x"));
    puts("P67 464512b3 rows reproduced: PASS");

    snprintf(dir,sizeof dir,"%s/fcs-XXXXXX",getenv("TMPDIR")?getenv("TMPDIR"):"/tmp");
    assert(mkdtemp(dir));
    const size_t nw=MC7_FCS_CHUNK+4096u;
    uint32_t *w=malloc(nw*4u);assert(w);
    struct mc7_fcs_report r;
    unsigned long long whole=(unsigned long long)nw*4u;

    /* the 464512b3 words across the 4 MiB piece boundary */
    for(size_t i=0;i<nw;i++)w[i]=NOP;
    const size_t at=MC7_FCS_CHUNK-7u;put(w,at,mc7_fcs_old);
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==1&&r.level==1&&r.exact==1&&r.shape==1&&r.pairs==2&&r.at_bytes==at*4u&&r.scanned==whole&&!strcmp(r.build,B731));
    assert(mc7_fcs_plan(B731,at,mc7_fcs_old,plan,sizeof plan)>0);
    assert(env_is("DM_ASPECT_PLAN",plan)&&env_is("MC7_FC_CAMERA_ROWS",plan)&&env_is("DM_VK_PICTURE_ASPECT","20:9"));
    assert(env_is("MC7_UW","0")&&env_is("DM_VK_STRETCH","0")&&mc7_fc_camera_plan_active());
    check_rows(getenv("DM_ASPECT_PLAN"),B731,at*4u);
    assert(mc7_fcs_prepare(&r)==2&&env_is("DM_ASPECT_PLAN",plan));      /* set once, then kept */
    setenv("DM_ASPECT_PLAN","custom",1);
    assert(!mc7_fc_camera_plan_active());
    /* the launcher's Stretch and a 20:9 it asks are kept */
    clean_env();setenv("DM_VK_STRETCH","1",1);setenv("DM_VK_PICTURE_ASPECT","20:9",1);
    assert(mc7_fcs_prepare(&r)==1&&env_is("DM_VK_STRETCH","1")&&env_is("DM_VK_PICTURE_ASPECT","20:9")&&mc7_fc_camera_plan_active());
    /* a 64-character BUILD_ID line, as a pack may write it */
    write_pack("731ae9feaa0c8856657f5123951cf2d200000000000000000000000000000000",0x10000000ull,w,nw);
    assert(run(&r)==1&&!strcmp(r.build,B731)&&r.at_bytes==at*4u);
    puts("P67 found across pieces, rows and settings set, launcher's kept: PASS");

    /* the same shape with other registers (FDIV, LDR, X registers) */
    for(size_t i=0;i<nw;i++)w[i]=NOP;
    put(w,12345,shape_w);
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==1&&r.level==2&&r.exact==0&&r.shape==1&&r.at_bytes==12345u*4u);
    assert(strstr(getenv("DM_ASPECT_PLAN"),",ratio_fmov,m0xc0e4,2318221e;"));
    check_rows(getenv("DM_ASPECT_PLAN"),B731,12345u*4u);
    for(size_t i=0;i<nw;i++)w[i]=NOP;
    put(w,777,shape_x);
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==1&&r.level==2&&r.at_bytes==777u*4u);
    check_rows(getenv("DM_ASPECT_PLAN"),B731,777u*4u);
    /* the 464512b3 words win over one more place of the shape */
    put(w,5000,mc7_fcs_old);
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==1&&r.level==1&&r.exact==1&&r.shape==2&&r.at_bytes==5000u*4u);
    puts("P67 same shape, other registers; the 464512b3 words first: PASS");

    /* more than one place, none, a broken pair, past the code's end */
    put(w,9000,mc7_fcs_old);
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==-7&&r.exact==2&&!getenv("DM_ASPECT_PLAN")&&!getenv("DM_VK_PICTURE_ASPECT"));
    for(size_t i=0;i<nw;i++)w[i]=NOP;
    put(w,100,shape_w);put(w,MC7_FCS_CHUNK+100u,shape_x);
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==-7&&r.exact==0&&r.shape==2&&!getenv("DM_ASPECT_PLAN"));
    for(size_t i=0;i<nw;i++)w[i]=NOP;
    w[300]=0x5291c728u;w[301]=0x72a7fc68u;              /* a 16/9 pair alone */
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==-6&&r.pairs==1&&r.shape==0&&!getenv("DM_ASPECT_PLAN"));
    put(w,2000,mc7_fcs_old);w[2000+6]=0x72a7fc69u;      /* MOVZ W8 then MOVK W9 */
    write_pack(B731,0x10000000ull,w,nw);
    assert(run(&r)==-6&&r.exact==0&&r.shape==0);
    for(size_t i=0;i<nw;i++)w[i]=NOP;
    put(w,50000,mc7_fcs_old);
    write_pack(B731,40000ull*4u,w,nw);
    assert(run(&r)==-6&&r.scanned==160000u);
    write_pack(B731,(50000ull+10u)*4u,w,nw);           /* the place does not end inside the code */
    assert(run(&r)==-6);
    write_pack(B731,(50000ull+14u)*4u,w,nw);
    assert(run(&r)==1&&r.at_bytes==200000u);
    puts("P67 refusals: two places, none, broken pair, past TEXT_END: PASS");

    /* the pack, the build, the time and the user's settings */
    write_pack("731AE9FEAA0C8856657F5123951CF2D2",0x10000000ull,w,nw);
    assert(run(&r)==-8&&!getenv("DM_ASPECT_PLAN"));     /* the host takes lower-case builds only */
    write_pack("0123456789abcdef0123456789abcdef",0x10000000ull,w,nw);
    assert(run(&r)==-5&&!getenv("DM_ASPECT_PLAN"));
    write_pack(B731,0x10000000ull,NULL,0);
    assert(run(&r)==-8&&!getenv("DM_ASPECT_PLAN"));     /* no main.patched.bin */
    write_pack(B731,0x10000000ull,w,nw);
    clean_env();setenv("DM_TEMP","/t/0100C49025D3E000",1);
    assert(mc7_fcs_prepare(&r)==-1&&!getenv("DM_ASPECT_PLAN"));
    clean_env();setenv("DM_VK_PICTURE_ASPECT","21:9",1);
    assert(mc7_fcs_prepare(&r)==-2&&!getenv("DM_ASPECT_PLAN")&&env_is("DM_VK_PICTURE_ASPECT","21:9"));
    clean_env();setenv("MC7_FC_NATIVE_CAMERA","0",1);
    assert(mc7_fcs_prepare(&r)==0&&!getenv("DM_ASPECT_PLAN"));
    clean_env();setenv("PN_BUILD_ID","464512B32A94DD3B6517A5B5D711D0D000000000000000000000000000000000",1);
    assert(mc7_fcs_prepare(&r)==0&&!getenv("DM_ASPECT_PLAN"));  /* its own rows */
    clean_env();unsetenv("PN_BUILD_ID");
    assert(mc7_fcs_prepare(&r)==0);
    static const char rows[]="464512b32a94dd3b6517a5b5d711d0d0,fps_f64,0xda5d0f8/0x8,2,0,FIFA frame regulator;"
                             MC7_FC_BUILD_655360 ",fps_f64,0xda67198/0x8,2,0,FIFA frame regulator";
    assert(!setenv("DM_FPS_LOCK_ROWS",rows,1));
    assert(!setenv("DM_PATCH_VARIANT","alt",1));
    assert(mc7_fcs_prepare(&r)==0&&!getenv("DM_ASPECT_PLAN"));
    assert(!unsetenv("DM_PATCH_VARIANT"));
    write_pack("0123456789abcdef0123456789abcdef",0x10000000ull,w,nw);
    assert(mc7_fcs_prepare(&r)==-5&&!getenv("DM_ASPECT_PLAN")&&!atomic_load(&mc7_fc27_verified_pack));
    write_pack(B731,0x10000000ull,w,nw);
    assert(mc7_fcs_prepare(&r)==1&&r.from_profile&&r.at_bytes==200000u&&mc7_fc_camera_plan_active());
    assert(!getenv("PN_BUILD_ID"));
    check_rows(getenv("DM_ASPECT_PLAN"),B731,200000u);
    assert(!setenv("DM_TEMP","/t/0100C49025D3E000",1));
    assert(mc7_fc27_docked_655360("24f42e1b109d",NULL,NULL));
    assert(!mc7_fc27_docked_655360("24f42e1b109d",NULL,"0"));
    assert(!mc7_fc27_docked_655360("24f42e1b109d","wrong",NULL));
    assert(!setenv("DM_TEMP","/t/01003D100E9C6000",1));
    assert(!mc7_fc27_docked_655360("24f42e1b109d",NULL,NULL));
    puts("FC27 v655360 without PN_BUILD_ID: camera plan and scoped docked profile PASS");
    clean_env();setenv("PN_BUILD_ID","731ae9feaa0c8856",1);
    assert(mc7_fcs_prepare(&r)==0);
    clean_env();unsetenv("MC7_FC_PACK");
    setenv("DM_VK_DRIVER","/data/user/0/dev.nxnative.android.peanuts.p67test/files/gpu_drivers/x",1);
    assert(mc7_fcs_prepare(&r)==-4&&!getenv("DM_ASPECT_PLAN"));
    puts("P67 pack, build, late, picture shape, off and 464512b3 guards: PASS");

    char p[512];
    snprintf(p,sizeof p,"%s/main.fixups.tsv",dir);unlink(p);
    snprintf(p,sizeof p,"%s/main.patched.bin",dir);unlink(p);
    rmdir(dir);free(w);
    return 0;
}
