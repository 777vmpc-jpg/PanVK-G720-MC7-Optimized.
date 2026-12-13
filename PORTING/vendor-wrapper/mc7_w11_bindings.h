/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Read-only diagnostic for the exact Peanuts 0.2.1 MSVK ABI.
 * No changes to pack bytes, descriptors, shader code or feature reports. */
#pragma once
static uint16_t w11_u16(const unsigned char *p){return (uint16_t)(p[0]|((uint16_t)p[1]<<8));}
static uint32_t w11_u32(const unsigned char *p){return (uint32_t)w11_u16(p)|((uint32_t)w11_u16(p+2)<<16);}
static uint64_t w11_u64(const unsigned char *p){return (uint64_t)w11_u32(p)|((uint64_t)w11_u32(p+4)<<32);}
static bool w11_read(int fd,uint64_t total,uint64_t off,void *dst,size_t n){
    if(off>total||n>total-off||off>INT64_MAX)return false;
    return pread(fd,dst,n,(off_t)off)==(ssize_t)n;
}
/* Store the exact compressed/raw library record before host rewrites.
 * Only the three histogram keys; hard limits on module size and count. */
static void mc7_w12_original(int fd,uint64_t total,const unsigned char *h,
        const unsigned char *e,uint64_t key){
    uint64_t mc=w11_u32(h+88),mo=w11_u32(h+92),blob=w11_u64(h+96),bs=w11_u64(h+104);
    uint64_t first=w11_u32(e+20),n=e[17];
    if(mo>total||mc>(total-mo)/16||blob>total||bs>total-blob||
       first>mc||n>mc-first||n>8)return;
    static size_t budget=16u<<20;
    for(uint64_t i=0;i<n;i++){
        unsigned char m[16];
        if(!w11_read(fd,total,mo+(first+i)*16,m,sizeof(m)))break;
        uint64_t off=w11_u32(m)|((uint64_t)w11_u16(m+14)<<32);
        uint32_t size=w11_u32(m+4),stored=w11_u32(m+8);
        if(!stored||!size||size>(8u<<20)||stored>(8u<<20)||stored>budget||
           off>bs||stored>bs-off)continue;
        unsigned char *data=malloc(stored);if(!data)continue;
        if(!w11_read(fd,total,blob+off,data,stored)){free(data);continue;}
        const char *dir=mc7_w14_witcher(getenv("DM_BUILD_COMMIT"))?"/storage/emulated/0/Download/MC7/W14":"/storage/emulated/0/Download/MC7";
        (void)mkdir("/storage/emulated/0/Download/MC7",0775);
        (void)mkdir(dir,0775);
        char path[256];
        snprintf(path,sizeof(path),"%s/hist_original_%016llx_v%u_c%u_n%u_%llu.bin",
            dir,(unsigned long long)key,(unsigned)m[12],(unsigned)m[13],size,(unsigned long long)i);
        int out=open(path,O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC|O_NOFOLLOW,0664);
        if(out>=0){
            size_t pos=0;
            while(pos<stored){
                ssize_t wr=write(out,data+pos,stored-pos);
                if(wr<0&&errno==EINTR)continue;
                if(wr<=0)break;
                pos+=(size_t)wr;
            }
            close(out);
            if(pos!=stored)(void)unlink(path);
            else{
                budget-=stored;
                LOGI("W12 original histogram %016llx variant=%u codec=%u size=%u stored=%u",
                    (unsigned long long)key,(unsigned)m[12],(unsigned)m[13],size,stored);
            }
        }else LOGI("W12 original histogram output unavailable: errno=%d",errno);
        free(data);
    }
}
static void mc7_w11_bindings(void){
    static atomic_bool done;
    if(!mc7_w10_witcher(getenv("DM_BUILD_COMMIT"))||atomic_exchange(&done,true))return;
    char path[4096];
    const char *explicit_lib=getenv("DM_VK_SHLIB");
    if(explicit_lib&&*explicit_lib){
        if(snprintf(path,sizeof(path),"%s",explicit_lib)>=(int)sizeof(path))return;
    }else{
        const char *profile=getenv("DM_PROFILE_PATH"),suffix[]="/kit/profile.bin";
        if(!profile)return;
        size_t n=strlen(profile),z=sizeof(suffix)-1;
        if(n<=z||strcmp(profile+n-z,suffix)||n-z>=sizeof(path))return;
        if(snprintf(path,sizeof(path),"%.*s/shaders/v-cbe3ef255d8a/dmsh_vk.lib",(int)(n-z),profile)>=(int)sizeof(path))return;
    }
    int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0){LOGI("W11 reflection unavailable: open errno=%d",errno);return;}
    struct stat st;
    unsigned char h[128],e[64],b[24];
    if(fstat(fd,&st)||st.st_size<128||!w11_read(fd,(uint64_t)st.st_size,0,h,sizeof(h))||
       w11_u32(h)!=0x4b56534d||w11_u32(h+4)!=1||
       memcmp(h+24,"cbe3ef255d8a",12)||memcmp(h+40,"01003D100E9C6000",16)||
       memcmp(h+116,"288a138fa7d1",12)){
        LOGI("W11 reflection skipped: unverified library header or ABI");close(fd);return;
    }
    uint64_t total=(uint64_t)st.st_size,ec=w11_u32(h+72),eo=w11_u32(h+76),bc=w11_u32(h+80),bo=w11_u32(h+84);
    if(eo>total||bo>total||ec>(total-eo)/64||bc>(total-bo)/24){
        LOGI("W11 reflection skipped: table bounds");close(fd);return;
    }
    const uint64_t keys[]={UINT64_C(0x7e064573d2f24090),UINT64_C(0x095c5da84264dd65),
        UINT64_C(0x3ef5601ed7a5dc03),UINT64_C(0xc03b77306aeca1c0),UINT64_C(0xf71bce7ec8fe07b7)};
    LOGI("W11 reflection chain=%.16s abi=%.12s subgroup=%u align=%u entries=%llu binds=%llu",
        (const char *)h+24,(const char *)h+116,(unsigned)w11_u16(h+112),(unsigned)w11_u16(h+114),
        (unsigned long long)ec,(unsigned long long)bc);
    for(size_t k=0;k<sizeof(keys)/sizeof(keys[0]);k++){
        uint64_t lo=0,hi=ec;bool found=false;
        while(lo<hi){
            uint64_t mid=lo+(hi-lo)/2;
            if(!w11_read(fd,total,eo+mid*64,e,sizeof(e)))break;
            uint64_t key=w11_u64(e);
            if(key==keys[k]){found=true;break;}
            if(key<keys[k])lo=mid+1;else hi=mid;
        }
        if(!found){LOGI("W11 shader %016llx not found",(unsigned long long)keys[k]);continue;}
        if((k>=2||mc7_w14_witcher(getenv("DM_BUILD_COMMIT")))&&mc7_w12_witcher(getenv("DM_BUILD_COMMIT")))mc7_w12_original(fd,total,h,e,keys[k]);
        uint64_t first=w11_u32(e+24),num=w11_u16(e+28);
        if(first>bc||num>bc-first||num>4096){LOGI("W11 shader binding range invalid");continue;}
        LOGI("W11 shader %016llx stage=%u local=%u,%u,%u bindings=%llu",
            (unsigned long long)keys[k],(unsigned)e[16],(unsigned)w11_u16(e+32),
            (unsigned)w11_u16(e+34),(unsigned)w11_u16(e+36),(unsigned long long)num);
        for(uint64_t i=0;i<num;i++){
            if(!w11_read(fd,total,bo+(first+i)*24,b,sizeof(b)))break;
            LOGI("W11 binding %016llx set=%u binding=%u kind=%u desc=%u flags=%02x count=%u reg=%d off=%u skind=%u dim=%02x sreg=%d soff=%u step=%u bytes=%u",
                (unsigned long long)keys[k],(unsigned)b[4],(unsigned)w11_u16(b+2),(unsigned)b[0],(unsigned)b[1],
                (unsigned)b[5],(unsigned)w11_u16(b+6),(int)(int16_t)w11_u16(b+8),(unsigned)w11_u16(b+10),
                (unsigned)b[12],(unsigned)b[13],(int)(int16_t)w11_u16(b+14),(unsigned)w11_u16(b+16),
                (unsigned)w11_u16(b+18),(unsigned)w11_u32(b+20));
        }
    }
    close(fd);
}
