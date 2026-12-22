/* SPDX-License-Identifier: GPL-3.0-or-later
 * P63 (118.40.115): crash marker around the GPU texture self-test.
 *
 * The self-test (r31_probe_etc) decides whether BC textures become
 * ETC2/EAC. On Android 17 it runs for the first time in 115. A file in the
 * app's own cache directory is written before it and removed after it: if
 * the process dies inside the test, the next start finds the file and
 * keeps the BC decoder instead of trying again. MC7_ETC_PROBE=1 removes
 * the file and runs the test anyway. Without the directory (another
 * package) the test runs as before, unguarded.
 */
#pragma once
#include "mc7_fc157.h"
#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>

#define P63_PROBE_MARK "mc7-texture-probe-running"

static int p63_app_cache_dir(void){
    char path[160];
    uid_t uid=getuid();
    snprintf(path,sizeof(path),"/data/user/%u/%s/cache",(unsigned)(uid/100000u),mc7_fc157_cache_owner());
    int dir=open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    struct stat st;
    if(dir>=0&&(fstat(dir,&st)||st.st_uid!=uid)){close(dir);dir=-1;}
    return dir;
}

/* 1: run the test (marker written, or no directory for it);
 * 0: a previous test never finished, keep the decoder. */
static int p63_probe_begin_at(int dir,bool forced){
    if(dir<0)return 1;
    struct stat st;
    if(!fstatat(dir,P63_PROBE_MARK,&st,AT_SYMLINK_NOFOLLOW)){
        if(!forced)return 0;
        unlinkat(dir,P63_PROBE_MARK,0);
    }
    int fd=openat(dir,P63_PROBE_MARK,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if(fd>=0){
        ssize_t w=write(fd,"115\n",4);
        (void)w;
        close(fd);
    }
    return 1;
}
static void p63_probe_end_at(int dir){
    if(dir>=0)unlinkat(dir,P63_PROBE_MARK,0);
}
