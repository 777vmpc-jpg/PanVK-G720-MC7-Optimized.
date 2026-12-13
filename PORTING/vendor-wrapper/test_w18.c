/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "mc7_w18.h"
#include <assert.h>
#include <stdio.h>
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    uint32_t w[4096];size_t n=fread(w,4,4096,f);assert(feof(f));fclose(f);
    size_t bytes=0;
    uint32_t *out=mc7_w18_apply(w,n*4,UINT64_C(0xa3cd3a6c474f8128),&bytes);
    assert(out&&bytes==n*4+16&&out[3]==w[3]+1);
    unsigned atomic=0,acquire=0;
    for(size_t i=5;i<bytes/4;){
        const uint32_t *p=out+i;
        unsigned len=p[0]>>16,op=p[0]&65535;
        assert(len&&len<=bytes/4-i);
        if(op==43&&len==4&&p[2]==w[3]){assert(p[3]==258);acquire++;}
        if(op>=227&&op<=242){
            assert(p[4]==1089&&p[5]==(op==227?w[3]:1090));
            if(op==230)assert(p[6]==w[3]);
            atomic++;
        }
        i+=len;
    }
    assert(atomic==5&&acquire==1);
    f=fopen(argv[2],"wb");assert(f);
    assert(fwrite(out,1,bytes,f)==bytes);assert(!fclose(f));free(out);
    assert(!mc7_w18_apply(w,n*4,0,&bytes));
    for(size_t i=5;i<n;){
        unsigned len=w[i]>>16;
        if((w[i]&65535)==32&&w[i+1]==934){w[i+2]=12;break;}
        i+=len;
    }
    assert(!mc7_w18_apply(w,n*4,UINT64_C(0xa3cd3a6c474f8128),&bytes));
    puts("W18 shared atomic scope, acquire/release and signature rejection PASS");
    return 0;
}
