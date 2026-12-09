/* SPDX-License-Identifier: GPL-3.0-or-later
 * P46 (118.40.84): one log line group with the switches the process runs
 * with. Needs LOGI(fmt,...) and <stdatomic.h> from the includer. */
#pragma once
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
/* 118.40.84: the switches this process runs with, once the defaults are in:
 * what the launcher's Extra environment and the bridge's own defaults left.
 * A setting of an earlier test stays in the launcher until it is removed and
 * the driver log did not show it (a v6 log with a leftover
 * MC7_TBUF_REFRESH=2 looked like a clean run). Names and short values only:
 * a value holding a path, or longer than 48 characters, is left out. */
extern char **environ;
static int mc7_env_cmp(const void *a,const void *b){
    return strcmp(*(const char *const *)a,*(const char *const *)b);
}
static void mc7_env_snapshot_log(void){
    static atomic_int printed;
    if(atomic_exchange(&printed,1))return;
    const char *v[320];
    size_t nv=0;
    for(char **e=environ;e&&*e&&nv<sizeof(v)/sizeof(v[0]);e++){
        const char *s=*e;
        if(strncmp(s,"MC7_",4)&&strncmp(s,"DM_VK_",6)&&strncmp(s,"DM_RES_",7)&&
           strncmp(s,"DM_MEM_",7)&&strncmp(s,"DM_DIRTY",8)&&strncmp(s,"DM_FPS",6)&&
           strncmp(s,"DM_LSFG",7)&&strncmp(s,"PN_",3))continue;
        const char *eq=strchr(s,'=');
        if(!eq||strchr(eq+1,'/')||strlen(eq+1)>48)continue;
        v[nv++]=s;
    }
    qsort(v,nv,sizeof(v[0]),mc7_env_cmp);
    char line[600];
    size_t n=0;
    unsigned part=1;
    line[0]=0;
    for(size_t i=0;i<nv;i++){
        size_t l=strlen(v[i]);
        if(l>=sizeof(line)-1)continue;
        if(n&&n+1+l>=sizeof(line)-1){
            LOGI("P46 environment %u: %s",part++,line);
            n=0;
            line[0]=0;
        }
        n+=(size_t)snprintf(line+n,sizeof(line)-n,"%s%s",n?" ":"",v[i]);
    }
    if(n)LOGI("P46 environment %u: %s",part,line);
    else LOGI("P46 environment: no MC7_ or DM_VK_ switch set");
}
