/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc172_half.h"
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));long bytes=ftell(f);assert(bytes>=20&&!(bytes%4));rewind(f);
    size_t n=(size_t)bytes/4,m=0,unit_n=0;
    uint32_t *w=malloc((size_t)bytes);assert(w&&fread(w,4,n,f)==n);fclose(f);
    uint32_t *unit=fc171_unit_factors_impl(w,n,&unit_n);assert(unit&&unit_n==n-2);
    uint32_t *o=fc172_half_factors_impl(w,n,&m);assert(o&&m==n+2&&o[3]==w[3]+1);
    size_t j=5;unsigned inserts=0,changes=0;
    for(size_t i=5;i<unit_n;){
        unsigned len=unit[i]>>16,op=unit[i]&65535;assert(len&&len<=unit_n-i);
        if(op==54&&!inserts){
            assert(o[j]==(4u<<16|43u)&&o[j+1]==4&&o[j+2]==w[3]&&o[j+3]==0x3f000000u);
            j+=4;inserts++;
        }
        if(op==83&&len==4&&(unit[i+2]==236||unit[i+2]==238)){
            assert(o[j]==unit[i]&&o[j+1]==unit[i+1]&&o[j+2]==unit[i+2]&&o[j+3]==w[3]);
            changes++;
        }else assert(!memcmp(unit+i,o+j,len*4));
        i+=len;j+=len;
    }
    assert(inserts==1&&changes==2&&j==m);
    f=fopen(argv[2],"wb");assert(f&&fwrite(o,4,m,f)==m);fclose(f);free(o);free(unit);
    unsigned held=0,sites=0;
    bool exact=fc171_target(w,n);
    uint32_t *prior=fc169_half_hold(w,n,&m,&held,&sites,false);assert(exact==(prior!=NULL));free(prior);
    prior=fc171_fixed_hold(w,n,&m,&held,&sites);assert(exact==(prior!=NULL));free(prior);
    uint32_t *p=fc172_half_hold(w,n,&m,&held,&sites);
    if(exact){assert(p&&held==1&&sites==1);free(p);}else assert(!p);
    for(size_t i=5;i<n;i+=w[i]>>16)
        if((w[i]&65535)==136&&(w[i]>>16)==5&&w[i+2]==238){w[i+4]=197;break;}
    assert(!fc172_half_factors_impl(w,n,&m));
    free(w);
    printf("PASS exact two factors at 0.5, shared 1.0 untouched, all other instructions preserved; gate %s\n",exact?"accepted captured shader":"rejected synthetic shader");
}
