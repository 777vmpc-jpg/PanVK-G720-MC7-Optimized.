/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p132_aniso.h (118.40.203): only the count is changed, and only downwards. */
#define _GNU_SOURCE
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
#define LOGI(...) ((void)(printf(__VA_ARGS__),putchar('\n')))
#include "mc7_p132_aniso.h"
#define CHECK(c) do{if(!(c)){printf("FAIL %s:%d: %s\n",__FILE__,__LINE__,#c);exit(1);}}while(0)
static VkSamplerCreateInfo got;
static VKAPI_ATTR VkResult VKAPI_CALL f_samp(VkDevice d,const VkSamplerCreateInfo *c,const VkAllocationCallbacks *a,VkSampler *o){(void)d;(void)a;(void)o;got=*c;return VK_SUCCESS;}
int main(void){
    unsetenv("MC7_ANISO");
    VkSamplerCreateInfo s={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.anisotropyEnable=VK_TRUE,.maxAnisotropy=16,.mipLodBias=-.5f};
    CHECK(p132_limit(NULL)==4&&p132_limit("0")==0&&p132_limit("1")==2&&p132_limit("8")==8&&p132_limit("99")==16&&p132_limit("x")==4);
    CHECK(p132_wrap("vkCreateImage",(PFN_vkVoidFunction)f_samp)==(PFN_vkVoidFunction)f_samp&&!p132_wrap("vkCreateSampler",NULL));
    CHECK(p132_wrap("vkCreateSampler",(PFN_vkVoidFunction)f_samp)==(PFN_vkVoidFunction)p132_sampler);
    CHECK(!p132_sampler(NULL,&s,NULL,NULL)&&got.maxAnisotropy==4&&got.anisotropyEnable&&got.mipLodBias==-.5f&&s.maxAnisotropy==16);
    s.maxAnisotropy=2;CHECK(!p132_sampler(NULL,&s,NULL,NULL)&&got.maxAnisotropy==2);
    s.anisotropyEnable=VK_FALSE;s.maxAnisotropy=16;CHECK(!p132_sampler(NULL,&s,NULL,NULL)&&got.maxAnisotropy==16);
    CHECK(atomic_load(&p132_seen[0])==1&&atomic_load(&p132_seen[1])==1&&atomic_load(&p132_seen[4])==1);
    puts("P132 PASS");return 0;
}
