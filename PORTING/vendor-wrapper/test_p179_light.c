/* SPDX-License-Identifier: GPL-3.0-or-later
 * Synthetic pictures for the actual embedded compute SPIR-V. Reuse P103's
 * Vulkan plumbing. No game assets or disk shader cache needed. */
#define main previous_light_main
#include "test_p103_lvp.c"
#undef main
static void frame(uint32_t flags){
    VkCommandBufferAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cp,.commandBufferCount=1};
    VkCommandBuffer cb;CK(vkAllocateCommandBuffers(dev,&ai,&cb));
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CK(vkBeginCommandBuffer(cb,&bi));
    VkMemoryBarrier ready={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT|VK_ACCESS_HOST_WRITE_BIT|VK_ACCESS_SHADER_WRITE_BIT,
        .dstAccessMask=VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_TRANSFER_BIT|VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,1,&ready,0,NULL,0,NULL);
    vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_COMPUTE,light_cs);
    vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,light_pl,0,1,&set,0,NULL);
    vkCmdPushConstants(cb,light_pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&flags);
    vkCmdDispatch(cb,1,1,1);
    VkMemoryBarrier done={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,
        .srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&done,0,NULL,0,NULL);
    CK(vkEndCommandBuffer(cb));
    VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};
    CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));vkFreeCommandBuffers(dev,cp,1,&cb);
    for(int k=0;k<20;k++)assert(isfinite(kept[k]));
    assert(kept[0]>=0.449f&&kept[0]<=1.501f&&kept[6]>=0.299f&&kept[6]<=1.501f);
}
static void stripe(int first,int rows,int flat){
    for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){
        float *t=texel+4*(TW*y+x);
        t[0]=t[1]=t[2]=0.30f;t[3]=1;
        if(y>=first&&y<first+rows){
            t[0]=0.75f;t[1]=0.98f;t[2]=flat?0.30f:0.16f+0.034f*(x%10);
        }
    }
    picture();
}
int main(void){
    setbuf(stdout,NULL);device();
    light_cs=light_pipe(115|P106_LIFT(108),90|(100u<<16),kept_at);
    memset(kept,0,80);stripe(TH-2,2,0);frame(3);
    printf("P179 bottom strip share %.4f, turf %.3f, stand %.3f\n",kept[14],kept[6],kept[0]);
    assert(kept[14]>0.06f&&kept[14]<0.10f&&kept[6]<0.73f&&kept[6]<kept[0]);
    float fresh[20];memcpy(fresh,kept,sizeof fresh);
    /* A graphic hid the camera change. Same six means, no hard cut. */
    kept[1]=1;kept[5]=0.04f;kept[6]=kept[7]=1;kept[14]=0;
    frame(3);
    const float reveal=kept[6];assert(fabsf(reveal-kept[7])<0.002f);
    memcpy(kept,fresh,sizeof fresh);kept[1]=21;kept[6]=kept[7]=1;
    frame(3);
    printf("P179 turf after wipe %.3f, same shot %.3f\n",reveal,kept[6]);
    assert(kept[6]>reveal+0.12f);
    memset(kept,0,80);stripe(TH-2,2,1);frame(3);
    assert(kept[14]<0.04f);
    memset(kept,0,80);stripe(0,2,0);frame(3);
    assert(kept[6]>reveal+0.06f);
    memset(kept,0,80);stripe(TH-2,2,0);frame(8);
    assert(kept[9]==0&&kept[6]>reveal+0.06f);
    stripe(2,TH-2,0);
    for(unsigned i=0;i<10;i++)frame(2);
    frame(4);frame(8);
    assert(kept[9]==0);
    /* 241: wipe returning to live gameplay (flags=2) snaps both turf and >1.0 player/stand boost */
    stripe(0,TH,0);
    kept[0]=1.25f;kept[1]=1;kept[2]=fresh[2];kept[3]=fresh[3];
    kept[5]=0.04f;kept[6]=kept[7]=1.0f;kept[14]=0.0f;
    frame(2);
    printf("P241 wipe->play turf %.3f, stand %.3f\n",kept[6],kept[0]);
    assert(kept[6]<0.90f&&kept[6]<kept[7]+0.002f&&kept[0]<=1.001f);
    /* 241: medium camera cut (CUT < far < SNAP, e.x > 0.12) after a settled shot snaps down on frame 0.
     * z1=(0.10,0.10,0.10) -> z2=(0.25,0.10,0.10) gives far=0.0418 (0.025 < far < 0.06) and e.x=0.388 > 0.12. */
    memset(kept,0,80);
    for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){
        float *t=texel+4*(TW*y+x);
        t[0]=0.10f;t[1]=0.10f;t[2]=0.10f;t[3]=1.0f;
    }
    picture();
    for(unsigned i=0;i<12;i++)frame(2);
    const float prev_a=kept[2],prev_b=kept[3];
    for(int y=0;y<TH;y++)for(int x=0;x<TW;x++){
        float *t=texel+4*(TW*y+x);
        const float v=(x<TW/3)?0.25f:0.10f;
        t[0]=v;t[1]=v;t[2]=v;t[3]=1.0f;
    }
    picture();
    kept[0]=1.40f;kept[1]=24.0f;kept[2]=prev_a;kept[3]=prev_b;kept[4]=1.40f;
    frame(2);
    printf("P241 medCut settled stand 1.400 -> %.3f (now %.3f, age %.1f)\n",kept[0],kept[4],kept[1]);
    assert(kept[1]<2.0f&&fabsf(kept[0]-kept[4])<0.002f&&kept[0]<1.30f);
    const float snapped=kept[0];
    /* Negative control: same medium change when shot is NOT settled (was.y < 2*SETTLE) must NOT snap on frame 0 */
    kept[0]=1.40f;kept[1]=4.0f;kept[2]=prev_a;kept[3]=prev_b;kept[4]=1.40f;
    frame(2);
    printf("P241 medCut unsettled stand 1.400 -> %.3f (snapped %.3f, age %.1f)\n",kept[0],snapped,kept[1]);
    assert(kept[0]>snapped+0.05f);
    puts("P179 narrow turf, wipe, continuous shot, board, play, menu, wipe->play and medCut PASS");
    return 0;
}
