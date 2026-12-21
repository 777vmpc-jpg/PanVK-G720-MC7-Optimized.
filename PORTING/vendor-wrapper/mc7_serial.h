/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.75): every compute dispatch between two full barriers
 * (MC7_SERIAL_DISPATCH=1; 118.40.76: opt-in, the 118.40.75 test showed the
 * blocks were not an ordering problem but atomics, mc7_tbuf_atom.h).
 *
 * The host leaves the barrier after a dispatch pending and orders
 * dispatches only through the game's barriers, narrowed to compute writes ->
 * compute reads ("Dispatch order", vka_gbar.c). The Arm driver runs
 * independent compute jobs side by side; PanVK's queue serializes more.
 * Hogwarts builds its light grid, light lists and fog volumes in chains of
 * dispatches, and what is left wrong on this driver (64-pixel cells on the
 * bank floor, the sky, the fog) lines up with those grids. Here no dispatch
 * can start before every earlier command is done, and nothing after it can
 * start before it is done: the ordering PanVK gives, at a small cost
 * (about 45 dispatches a frame). */
#pragma once
static _Atomic(PFN_vkCmdDispatch) mc7_sd_native_dispatch;
static _Atomic(PFN_vkCmdDispatchIndirect) mc7_sd_native_indirect;
static _Atomic(PFN_vkCmdDispatchBase) mc7_sd_native_base;
static _Atomic(PFN_vkCmdPipelineBarrier) mc7_sd_barrier;
static atomic_uint_fast64_t mc7_sd_count;
static int mc7_sd_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode()){atomic_store(&on,0);return 0;}
    const char *e=getenv("MC7_SERIAL_DISPATCH"),*b=getenv("DM_BUILD_COMMIT");
    if(!e&&!b&&!getenv("DM_TEMP"))return 0;
    v=e&&strcmp(e,"0")!=0;(void)b;
    atomic_store(&on,v);
    LOGI("P41 compute dispatches between full barriers: %s (MC7_SERIAL_DISPATCH=0/1)",v?"on":"off");
    return v;
}
/* From the first command buffer the host begins: the vendor barrier entry. */
static void mc7_sd_init(VkDevice dev){
    if(atomic_load_explicit(&mc7_sd_barrier,memory_order_relaxed)||!mc7_sd_on())return;
    atomic_store(&mc7_sd_barrier,(PFN_vkCmdPipelineBarrier)vendor_device_proc(dev,"vkCmdPipelineBarrier"));
}
static inline bool mc7_sd_full(VkCommandBuffer cb){
    PFN_vkCmdPipelineBarrier b=atomic_load_explicit(&mc7_sd_barrier,memory_order_relaxed);
    if(!b||mc7_sd_on()<=0)return false;
    VkMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
    b(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&mb,0,NULL,0,NULL);
    return true;
}
static void mc7_sd_note(void){
    uint64_t k=atomic_fetch_add_explicit(&mc7_sd_count,1,memory_order_relaxed)+1;
    if(k==1||k==1000||k==100000)LOGI("P41 compute dispatches between full barriers: %llu so far",(unsigned long long)k);
}
static VKAPI_ATTR void VKAPI_CALL mc7_sd_dispatch(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){
    PFN_vkCmdDispatch fn=atomic_load(&mc7_sd_native_dispatch);if(!fn)return;
    bool on=mc7_sd_full(cb);
    if(!grid_dispatch(fn,cb,x,y,z))fn(cb,x,y,z);
    if(on){mc7_sd_full(cb);mc7_sd_note();}
}
static VKAPI_ATTR void VKAPI_CALL mc7_sd_indirect(VkCommandBuffer cb,VkBuffer buf,VkDeviceSize off){
    PFN_vkCmdDispatchIndirect fn=atomic_load(&mc7_sd_native_indirect);if(!fn)return;
    bool on=mc7_sd_full(cb);
    fn(cb,buf,off);
    if(on){mc7_sd_full(cb);mc7_sd_note();}
}
static VKAPI_ATTR void VKAPI_CALL mc7_sd_base(VkCommandBuffer cb,uint32_t bx,uint32_t by,uint32_t bz,uint32_t x,uint32_t y,uint32_t z){
    PFN_vkCmdDispatchBase fn=atomic_load(&mc7_sd_native_base);if(!fn)return;
    bool on=mc7_sd_full(cb);
    fn(cb,bx,by,bz,x,y,z);
    if(on){mc7_sd_full(cb);mc7_sd_note();}
}
