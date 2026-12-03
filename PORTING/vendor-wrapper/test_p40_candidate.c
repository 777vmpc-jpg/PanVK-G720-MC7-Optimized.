#include <assert.h>
#include <stdio.h>
#include "mc7_p40_candidate.h"
static int load(const char *name){
    FILE *f=fopen(name,"rb");assert(f);assert(!fseek(f,0,SEEK_END));long n=ftell(f);assert(n>0&&n%4==0);rewind(f);
    uint32_t *p=malloc((size_t)n);assert(p);assert(fread(p,1,(size_t)n,f)==(size_t)n);fclose(f);
    int b=p40_binding(p,(size_t)n/4);free(p);return b;
}
int main(int argc,char **argv){
    assert(argc==3);assert(load(argv[1])==0);assert(load(argv[2])==-1);
    assert(p40_format(VK_FORMAT_R32_UINT)==1);assert(p40_format(VK_FORMAT_R32G32B32A32_SINT)==2);assert(!p40_format(VK_FORMAT_R32_SFLOAT));assert(!p40_format(VK_FORMAT_R16_UINT));return 0;
}
