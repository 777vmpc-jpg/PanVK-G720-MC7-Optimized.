/* SPDX-License-Identifier: GPL-3.0-or-later
 * FC27 diagnostic export. No permissions changes, no game data writes.
 * The host owns the shader library. Only copy the known pack from the log. */
#pragma once
#define MC7_FC_DIR "/storage/emulated/0/Download/MC7-FC27"
#define MC7_FC_TSV MC7_FC_DIR "/mc7-fc-dual-want.tsv"
/* Title recognition is independent of public diagnostics: the private
 * dual-source sidecar must remain active when exports are disabled. */
static bool mc7_fc_title(void){
    const char *s=getenv("DM_TEMP");
    if(!s)return false;
    const char suffix[]="/temp/0100C49025D3E000";
    size_t n=strlen(s),m=sizeof(suffix)-1;
    return n>=m&&s[0]=='/'&&!strcmp(s+n-m,suffix);
}
static bool mc7_fc_export_title(void){
    const char *o=getenv("MC7_FC_EXPORT");
    return o&&!strcmp(o,"1")&&mc7_fc_title();
}
static bool mc7_fc_export_dir(void){
    if(mkdir(MC7_FC_DIR,0755)&&errno!=EEXIST)return false;
    int fd=open(MC7_FC_DIR,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return false;
    close(fd);return true;
}
/* Called before game device creation, not during command replay.
 * Preserve an explicit host/user override and fall back on denied storage. */
static void mc7_fc_export_prepare(void){
    if(!mc7_fc_export_title())return;
    static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;
    static bool done;
    pthread_mutex_lock(&mu);
    if(!done&&mc7_fc_export_dir()){
        int fd=open(MC7_FC_TSV,O_WRONLY|O_APPEND|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0644);
        if(fd>=0){
            close(fd);
            if(!getenv("DM_NVN_DUAL_WANT"))setenv("DM_NVN_DUAL_WANT",MC7_FC_TSV,0);
            done=true;
            LOGI("FC27 export: dual-want capture target=%s (host must support capture)",getenv("DM_NVN_DUAL_WANT")?getenv("DM_NVN_DUAL_WANT"):"unset");
        }
    }
    if(!done)LOGI("FC27 export: public path unavailable; original host behavior retained");
    pthread_mutex_unlock(&mu);
}
/* Copy a stable regular file, bounded size and checked short writes.
 * Publish only after a complete copy; never modify the source. */
static bool mc7_fc_copy(const char *src,const char *dst,size_t limit){
    int in=open(src,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(in<0)return false;
    struct stat st,old,after;
    bool ok=!fstat(in,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&(uint64_t)st.st_size<=limit;
    if(!ok){close(in);return false;}
    if(!lstat(dst,&old)&&S_ISREG(old.st_mode)&&old.st_size==st.st_size&&old.st_mtime==st.st_mtime){
        close(in);return true;
    }
    char tmp[256];
    int n=snprintf(tmp,sizeof(tmp),"%s.%ld.part",dst,(long)getpid());
    if(n<=0||(size_t)n>=sizeof(tmp)){close(in);return false;}
    int out=open(tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0644);
    if(out<0){close(in);return false;}
    unsigned char buf[65536];size_t total=0;
    while(total<(size_t)st.st_size){
        size_t left=(size_t)st.st_size-total;
        ssize_t r=read(in,buf,left<sizeof(buf)?left:sizeof(buf));
        if(r<0&&errno==EINTR)continue;
        if(r<=0){ok=false;break;}
        size_t written=0;
        while(written<(size_t)r){
            ssize_t w=write(out,buf+written,(size_t)r-written);
            if(w<0&&errno==EINTR)continue;
            if(w<=0){ok=false;break;}
            written+=(size_t)w;
        }
        if(!ok)break;
        total+=(size_t)r;
    }
    if(fstat(in,&after)||after.st_size!=st.st_size||after.st_mtime!=st.st_mtime)ok=false;
    if(ok){struct timespec ts[2]={st.st_atim,st.st_mtim};(void)futimens(out,ts);}
    if(close(out))ok=false;
    close(in);
    if(ok&&total==(size_t)st.st_size&&rename(tmp,dst)==0)return true;
    unlink(tmp);return false;
}
static void mc7_fc_export_library(void){
    if(!mc7_fc_export_title())return;
    static atomic_bool attempted;
    if(atomic_exchange(&attempted,true))return;
    if(!mc7_fc_export_dir())return;
    const char *temp=getenv("DM_TEMP");
    const char suffix[]="/temp/0100C49025D3E000";
    size_t prefix=strlen(temp)-(sizeof(suffix)-1);
    if(prefix>1024)return;
    char path[1400];
    int n=snprintf(path,sizeof(path),"%.*s/packs/0100C49025D3E000/shaders/v-67daf7a35f16/dmsh_vk.lib",(int)prefix,temp);
    bool ok=n>0&&(size_t)n<sizeof(path)&&mc7_fc_copy(path,MC7_FC_DIR "/dmsh_vk.lib",256u*1024u*1024u);
    LOGI("FC27 export: known shader pack v-67daf7a35f16 copy=%s",ok?"ok":"unavailable/denied");
    n=snprintf(path,sizeof(path),"%s/mc7-fc-dual-want.tsv",temp);
    if(n>0&&(size_t)n<sizeof(path)&&mc7_fc_copy(path,MC7_FC_DIR "/previous-dual-want.tsv",4u*1024u*1024u))
        LOGI("FC27 export: prior private dual-want snapshot copied");
}
