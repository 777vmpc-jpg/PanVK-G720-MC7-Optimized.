#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include "mc7_fc174_scene.h"
int main(int argc,char **argv){
    assert(argc==4);
    unsigned which=(unsigned)atoi(argv[3]);assert(which<2);
    const struct fc174_rule *r=&fc174_rules[which];
    FILE *f=fopen(argv[1],"rb");assert(f);assert(!fseek(f,0,SEEK_END));
    long bytes=ftell(f);assert(bytes>=20&&!(bytes%4));rewind(f);
    size_t n=(size_t)bytes/4,m=0;
    uint32_t *w=malloc((size_t)bytes);assert(w&&fread(w,4,n,f)==n);fclose(f);
    uint64_t h=1469598103934665603ull;
    for(size_t i=0;i<(size_t)bytes;i++){h^=((uint8_t*)w)[i];h*=1099511628211ull;}
    uint32_t *o=fc174_apply_impl(w,n,r,&m);assert(o&&m==n+15&&o[3]==w[3]+3);
    size_t j=5;unsigned changes=0;
    for(size_t i=5;i<n;){
        unsigned len=w[i]>>16,op=w[i]&65535u;assert(len&&len<=n-i);
        int k=-1;
        if(op==133&&len==5)for(unsigned a=0;a<3;a++)if(w[i+2]==r->site[a].result)k=(int)a;
        if(k>=0){
            uint32_t fresh=w[3]+changes;
            assert(o[j]==(5u<<16|133u)&&o[j+1]==4&&o[j+2]==fresh&&o[j+3]==w[i+4]&&o[j+4]==r->half);
            j+=5;assert(!memcmp(w+i,o+j,4*4)&&o[j+4]==fresh);changes++;
        }else assert(!memcmp(w+i,o+j,len*4));
        i+=len;j+=len;
    }
    assert(changes==3&&j==m);
    f=fopen(argv[2],"wb");assert(f&&fwrite(o,4,m,f)==m);fclose(f);free(o);
    const bool exact=fc174_find(h,n)!=NULL;
    o=fc174_apply(w,n,h,&m);assert(exact==(o!=NULL));free(o);
    assert(!fc174_apply(w,n,h^1,&m));
    for(size_t i=5;i<n;i+=w[i]>>16)
        if((w[i]&65535)==133&&(w[i]>>16)==5&&w[i+2]==r->site[2].result){w[i+4]=r->half;break;}
    assert(!fc174_apply_impl(w,n,r,&m));free(w);
    printf("PASS three pre-LUT gain factors x0.5; all other operations unchanged, wrong operands refused; exact hash gate %s\n",exact?"accepted captured shader":"rejected synthetic shader");
}
