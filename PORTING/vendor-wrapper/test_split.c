#include <vulkan/vulkan_core.h>
#include <stdio.h>
#include <assert.h>
#include "mc7_p1_host.h"
#define LOGI(...) printf(__VA_ARGS__)
static bool nx_compat_mode(void){return true;}
#include "mc7_split.h"
static int calls;
static VKAPI_ATTR VkResult VKAPI_CALL fake(VkQueue q,const VkPresentInfoKHR *p){
    assert(!q&&!p);calls++;return VK_TIMEOUT;
}
static unsigned recorded;
static VKAPI_ATTR void VKAPI_CALL draw(VkCommandBuffer c,uint32_t n,uint32_t instances,uint32_t first,uint32_t base){
    assert(!c&&n==6&&instances==1&&!first&&!base);recorded++;
}
int main(void){
    PFN_vkVoidFunction f=(PFN_vkVoidFunction)fake;
    setenv("DM_TEMP","/t/0100F2C0115B6000",1);
    assert(sd_route("vkQueuePresentKHR",f,true)==f);
    const char *titles[]={"/t/0100C49025D3E000","/t/01003D100E9C6000","/t/010035F022078000"};
    for(int i=0;i<3;i++){
        setenv("DM_TEMP",titles[i],1);
        assert(!sd_route("vkQueuePresentKHR",NULL,true));
        PFN_vkVoidFunction g=sd_route("vkQueuePresentKHR",f,i!=1);
        assert(g!=f&&((PFN_vkQueuePresentKHR)g)(NULL,NULL)==VK_TIMEOUT);
    }
    assert(calls==3&&sd_QueuePresentKHR.timeout==3);
    sd_count(&sd_gap,70000,1,VK_ERROR_DEVICE_LOST);
    assert(sd_gap.slow&&sd_gap.errors&&sd_gap.peak>=70000);
#if MC7_SPLIT == 1
    assert(sd_route("vkAllocateMemory",f,true)==f);
    assert(sd_route("vkQueueSubmit",f,true)!=f);
#else
    assert(sd_route("vkQueueSubmit",f,true)==f);
    assert(sd_route("vkAllocateMemory",f,true)!=f);
#endif
    PFN_vkCmdDraw cmd=(PFN_vkCmdDraw)sd_route("vkCmdDraw",(PFN_vkVoidFunction)draw,true);
    for(unsigned i=0;i<128000;i++)cmd(NULL,6,1,0,0);
    assert(recorded==128000);
#if MC7_SPLIT == 1
    assert(sd_CmdDraw.n==1000&&sd_CmdDraw.units==6000);
#else
    assert(cmd==draw);
#endif
    return 0;
}
