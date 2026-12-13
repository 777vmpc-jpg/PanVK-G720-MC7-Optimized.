#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static inline bool mc7_witcher_cache_path(char out[1024], const char *dir){
    if(!dir||dir[0]!='/')return false;
    static const char *const names[]={
        "vk_pipelines-MC7-Witcher3-ID9-fp0.bin",
        "vk_pipelines-MC7_Mali_Vendor_Bridge_118.40.132_Witcher_3_4.04b_-fp0.bin",
        "vk_pipelines-MC7_Mali_Vendor_Bridge_118.40.131_MaliPeanutGPT_G720_MC7_8GB_v7_-fp0.bin",
    };
    /* Keep compatible pipeline data after a driver import changes the name.
     * Peanuts checks device/driver UUID and shader-library stamps on load. */
    time_t newest=0;
    bool found=false;
    for(unsigned i=0;i<sizeof(names)/sizeof(names[0]);i++){
        char path[1024],stamp[1028];
        int n=snprintf(path,sizeof(path),"%s/%s",dir,names[i]);
        if(n<0||(size_t)n>=sizeof(path))continue;
        snprintf(stamp,sizeof(stamp),"%s.lib",path);
        struct stat pc,lib;
        if(lstat(path,&pc)||!S_ISREG(pc.st_mode)||pc.st_size<=32||pc.st_size>(64l<<20)||
           lstat(stamp,&lib)||!S_ISREG(lib.st_mode)||lib.st_size<=0||lib.st_size>(64l<<20))continue;
        if(!found||pc.st_mtime>newest){
            memcpy(out,path,(size_t)n+1);
            newest=pc.st_mtime;
            found=true;
        }
    }
    if(found)return true;
    int n=snprintf(out,1024,"%s/%s",dir,names[0]);
    return n>0&&n<1024;
}

static inline bool mc7_witcher_cache_defaults(const char *dir,bool shader_opt,bool deep){
    if(!dir||dir[0]!='/'||getenv("DM_VK_PCACHE")||getenv("DM_VK_PREWARM_FILE"))return false;
    char cache[1024],keys[1024];
    if(shader_opt){
        int n=snprintf(cache,sizeof(cache),"%s/vk_pipelines-MC7-Witcher3-r63%s-fp0.bin",dir,deep?"-deep-v1":"");
        if(n<0||(size_t)n>=sizeof(cache))return false;
    }else if(!mc7_witcher_cache_path(cache,dir))return false;
    int n=snprintf(keys,sizeof(keys),"%s/vk_pipelines.keys",dir);
    if(n<0||(size_t)n>=sizeof(keys)||setenv("DM_VK_PREWARM_FILE",keys,0))return false;
    if(!setenv("DM_VK_PCACHE",cache,0))return true;
    unsetenv("DM_VK_PREWARM_FILE");
    return false;
}
