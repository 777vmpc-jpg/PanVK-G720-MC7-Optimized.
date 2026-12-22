/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE 1
#include "mc7_cv14_cache_name.h"
#include <assert.h>
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
int main(void){
    char path[]="/tmp/mc7-cv14-XXXXXX";assert(mkdtemp(path));
    int d=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC);assert(d>=0);
    const char *hl=cv14_astc_cache_name(true,false,false),*legacy=cv14_astc_cache_name(false,false,false);
    const char *fc=cv14_astc_cache_name(false,true,false),*db=cv14_astc_cache_name(false,false,true);
    bool seed=true;assert(strcmp(hl,legacy)&&strcmp(fc,legacy)&&strcmp(db,legacy)&&strcmp(fc,db)&&strcmp(fc,hl)&&strcmp(db,hl));
    assert(cv14_astc_cache_read(d,hl,&seed)<0&&!seed);
    int fd=openat(d,legacy,O_WRONLY|O_CREAT|O_EXCL,0600);assert(fd>=0&&write(fd,"L",1)==1&&!close(fd));
    char v=0;fd=cv14_astc_cache_read(d,hl,&seed);assert(fd>=0&&seed&&read(fd,&v,1)==1&&v=='L'&&!close(fd));
    fd=openat(d,hl,O_WRONLY|O_CREAT|O_EXCL,0600);assert(fd>=0&&write(fd,"H",1)==1&&!close(fd));
    fd=cv14_astc_cache_read(d,hl,&seed);assert(fd>=0&&!seed&&read(fd,&v,1)==1&&v=='H'&&!close(fd));
    fd=cv14_astc_cache_read(d,legacy,&seed);assert(fd>=0&&!seed&&read(fd,&v,1)==1&&v=='L'&&!close(fd));
    assert(!unlinkat(d,hl,0)&&!symlinkat(legacy,d,hl));
    assert(cv14_astc_cache_read(d,hl,&seed)<0&&errno==ELOOP&&!seed);
    assert(!unlinkat(d,hl,0)&&!unlinkat(d,legacy,0)&&!close(d)&&!rmdir(path));
    puts("CV14 per-title namespace and safe legacy seed: PASS");
}
