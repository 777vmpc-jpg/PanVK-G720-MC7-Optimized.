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
#include "mc7_tbuf_atom.h"
int main(int argc,char **argv){
    if(argc<4)return 2;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);
    uint32_t *w=malloc((size_t)n);if(!w||fread(w,1,(size_t)n,f)!=(size_t)n)return 2;fclose(f);
    size_t on=0;int cnt=0;uint32_t *o=mc7_ta_apply(w,(size_t)n/4,&on,&cnt);
    printf("atomics split: %d\n",cnt);
    if(!o||cnt!=atoi(argv[3]))return 1;
    f=fopen(argv[2],"wb");if(!f)return 2;
    if(fwrite(o,4,on,f)!=on)return 2;
    fclose(f);free(o);free(w);
    (void)mc7_ta_on;
    return 0;
}
