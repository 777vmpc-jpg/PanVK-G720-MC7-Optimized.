/* Host regression for deferred FIFO; uses mock native calls only. */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdatomic.h>
#include <pthread.h>
#include <assert.h>
#include <stdio.h>
#include <vulkan/vulkan.h>
#define LOGI(...) ((void)printf(__VA_ARGS__), (void)puts(""))
static bool nx_compat_mode(void){return true;}
static bool p1_title(const char *s){(void)s;return true;}
#include "mc7_defer_destroy.h"
static uint64_t expected=1;
static VKAPI_ATTR void VKAPI_CALL destroy_mock(VkDevice d,VkImageView v,const VkAllocationCallbacks *a){
    (void)d;(void)a;assert((uint64_t)(uintptr_t)v==expected++);
}
static VkResult submit_result=VK_SUCCESS;
static VKAPI_ATTR VkResult VKAPI_CALL submit_mock(VkQueue q,uint32_t n,const VkSubmitInfo *s,VkFence f){
    (void)q;(void)n;(void)s;(void)f;return submit_result;
}
int main(void){
    mc7_df_iv_n=destroy_mock;mc7_df_sub_n=submit_mock;mc7_df_hold=16;
    for(uint64_t i=1;i<=600;i++)mc7_df_push(1,VK_NULL_HANDLE,i);
    for(int i=0;i<8;i++)mc7_df_tick();
    for(uint64_t i=601;i<=1024;i++)mc7_df_push(1,VK_NULL_HANDLE,i);
    for(int i=0;i<7;i++)mc7_df_tick();
    assert(expected==1);
    submit_result=VK_ERROR_DEVICE_LOST;
    assert(mc7_df_sub(VK_NULL_HANDLE,0,NULL,VK_NULL_HANDLE)==VK_ERROR_DEVICE_LOST);
    assert(mc7_df_stamp==15&&expected==1);
    submit_result=VK_SUCCESS;
    assert(mc7_df_sub(VK_NULL_HANDLE,0,NULL,VK_NULL_HANDLE)==VK_SUCCESS);
    assert(expected==601&&mc7_df_head==600);
    for(uint64_t i=1025;i<=1700;i++)mc7_df_push(1,VK_NULL_HANDLE,i);
    assert(atomic_load(&mc7_df_compacts)==1);
    for(int i=0;i<8;i++)mc7_df_tick();
    assert(expected==1025);
    for(int i=0;i<8;i++)mc7_df_tick();
    assert(expected==1701&&mc7_df_head==0&&mc7_df_n==0);
    (void)mc7_df_wrap("unused",NULL);
    free(mc7_df_q);puts("Alternative R2 deferred FIFO order and failed submit PASS");return 0;
}
