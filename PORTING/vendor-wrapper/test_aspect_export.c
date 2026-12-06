#define _GNU_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#define LOGI(...) ((void)printf(__VA_ARGS__), (void)puts(""))
#define LOGE(...) LOGI(__VA_ARGS__)
#include "mc7_aspect_export.h"
int main(void){
    char root[]="/tmp/mc7-export-XXXXXX";assert(mkdtemp(root));
    int dir=open(root,O_RDONLY|O_DIRECTORY);assert(dir>=0);
    int src=openat(dir,"source",O_CREAT|O_EXCL|O_RDWR,0600);assert(src>=0);
    unsigned char data[4096];for(unsigned i=0;i<sizeof data;i++)data[i]=(unsigned char)(i*17u);
    for(int i=0;i<160;i++)assert(write(src,data,sizeof data)==sizeof data);
    assert(p50_copy(src,dir,"copy",1024u*1024u));
    assert(!p50_copy(src,dir,"copy",1024u*1024u));
    assert(!p50_copy(src,dir,"small",1024u));
    int copy=openat(dir,"copy",O_RDONLY);assert(copy>=0);
    unsigned char got[4096];for(int i=0;i<160;i++){assert(read(copy,got,sizeof got)==sizeof got);assert(!memcmp(got,data,sizeof got));}
    assert(read(copy,got,sizeof got)==0);assert(lseek(src,0,SEEK_CUR)==160*(off_t)sizeof data);
    close(copy);close(src);unlinkat(dir,"copy",0);unlinkat(dir,"source",0);close(dir);assert(!rmdir(root));
    (void)p50_export;puts("P50 copy integrity, no overwrite and size bounds PASS");
}
