/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P121's trials and what each decides, P136 on a kernel made here and on this one, P137 on a list made here and on this process. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char last_line[2048];static unsigned lines;
#define P121_LOG(...) (snprintf(last_line,sizeof last_line,__VA_ARGS__),lines++)
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%s:%d: %s\n  last line: %s\n",__FILE__,__LINE__,#x,last_line);exit(1);}}while(0)
#include "mc7_p121_gpu_clock.h"
#include "mc7_p136_floor.h"
#include "mc7_p137_ram.h"
static void say(const char *s){snprintf(last_line,sizeof last_line,"%s",s);lines++;}

/* ---- a kernel ---- */
static uint32_t k_min[4];static bool k_old,k_no;static unsigned k_puts;
static long k_get(int tid,struct p136_attr *a){memset(a,0,sizeof *a);if(k_old){a->size=48;return 0;}a->size=sizeof *a;a->umin=k_min[tid>2?3:tid];a->umax=1024;return 0;}
static long k_put(int tid,struct p136_attr *a){if(k_no){errno=EPERM;return -1;}CHECK(a->size==sizeof *a&&a->flags==0x38);k_min[tid>2?3:tid]=a->umin;k_puts++;return 0;}
static void fresh(void){memset(k_min,0,sizeof k_min);k_old=k_no=false;k_puts=0;memset(p136.tid,0,sizeof p136.tid);memset(p136.raised,0,sizeof p136.raised);p136.want=p136.hot=p136.asked=p136.can=false;p136.err=0;}

/* One trial: the pictures' distance and the GPU's time each way, on a load that doubles half way. The records come in late, some of them after the trial. */
static uint64_t T=1000000000ull;static unsigned sets[2];
static void set_count(bool on){sets[on]++;p136_set(on);}
static void trial(int which,uint32_t us0,uint32_t us1,uint64_t gpu0,uint64_t gpu1){
    const unsigned was=lines;p121.end=T;p121_ab_start(which);CHECK(atomic_load(&p121_ab.run)&&!p121_ab.said);
    for(int k=0;k<P121_TRIALS;k++)if(k!=which)p121_ab_start(k);               /* one at a time */
    CHECK(atomic_load(&p121_ab.cur)==which);
    for(uint32_t i=0;atomic_load(&p121_ab.run);i++){
        const bool with=p121_way(which);const uint32_t m=i<P121_AB_FRAMES/2?1:2;
        for(int k=0;k<P121_TRIALS;k++)if(k!=which)CHECK(p121_way(k)==atomic_load(&p121_t[k].with));
        const uint8_t w=p121_way_of(atomic_load(&p121_ab.frame));CHECK(!w||with==(w==2));
        if(which==P121_FLOOR&&p121_t[which].set)CHECK(k_min[1]==(with?P136_FLOOR:100u));
        const uint64_t d=(with?gpu1:gpu0)*m;
        p121.rec[p121.nrec++]=(struct p121_rec){.t0=T,.t1=T+d,.passes=1,.way=(uint8_t)(w?w+2*which:0)};T+=d+1000000;
        p121.said=T;p121_work(UINT64_MAX,T);p121_frame_at(p121_ab.last+(with?us1:us0)*m);
    }
    CHECK(lines==was);
    p121.rec[p121.nrec++]=(struct p121_rec){.t0=T,.t1=T+900000000,.passes=1,.way=(uint8_t)(1+2*((which+1)%P121_TRIALS))};T+=900000001;     /* another trial's, read late */
    p121.said=T;p121_work(UINT64_MAX,T);T+=2900000000ull;p121.said=T;p121_work(UINT64_MAX,T);CHECK(!p121_ab.said);
    p121_ab_start((which+1)%P121_TRIALS);CHECK(!atomic_load(&p121_ab.run));
    T+=200000000;p121.said=T;p121_work(UINT64_MAX,T);CHECK(p121_ab.said&&strstr(last_line,"P121 measured"));
    const double a=(double)p121_ab.ns[0]/1e6/atomic_load(&p121_ab.n[0]),b=(double)p121_ab.ns[1]/1e6/atomic_load(&p121_ab.n[1]);
    CHECK(a>gpu0*1.48e-6&&a<gpu0*1.52e-6&&b>gpu1*1.48e-6&&b<gpu1*1.52e-6);
    p121_ab_start(which);CHECK(!atomic_load(&p121_ab.run));                    /* once */
}
static void again(void){for(int k=0;k<P121_TRIALS;k++){p121_t[k].begun=false;p121_t[k].set=NULL;atomic_store(&p121_t[k].with,k==P121_ROWS);}}

