/* SPDX-License-Identifier: GPL-3.0-or-later
 * Build an experimental FC27 shader-library sidecar from the user's installed
 * MSVK pack. No game bytes in this source or driver package. Original stays
 * read-only. Only the observed ABI/chain/input combination is accepted.
 * Variant semantics: BananaNative PR #644, independent implementation.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <zstd.h>
#include <spirv-tools/libspirv.h>

static uint32_t u32(const unsigned char *p){uint32_t x;memcpy(&x,p,4);return x;}
static uint64_t u64(const unsigned char *p){uint64_t x;memcpy(&x,p,8);return x;}
static void put32(unsigned char *p,uint32_t x){memcpy(p,&x,4);}
static void put64(unsigned char *p,uint64_t x){memcpy(p,&x,8);}
static bool writeall(int fd,const void *data,size_t n){
    const unsigned char *p=data;
    while(n){ssize_t z=write(fd,p,n);if(z<0&&errno==EINTR)continue;if(z<=0)return false;p+=z;n-=(size_t)z;}
    return true;
}
static bool header_ok(const unsigned char *b,size_t n){
    return n>=128&&!memcmp(b,"MSVK",4)&&u32(b+4)==1&&
        !memcmp(b+8,"f36b2a1bcf19",12)&&!memcmp(b+24,"67daf7a35f16",12)&&
        !memcmp(b+40,"0100C49025D3E000",16)&&!memcmp(b+56,"7ecefd61283b",12)&&
        !memcmp(b+116,"288a138fa7d1",12)&&u32(b+72)==7883&&u32(b+76)==128&&
        u32(b+80)==84742&&u32(b+84)==504640&&u32(b+92)==2538448&&
        u32(b+88)>=9153&&u32(b+88)<=9203&&
        u32(b+96)==u32(b+92)+16u*u32(b+88)&&
        u32(b+96)<=n&&u64(b+104)==n-u32(b+96);
}
/* Direct SPIR-V output remap: keep the shader body unchanged, require one
 * Fragment entry point and exactly two unique float vec4 color outputs.
 * Unknown/grouped output decorations and any Index are rejected.
 * An explicit Index 1 decoration follows the changed Location decoration.
 */
static uint32_t *dual_words(const uint32_t *w,size_t n,size_t *on){
    *on=0;
    if(n<5||n>1048576||w[0]!=0x07230203u||!w[3]||w[3]>1048576)return NULL;
    uint32_t bound=w[3],out0=0,out1=0;size_t loc1=0;
    unsigned entries=0;uint32_t *loc=malloc((size_t)bound*4),*ptr=calloc(bound,4),
        *vec=calloc(bound,4),*var=calloc(bound,4);
    unsigned char *flt=calloc(bound,1);
    uint32_t *res=NULL;
    if(!loc||!ptr||!vec||!var||!flt)goto done;
    for(uint32_t k=0;k<bound;k++)loc[k]=UINT32_MAX;
    for(size_t i=5;i<n;){
        unsigned wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)goto done;
        if(op==15){if(wc<4||w[i+1]!=4)goto done;entries++;}
        if(op==71&&wc>=3){
            uint32_t id=w[i+1],d=w[i+2];if(id>=bound)goto done;
            if(d==32||d==31)goto done; /* Index, Component */
            if(d==30){if(wc!=4||loc[id]!=UINT32_MAX)goto done;loc[id]=w[i+3];}
        }
        if((op==73||op==74||op==75))goto done; /* decoration groups */
        if(op==22&&wc==3&&w[i+1]<bound&&w[i+2]==32)flt[w[i+1]]=1;
        if(op==23&&wc==4&&w[i+1]<bound&&w[i+2]<bound&&w[i+3]==4)vec[w[i+1]]=w[i+2];
        if(op==32&&wc==4&&w[i+1]<bound&&w[i+3]<bound&&w[i+2]==3)ptr[w[i+1]]=w[i+3];
        if(op==59&&wc>=4&&w[i+3]==3){if(w[i+1]>=bound||w[i+2]>=bound)goto done;var[w[i+2]]=w[i+1];}
        i+=wc;
    }
    if(entries!=1)goto done;
    for(uint32_t k=1;k<bound;k++)if(var[k]&&loc[k]!=UINT32_MAX){
        if(!ptr[var[k]]||!vec[ptr[var[k]]]||!flt[vec[ptr[var[k]]]])goto done;
        if(loc[k]==0&&!out0)out0=k;
        else if(loc[k]==1&&!out1)out1=k;
        else goto done;
    }
    if(!out0||!out1)goto done;
    for(size_t i=5;i<n;i+=w[i]>>16)
        if((w[i]&65535u)==71&&(w[i]>>16)==4&&w[i+1]==out1&&w[i+2]==30){loc1=i;break;}
    if(!loc1)goto done;
    res=malloc((n+4)*4);if(!res)goto done;
    memcpy(res,w,(loc1+4)*4);res[loc1+3]=0;
    res[loc1+4]=(4u<<16)|71u;res[loc1+5]=out1;res[loc1+6]=32;res[loc1+7]=1;
    memcpy(res+loc1+8,w+loc1+4,(n-loc1-4)*4);
    *on=n+4;
