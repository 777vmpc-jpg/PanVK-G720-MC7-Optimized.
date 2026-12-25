/* SPDX-License-Identifier: GPL-3.0-or-later
 * P166 (118.40.225). argv: crowd.spv player.spv small.spv big.spv dropping.spv. Which shaders count, what their pipelines are made with, in which passes, and the rate that stands at
 * each draw, against a stand-in for the driver. */
#include <assert.h>
#include <stdio.h>
static char said[8][256];static int nsaid;
#define P166_LOG(...) (void)(nsaid<8&&snprintf(said[nsaid++],256,__VA_ARGS__))
#include "mc7_p166_scene_shade.h"
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
/* the driver: pipelines whose rate is dynamic lose it at each bind, others put 1 x 1 */
static struct{uint32_t n;bool rate;VkDynamicState d[60];}made[8192];static uintptr_t npipe;static int refuse,ngone;
static VKAPI_ATTR VkResult VKAPI_CALL f_make(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *o){(void)d;(void)c;(void)a;
 for(uint32_t i=0;i<n;i++){const VkPipelineDynamicStateCreateInfo *y=ci[i].pDynamicState;const uintptr_t k=++npipe;assert(k<8192);made[k].n=y?y->dynamicStateCount:0;made[k].rate=false;
  for(uint32_t j=0;j<made[k].n;j++){made[k].d[j]=y->pDynamicStates[j];made[k].rate|=y->pDynamicStates[j]==VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR;}o[i]=(VkPipeline)k;}
 return refuse?VK_ERROR_OUT_OF_HOST_MEMORY:VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_gone(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){(void)d;(void)p;(void)a;ngone++;}
static VkExtent2D rate;static bool known,dynamic;static int nsets;
static VKAPI_ATTR void VKAPI_CALL f_bind(VkCommandBuffer c,VkPipelineBindPoint b,VkPipeline p){(void)c;if(b!=VK_PIPELINE_BIND_POINT_GRAPHICS)return;dynamic=made[(uintptr_t)p].rate;known=!dynamic;rate=(VkExtent2D){1,1};}
static VKAPI_ATTR void VKAPI_CALL f_rate(VkCommandBuffer c,const VkExtent2D *e,const VkFragmentShadingRateCombinerOpKHR k[2]){(void)c;assert(dynamic&&k[0]==VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR&&k[1]==VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR);rate=*e;known=true;nsets++;}
#define IS(W,H) assert(known&&rate.width==(W)&&rate.height==(H))   /* what a draw here would get; never without a rate */
static VkBool32 has_;static VKAPI_ATTR void VKAPI_CALL f_feat(VkPhysicalDevice p,VkPhysicalDeviceFeatures2 *f){(void)p;VkPhysicalDeviceFragmentShadingRateFeaturesKHR *r=f->pNext;assert(r->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR);r->pipelineFragmentShadingRate=has_;}
int main(int c,char **v){
 assert(c==6);size_t n[5];uint32_t *w[5];for(int i=0;i<5;i++)w[i]=load(v[i+1],n+i);
 assert(n[2]<P166_LEAST&&n[3]>=P166_LEAST&&n[4]>=P166_LEAST);
 for(int i=0;i<5;i++){assert(p166_crowd(w[i],n[i])==(i==0)&&p166_drops(w[i],n[i])==(i==4)&&p166_pixel(w[i],n[i])==(i>1));
  for(size_t k=0;k<n[i];k+=k<400?1:97){uint32_t *s=malloc(k?k*4:4);memcpy(s,w[i],k*4);(void)p166_crowd(s,k);(void)p166_drops(s,k);(void)p166_pixel(s,k);free(s);}}   /* cut short: no read past the end */
 assert(p166_level(NULL)==2&&p166_level("")==2&&p166_level("0")==0&&p166_level("1")==1&&p166_level("2")==2&&p166_level("x")==2);
 has_=1;assert(p166_ask(NULL,true,true,f_feat,NULL)&&!p166_ask(NULL,false,true,f_feat,NULL)&&!p166_ask(NULL,true,false,f_feat,NULL)&&!p166_ask(NULL,true,true,NULL,NULL)&&!p166_ask(NULL,true,true,f_feat,"0"));has_=0;assert(!p166_ask(NULL,true,true,f_feat,NULL));
 /* which passes */
 {struct p166_state s={0};assert(!p166_step(&s,1,false)&&!p166_step(&s,0,true)&&p166_step(&s,2,false)&&p166_step(&s,0,true)&&!p166_step(&s,0,false));
  for(int i=0;i<P166_HOLD;i++)assert(p166_step(&s,1,false)&&p166_step(&s,0,true));
  for(int i=0;i<20;i++)assert(!p166_step(&s,1,false)&&!p166_step(&s,0,true));
  for(int i=0;i<40;i++)assert(p166_step(&s,i%5?1:2,false));}   /* a depth pass that comes and goes */
 /* not offered: every call as it was, and no table */
 unsetenv("MC7_FC_SCENE_SHADE");const PFN_vkVoidFunction r_=(PFN_vkVoidFunction)f_rate;assert(p166_route("vkCmdBindPipeline",(PFN_vkVoidFunction)f_bind,r_)==(PFN_vkVoidFunction)f_bind);p166_module((VkShaderModule)(uintptr_t)0x11,w[3],n[3]);assert(!p166_has(&p166_mods,0x11));p166_pass((VkCommandBuffer)(uintptr_t)0x10,true);assert(!nsets);
 p166_result(true);assert(nsaid==1&&strstr(said[0],"2 x 2: on"));assert(p166_route("vkCmdBindPipeline",(PFN_vkVoidFunction)f_bind,NULL)==(PFN_vkVoidFunction)f_bind&&p166_route("vkCmdDraw",(PFN_vkVoidFunction)f_bind,r_)==(PFN_vkVoidFunction)f_bind);
#define R(n,f) const PFN_##n n##_=(PFN_##n)p166_route(#n,(PFN_vkVoidFunction)f,r_);assert((PFN_vkVoidFunction)n##_!=(PFN_vkVoidFunction)f)
 R(vkCreateGraphicsPipelines,f_make);R(vkDestroyPipeline,f_gone);R(vkCmdBindPipeline,f_bind);
 VkShaderModule m[5];for(int i=0;i<5;i++){m[i]=(VkShaderModule)(uintptr_t)(0x100+0x10*i);p166_module(m[i],w[i],n[i]);assert(p166_has(&p166_mods,P166_H(m[i]))==(i==3)&&p166_has(&p166_people,P166_H(m[i]))==(i==0));}
 const VkDynamicState dy[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR},own[1]={VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR};const VkPipelineDynamicStateCreateInfo y={.dynamicStateCount=2,.pDynamicStates=dy},y1={.dynamicStateCount=1,.pDynamicStates=own};
 /* 0 a player, 1 the crowd with a big material, 2 a small shader, 3 a player without dynamic state, 4 its depth alone, 5 with a rate of the host's own, 6 one that drops pixels */
 VkPipelineShaderStageCreateInfo st[7][2];VkGraphicsPipelineCreateInfo ci[7];VkPipeline p[7];memset(ci,0,sizeof ci);memset(st,0,sizeof st);
 for(int i=0;i<7;i++){st[i][0].stage=VK_SHADER_STAGE_VERTEX_BIT;st[i][0].module=m[i!=1];st[i][1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;st[i][1].module=m[i==2?2:i==6?4:3];ci[i].stageCount=i==4?1:2;ci[i].pStages=st[i];ci[i].pDynamicState=i==3?NULL:i==5?&y1:&y;}
 assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,7,ci,NULL,p)==VK_SUCCESS);
 for(int i=0;i<7;i++){const uintptr_t k=(uintptr_t)p[i];const bool mine=i==0||i==3;assert(p166_has(&p166_pipes,P166_H(p[i]))==mine&&made[k].rate==(mine||i==5)&&made[k].n==(uint32_t)(i==3||i==5?1:mine?3:2));if(i==0)assert(made[k].d[0]==dy[0]&&made[k].d[1]==dy[1]);}
 assert(ci[0].pDynamicState==&y&&y.dynamicStateCount==2&&nsaid==2);
 {VkPipeline q[7];const unsigned held=atomic_load(&p166_pipes.used);refuse=1;assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,7,ci,NULL,q)==VK_ERROR_OUT_OF_HOST_MEMORY&&atomic_load(&p166_pipes.used)==held);refuse=0;}   /* the driver's refusal is passed on */
 const VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x10,cb2=(VkCommandBuffer)(uintptr_t)0x20;
