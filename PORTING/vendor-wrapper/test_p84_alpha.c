/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_p84_alpha.h"
#define I(n,op) (((n)<<16)|(op))
static const uint32_t original[]={
    0x07230203,0x00010000,0,24,0,
    I(5,15),4,5,0x6e69616d,0,
    I(4,71),10,1,1,
    I(4,71),11,1,2,
    I(4,71),12,1,3,
    I(4,21),2,32,0,
    I(2,20),3,
    I(4,50),2,10,0,
    I(4,50),2,11,77,
    I(3,48),3,12,
};
static void verify(const uint32_t *w,size_t n,unsigned val){
    unsigned alpha=0,other=0,b=0;
    for(size_t i=5;i<n;i+=w[i]>>16){
        unsigned l=w[i]>>16,op=w[i]&65535u;assert(l&&l<=n-i);
        assert(!(op==71&&l>=3&&w[i+2]==1));assert(op!=48&&op!=49&&op!=50);
        if(op==43&&w[i+2]==10){assert(w[i+3]==val);alpha++;}
        if(op==43&&w[i+2]==11){assert(w[i+3]==77);other++;}
        if(op==41&&w[i+2]==12)b++;
    }
    assert(alpha==1&&other==1&&b==1);
}
int main(int argc,char **argv){
    size_t n=sizeof(original)/4,k=0;uint32_t copy[sizeof(original)/4];
    for(unsigned v=1;v<=8;v++){uint32_t *r=p84_fold(original,n,v,&k);assert(r&&k==n-12);verify(r,k,v);free(r);}
    assert(!p84_fold(original,n,0,&k)&&k==0);assert(!p84_fold(original,n,9,&k));
    assert(!p84_fold(original,n-1,2,&k));
    memcpy(copy,original,sizeof(copy));copy[6]=0;assert(!p84_fold(copy,n,2,&k)); /* vertex */
    memcpy(copy,original,sizeof(copy));copy[13]=4;assert(!p84_fold(copy,n,2,&k)); /* alpha id absent */
    memcpy(copy,original,sizeof(copy));copy[17]=1;assert(!p84_fold(copy,n,2,&k)); /* duplicate ID */
    memcpy(copy,original,sizeof(copy));copy[30]=I(4,52);assert(!p84_fold(copy,n,2,&k)); /* spec op */
    if(argc==3){
        FILE *f=fopen(argv[1],"rb");assert(f);assert(!fseek(f,0,SEEK_END));long bytes=ftell(f);assert(bytes>0&&bytes%4==0);rewind(f);
        uint32_t *w=malloc((size_t)bytes);assert(w&&fread(w,1,(size_t)bytes,f)==(size_t)bytes);fclose(f);
        uint32_t *r=p84_fold(w,(size_t)bytes/4,1,&k);assert(r&&k);free(w);
        f=fopen(argv[2],"wb");assert(f&&fwrite(r,4,k,f)==k);assert(!fclose(f));free(r);
    }
    puts("P84 alpha specialization tests PASS");return 0;
}
