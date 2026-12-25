/* SPDX-License-Identifier: GPL-3.0-or-later
 * P144 (118.40.210): the game's shader library, whichever version of the host made it.
 *
 * P91 and P95 (and with them all of FC 27's light) read <files>/packs/<title>/shaders/v-<version>/dmsh_vk.lib. Until 209 the version was written here, cbe3ef255d8a:
 * the one of every host from 0.2.0 to 0.2.3. The next change of the host's translator gives another, and the light would be gone again. So the folder is looked for the
 * way the host does it (vka_shader.c): of the libraries that can be read as this one is (same game; the known version, or the same ABI field: what the host itself goes
 * by), the one of the version the host names in its own library, else the newest. Only when there is more than one is the host's library looked into.
 *
 * What is changed in it is still decided shader by shader, from the shader's own words. MC7_FC_DUAL_ALL=0 leaves the host's own library in use. */
#ifndef MC7_P144_PACK_H
#define MC7_P144_PACK_H
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <elf.h>
#include <link.h>
#include "mc7_p91_shlib.h"

struct p144_host { char name[24]; bool found; };
static int p144_host_cb(struct dl_phdr_info *info,size_t size,void *arg){
    (void)size;struct p144_host *q=arg;
    const char *b=info->dlpi_name?strrchr(info->dlpi_name,'/'):NULL;b=b?b+1:info->dlpi_name?info->dlpi_name:"";
    if(strncmp(b,"libnxhost",9))return 0;
    for(unsigned i=0;i<info->dlpi_phnum&&!q->found;i++){
        const ElfW(Phdr) *ph=&info->dlpi_phdr[i];                       /* its constants: read only, no code */
        if(ph->p_type!=PT_LOAD||(ph->p_flags&(PF_W|PF_X))||!(ph->p_flags&PF_R)||!ph->p_filesz)continue;
        q->found=memmem((const void *)(uintptr_t)(info->dlpi_addr+ph->p_vaddr),ph->p_filesz,q->name,strlen(q->name)+1)!=NULL;   /* (with its end) */
    }
    return q->found;
}
static bool p144_host_has(const char *version){
    struct p144_host q={.found=false};if(strlen(version)>=sizeof q.name)return false;
    strcpy(q.name,version);dl_iterate_phdr(p144_host_cb,&q);return q.found;
}
static bool (*p144_names)(const char *)=p144_host_has;                  /* a test puts its own here */
/* Its header alone: a library of this game that can be read here. */
static bool p144_fits(const char *path,const char *game,struct stat *st){
    p91_header h;bool ok=false;const int fd=open(path,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);if(fd<0)return false;
    ok=!fstat(fd,st)&&S_ISREG(st->st_mode)&&st->st_size>=(off_t)sizeof h&&pread(fd,&h,sizeof h,0)==(ssize_t)sizeof h&&h.magic==0x4b56534du&&h.version==1&&p91_known(&h)&&!memcmp(h.game,game,16);
    close(fd);return ok;
}
/* The library under dir (…/shaders) into out, its version into v; how many there were to choose from, 0 = none. */
static int p144_pack(const char *dir,const char *game,char *out,size_t cap,char v[24]){
    int n=0;bool named=false;struct stat best={0};DIR *d=opendir(dir);if(!d)return 0;
    char first[24]="",path[4096];
    for(int pass=0;pass<2;pass++){                                      /* the first counts; the second, with more than one, asks the host which is its own */
        rewinddir(d);
        for(struct dirent *e;(e=readdir(d));){
            struct stat st;
            if(strncmp(e->d_name,"v-",2)||strlen(e->d_name+2)<4||strlen(e->d_name+2)>=sizeof first)continue;
            const int k=snprintf(path,sizeof path,"%s/%s/dmsh_vk.lib",dir,e->d_name);
            if(k<0||(size_t)k>=sizeof path||(size_t)k>=cap||!p144_fits(path,game,&st))continue;
            if(!pass){n++;}else{
                const bool own=p144_names(e->d_name+2);
                if(named&&!own)continue;
                if(named==own&&(st.st_mtim.tv_sec<best.st_mtim.tv_sec||(st.st_mtim.tv_sec==best.st_mtim.tv_sec&&st.st_mtim.tv_nsec<=best.st_mtim.tv_nsec)))continue;
                named=own;
            }
            best=st;memcpy(out,path,(size_t)k+1);strcpy(v,e->d_name+2);
        }
        if(n<2)break;
        if(!pass)memset(&best,0,sizeof best);
    }
    closedir(d);return n;
}
#endif
