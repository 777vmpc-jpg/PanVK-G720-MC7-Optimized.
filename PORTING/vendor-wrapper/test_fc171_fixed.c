/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_fc171_fixed.h"
int main(int argc,char **argv){
    assert(argc==3);
    FILE *f=fopen(argv[1],"rb");assert(f);
    assert(!fseek(f,0,SEEK_END));long bytes=ftell(f);assert(bytes>=20&&!(bytes%4));rewind(f);
    size_t n=(size_t)bytes/4,m=0;
    uint32_t *w=malloc((size_t)bytes);assert(w&&fread(w,4,n,f)==n);fclose(f);
    uint32_t *o=fc171_unit_factors_impl(w,n,&m);assert(o&&m==n-2);
    size_t j=5;unsigned changes=0;
    for(size_t i=5;i<n;i+=w[i]>>16){
        unsigned len=w[i]>>16;assert(len&&len<=n-i);
        if((w[i]&65535)==136&&len==5&&(w[i+2]==236||w[i+2]==238)){
            assert(o[j]==(4u<<16|83u)&&o[j+1]==4&&o[j+2]==w[i+2]&&o[j+3]==234);
            j+=4;changes++;
        }else{assert(!memcmp(w+i,o+j,len*4));j+=len;}
    }
    assert(changes==2&&j==m);
    free(o);
    const bool exact=fc171_target(w,n);
    unsigned held=0,sites=0;
    uint32_t *prior=fc169_half_hold(w,n,&m,&held,&sites,false);
    assert(exact==(prior!=NULL));free(prior);
    uint32_t *p=fc171_fixed_hold(w,n,&m,&held,&sites);
    if(exact){assert(p&&held==1&&sites==1);free(p);}
    else assert(!p);
    o=fc171_unit_factors_impl(w,n,&m);assert(o);
    f=fopen(argv[2],"wb");assert(f&&fwrite(o,4,m,f)==m);fclose(f);free(o);
    /* Change the second divisor; must reject rather than partially rewrite. */
    for(size_t i=5;i<n;i+=w[i]>>16)
        if((w[i]&65535)==136&&(w[i]>>16)==5&&w[i+2]==238){w[i+4]=197;break;}
    assert(!fc171_unit_factors_impl(w,n,&m));
    assert(!fc171_fixed_hold(w,n,&m,&held,&sites));
    free(w);
    printf("PASS two unit factors, all other words preserved; wrong operands refused; exact gate %s\n",exact?"accepted captured shader":"rejected synthetic shader");
}
