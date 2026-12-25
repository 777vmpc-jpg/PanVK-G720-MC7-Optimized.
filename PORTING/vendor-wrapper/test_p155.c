/* SPDX-License-Identifier: GPL-3.0-or-later
 * P155 (118.40.216). argv: out-prefix, how many modules must change, those, then those that must stay as they are. Each changed one is run beside the original on made-up
 * inputs (test_p155_run.h): what it hands on must be the same to the bit, and it may read nothing the original does not read then. Modules spoilt on purpose must be
 * caught by that, and modules cut short or with random words in them are never read outside. */
#include <assert.h>
#include "mc7_p155_one_if.h"
#include "test_p155_run.h"
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
static void hurt(const uint32_t *w,size_t n){
    size_t on;unsigned a,b;
    for(size_t k=0;k<n;k+=k<400?1:13){uint32_t *s=malloc(k?k*4:4);memcpy(s,w,k*4);free(p155_one_if(s,k,&on,&a,&b));free(s);}
    uint32_t *s=malloc(n*4);srand(1);
    for(int t=0;t<3000;t++){memcpy(s,w,n*4);for(int j=0;j<1+t%3;j++)s[3+(size_t)rand()%(n-3)]=t&1?(uint32_t)rand()%w[3]:w[5+(size_t)rand()%(n-5)];free(p155_one_if(s,n,&on,&a,&b));}
    free(s);assert(!p155_one_if(NULL,9,&on,&a,&b)&&!on&&!a&&!b&&!p155_one_if(w,4,&on,&a,&b));
}
static unsigned spoil(const uint32_t *w,size_t n,uint32_t *o,size_t on){                      /* the two ways of each if swapped, or one read moved: how many go unseen */
    unsigned seen=0,all=0;size_t fn=0;struct rsum s={0};
    for(size_t i=5;i<on;i+=o[i]>>16){if((o[i]&65535u)==54)fn=i;
        if((o[i]&65535u)==250){all++;uint32_t t=o[i+2];o[i+2]=o[i+3];o[i+3]=t;seen+=rsame(w,n,o,on,200,&s)!=NULL;o[i+3]=o[i+2];o[i+2]=t;}
        if(fn&&(o[i]&65535u)==129){all++;o[i]+=2;seen+=rsame(w,n,o,on,200,&s)!=NULL;o[i]-=2;}}  /* a sum made a difference */
    assert(all>8);return all-seen;
}
int main(int c,char **v){
    assert(c>3);const int must=atoi(v[2]);
    for(int i=3;i<c;i++){
        size_t n,on;unsigned a,b;uint32_t *w=load(v[i],&n),*was=malloc(n*4);memcpy(was,w,n*4);uint32_t *o=p155_one_if(w,n,&on,&a,&b);assert(!memcmp(w,was,n*4));
        if(i-3>=must){assert(!o&&!on&&!a&&!b);printf("P155 %s stays\n",v[i]);hurt(w,n);free(w);free(was);continue;}
        assert(o&&a>=P155_FEW&&b&&b*2<=a&&on<n);
        struct rsum s={0};const char *bad=rsame(w,n,o,on,6000,&s);if(bad){printf("P155 %s: %s\n",v[i],bad);return 1;}
        printf("P155 %s: %u ifs made %u, %zu words %zu; %llu runs alike, reads a run %.2f -> %.2f\n",v[i],a,b,n,on,s.runs,(double)s.before/s.runs,(double)s.after/s.runs);
        assert(s.runs>5000&&s.after<=s.before);char nm[512];snprintf(nm,sizeof nm,"%s%d.spv",v[1],i-3);FILE *f=fopen(nm,"wb");assert(f&&fwrite(o,4,on,f)==on);fclose(f);
        const unsigned unseen=spoil(w,n,o,on);printf("P155 spoilt modules not noticed: %u\n",unseen);assert(!unseen);
        assert(!p155_one_if(o,on,&on,&a,&b));                                             /* a second time there is nothing to do */
        hurt(w,n);free(o);free(w);free(was);
    }
    puts("P155 PASS");return 0;
}
