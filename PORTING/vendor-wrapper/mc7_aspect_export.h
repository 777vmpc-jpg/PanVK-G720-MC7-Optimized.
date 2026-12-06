/* P50: user-requested local export of exact-build game module files.
 * No network, no root, no writes to original files. */
#pragma once
static bool p50_copy(int src,int dir,const char *name,uint64_t limit){
    struct stat st;
    if(fstat(src,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||(uint64_t)st.st_size>limit){errno=EINVAL;return false;}
    int dst=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0644);
    if(dst<0)return false;
    unsigned char *buf=malloc(256*1024);bool ok=buf!=NULL;
    uint64_t pos=0;
    while(ok&&pos<(uint64_t)st.st_size){
        size_t want=(uint64_t)st.st_size-pos<256*1024?(size_t)((uint64_t)st.st_size-pos):256*1024;
        ssize_t n=pread(src,buf,want,(off_t)pos);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){ok=false;break;}
        size_t done=0;
        while(done<(size_t)n){ssize_t w=write(dst,buf+done,(size_t)n-done);if(w<0&&errno==EINTR)continue;if(w<=0){ok=false;break;}done+=(size_t)w;}
        pos+=done;
    }
    free(buf);
    if(ok&&fsync(dst))ok=false;
    if(close(dst))ok=false;
    if(!ok){unlinkat(dir,name,0);return false;}
    LOGI("P50 export file=%s bytes=%llu",name,(unsigned long long)pos);
    return true;
}
static bool p50_export(const char *id,const char *build,const char *source,int mainfd){
    const char *opt=getenv("MC7_ASPECT_EXPORT");if(opt&&!strcmp(opt,"0"))return false;
    const char *root="/storage/emulated/0/Download/MC7-Aspect";
    if(mkdir(root,0755)&&errno!=EEXIST){LOGE("P50 export mkdir failed errno=%d",errno);return false;}
    int rootfd=open(root,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(rootfd<0){LOGE("P50 export root denied errno=%d",errno);return false;}
    char sub[96];snprintf(sub,sizeof sub,"%s-%s-%ld-%lld",id,build,(long)getpid(),(long long)time(NULL));
    if(mkdirat(rootfd,sub,0755)){LOGE("P50 export directory failed errno=%d",errno);close(rootfd);return false;}
    int out=openat(rootfd,sub,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    int in=open(source,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    bool mainok=false,fixok=false,packok=false;
    if(in>=0&&out>=0){
        int fix=openat(in,"main.fixups.tsv",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
        int pack=openat(in,"pack.tsv",O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
        if(fix>=0){fixok=p50_copy(fix,out,"main.fixups.tsv",16u<<20);close(fix);}
        if(pack>=0){packok=p50_copy(pack,out,"pack.tsv",16u<<20);close(pack);}
        if(fixok)mainok=p50_copy(mainfd,out,"main.patched.bin",512u<<20);
    }
    if(in>=0)close(in);
    if(out>=0)close(out);
    close(rootfd);
    LOGI("P50 export %s path=%s/%s main=%u fixups=%u pack=%u",mainok&&fixok&&packok?"COMPLETE":"PARTIAL",root,sub,(unsigned)mainok,(unsigned)fixok,(unsigned)packok);
    return mainok&&fixok&&packok;
}
