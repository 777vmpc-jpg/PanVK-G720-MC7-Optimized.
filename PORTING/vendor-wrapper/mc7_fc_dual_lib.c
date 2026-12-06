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
    int len=snprintf(dst,cap,"%s/mc7-fc27-dual-v1-%016llx.lib",dir,(unsigned long long)hash);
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
            result=(int)(u32(h+88)-nm);close(old);goto done;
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
        if(e[16]!=4||e[38]!=3||hasdual||m[12]!=0||m[13]!=1||added>=50||count==255)continue;
        uint32_t raw=u32(m+4),stored=u32(m+8);
        uint64_t off=u32(m)|((uint64_t)m[14]<<32)|((uint64_t)m[15]<<40);
        if(raw<20||raw%4||raw>4u*1024u*1024u||!stored)continue;
        uint32_t *words=malloc(raw);if(!words)goto done;
        size_t got=ZSTD_decompress(words,raw,b+bo+off,stored),on=0;
        uint32_t *dual=got==raw?dual_words(words,raw/4,&on):NULL;free(words);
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


/* B10: export only the four shader keys implicated by B09's NaN scan.
 * MSVK v1 layout checked against dmsh_abi_vk.h at host 663e598b3c93.
 * Read only the header, binary-search entries, and selected module bytes;
 * never map or copy the ~922 MB library. No shader modification.
 * File MC7HG02\n, then records: LE u64 key, u32 variant, u32 bytes, SPIR-V. */
static bool hg10_read(int fd,void *p,size_t n,uint64_t off,uint64_t total){
    if(off>total||n>total-off)return false;
    unsigned char *b=p;
    while(n){
        ssize_t z=pread(fd,b,n,(off_t)off);
        if(z<0&&errno==EINTR)continue;
        if(z<=0)return false;
        b+=z;n-=(size_t)z;off+=(size_t)z;
    }
    return true;
}
/* B13: share the previously tested bounded reader. All callers supply
 * fragment keys first, then vertex keys; destination is fixed by caller. */
static int hg_export_keys(const char *src,const uint64_t *keys,unsigned key_count,const char *dst,char *tmp){
    int fd=-1,out=-1,result=-1;unsigned count=0,found=0;bool made=false;
    unsigned char h[128];struct stat st,after;size_t sum=0;
    fd=open(src,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0||fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<128||
       st.st_size>INT64_C(4294967296))goto done;
    uint64_t total=(uint64_t)st.st_size;
    if(!hg10_read(fd,h,sizeof(h),0,total)||memcmp(h,"MSVK",4)||u32(h+4)!=1||
       memcmp(h+24,"67daf7a35f16",12)||memcmp(h+40,"0100F7E00C70E000",16))goto done;
    uint32_t ne=u32(h+72),eo=u32(h+76),nm=u32(h+88),mo=u32(h+92);
    uint64_t bo=u64(h+96),bs=u64(h+104);
    if(!ne||!nm||ne>1000000||nm>2000000||eo<128||
       (uint64_t)eo+64ull*ne>mo||(uint64_t)mo+16ull*nm>bo||
       bo>total||bs>total-bo)goto done;
    out=mkstemp(tmp);if(out<0)goto done;
    made=true;
    if(!writeall(out,"MC7HG02\n",8))goto done;
    for(unsigned k=0;k<key_count;k++){
        uint32_t lo=0,hi=ne;unsigned char e[64];bool hit=false;
        while(lo<hi){
            uint32_t mid=lo+(hi-lo)/2;
            if(!hg10_read(fd,e,sizeof(e),(uint64_t)eo+64ull*mid,total))goto done;
            uint64_t key=u64(e);
            if(key==keys[k]){hit=true;break;}
            if(key<keys[k])lo=mid+1;else hi=mid;
        }
        if(!hit||e[16]!=(k<2?4:0))goto done;
        uint32_t first=u32(e+20),n=e[17];
        if(!n||n>32||first>nm||n>nm-first)goto done;
        for(uint32_t j=0;j<n;j++){
            unsigned char m[16];if(!hg10_read(fd,m,sizeof(m),(uint64_t)mo+16ull*(first+j),total))goto done;
            uint32_t raw=u32(m+4),stored=u32(m+8);
            uint64_t off=u32(m)|((uint64_t)m[14]<<32)|((uint64_t)m[15]<<40);
            if(raw<20||raw%4||raw>4u*1024u*1024u||!stored||stored>8u*1024u*1024u||
               off>bs||stored>bs-off||m[13]>1||sum+raw>32u*1024u*1024u)goto done;
            unsigned char *z=malloc(stored),*w=malloc(raw);
            bool ok=z&&w&&hg10_read(fd,z,stored,bo+off,total);
            if(ok&&m[13]==0){ok=raw==stored;if(ok)memcpy(w,z,raw);}
            else if(ok){size_t nraw=ZSTD_decompress(w,raw,z,stored);ok=!ZSTD_isError(nraw)&&nraw==raw;}
            if(ok)ok=u32(w)==0x07230203u;
            uint64_t key=keys[k];uint32_t fields[2]={m[12],raw};
            if(ok)ok=writeall(out,&key,8)&&writeall(out,fields,8)&&writeall(out,w,raw);
            free(z);free(w);if(!ok)goto done;
            count++;sum+=raw;
        }
        found++;
    }
    if(found!=key_count||!count||fstat(fd,&after)||st.st_size!=after.st_size||
       st.st_mtim.tv_sec!=after.st_mtim.tv_sec||st.st_mtim.tv_nsec!=after.st_mtim.tv_nsec)goto done;
    if(close(out)){out=-1;goto done;}out=-1;
    if(rename(tmp,dst))goto done;
    made=false;result=(int)count;
done:
    if(out>=0)close(out);
    if(made)unlink(tmp);
    if(fd>=0)close(fd);
    return result;
}

int mc7_hg_export_solar(const char *src){
    const uint64_t keys[]={UINT64_C(0x56aa7ed34e604447),UINT64_C(0x5b59a46259f6f575),
        UINT64_C(0x6336e6cfdc398308),UINT64_C(0x942304d841a15467)};
    char tmp[]="/storage/emulated/0/Download/.Hogwarts-solar-XXXXXX";
    return hg_export_keys(src,keys,4,"/storage/emulated/0/Download/Hogwarts-solar-shaders.bin",tmp);
}
int mc7_hg_export_lowres(const char *src){
    const uint64_t keys[]={UINT64_C(0x8653bb0c8ed32404),UINT64_C(0x6acad7c9db255f6d),
        UINT64_C(0x9bf9a3df94b6cc3f)};
    char tmp[]="/storage/emulated/0/Download/.Hogwarts-lowres-XXXXXX";
    return hg_export_keys(src,keys,3,"/storage/emulated/0/Download/Hogwarts-lowres-shaders.bin",tmp);
}
