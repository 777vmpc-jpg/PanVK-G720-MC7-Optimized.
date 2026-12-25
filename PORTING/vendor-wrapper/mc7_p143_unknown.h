/* SPDX-License-Identifier: GPL-3.0-or-later
 * P143 (118.40.209): eleven pixel shaders of FC 27 that fill much of the screen (profile of the 207 run) are known by number only. The first time the game makes one, its
 * module goes to the log (zstd, base64, 450 bytes a line), once in a run: with it the next build can make it cheaper. Read only. MC7_FC_DUMP=0: not. */
#ifndef MC7_P143_UNKNOWN_H
#define MC7_P143_UNKNOWN_H
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>
#ifndef P143_LOG
#define P143_LOG(...) LOGI(__VA_ARGS__)
#endif
static const uint64_t p143_key[]={UINT64_C(0x618079a72c8cf1d2),UINT64_C(0x021a26dd10ffbdda),UINT64_C(0x0e09992859d1573c),UINT64_C(0x25847b9f4e6e7779),UINT64_C(0x3601c464fe619678),UINT64_C(0xc1c7809c10ec4096),
    UINT64_C(0x8d81d5aaa575e66b),UINT64_C(0x202e173355703ebb),UINT64_C(0x7ff836a3de6fa5a2),UINT64_C(0x40d7a867f14737a2),UINT64_C(0xc073cfaf50fc03e0)};
static atomic_uint p143_seen;
static bool p143_wanted(uint64_t h){                                   /* true once for each */
    for(uint32_t i=0;i<sizeof p143_key/sizeof *p143_key;i++)if(p143_key[i]==h)return !(atomic_fetch_or(&p143_seen,1u<<i)>>i&1);
    return false;
}
static void p143_dump(uint64_t h,const uint32_t *w,size_t n){
    const char *e=getenv("MC7_FC_DUMP");if(e&&!strcmp(e,"0"))return;
    const size_t cap=ZSTD_compressBound(n*4);uint8_t *z=malloc(cap);const size_t zn=z?ZSTD_compress(z,cap,w,n*4,12):0;
    if(z&&!ZSTD_isError(zn)&&zn&&zn<=48u*1024u){
        static const char b64[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for(size_t at=0,part=1;at<zn;at+=450,part++){
            char line[604];size_t o=0;const size_t end=at+450<zn?at+450:zn;
            for(size_t i=at;i<end;i+=3){
                const unsigned k=(unsigned)(end-i>3?3:end-i);const uint32_t v=(uint32_t)z[i]<<16|(k>1?(uint32_t)z[i+1]<<8:0)|(k>2?z[i+2]:0);
                line[o++]=b64[v>>18];line[o++]=b64[v>>12&63];line[o++]=k>1?b64[v>>6&63]:'=';line[o++]=k>2?b64[v&63]:'=';
            }
            line[o]=0;P143_LOG("P143 %016llx.zst %zu/%zu %s",(unsigned long long)h,part,(zn+449)/450,line);
        }
    }
    free(z);
}
#endif