int main(void){
    p113_say=say;
    CHECK(p121_way(P121_ROWS)&&!p121_way(P121_FLOOR)&&!p121_way(P121_EARLY));
    p121_ab_start(P121_ROWS);CHECK(p121_ab.said);                              /* no clock, no trial */
    atomic_store(&p121_ready,true);p121.end=p121.span0=0;
    trial(P121_ROWS,30000,30000,20000000,19000000);CHECK(p121_way(P121_ROWS)&&strstr(last_line,"stays on"));
    trial(P121_EARLY,25000,24000,20000000,20000000);CHECK(p121_way(P121_EARLY));      /* 4 % */
    /* the floor, with what the system's hints had there */
    fresh();p136_get=k_get;p136_put=k_put;k_min[1]=100;
    CHECK(p136_tick(1,2,0)&&strstr(last_line,"can be asked for"));CHECK(k_min[1]==100&&k_min[2]==0&&k_min[3]==0);
    p121_t[P121_FLOOR].set=set_count;trial(P121_FLOOR,25000,23000,20000000,20000000);
    CHECK(p121_way(P121_FLOOR)&&k_min[1]==P136_FLOOR&&k_min[2]==P136_FLOOR&&sets[0]>60&&sets[1]>60);
    p136_tick(1,2,2);CHECK(k_min[1]==100&&!k_min[2]);                          /* hot: given back */
    p136_tick(1,2,3);p136_tick(1,2,1);CHECK(k_min[1]==P136_FLOOR&&k_min[2]==P136_FLOOR);
    k_min[1]=300;p136_tick(1,2,0);CHECK(k_min[1]==P136_FLOOR);p136_set(false);CHECK(k_min[1]==300&&!k_min[2]);      /* a newer hint is what comes back */
    p136_set(true);k_min[2]=900;p136_tick(1,2,0);CHECK(k_min[2]==900);p136_set(false);CHECK(k_min[2]==900);          /* a higher one is left */
    p136_set(true);p136_tick(1,0,0);p136_tick(1,2,0);CHECK(k_min[2]==900&&k_min[1]==P136_FLOOR);
    /* not better: off again */
    again();fresh();k_min[1]=100;CHECK(p136_tick(1,2,0));p121_t[P121_FLOOR].set=p136_set;
    trial(P121_FLOOR,25000,24900,20000000,15000000);CHECK(!p121_way(P121_FLOOR)&&k_min[1]==100&&!k_min[2]&&strstr(last_line,"off from now on"));
    trial(P121_ROWS,30000,20000,20000000,20500000);CHECK(!p121_way(P121_ROWS));
    trial(P121_EARLY,25000,26000,20000000,10000000);CHECK(!p121_way(P121_EARLY));
    /* kernels that do not take it: nothing is asked of the threads */
    fresh();k_old=true;CHECK(!p136_tick(1,2,0)&&strstr(last_line,"no such value"));p136_set(true);CHECK(!k_puts);
    fresh();k_no=true;CHECK(!p136_tick(1,2,0)&&strstr(last_line,"refused"));k_no=false;p136_set(true);CHECK(!k_puts);
    fresh();setenv("MC7_SCHED_FLOOR","0",1);CHECK(!p136_tick(1,2,0)&&!k_min[1]);
    fresh();setenv("MC7_SCHED_FLOOR","1",1);CHECK(p136_tick(1,2,0)&&k_min[1]==P136_FLOOR&&k_min[2]==P136_FLOOR);unsetenv("MC7_SCHED_FLOOR");
    /* the kernel this runs on, whatever it says */
    fresh();p136_get=p136_sys_get;p136_put=p136_sys_set;const int me=(int)syscall(SYS_gettid);const bool real=p136_tick(me,0,0);printf("this kernel: %s\n",last_line);
    if(real){struct p136_attr a;const uint32_t was=(p136_get(me,&a),a.umin);p136_set(true);CHECK(!p136_get(me,&a)&&a.umin==P136_FLOOR&&!a.policy&&!a.nice);p136_set(false);CHECK(!p136_get(me,&a)&&a.umin==was);}
    /* P137 */
    static const char list[]="70000000-70100000 rw-p 00000000 00:00 0                                  [anon:scudo:primary12]\nSize: 1024 kB\nRss: 1024 kB\nPss:                2048 kB\nPss_Dirty:  9 kB\nSwapPss: 1024 kB\n"
        "70200000-70300000 rw-s 00001000 00:05 77                         /dev/mali0\nPss:   10240 kB\nSwapPss:     0 kB\n"
        "70400000-70500000 rw-p 00000000 00:00 0                                  [anon:scudo:primary7]\nPss:   3072 kB\nSwapPss:     0 kB\n"
        "70600000-70700000 r-xp 00000000 fe:01 12                         /data/app/x y/lib/arm64/libnxhost.so\nPss:   1024 kB\nVmFlags: rd ex\n"
        "70800000-70900000 rw-p 00000000 00:00 0 \nPss:   512 kB\nSwapPss:  4096 kB\n";
    char out[960];FILE *f=fmemopen((void *)list,sizeof list-1,"r");CHECK(f&&p137_read(f,out,sizeof out));fclose(f);puts(out);
    CHECK(strstr(out,": 16 MB in memory, 5 MB in swap, 5 mappings")&&strstr(out,": mali# 10+0 (1), [anon:scudo:primary#] 5+1 (2), (no name) 0+4 (1), libnxhost.so 1+0 (1)"));
    f=fmemopen((void *)"nothing\n",8,"r");CHECK(!p137_read(f,out,sizeof out));fclose(f);
    {char *big=malloc(400*120);size_t o=0;for(unsigned i=0;i<400;i++)o+=(size_t)sprintf(big+o,"%x000-%x000 rw-p 00000000 00:00 0   /m/%c%c%c\nPss: 1024 kB\n",i+1,i+2,'a'+i%26,'a'+i/26,'q');
     f=fmemopen(big,o,"r");CHECK(p137_read(f,out,sizeof out)&&strstr(out,": 400 MB in memory")&&strstr(out,"others 209+0 (209)")&&strlen(out)<960);fclose(f);free(big);}
    lines=0;for(int i=0;i<11;i++){p137_tick(false);p137_tick(true);}CHECK(!lines);p137_tick(true);CHECK(lines==1&&strstr(last_line,"P137 memory of the process"));p137_tick(true);CHECK(lines==1);puts(last_line);
    puts("P121 trials, P136, P137: ok");return 0;
}
