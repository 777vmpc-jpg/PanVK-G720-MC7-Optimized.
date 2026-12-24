/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Read-only telemetry, one sleeping worker for live tracked devices.
 * No Vulkan calls, no clock writes, no root or thermal policy changes. */
#pragma once
#include <android/thermal.h>
#include <dirent.h>
#include <math.h>
#include <ctype.h>
static pthread_mutex_t r115_life=PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t r115_wait=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t r115_cv=PTHREAD_COND_INITIALIZER;
static pthread_t r115_thread;
static unsigned r115_users;
static bool r115_running,r115_stop;
static atomic_int r115_hot=-1;                                           /* the last thermal status (P136) */
static bool r115_text(const char *path,char *buf,size_t cap){
    int fd=open(path,O_RDONLY|O_CLOEXEC);
    if(fd<0)return false;
    ssize_t n;
    do{n=read(fd,buf,cap-1);}while(n<0&&errno==EINTR);
    close(fd);
    if(n<=0)return false;
    buf[n]=0;
    while(n>0&&isspace((unsigned char)buf[n-1]))buf[--n]=0;
    return n>0;
}
static long r115_read(const char *path){
    char b[64],*end;
    if(!r115_text(path,b,sizeof(b)))return LONG_MIN;
    errno=0;
    long v=strtol(b,&end,10);
    return errno||end==b||*end?LONG_MIN:v;
}
static void r115_value(char *dst,size_t n,long v,double divisor){
    if(v==LONG_MIN)snprintf(dst,n,"NA");
    else snprintf(dst,n,"%.2f",(double)v/divisor);
}
struct r115_zone {char name[64],path[160];};
static unsigned r115_discover(struct r115_zone *z,unsigned cap){
    DIR *d=opendir("/sys/class/thermal");
    if(!d)return 0;
    struct dirent *e;unsigned n=0;
    while(n<cap&&(e=readdir(d))){
        unsigned k;char extra;
        if(sscanf(e->d_name,"thermal_zone%u%c",&k,&extra)!=1)continue;
        char p[160],type[64];
        snprintf(p,sizeof(p),"/sys/class/thermal/thermal_zone%u/type",k);
        if(!r115_text(p,type,sizeof(type)))continue;
        if(!strcasestr(type,"cpu")&&!strcasestr(type,"gpu")&&!strcasestr(type,"skin")&&
           !strcasestr(type,"battery")&&!strcasestr(type,"soc")&&!strcasestr(type,"ap_temp"))continue;
        snprintf(z[n].path,sizeof(z[n].path),"/sys/class/thermal/thermal_zone%u/temp",k);
        if(r115_read(z[n].path)==LONG_MIN)continue;
        for(char *c=type;*c;c++)if(!isalnum((unsigned char)*c)&&*c!='_'&&*c!='-')*c='_';
        snprintf(z[n].name,sizeof(z[n].name),"%s",type);
        n++;
    }
    closedir(d);return n;
}
static void r115_clocks(void){
    char cur[3][24],max[3][24],p[160],g[24],gm[24],bat[24];
    const unsigned policy[]={0,4,7};
    for(unsigned i=0;i<3;i++){
        snprintf(p,sizeof(p),"/sys/devices/system/cpu/cpufreq/policy%u/scaling_cur_freq",policy[i]);
        r115_value(cur[i],sizeof(cur[i]),r115_read(p),1000.);
        snprintf(p,sizeof(p),"/sys/devices/system/cpu/cpufreq/policy%u/scaling_max_freq",policy[i]);
        r115_value(max[i],sizeof(max[i]),r115_read(p),1000.);
    }
    long gc=r115_read("/sys/class/devfreq/13000000.mali/cur_freq");
    long gl=r115_read("/sys/class/devfreq/13000000.mali/min_freq");
    long gh=r115_read("/sys/class/devfreq/13000000.mali/max_freq");
    bool suspect=gc!=LONG_MIN&&gl!=LONG_MIN&&gc<gl;
    r115_value(g,sizeof(g),gc,1000000.);
    r115_value(gm,sizeof(gm),gh,1000000.);
    r115_value(bat,sizeof(bat),r115_read("/sys/class/power_supply/battery/temp"),10.);
    LOGI("R118 thermal clocks cpu0_MHz=%s/%s cpu4_MHz=%s/%s cpu7_MHz=%s/%s gpu_devfreq_MHz=%s/%s gpu_below_min=%d battery_C=%s (current/limit; devfreq not measured hardware clock)",
         cur[0],max[0],cur[1],max[1],cur[2],max[2],g,gm,suspect,bat);
    /* Read-only standard power_supply attributes; permissions and units
     * are kernel-defined. NA means unavailable, not zero consumption. */
    char current[24],voltage[24],capacity[24];
    r115_value(current,sizeof(current),r115_read("/sys/class/power_supply/battery/current_now"),1000.);
    r115_value(voltage,sizeof(voltage),r115_read("/sys/class/power_supply/battery/voltage_now"),1000.);
    r115_value(capacity,sizeof(capacity),r115_read("/sys/class/power_supply/battery/capacity"),1.);
    LOGI("P25 battery current_mA_signed=%s voltage_mV=%s capacity_pct=%s (instantaneous, sign vendor-specific)",current,voltage,capacity);
}
static void *r115_monitor(void *arg){
    (void)arg;
    pthread_setname_np(pthread_self(),"mc7-thermal");
    (void)setpriority(PRIO_PROCESS,0,10);
    void *lib=dlopen("libandroid.so",RTLD_NOW|RTLD_LOCAL);
    __typeof__(&AThermal_acquireManager) acquire=lib?dlsym(lib,"AThermal_acquireManager"):NULL;
    __typeof__(&AThermal_releaseManager) release=lib?dlsym(lib,"AThermal_releaseManager"):NULL;
    __typeof__(&AThermal_getCurrentThermalStatus) status=lib?dlsym(lib,"AThermal_getCurrentThermalStatus"):NULL;
    __typeof__(&AThermal_getThermalHeadroom) head=lib?dlsym(lib,"AThermal_getThermalHeadroom"):NULL;
    AThermalManager *mgr=acquire&&release?acquire():NULL;
    struct r115_zone zones[16];
    unsigned nz=r115_discover(zones,16),sample=0;
    int peak=-1;float peak_h=-1.f;
    for(;;){
        pthread_mutex_lock(&r115_wait);
        bool stop=r115_stop;
        pthread_mutex_unlock(&r115_wait);
        if(stop)break;
        int st=mgr&&status?(int)status(mgr):-1;
        atomic_store_explicit(&r115_hot,st,memory_order_relaxed);
        if(st>=0&&st<=6&&st>peak)peak=st;
        /* Host may also poll headroom. Respect API cadence, preserve NaN
         * as unavailable rather than claiming a cool device. */
        float h=-1.f;
        if(mgr&&head&&!(sample%2))h=head(mgr,0);
        bool valid=isfinite(h)&&h>=0.f;
        if(valid&&h>peak_h)peak_h=h;
        char hs[24],ph[24];
        if(valid)snprintf(hs,sizeof(hs),"%.3f",(double)h);else strcpy(hs,"NA");
        if(peak_h>=0.f)snprintf(ph,sizeof(ph),"%.3f",(double)peak_h);else strcpy(ph,"NA");
        LOGI("R118 thermal sample=%u status=%d peak_status=%d headroom=%s peak_headroom=%s readable_zones=%u (-1/NA unavailable; headroom sampled every 30s)",++sample,st,peak,hs,ph,nz);
        r115_clocks();
        for(unsigned i=0;i<nz;i++){
            long v=r115_read(zones[i].path);
            char temp[24];r115_value(temp,sizeof(temp),v,1000.);
            LOGI("R118 thermal zone=%s temp_C=%s",zones[i].name,temp);
        }
        pthread_mutex_lock(&r115_wait);
        struct timespec deadline;
        if(clock_gettime(CLOCK_REALTIME,&deadline)==0){
            deadline.tv_sec+=15;
            while(!r115_stop){
                int rc=pthread_cond_timedwait(&r115_cv,&r115_wait,&deadline);
                if(rc)break;
            }
        }else r115_stop=true;
        stop=r115_stop;
        pthread_mutex_unlock(&r115_wait);
        if(stop)break;
    }
    if(mgr)release(mgr);
    if(lib)dlclose(lib);
    return NULL;
}
static void r115_telemetry_get(void){
    pthread_mutex_lock(&r115_life);
    if(!r115_users++){
        pthread_mutex_lock(&r115_wait);r115_stop=false;pthread_mutex_unlock(&r115_wait);
        int rc=pthread_create(&r115_thread,NULL,r115_monitor,NULL);
        r115_running=rc==0;
        if(rc)LOGI("R118 thermal worker unavailable=%d",rc);
    }
    pthread_mutex_unlock(&r115_life);
}
static void r115_telemetry_put(void){
    pthread_mutex_lock(&r115_life);
    if(r115_users&&!--r115_users&&r115_running){
        pthread_mutex_lock(&r115_wait);r115_stop=true;pthread_cond_signal(&r115_cv);pthread_mutex_unlock(&r115_wait);
        pthread_join(r115_thread,NULL);
        r115_running=false;
    }
    pthread_mutex_unlock(&r115_life);
}
