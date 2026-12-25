/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p144_pack.h (118.40.210): the library of the host's version, else the newest that can be read, and none of another game, ABI or form; its rewritten copy
 * is made again when the source is another one. */
#define _GNU_SOURCE
#include <assert.h>
#include "mc7_p95_dual_all.h"
#include "mc7_p144_pack.h"
static const char *own="";static unsigned asked;
static bool names(const char *v){asked++;return !strcmp(v,own);}
static char root[]="/tmp/p144-test-XXXXXX";
static void lib(const char *v,const char *vk,const char *chain,const char *abi,const char *game,uint32_t magic,time_t when){
    char p[256];snprintf(p,sizeof p,"%s/%s",root,v);assert(!mkdir(p,0700)||errno==EEXIST);strcat(p,"/dmsh_vk.lib");
    p91_header h={.magic=magic,.version=1,.eo=128,.bo=128,.mo=128,.off=128};
    memcpy(h.vk_chain,vk,strlen(vk));memcpy(h.chain,chain,strlen(chain));memcpy(h.abi,abi,strlen(abi));memcpy(h.game,game,16);
    const int fd=open(p,O_CREAT|O_TRUNC|O_WRONLY,0600);assert(fd>=0&&p91_fullwrite(fd,&h,sizeof h));close(fd);
    const struct timespec t[2]={{.tv_sec=when},{.tv_sec=when}};assert(!utimensat(AT_FDCWD,p,t,0));
}
static void gone(const char *v){char p[256];snprintf(p,sizeof p,"%s/%s/dmsh_vk.lib",root,v);unlink(p);*strrchr(p,'/')=0;rmdir(p);}
#define FC "0100C49025D3E000"
#define OLD "cbe3ef255d8a"
#define ABI "288a138fa7d1"
#define M 0x4b56534du
int main(void){
    char out[512],v[24];assert(mkdtemp(root));p144_names=names;
#define GO (memset(out,0,sizeof out),memset(v,0,sizeof v),asked=0,p144_pack(root,FC,out,sizeof out,v))
    assert(!GO&&!p144_pack("/nowhere",FC,out,sizeof out,v));
    /* today's: with and without the ABI in it; nobody is asked */
    lib("v-" OLD,OLD,"077302b21a05","",FC,M,1000);assert(GO==1&&!strcmp(v,OLD)&&strstr(out,"/v-" OLD "/dmsh_vk.lib")&&!asked);
    /* a later version beside it: the host's own, whichever is newer; not named: the newest */
    lib("v-0a1b2c3d4e5f","0a1b2c3d4e5f","111111111111",ABI,FC,M,2000);
    own="0a1b2c3d4e5f";assert(GO==2&&!strcmp(v,own));own=OLD;assert(GO==2&&!strcmp(v,OLD));own="ffffffffffff";assert(GO==2&&!strcmp(v,"0a1b2c3d4e5f"));
    lib("v-" OLD,OLD,"077302b21a05",ABI,FC,M,3000);assert(GO==2&&!strcmp(v,OLD));own="0a1b2c3d4e5f";assert(GO==2&&!strcmp(v,own));
    lib("v-777777777777","777777777777","111111111111",ABI,FC,M,9000);assert(GO==3&&!strcmp(v,own));own="";assert(GO==3&&!strcmp(v,"777777777777"));gone("v-777777777777");
    /* only a later one */
    gone("v-" OLD);assert(GO==1&&!strcmp(v,"0a1b2c3d4e5f")&&!asked);
    /* not to be read here: another ABI, none given with another version, another game, not a library, too short, a link, other names */
    gone("v-0a1b2c3d4e5f");
    lib("v-1","1","111111111111",ABI,FC,M,1);lib("x-0a1b2c3d4e5f","0a1b2c3d4e5f","1",ABI,FC,M,1);
    lib("v-aaaaaaaaaaaa","aaaaaaaaaaaa","1","999999999999",FC,M,1);lib("v-bbbbbbbbbbbb","bbbbbbbbbbbb","1","",FC,M,1);lib("v-cccccccccccc","cccccccccccc","1",ABI,"010035F022078000",M,1);
    lib("v-dddddddddddd","dddddddddddd","1",ABI,FC,1,1);lib("v-eeeeeeeeeeee","eeeeeeeeeeee","1",ABI,FC,M,1);
    {char p[256],q[300];snprintf(p,sizeof p,"%s/v-eeeeeeeeeeee/dmsh_vk.lib",root);assert(!truncate(p,100));snprintf(q,sizeof q,"%s/v-ffffffffffff",root);assert(!mkdir(q,0700));strcat(q,"/dmsh_vk.lib");snprintf(p,sizeof p,"%s/x-0a1b2c3d4e5f/dmsh_vk.lib",root);assert(!symlink(p,q));}
    assert(!GO);
    lib("v-123456789abc","123456789abc","222222222222",ABI,FC,M,5);assert(GO==1&&!strcmp(v,"123456789abc"));
    assert(!p144_pack(root,FC,out,20,v));
    /* the form is still checked whole before anything is made of it */
    {const p91_header *h;char p[256];snprintf(p,sizeof p,"%s/v-123456789abc/dmsh_vk.lib",root);FILE *f=fopen(p,"rb");uint8_t b[128];assert(f&&fread(b,1,128,f)==128);fclose(f);
        assert(p91_valid_as(b,128,&h,false));b[127]^=1;assert(!p91_valid_as(b,128,&h,false));b[127]^=1;b[0]^=1;assert(!p91_valid_as(b,128,&h,false));}
    /* the host's library names a version: found among what is loaded (there is no libnxhost here) */
    assert(!p144_host_has(OLD)&&!p144_host_has("a name that is longer than any"));
    char cmd[300];snprintf(cmd,sizeof cmd,"rm -r %s",root);assert(!system(cmd));
    (void)p95_rewrite;(void)p96_visit;(void)p91_rewrite;puts("P144 PASS: the shader library is found by version, ABI and age");return 0;
}
