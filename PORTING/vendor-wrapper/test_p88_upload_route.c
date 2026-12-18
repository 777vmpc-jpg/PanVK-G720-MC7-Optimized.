/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p88_upload_route.h (118.40.142): an upload into an image the driver knows is not 16384 texels wide reaches the next call
 * without the crowd mirror's lock (held here by another thread, as a crowd search does for 20-150 ms); a 16384-wide image, or one the
 * driver's list does not know, still goes through the mirror. usage: test-p88-upload-route <expected state 0/1> (MC7_P88=0: 0) */
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
static int g_p88_logs;
static void test_log(const char *fmt,...) __attribute__((format(printf,1,2)));
static void test_log(const char *fmt,...){
    char b[768];
    va_list ap;va_start(ap,fmt);vsnprintf(b,sizeof(b),fmt,ap);va_end(ap);
    if(strstr(b,"P88 uploads"))g_p88_logs++;
    puts(b);
}
#define LOGI(...) test_log(__VA_ARGS__)
#include "mc7_p1_host.h"
static PFN_vkVoidFunction r56_cached_proc(VkDevice dev,const char *lit){(void)dev;(void)lit;return NULL;}
static bool nx_compat_mode(void){return true;}
#include "mc7_tbuf_mirror.h"
/* the BC layer's image list, as mc7_bc_upload.h keeps it (the fields P88 reads) */
struct bc_image { VkDevice dev; VkImage image; VkFormat format; VkExtent3D extent; VkImageCreateFlags flags; struct bc_image *next; };
#define BC_IMAGE_BUCKETS 64
static pthread_mutex_t r47_image_mu=PTHREAD_MUTEX_INITIALIZER;
static struct bc_image *bc_images[BC_IMAGE_BUCKETS];
static unsigned bc_image_bucket(VkImage img){return (unsigned)(((uintptr_t)img>>8)%BC_IMAGE_BUCKETS);}
#include "mc7_p88_upload_route.h"
#define CHECK(c) do{if(!(c)){printf("%s:%d: %s\n",__FILE__,__LINE__,#c);return 1;}}while(0)
static int n_up;
static VkImage last_img;
static void f_up(VkCommandBuffer cb,VkBuffer b,VkImage im,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){(void)cb;(void)b;(void)l;(void)n;(void)r;n_up++;last_img=im;}
static void f_other(VkCommandBuffer cb){(void)cb;}
static void add_image(struct bc_image *i,uintptr_t h,uint32_t w,uint32_t hgt){
    *i=(struct bc_image){.image=(VkImage)h,.format=VK_FORMAT_UNDEFINED,.extent={w,hgt,1}};
    unsigned k=bc_image_bucket(i->image);i->next=bc_images[k];bc_images[k]=i;
}
static atomic_int held;
static void *hold_mirror_lock(void *arg){
    (void)arg;
    pthread_mutex_lock(&mc7_tm_mu);
    atomic_store(&held,1);
    while(atomic_load(&held)==1)usleep(1000);
    pthread_mutex_unlock(&mc7_tm_mu);
    return NULL;
}
static void on_alarm(int s){(void)s;static const char m[]="P88: an upload waited for the crowd mirror's lock\n";if(write(1,m,sizeof(m)-1)){}_exit(1);}
int main(int argc,char **argv){
    if(argc<2)return 2;
    const int want_on=atoi(argv[1]);
    setenv("MC7_TBUF_MIRROR","1",1);
    CHECK(mc7_tm_on()==1);
    PFN_vkVoidFunction up=mc7_tm_wrap("vkCmdCopyBufferToImage",(PFN_vkVoidFunction)f_up);
    CHECK(up==(PFN_vkVoidFunction)mc7_tm_up);
    CHECK(mc7_tm_n_up==(PFN_vkCmdCopyBufferToImage)f_up);
    PFN_vkVoidFunction w=p88_wrap("vkCmdCopyBufferToImage",up);
    CHECK(g_p88_logs==1);
    if(!want_on){
        CHECK(w==up);
        puts("118.40.142 P88 off (MC7_P88=0): every upload through the mirror: PASS");
        return 0;
    }
    CHECK(w==(PFN_vkVoidFunction)p88_up);
    /* only the mirror's own hook, only for vkCmdCopyBufferToImage */
    CHECK(p88_wrap("vkCmdCopyBufferToImage",(PFN_vkVoidFunction)f_up)==(PFN_vkVoidFunction)f_up);
    CHECK(p88_wrap("vkCmdCopyBufferToImage2",up)==up);
    CHECK(p88_wrap("vkCmdDraw",(PFN_vkVoidFunction)f_other)==(PFN_vkVoidFunction)f_other);
    CHECK(p88_wrap("vkCmdCopyBufferToImage",NULL)==NULL);
    CHECK(g_p88_logs==1);
    static struct bc_image tex512,tex8,row16k;
    add_image(&tex512,0x10100,512,512);
    add_image(&tex8,0x10200,8,8);
    add_image(&row16k,0x10300,MC7_TM_ROW,64);
    const VkBufferImageCopy rg={0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{512,512,1}};
    PFN_vkCmdCopyBufferToImage call=(PFN_vkCmdCopyBufferToImage)w;
    /* the mirror's lock held by another thread (a crowd search): uploads into known small textures do not wait */
    pthread_t t;
    CHECK(pthread_create(&t,NULL,hold_mirror_lock,NULL)==0);
    while(!atomic_load(&held))usleep(1000);
    signal(SIGALRM,on_alarm);alarm(5);
    call(NULL,(VkBuffer)(uintptr_t)0x900,tex512.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&rg);
    CHECK(n_up==1&&last_img==tex512.image);
    call(NULL,(VkBuffer)(uintptr_t)0x900,tex8.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&rg);
    CHECK(n_up==2&&last_img==tex8.image);
    alarm(0);
    CHECK(atomic_load(&p88_direct)==2&&atomic_load(&p88_through)==0);
    atomic_store(&held,2);
    CHECK(pthread_join(t,NULL)==0);
    /* a 16384-wide image and an image the list does not know: through the mirror (it reaches the next call there) */
    call(NULL,(VkBuffer)(uintptr_t)0x900,row16k.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&rg);
    CHECK(n_up==3&&last_img==row16k.image);
    call(NULL,(VkBuffer)(uintptr_t)0x900,(VkImage)(uintptr_t)0x10400,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&rg);
    CHECK(n_up==4&&last_img==(VkImage)(uintptr_t)0x10400);
    call(NULL,(VkBuffer)(uintptr_t)0x900,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,0,NULL);
    CHECK(n_up==5);
    CHECK(atomic_load(&p88_direct)==2&&atomic_load(&p88_through)==3);
    /* an image destroyed (out of the list) whose handle comes back 16384 wide: through the mirror again */
    bc_images[bc_image_bucket(tex512.image)]=tex512.next;
    add_image(&tex512,0x10100,MC7_TM_ROW,32);
    call(NULL,(VkBuffer)(uintptr_t)0x900,tex512.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,1,&rg);
    CHECK(n_up==6&&atomic_load(&p88_through)==4);
    puts("118.40.142 P88 uploads into small textures do not wait for the crowd mirror: PASS");
    return 0;
}
