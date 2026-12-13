/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include "mc7_witcher_camera.h"

int main(void){
    char dir[]="/tmp/mc7-w3-camera-XXXXXX",text[512],fixups[512],profile[512];
    assert(mkdtemp(dir));
    snprintf(text,sizeof text,"%s/main.patched.bin",dir);
    snprintf(fixups,sizeof fixups,"%s/main.fixups.tsv",dir);
    snprintf(profile,sizeof profile,"%s/kit/profile.bin",dir);
    assert(!unsetenv("DM_PROFILE_PATH")&&!unsetenv("DM_PATCH_VARIANT"));
    struct mc7_w3_camera_report report={0};
    assert(mc7_w3_camera_probe(&report)==-1);
    assert(!setenv("DM_PROFILE_PATH",profile,1));
    assert(mc7_w3_camera_probe(&report)==-2);
    FILE *f=fopen(fixups,"w");
    assert(f&&fprintf(f,"# TEXT_END 900000\n# BUILD_ID b151a224a429f9a73abb05c5a3de9468\n")>0&&!fclose(f));
    assert(mc7_w3_camera_probe(&report)==-2);
    f=fopen(fixups,"w");
    assert(f&&fprintf(f,"# TEXT_END 900000\n# BUILD_ID %s\n",MC7_W3_EU_CAMERA_BUILD)>0&&!fclose(f));
    assert(mc7_w3_camera_probe(&report)==-3);
    int fd=open(text,O_CREAT|O_RDWR|O_CLOEXEC,0600);
    assert(fd>=0&&!ftruncate(fd,0x900000));
    uint32_t camera[19]={0};
    camera[0]=MC7_W3_CAMERA_LOAD;
    camera[1]=MC7_W3_DEGREES_180;
    camera[18]=0x1e2d1004u; /* FMOV S4, #imm */
    assert(pwrite(fd,camera,sizeof camera,MC7_W3_US_CAMERA_SITE-4)==sizeof camera);
    assert(pwrite(fd,camera,sizeof camera,0x880000)==sizeof camera);
    camera[0]=0;
    assert(pwrite(fd,camera,sizeof camera,0x200000)==sizeof camera);
    assert(!close(fd));
    assert(!setenv("DM_PATCH_VARIANT","alternate",1));
    assert(mc7_w3_camera_probe(&report)==-1);
    assert(!unsetenv("DM_PATCH_VARIANT")&&!mc7_w3_camera_probe(&report));
    assert(report.scanned==0x800000&&report.constants==2&&report.with_fov==2&&report.with_load==1);
    assert(report.count==1&&report.candidates[0].site==MC7_W3_US_CAMERA_SITE&&report.candidates[0].load_delta==-4);
    assert(!unlink(text)&&!unlink(fixups)&&!rmdir(dir));
    puts("Witcher 3 EU read-only camera probe and build/variant checks: PASS");
}
