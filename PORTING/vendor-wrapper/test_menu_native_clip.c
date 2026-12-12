#include <assert.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static void log_stub(const char *fmt,...){(void)fmt;}
#define LOGI log_stub
#include "mc7_p1_host.h"
#include "mc7_menu_fill.h"

static VkViewport last_vp;
static VkRect2D last_rect;
static void fake_vp(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkViewport *v){
    (void)cb;(void)first;assert(n==1);last_vp=*v;
}
static void fake_sc(VkCommandBuffer cb,uint32_t first,uint32_t n,const VkRect2D *s){
    (void)cb;(void)first;assert(n==1);last_rect=*s;
}
int main(void){
    setenv("DM_BUILD_COMMIT","24f42e1b109d",1);
    setenv("DM_TEMP","/test/0100C49025D3E000",1);
    setenv("DM_VK_PICTURE_ASPECT","20:9",1);
    atomic_store(&p52_native_vp,fake_vp);atomic_store(&p52_native_sc,fake_sc);
    VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)1,other=(VkCommandBuffer)(uintptr_t)2;
    VkViewport wide={0,720,1600,-720,0,1};
    VkRect2D center={{160,0},{1280,720}}, panel={{160,100},{1280,300}};
    p52_set_viewport(cb,0,1,&wide);
    assert(last_vp.width==1600&&last_vp.height==-720&&last_vp.x==0);
    p52_set_scissor(other,0,1,&center);
    assert(last_rect.offset.x==160&&last_rect.extent.width==1280);
    p52_set_scissor(cb,0,1,&panel);
    assert(last_rect.offset.x==160&&last_rect.offset.y==100);
    p52_set_scissor(cb,0,1,&center);
    assert(last_rect.offset.x==0&&last_rect.extent.width==1600&&last_rect.extent.height==720);
    VkViewport normal={0,720,1280,-720,0,1};
    p52_set_viewport(cb,0,1,&normal);
    p52_set_scissor(cb,0,1,&center);
    assert(last_rect.offset.x==160&&last_rect.extent.width==1280);
    assert(!p52_native_clip(&center,1280,720));
    center.offset.x=180;
    assert(!p52_native_clip(&center,1600,720));
    puts("FC27 native menu clip: PASS");
}
