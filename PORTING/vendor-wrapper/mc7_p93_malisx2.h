/* P93: independent ID9 policy inspired by malisx2 v0.7.2:
 * - ASTC UNORM is wide unless a caller requests narrow precision explicitly;
 * - persistent pipelines have a stable native identity, plus game namespace.
 * No kernel, Vulkan capability or proprietary compiler changes. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
static inline char p93_hex_upper(char c){
    return c>='a'&&c<='f'?(char)(c-'a'+'A'):c;
}
static inline bool p93_hex(char c){
    return (c>='0'&&c<='9')||(c>='A'&&c<='F')||(c>='a'&&c<='f');
}
/* Only a complete title-ID path component is accepted. No arbitrary
 * directory names from the app environment become cache filenames. */
static inline bool p93_title_id(const char *temp,char title[17]){
    if(!temp||*temp!='/')return false;
    bool found=false;
    for(const char *p=temp;*p;){
        if(*p=='/'){++p;continue;}
        const char *end=strchr(p,'/');size_t n=end?(size_t)(end-p):strlen(p);
        if(n==16&&!memcmp(p,"0100",4)){
            bool ok=true;for(size_t i=0;i<n;i++)if(!p93_hex(p[i])){ok=false;break;}
            if(ok){for(size_t i=0;i<n;i++)title[i]=p93_hex_upper(p[i]);title[n]=0;found=true;}
        }
        if(!end)break;
        p=end;
    }
    return found;
}
static inline bool p93_cache_dirname(const char *temp,char dst[64]){
    char title[17];
    if(!p93_title_id(temp,title)){
        memcpy(dst,"mc7-p76-vk-pcache-v1",sizeof("mc7-p76-vk-pcache-v1"));return false;
    }
    snprintf(dst,64,"mc7-p93-vk-pcache-%s",title);return true;
}
/* Preserve existing caller chains, and never add a decode-mode structure
 * to HDR, sRGB or unconverted native textures. Opt-in for the old forced
 * narrow LDR conversion only (not a replacement for the application's pNext). */
static inline bool p93_astc_narrow(const char *opt,bool native_supported,
                                   bool converted_ldr_unorm,bool has_chain){
    return opt&&!strcmp(opt,"1")&&native_supported&&converted_ldr_unorm&&!has_chain;
}