#define BIND(c_,i) vkCmdBindPipeline_(c_,VK_PIPELINE_BIND_POINT_GRAPHICS,p[i])
 /* play, and passes nobody has named: one to one */
 BIND(cb,0);IS(1,1);p166_pass(cb,false);IS(1,1);assert(nsets==1);
 /* a scene: the player and the pitch coarser; the people in the stands, small shaders and those that drop pixels as they were */
 p166_pass(cb,true);IS(2,2);assert(nsets==2);BIND(cb,3);IS(2,2);for(int i=0;i<7;i++)if(i!=0&&i!=3&&i!=5){const int was=nsets;BIND(cb,i);IS(1,1);assert(nsets==was);}
 BIND(cb,0);IS(2,2);vkCmdBindPipeline_(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p[2]);IS(2,2);
 /* the next pass is no such scene, with the pipeline still bound; another command buffer knows nothing of this one */
 p166_pass(cb,false);IS(1,1);p166_pass(cb,true);IS(2,2);BIND(cb2,0);IS(1,1);p166_pass(cb2,true);IS(2,2);
 /* half of it */
 setenv("MC7_FC_SCENE_SHADE","1",1);p166_result(true);p166_pass(cb,true);BIND(cb,0);IS(2,1);
 /* a handle that comes back as another shader or another pipeline */
 p166_module(m[3],w[2],n[2]);assert(!p166_has(&p166_mods,P166_H(m[3])));p166_module(m[3],w[3],n[3]);assert(p166_has(&p166_mods,P166_H(m[3])));p166_forget(m[3]);assert(!p166_has(&p166_mods,P166_H(m[3])));p166_module(m[3],w[3],n[3]);
 vkDestroyPipeline_(NULL,p[0],NULL);assert(ngone==1&&!p166_has(&p166_pipes,P166_H(p[0])));
 /* more pipelines than there is room for: the rest as the host asked, none without a rate */
 for(int i=0;i<3400;i++){VkPipeline q;assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,1,ci,NULL,&q)==VK_SUCCESS);assert(p166_has(&p166_pipes,P166_H(q))==made[(uintptr_t)q].rate);vkCmdBindPipeline_(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,q);assert(known);}
 assert(ngone>100);for(int i=0;i<5;i++)free(w[i]);
 puts("P166 PASS");return 0;
}
