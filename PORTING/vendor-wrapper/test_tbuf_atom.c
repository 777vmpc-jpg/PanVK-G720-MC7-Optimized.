/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_tbuf_atom.h: the module of test_tbuf_atom.comp with its texel
 * buffer atomics split (written for spirv-val), and the count checked. */
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define LOGI(...) (printf(__VA_ARGS__),printf("\n"))
static bool nx_compat_mode(void){return true;}
#include "mc7_p1_host.h"   /* p1_title: the 118.40.82 v6 header leaves the FC 27 texel atomics alone by default */
#include "mc7_tbuf_atom.h"
int main(int argc,char **argv){
    if(!mc7_ta_excluded("1c9dd86557153af6,8090331AC973F3D0",UINT64_C(0x8090331ac973f3d0))||
       mc7_ta_excluded("8090331ac973f3d0x",UINT64_C(0x8090331ac973f3d0))||
       mc7_ta_excluded("8090331ac973f3dg",UINT64_C(0x8090331ac973f3d0)))return 1;
    if(argc<4)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)n);if(!w||fread(w,1,(size_t)n,f)!=(size_t)n)return 2;fclose(f);
    size_t on=0;int cnt=0;uint32_t *o=mc7_ta_apply(w,(size_t)n/4,&on,&cnt);
    printf("atomics split: %d\n",cnt);
    if(!o||cnt!=atoi(argv[3]))return 1;
    /* Every original direct read/write qualifier must remain present. */
    for(size_t i=5;i<(size_t)n/4;){
        uint32_t l=w[i]>>16;if(!l||l>(size_t)n/4-i)return 1;
        if((w[i]&65535u)==71&&l==3&&(w[i+2]==24||w[i+2]==25)){
            bool found=false;
            for(size_t j=5;j<on;){uint32_t k=o[j]>>16;if(!k||k>on-j)return 1;
                if(k==3&&!memcmp(w+i,o+j,12)){found=true;break;}j+=k;}
            if(!found)return 1;
        }
        i+=l;
    }
    f=fopen(argv[2],"wb");if(!f)return 2;
    if(fwrite(o,4,on,f)!=on)return 2;
    fclose(f);free(o);free(w);
    (void)mc7_ta_on;
    return 0;
}
