#include <assert.h>
#include <stdio.h>
#include "mc7_p94_malisx2.h"
#define OP(n,op) (((n)<<16)|(op))
int main(int argc,char **argv){
    assert(p94_light_mode(true,true,"1",NULL)==0);
    assert(p94_light_mode(true,true,"0",NULL)==0);
    assert(p94_light_mode(true,true,NULL,NULL)==0);
    assert(p94_light_mode(true,false,"1",NULL)==0);
    assert(p94_light_mode(true,false,"0",NULL)==1);
    assert(p94_light_mode(true,false,NULL,NULL)==1);
    assert(p94_light_mode(true,true,"1","")==0);
    assert(p94_target_mode(p94_light_mode(true,true,"1",NULL))==0);
    assert(p94_light_mode(false,true,"1",NULL)==0);
    assert(p94_light_mode(true,true,"1","0")==0);
    assert(p94_light_mode(true,true,"1","1")==1);
    assert(p94_light_mode(true,true,"1","130")==2);
    assert(p94_target_mode(3)==3&&p94_target_mode(2)==1&&p94_target_mode(1)==2&&p94_target_mode(0)==0);
    uint32_t w[]={0x07230203,0x00010300,0,200,0,
      OP(6,11),100,0x4c534c47,0x6474732e,0x3035342e,0,
      OP(5,15),4,101,0x6e69616d,0,
      OP(3,22),102,32,OP(4,21),103,32,1,OP(4,21),104,32,0,
      OP(6,12),102,110,100,3,111,OP(4,110),103,112,110,
      OP(6,12),102,120,100,3,121,OP(4,109),104,122,120};
    size_t n=sizeof w/4,on=0;unsigned count=0;
    uint32_t *o=p94_trunc_apply(w,n,&on,&count);
    assert(o&&count==2&&on==n-12);
    assert(o[on-5]==111&&o[on-1]==121);
    size_t n2=0;unsigned c2=0;assert(!p94_trunc_apply(o,on,&n2,&c2));free(o);
    /* Vertex, malformed and shader with a second ordinary use are skipped. */
    w[12]=0;assert(!p94_trunc_apply(w,n,&on,&count));w[12]=4;
    w[n-4]=OP(9,109);assert(!p94_trunc_apply(w,n,&on,&count));w[n-4]=OP(4,109);
    uint32_t extra[100];memcpy(extra,w,n*4);extra[n]=OP(3,62);extra[n+1]=130;extra[n+2]=110;
    o=p94_trunc_apply(extra,n+3,&on,&count);assert(o&&count==1);free(o);
    extra[n]=OP(3,71);extra[n+1]=110;extra[n+2]=0;
    assert(!p94_trunc_apply(extra,n+3,&on,&count));
    if(argc==3){
        FILE *f=fopen(argv[1],"rb");assert(f);assert(!fseek(f,0,SEEK_END));
        long bytes=ftell(f);assert(bytes>=20&&bytes%4==0);rewind(f);
        uint32_t *in=malloc((size_t)bytes);assert(in&&fread(in,1,(size_t)bytes,f)==(size_t)bytes);fclose(f);
        o=p94_trunc_apply(in,(size_t)bytes/4,&on,&count);assert(o&&count==2);
        f=fopen(argv[2],"wb");assert(f&&fwrite(o,4,on,f)==on);assert(!fclose(f));free(o);free(in);
        printf("P94 validated fixture: %u redundant float truncations removed\n",count);
    }
    puts("P94 1080p eligibility and strict truncation optimization PASS");return 0;
}
