/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>

#define CV14_ASTC_CACHE "mc7-astc-pipelines-v1.bin"
#define CV14_ASTC_HOGWARTS_CACHE "mc7-astc-hogwarts-v1.bin"
#define CV14_ASTC_FC_CACHE "mc7-astc-fc-v1.bin"
#define CV14_ASTC_DB_CACHE "mc7-astc-db-v1.bin"

/* Device pipeline-cache UUID validates binary compatibility, not compiler
 * specialization. Hogwarts and the other titles create the runtime device
 * with different robustness/rendering state. Preserve its warm blob when
 * another title starts. Never change the qualification or converter path. */
static inline const char *cv14_astc_cache_name(bool hogwarts,bool fc,bool db){
    if(hogwarts)return CV14_ASTC_HOGWARTS_CACHE;
    if(fc)return CV14_ASTC_FC_CACHE;
    if(db)return CV14_ASTC_DB_CACHE;
    return CV14_ASTC_CACHE;
}

static inline int cv14_astc_cache_read(int dir,const char *name,bool *seeded){
    *seeded=false;
    const int flags=O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK;
    int fd=openat(dir,name,flags);
    /* Never silently substitute the shared cache for an existing title file
     * that is unreadable or redirected. The caller still validates the blob. */
    if(fd<0&&errno==ENOENT&&strcmp(name,CV14_ASTC_CACHE)){
        fd=openat(dir,CV14_ASTC_CACHE,flags);
        *seeded=fd>=0;
    }
    return fd;
}
