#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include "mc7_p93_malisx2.h"
#include "mc7_p93_nonuniform.h"
#define OP(n,op) (((n)<<16)|(op))
int main(int argc,char **argv){
    char t[17],dir[64];
    assert(p93_title_id("/temp/0100c49025d3e000/",t)&&!strcmp(t,"0100C49025D3E000"));
    assert(p93_cache_dirname("/temp/0100C49025D3E000",dir)&&!strcmp(dir,"mc7-p93-vk-pcache-0100C49025D3E000"));
    assert(!p93_cache_dirname("/temp/0100C49025D3E000abc",dir)&&!strcmp(dir,"mc7-p76-vk-pcache-v1"));
    assert(!p93_title_id("/temp/0100C49025D3E00Z",t));
    assert(!p93_astc_narrow(NULL,true,true,false));
    assert(!p93_astc_narrow("0",true,true,false));
    assert(p93_astc_narrow("1",true,true,false));
    assert(!p93_astc_narrow("1",false,true,false));
    assert(!p93_astc_narrow("1",true,false,false));
    assert(!p93_astc_narrow("1",true,true,true));
    uint32_t w[]={0x07230203,0x00010500,0,20,0,
        OP(2,17),5301,OP(3,71),2,5300,
        OP(5,86),1,4,2,3,OP(4,100),1,5,4,
        OP(5,86),1,8,6,7,OP(4,100),1,9,8};
    size_t n=sizeof w/4,on=0;unsigned count=0;
    uint32_t *o=p93_nonuniform(w,n,&on,&count);
    assert(o&&on==n+3&&count==1);
    assert(o[10]==OP(3,71)&&o[11]==5&&o[12]==5300);
    assert(!memcmp(o,w,10*4)&&!memcmp(o+13,w+10,(n-10)*4));
    size_t again=0;unsigned a=0;assert(!p93_nonuniform(o,on,&again,&a));free(o);
    w[6]=1;assert(!p93_nonuniform(w,n,&on,&count));w[6]=5301;
    w[13]=20;assert(!p93_nonuniform(w,n,&on,&count));w[13]=2;
    if(argc==3){
        FILE *f=fopen(argv[1],"rb");assert(f);assert(!fseek(f,0,SEEK_END));
        long bytes=ftell(f);assert(bytes>=20&&bytes%4==0);rewind(f);
        uint32_t *in=malloc((size_t)bytes);assert(in&&fread(in,1,(size_t)bytes,f)==(size_t)bytes);fclose(f);
        o=p93_nonuniform(in,(size_t)bytes/4,&on,&count);
        assert(o&&count==1);
        f=fopen(argv[2],"wb");assert(f);
        if(o){assert(count>0&&fwrite(o,4,on,f)==on);free(o);}
        else assert(fwrite(in,1,(size_t)bytes,f)==(size_t)bytes);
        assert(!fclose(f));free(in);
        printf("P93 real SPIR-V input: %u explicit NonUniform results\n",count);
    }
    puts("P93 ASTC precision, title namespace, direct NonUniform and idempotence PASS");return 0;
}
