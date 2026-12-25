/* SPDX-License-Identifier: GPL-3.0-or-later
 * P163 (118.40.222). argv: vertex.spv, an empty directory, out-prefix, a shader that must stay as it is, the pixel shaders. Each is drawn as it was and as P163 leaves it, on a software driver,
 * with every render_scale 1.0 as the host writes it: the same pictures. With another scale they must differ (else the pictures would prove nothing). What is kept comes back the same,
 * and a kept file that was cut, changed or belongs to another shader is made again. Modules cut short or with random words in them are never read outside. */
#include <dirent.h>
#include <math.h>
static float scale=1.f;static void fill(float *b){for(int k=0;k<73;k++)b[48+4*k]=scale;}
#define T_FILL(b,turn) (fill(b),(void)(turn))
#define main p140_main
#include "test_p140.c"
#undef main
#include "mc7_p163_lean.h"
uint32_t *vka_spv_img_retype(const uint32_t *,size_t,uint32_t,uint64_t,uint64_t,size_t *,char *,size_t);
uint32_t *vka_spv_img_retype(const uint32_t *w,size_t n,uint32_t a,uint64_t b,uint64_t c,size_t *o,char *e,size_t m){(void)w,(void)n,(void)a,(void)b,(void)c,(void)o,(void)e,(void)m;abort();}
static void hurt163(const uint32_t *w,size_t n){
    size_t on;unsigned r;for(size_t k=0;k<n;k+=k<400?1:7){uint32_t *s=malloc(k?k*4:4);memcpy(s,w,k*4);free(p163_plain(s,k,&on,&r));free(s);}
    uint32_t *s=malloc(n*4);srand(1);
    for(int t=0;t<4000;t++){memcpy(s,w,n*4);for(int j=0;j<3;j++)s[3+(size_t)rand()%(n-3)]=t&1?(uint32_t)rand():w[5+(size_t)rand()%(n-5)];free(p163_plain(s,n,&on,&r));}
    memcpy(s,w,n*4);for(size_t i=5;i<n;i+=s[i]>>16)if((s[i]&65535u)==15)s[i+1]=5;
    assert(!p163_plain(s,n,&on,&r)&&!r&&!on&&!p163_plain(NULL,9,&on,&r)&&!p163_plain(w,4,&on,&r));free(s);
}
static int near(const uint8_t *a,const uint8_t *b,size_t n){const float *x=(const float *)a,*y=(const float *)b;for(size_t i=0;i<n/4;i++)if(memcmp(x+i,y+i,4)&&!(fabsf(x[i]-y[i])<=1e-6f*fabsf(x[i])))return 0;return 1;}
int main(int c,char **v){
    assert(c>5&&p163_native(NULL)&&p163_native("")&&p163_native("1")&&p163_native("1.0")&&!p163_native("0.75")&&!p163_native("2")&&!p163_native("1x")&&!p163_native("nada"));
    /* 224: never the three of the exposure (mc7_fc169_half.h knows them by their exact words, of these lengths), always the materials */
    assert(!p163_wanted(1039)&&!p163_wanted(1294)&&!p163_wanted(2034)&&!p163_wanted(P163_LEAST-1)&&p163_wanted(P163_LEAST)&&p163_wanted(11191));
    setup();size_t n,on,m;unsigned r;int from;uint32_t *w=load(v[1],&n);const VkShaderModule vs=module(w,n);assert(!p163_plain(w,n,&on,&r));free(w);
    const int dir=open(v[2],O_RDONLY|O_DIRECTORY);assert(dir>=0);w=load(v[4],&n);assert(!p163_lean(dir,w,n,&on,&r,&from)&&!r);free(w);
    const size_t all=PIX*OUTS+SB;uint8_t *a=malloc(all),*b=malloc(all);
    for(int i=5;i<c;i++){
        w=load(v[i],&n);uint32_t *was=malloc(n*4);memcpy(was,w,n*4);uint32_t *o=p163_lean(dir,w,n,&on,&r,&from);assert(o&&!from&&r>3&&!memcmp(w,was,n*4));
        uint32_t *k=p163_lean(dir,w,n,&m,&r,&from);assert(k&&from==1&&m==on&&!memcmp(k,o,on*4));free(k);
        char nm[600];snprintf(nm,sizeof nm,"%s/%016llx",v[2],(unsigned long long)p163_hash(w,n,1));struct stat st;assert(!stat(nm,&st));
        for(int t=0;t<4;t++){                                   /* what is kept, hurt: a word of its shader, of its header, cut, another's */
            if(t==2)assert(!truncate(nm,st.st_size-4));
            else{const int f=open(nm,O_RDWR);uint32_t x;const off_t at=t==0?st.st_size/2/4*4:t==1?0:16;assert(f>=0&&pread(f,&x,4,at)==4);x^=64;assert(pwrite(f,&x,4,at)==4);close(f);}
            k=p163_lean(dir,w,n,&m,&r,&from);assert(k&&!from&&m==on&&!memcmp(k,o,on*4));free(k);k=p163_lean(dir,w,n,&m,&r,&from);assert(k&&from==1);free(k);}
        k=p163_lean(-1,w,n,&m,&r,&from);assert(k&&!from&&m==on&&!memcmp(k,o,on*4));free(k);
        assert(p163_keep(dir,w,n,NULL,0)&&!p163_lean(dir,w,n,&m,&r,&from)&&from==1&&!unlink(nm));       /* one that must stay is remembered too */
        snprintf(nm,sizeof nm,"%s%d.spv",v[3],i-5);FILE *f=fopen(nm,"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);
        const VkPipeline p0=pipeline(vs,module(w,n)),p1=pipeline(vs,module(o,on));int shows=0;
        for(uint32_t t=0;t<6;t++){scale=1.f;draw(p0,t,0,a);draw(p1,t,0,b);assert(near(a,b,all));scale=t&1?-2.f:.5f;draw(p0,t,0,a);draw(p1,t,0,b);shows+=!near(a,b,PIX);}
        assert(shows==6);hurt163(w,n);printf("P163 %s: %zu words made %zu, %u reads of the scale gone, the same pictures\n",v[i],n,on,r);free(o);free(w);free(was);
    }
    DIR *d=opendir(v[2]);assert(d);for(struct dirent *e;(e=readdir(d));)assert(strncmp(e->d_name,"part",4));closedir(d);        /* nothing half written stays */
    free(a);free(b);puts("P163 PASS");return 0;
}
