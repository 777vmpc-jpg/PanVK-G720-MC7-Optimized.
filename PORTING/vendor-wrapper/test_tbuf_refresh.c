/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_tbuf_refresh.h (118.40.84): MC7_TBUF_REFRESH does nothing unless
 * MC7_TBUF_REFRESH_FORCE=1 asks for it, because the replay re-copies the host's
 * recycled scratch over the crowd's rows.
 * usage: test-tbuf-refresh <expected mode 0/1/2> <expected "ignored" log 0/1>
 * run once per environment: the mode is decided once per process. */
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
static int g_logs,g_ignored,g_forced;
static void test_log(const char *fmt,...) __attribute__((format(printf,1,2)));
static void test_log(const char *fmt,...){
    char b[768];
    va_list ap;va_start(ap,fmt);vsnprintf(b,sizeof(b),fmt,ap);va_end(ap);
    g_logs++;
    if(strstr(b,"ignored"))g_ignored++;
    if(strstr(b,"forced"))g_forced++;
    puts(b);
}
#define LOGI(...) test_log(__VA_ARGS__)
#include "mc7_tbuf_refresh.h"
static void dummy_entry(void){}
int main(int argc,char **argv){
    if(argc<3)return 2;
    int want_mode=atoi(argv[1]),want_ignored=atoi(argv[2]);
    int mode=mc7_tr_on();
    if(mode!=want_mode){printf("mode %d, wanted %d\n",mode,want_mode);return 1;}
    if(g_ignored!=want_ignored){printf("ignored log %d, wanted %d\n",g_ignored,want_ignored);return 1;}
    if(want_mode&&g_forced!=1){printf("a forced refresh logs itself once, got %d\n",g_forced);return 1;}
    if(!want_mode&&g_forced){puts("a refresh that is off must not log it is on");return 1;}
    /* every entry point the refresh wraps: left alone while it is off, wrapped while it is on */
    static const char *const names[]={"vkCmdCopyBufferToImage","vkCmdBeginRendering","vkCmdBeginRenderingKHR","vkCmdBeginRenderPass",
        "vkCmdBeginRenderPass2","vkCmdBeginRenderPass2KHR","vkCmdDispatch","vkCmdDispatchIndirect","vkCmdDispatchBase",
        "vkCmdDispatchBaseKHR","vkDestroyImage","vkDestroyBuffer"};
    PFN_vkVoidFunction f=(PFN_vkVoidFunction)dummy_entry;
    for(size_t i=0;i<sizeof(names)/sizeof(names[0]);i++){
        PFN_vkVoidFunction r=mc7_tr_wrap(names[i],f);
        if(want_mode?r==f:r!=f){printf("%s: wrapped=%d with mode %d\n",names[i],r!=f,want_mode);return 1;}
    }
    /* the barrier entry is only remembered, never replaced */
    if(mc7_tr_wrap("vkCmdPipelineBarrier",f)!=f)return 1;
    /* the mode is decided once */
    if(mc7_tr_on()!=want_mode)return 1;
    if(g_logs>2)return 1;
    puts("buffer-texture refresh guard: PASS");
    return 0;
}