done:
    free(loc);free(ptr);free(vec);free(var);free(flt);return res;
}
/* The native host records actual missing NVN dual-source keys here.
 * Accept only complete hexadecimal keys; a captured list overrides the
 * speculative candidate scan. Never modify the capture or source pack. */
static unsigned requested_keys(const char *dir,uint64_t keys[50]){
    char path[1200],line[256];
    int z=snprintf(path,sizeof(path),"%s/mc7-fc-dual-want.tsv",dir);
    if(z<=0||(size_t)z>=sizeof(path))return 0;
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return 0;
    struct stat st;
    if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size>65536){close(fd);return 0;}
    FILE *fp=fdopen(fd,"r");
    if(!fp){close(fd);return 0;}
    unsigned count=0;
    while(count<50&&fgets(line,sizeof(line),fp)){
        const char *p=line;
        while(*p==' '||*p=='\t')p++;
        uint64_t k=0;unsigned n=0;
        for(;n<16&&p[n];n++){
            unsigned c=(unsigned char)p[n],v;
            if(c>='0'&&c<='9')v=c-'0';
            else if(c>='a'&&c<='f')v=c-'a'+10;
            else if(c>='A'&&c<='F')v=c-'A'+10;
            else break;
            k=(k<<4)|v;
        }
        if(n!=16||!k||(p[16]&&p[16]!='\t'&&p[16]!=' '&&p[16]!='\r'&&p[16]!='\n'))continue;
        bool seen=false;
        for(unsigned i=0;i<count;i++)if(keys[i]==k)seen=true;
        if(!seen)keys[count++]=k;
    }
    fclose(fp);
    return count;
}
struct patch { unsigned char *p;size_t size,pad; };
int mc7_fc_build_dual_library(const char *src,const char *dir,char *dst,size_t cap){
    int fd=-1,out=-1,result=-1;unsigned char *b=MAP_FAILED,*prefix=NULL,*mods=NULL;
    struct patch patches[50]={{0}};unsigned added=0;size_t n=0;
    spv_context ctx=NULL;char tmp[1200]={0};struct stat st,after;
    fd=open(src,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<128||st.st_size>256ll*1024*1024)goto done;
    n=(size_t)st.st_size;b=mmap(NULL,n,PROT_READ,MAP_PRIVATE,fd,0);
    if(b==MAP_FAILED||!header_ok(b,n)||u32(b+88)!=9153)goto done;
    uint64_t hash=14695981039346656037ull;
    for(size_t i=0;i<n;i++){hash^=b[i];hash*=1099511628211ull;}
    uint64_t keys[50];
    unsigned requested=requested_keys(dir,keys);
    for(unsigned i=0;i<requested;i++)
        for(unsigned j=0;j<8;j++){hash^=(keys[i]>>(8*j))&255u;hash*=1099511628211ull;}
    int len=snprintf(dst,cap,"%s/mc7-fc27-dual-v3-%016llx.lib",dir,(unsigned long long)hash);
    if(len<=0||(size_t)len>=cap)goto done;
    uint32_t ne=u32(b+72),eo=u32(b+76),nm=u32(b+88),mo=u32(b+92),bo=u32(b+96);
    size_t blob=n-bo,tail=blob;
    /* A cached sidecar is private, published atomically, and keyed by all
     * source bytes. Check the header and complete file length on reuse. */
    int old=open(dst,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(old>=0){
        unsigned char h[128];struct stat os;
        if(!fstat(old,&os)&&S_ISREG(os.st_mode)&&read(old,h,sizeof(h))==(ssize_t)sizeof(h)&&
           os.st_size>=(off_t)n&&os.st_size<=(off_t)(n+64u*1024u*1024u)&&
           header_ok(h,(size_t)os.st_size)&&u32(h+88)>nm){
            unsigned char *cached=mmap(NULL,(size_t)os.st_size,PROT_READ,MAP_PRIVATE,old,0);
            if(cached!=MAP_FAILED){
                size_t cb=u32(h+96);
                bool same=cb<=(size_t)os.st_size&&blob<=(size_t)os.st_size-cb&&!memcmp(cached+cb,b+bo,blob);
                munmap(cached,(size_t)os.st_size);
                if(same){result=(int)(u32(h+88)-nm);close(old);goto done;}
            }
        }
        close(old);
    }
    prefix=malloc(mo);mods=calloc((size_t)nm+50,16);
    ctx=spvContextCreate(SPV_ENV_VULKAN_1_3);
    if(!prefix||!mods||!ctx)goto done;
    memcpy(prefix,b,mo);
    uint32_t prior=0,next=0;
    for(uint32_t i=0;i<ne;i++){
        const unsigned char *e=b+eo+(size_t)i*64;
        unsigned char *d=prefix+eo+(size_t)i*64;
        uint32_t first=u32(e+20),count=e[17];
        if(!count||first!=prior||first>nm||count>nm-first)goto done;
        const unsigned char *m=b+mo+(size_t)first*16;
        bool hasdual=false;
        for(uint32_t k=0;k<count;k++){
            const unsigned char *q=m+(size_t)k*16;
            uint64_t off=u32(q)|((uint64_t)q[14]<<32)|((uint64_t)q[15]<<40);
            if(off>blob||u32(q+8)>blob-off)goto done;
            if(q[12]==3)hasdual=true;
        }
        put32(d+20,next);
        memcpy(mods+(size_t)next*16,m,(size_t)count*16);
        next+=count;prior+=count;
        if(requested){
            bool wanted=false;
            for(unsigned j=0;j<requested;j++)if(keys[j]==u64(e)){wanted=true;break;}
            if(!wanted)continue;
        }
        if(e[16]!=4||e[38]!=3||hasdual||m[12]!=0||m[13]!=1||added>=50||count==255)continue;
        uint32_t raw=u32(m+4),stored=u32(m+8);
        uint64_t off=u32(m)|((uint64_t)m[14]<<32)|((uint64_t)m[15]<<40);
        if(raw<20||raw%4||raw>4u*1024u*1024u||!stored)continue;
        uint32_t *words=malloc(raw);if(!words)goto done;
        size_t got=ZSTD_decompress(words,raw,b+bo+off,stored),on=0;
        spv_diagnostic base_diag=NULL;
        bool base_valid=got==raw&&spvValidateBinary(ctx,words,raw/4,&base_diag)==SPV_SUCCESS;
        if(base_diag)spvDiagnosticDestroy(base_diag);
        uint32_t *dual=base_valid?dual_words(words,raw/4,&on):NULL;free(words);
        if(!dual)continue;
        spv_diagnostic diag=NULL;
        spv_result_t valid=spvValidateBinary(ctx,dual,on,&diag);
        if(diag)spvDiagnosticDestroy(diag);
        if(valid!=SPV_SUCCESS){free(dual);continue;}
        size_t max=ZSTD_compressBound(on*4);
        unsigned char *z=malloc(max);if(!z){free(dual);goto done;}
        size_t zs=ZSTD_compress(z,max,dual,on*4,3);free(dual);
        if(ZSTD_isError(zs)||zs>UINT32_MAX||tail>UINT32_MAX-16-zs){free(z);goto done;}
        size_t pad=(16-tail%16)%16;tail+=pad;
        unsigned char *q=mods+(size_t)next*16;
        put32(q,(uint32_t)tail);put32(q+4,(uint32_t)(on*4));put32(q+8,(uint32_t)zs);
        q[12]=3;q[13]=1;d[17]=(unsigned char)(count+1);next++;
        patches[added++]=(struct patch){z,zs,pad};tail+=zs;
    }
    if(prior!=nm||!added||next!=nm+added)goto done;
    put32(prefix+88,next);put32(prefix+96,mo+16u*next);put64(prefix+104,tail);
    len=snprintf(tmp,sizeof(tmp),"%s/.mc7-fc-dual-XXXXXX",dir);
    if(len<=0||(size_t)len>=sizeof(tmp)){tmp[0]=0;goto done;}
    out=mkstemp(tmp);if(out<0){tmp[0]=0;goto done;}
    unsigned char zeros[16]={0};
    if(!writeall(out,prefix,mo)||!writeall(out,mods,(size_t)next*16)||!writeall(out,b+bo,blob))goto done;
    for(unsigned i=0;i<added;i++)
        if(!writeall(out,zeros,patches[i].pad)||!writeall(out,patches[i].p,patches[i].size))goto done;
    if(fstat(fd,&after)||after.st_size!=st.st_size||after.st_mtime!=st.st_mtime||fsync(out))goto done;
    if(close(out)){out=-1;goto done;}out=-1;
    if(rename(tmp,dst))goto done;
    tmp[0]=0;result=(int)added;
done:
    if(out>=0)close(out);
    if(tmp[0])unlink(tmp);
    if(ctx)spvContextDestroy(ctx);
    for(unsigned i=0;i<added;i++)free(patches[i].p);
    free(prefix);free(mods);
    if(b!=MAP_FAILED)munmap(b,n);
    if(fd>=0)close(fd);
    return result;
}
