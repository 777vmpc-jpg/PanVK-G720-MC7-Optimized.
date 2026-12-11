/* Test of mc7_nan_keep.h (P66, 118.40.120): every .spv given gets
 * SignedZeroInfNanPreserve 32 on each entry point and NMin / NMax / NClamp
 * for FMin / FMax / FClamp; written to <out_dir>/<name> for spirv-val, and
 * with P41's DenormPreserve first to <out_dir>/<name minus .spv>.dn.spv.
 * usage: test-nan-keep out_dir file.spv... */
#include <stdatomic.h>
#include <stdio.h>
#include "mc7_nan_keep.h"
#define LOGI(...) (printf(__VA_ARGS__),putchar('\n'))
#include "mc7_denorm.h"

#define CHECK(c) do{if(!(c)){printf("%s:%d: %s\n",__FILE__,__LINE__,#c);return 1;}}while(0)

static unsigned count_op(const uint32_t *w,size_t n,uint32_t op,int at,uint32_t v){
    unsigned c=0;
    for(size_t i=5;i<n;){
        const uint32_t o=w[i]&0xffffu,len=w[i]>>16;
        if(!len||len>n-i)return 9999;
        if(o==op&&(at<0||((size_t)at<len&&w[i+(size_t)at]==v)))c++;
        i+=len;
    }
    return c;
}
static unsigned count_ext(const uint32_t *w,size_t n){
    unsigned c=0;
    for(size_t i=5;i<n;){
        const uint32_t o=w[i]&0xffffu,len=w[i]>>16;
        if(!len||len>n-i)return 9999;
        if(o==10&&mc7_nk_str_is(w+i+1,len-1,"SPV_KHR_float_controls"))c++;
        i+=len;
    }
    return c;
}
static int write_spv(const char *dir,const char *path,const char *suffix,const uint32_t *w,size_t n){
    const char *b=strrchr(path,'/');b=b?b+1:path;
    char p[1024];
    if(suffix){
        size_t l=strlen(b);if(l>4&&!strcmp(b+l-4,".spv"))l-=4;
        snprintf(p,sizeof(p),"%s/%.*s%s",dir,(int)l,b,suffix);
    }else snprintf(p,sizeof(p),"%s/%s",dir,b);
    FILE *g=fopen(p,"wb");
    if(!g||fwrite(w,4,n,g)!=n){if(g)fclose(g);return 1;}
    return fclose(g)!=0;
}

int main(int argc,char **argv){
    if(argc<3){fprintf(stderr,"usage: %s out_dir file.spv...\n",argv[0]);return 2;}
    unsigned files=0,modes=0,minmax=0,relaxed=0;
    (void)mc7_dn_on();   /* P41's switch (the injection below does not depend on it) */
    for(int a=2;a<argc;a++){
        FILE *f=fopen(argv[a],"rb");CHECK(f);
        fseek(f,0,SEEK_END);long sz=ftell(f);fseek(f,0,SEEK_SET);
        CHECK(sz>=24&&sz%4==0);
        uint32_t *w=malloc((size_t)sz);CHECK(w&&fread(w,1,(size_t)sz,f)==(size_t)sz);fclose(f);
        const size_t nw=(size_t)sz/4;
        const unsigned smax=count_op(w,nw,12,4,42);
        struct mc7_nk_stats st;size_t on=0;
        uint32_t *o=mc7_nk_apply(w,nw,&on,&st);
        CHECK(o);
        CHECK(st.entries>=1&&st.modes==st.entries&&st.minmax>=1);
        CHECK(on==nw+2+(1+(sizeof("SPV_KHR_float_controls")+3)/4)+4*st.modes);
        CHECK(count_op(o,on,16,2,4461)==st.entries);              /* the mode on each entry point */
        CHECK(count_op(o,on,17,1,4466)==1&&count_ext(o,on)==1);   /* its capability and extension once */
        CHECK(count_op(o,on,12,4,37)+count_op(o,on,12,4,40)+count_op(o,on,12,4,43)==0);
        CHECK(count_op(o,on,12,4,79)+count_op(o,on,12,4,80)+count_op(o,on,12,4,81)==st.minmax);
        CHECK(count_op(o,on,12,4,42)==smax);                       /* integer max stays */
        CHECK(o[3]==w[3]);                                         /* no new ids */
        struct mc7_nk_stats s2;size_t n2=0;
        CHECK(!mc7_nk_apply(o,on,&n2,&s2)&&s2.entries==st.entries);   /* nothing left to do */
        /* a module that keeps NaN already but has an FMin again: the rewrite alone, same size */
        uint32_t *back=malloc(on*4);CHECK(back);memcpy(back,o,on*4);
        for(size_t i=5;i<on;){const uint32_t op=back[i]&0xffffu,len=back[i]>>16;
            if(op==12&&len>=5&&back[i+4]>=79u&&back[i+4]<=81u){back[i+4]=back[i+4]==79u?37u:back[i+4]==80u?40u:43u;break;}i+=len;}
        uint32_t *o3=mc7_nk_apply(back,on,&n2,&s2);
        CHECK(o3&&n2==on&&s2.modes==0&&s2.minmax==1&&!memcmp(o3,o,on*4));
        free(o3);free(back);
        /* not SPIR-V, cut inside an instruction, an instruction of length 0: left alone */
        uint32_t m0=w[0];w[0]=0x03022307u;CHECK(!mc7_nk_apply(w,nw,&n2,&s2));w[0]=m0;
        for(size_t i=5;i<nw;){const uint32_t len=w[i]>>16;
            for(size_t cut=i+1;cut<i+len;cut++)CHECK(!mc7_nk_apply(w,cut,&n2,&s2));
            i+=len;}
        uint32_t h=w[5];w[5]&=0xffffu;CHECK(!mc7_nk_apply(w,nw,&n2,&s2));w[5]=h;
        CHECK(!mc7_nk_apply(w,5,&n2,&s2)&&!mc7_nk_apply(NULL,nw,&n2,&s2));
        /* after P41's DenormPreserve: the extension is there, the capability and mode are added */
        size_t dn_n=0;uint32_t *dn=mc7_dn_inject(w,nw,&dn_n);
        CHECK(dn&&count_ext(dn,dn_n)==1);
        size_t on2=0;uint32_t *o2=mc7_nk_apply(dn,dn_n,&on2,&s2);
        CHECK(o2&&s2.modes==st.entries&&on2==dn_n+2+4*s2.modes);
        CHECK(count_ext(o2,on2)==1&&count_op(o2,on2,17,1,4466)==1&&count_op(o2,on2,17,1,4464)==1);
        CHECK(count_op(o2,on2,16,2,4461)==st.entries&&count_op(o2,on2,16,2,4459)==st.entries);
        CHECK(!write_spv(argv[1],argv[a],NULL,o,on)&&!write_spv(argv[1],argv[a],".dn.spv",o2,on2));
        free(o2);free(dn);
        files++;modes+=st.modes;minmax+=st.minmax;relaxed+=st.relaxed;
        printf("%s: %u entry points, %u modes added, %u min/max/clamp, %u RelaxedPrecision%s\n",
               argv[a],st.entries,st.modes,st.minmax,st.relaxed,st.f16?", Float16":"");
        free(o);free(w);
    }
    printf("files=%u modes=%u minmax=%u relaxed=%u\n",files,modes,minmax,relaxed);
    return 0;
}
