/* SPDX-License-Identifier: GPL-3.0-or-later
 * P151 (118.40.213). argv: crowd.spv instanced.spv player.spv pixel.spv dropping.spv. Which shaders count, what their pipelines are made with, and the rate that stands when each draw is recorded. */
#include <assert.h>
#include <stdio.h>
static char said[8][256];static int nsaid;
#define P151_LOG(...) (void)(nsaid<8&&snprintf(said[nsaid++],256,__VA_ARGS__))
#include "mc7_p151_far_shade.h"
static uint32_t *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");assert(f);fseek(f,0,SEEK_END);*n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(*n*4);assert(w&&fread(w,4,*n,f)==*n);fclose(f);return w;}
/* the driver: pipelines whose rate is dynamic lose it at each bind, others put 1 x 1 */
static struct { uint32_t n;bool rate;VkDynamicState d[60]; } made[2048];static uintptr_t npipe;static int fail_at=-1,ngone;
static VKAPI_ATTR VkResult VKAPI_CALL f_make(VkDevice d,VkPipelineCache c,uint32_t n,const VkGraphicsPipelineCreateInfo *ci,const VkAllocationCallbacks *a,VkPipeline *o){(void)d;(void)c;(void)a;
 for(uint32_t i=0;i<n;i++){const VkPipelineDynamicStateCreateInfo *y=ci[i].pDynamicState;const uintptr_t k=++npipe;assert(k<2048);made[k].n=y?y->dynamicStateCount:0;made[k].rate=false;for(uint32_t j=0;j<made[k].n;j++){made[k].d[j]=y->pDynamicStates[j];made[k].rate|=y->pDynamicStates[j]==VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR;}o[i]=(VkPipeline)k;}
 return fail_at==0?VK_ERROR_OUT_OF_HOST_MEMORY:VK_SUCCESS;}
static VKAPI_ATTR void VKAPI_CALL f_gone(VkDevice d,VkPipeline p,const VkAllocationCallbacks *a){(void)d;(void)p;(void)a;ngone++;}
static VkExtent2D rate;static bool known,dynamic;static int nsets,ndraws;static VkExtent2D drawn;
static VKAPI_ATTR void VKAPI_CALL f_bind(VkCommandBuffer c,VkPipelineBindPoint b,VkPipeline p){(void)c;if(b!=VK_PIPELINE_BIND_POINT_GRAPHICS)return;dynamic=made[(uintptr_t)p].rate;known=!dynamic;rate=(VkExtent2D){1,1};}
static VKAPI_ATTR void VKAPI_CALL f_rate(VkCommandBuffer c,const VkExtent2D *e,const VkFragmentShadingRateCombinerOpKHR k[2]){(void)c;assert(dynamic&&k[0]==VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR&&k[1]==VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR);rate=*e;known=true;nsets++;}
static void any(void){assert(known);drawn=rate;ndraws++;}   /* no draw without a rate */
static VKAPI_ATTR void VKAPI_CALL f_d(VkCommandBuffer c,uint32_t v,uint32_t i,uint32_t a,uint32_t b){(void)c;(void)v;(void)i;(void)a;(void)b;any();}
static VKAPI_ATTR void VKAPI_CALL f_dx(VkCommandBuffer c,uint32_t v,uint32_t i,uint32_t a,int32_t o,uint32_t b){(void)c;(void)v;(void)i;(void)a;(void)b;(void)o;any();}
static VKAPI_ATTR void VKAPI_CALL f_di(VkCommandBuffer c,VkBuffer b,VkDeviceSize o,uint32_t n,uint32_t s){(void)c;(void)b;(void)o;(void)n;(void)s;any();}
static VKAPI_ATTR void VKAPI_CALL f_dc(VkCommandBuffer c,VkBuffer b,VkDeviceSize o,VkBuffer t,VkDeviceSize u,uint32_t n,uint32_t s){(void)c;(void)b;(void)o;(void)n;(void)s;(void)t;(void)u;any();}
static int nops;static VKAPI_ATTR void VKAPI_CALL f_op(VkCommandBuffer c,VkCompareOp o){(void)c;(void)o;nops++;}
static VkBool32 has_;static VKAPI_ATTR void VKAPI_CALL f_feat(VkPhysicalDevice p,VkPhysicalDeviceFeatures2 *f){(void)p;VkPhysicalDeviceFragmentShadingRateFeaturesKHR *r=f->pNext;assert(r->sType==VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR);r->pipelineFragmentShadingRate=has_;}
int main(int c,char **v){
 assert(c==6);size_t n[5];uint32_t *w[5];for(int i=0;i<5;i++)w[i]=load(v[i+1],n+i);
 for(int i=0;i<5;i++)assert(p151_crowd(w[i],n[i])==(i==0)&&p151_drops(w[i],n[i])==(i==4));
 for(size_t k=0;k<n[0];k++){uint32_t *s=malloc(k?k*4:4);memcpy(s,w[0],k*4);(void)p151_crowd(s,k);free(s);}for(size_t k=0;k<n[4];k++){uint32_t *s=malloc(k?k*4:4);memcpy(s,w[4],k*4);(void)p151_drops(s,k);free(s);}assert(!p151_crowd(NULL,9));
 assert(p151_level(NULL)==2&&p151_level("")==2&&p151_level("0")==0&&p151_level("1")==1&&p151_level("2")==2&&p151_level("x")==2);
 has_=1;assert(p151_ask(NULL,true,true,f_feat,NULL)&&!p151_ask(NULL,false,true,f_feat,NULL)&&!p151_ask(NULL,true,false,f_feat,NULL)&&!p151_ask(NULL,true,true,NULL,NULL)&&!p151_ask(NULL,true,true,f_feat,"0"));has_=0;assert(!p151_ask(NULL,true,true,f_feat,NULL));
 /* not offered: every call as it was, and no table */
 unsetenv("MC7_FC_FAR_SHADE");const PFN_vkVoidFunction r_=(PFN_vkVoidFunction)f_rate;assert(p151_route("vkCmdDraw",(PFN_vkVoidFunction)f_d,r_)==(PFN_vkVoidFunction)f_d);p151_module((VkShaderModule)(uintptr_t)0x11,w[0],n[0]);assert(!p151_has(&p151_mods,0x11));
 p151_result(true);assert(nsaid==1&&strstr(said[0],"2 x 2: on"));assert(p151_route("vkCmdDraw",(PFN_vkVoidFunction)f_d,NULL)==(PFN_vkVoidFunction)f_d&&p151_route("vkCmdSetViewport",(PFN_vkVoidFunction)f_d,r_)==(PFN_vkVoidFunction)f_d);
#define R(n,f) const PFN_##n n##_=(PFN_##n)p151_route(#n,(PFN_vkVoidFunction)f,r_);assert((PFN_vkVoidFunction)n##_!=(PFN_vkVoidFunction)f)
 R(vkCreateGraphicsPipelines,f_make);R(vkDestroyPipeline,f_gone);R(vkCmdBindPipeline,f_bind);R(vkCmdDraw,f_d);R(vkCmdDrawIndexed,f_dx);R(vkCmdDrawIndirect,f_di);R(vkCmdDrawIndexedIndirect,f_di);R(vkCmdDrawIndirectCount,f_dc);R(vkCmdDrawIndexedIndirectCount,f_dc);R(vkCmdSetDepthCompareOp,f_op);assert(p151_route("vkCmdSetDepthCompareOpEXT",(PFN_vkVoidFunction)f_op,r_)==(PFN_vkVoidFunction)vkCmdSetDepthCompareOp_);
 assert(p151_route("vkCmdDrawIndirectCountKHR",(PFN_vkVoidFunction)f_dc,r_)==(PFN_vkVoidFunction)vkCmdDrawIndirectCount_);
 VkShaderModule m[5];for(int i=0;i<5;i++){m[i]=(VkShaderModule)(uintptr_t)(0x100+0x10*i);p151_module(m[i],w[i],n[i]);assert(p151_has(&p151_mods,P151_H(m[i]))==(i==0));}
 const VkDynamicState dy[2]={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR},own[1]={VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR};const VkPipelineDynamicStateCreateInfo y={.dynamicStateCount=2,.pDynamicStates=dy},y1={.dynamicStateCount=1,.pDynamicStates=own};
 VkPipelineShaderStageCreateInfo st[6][2];VkGraphicsPipelineCreateInfo ci[6];VkPipeline p[6];memset(ci,0,sizeof ci);memset(st,0,sizeof st);
 for(int i=0;i<6;i++){st[i][0].stage=VK_SHADER_STAGE_VERTEX_BIT;st[i][0].module=m[i==1?1:i==2?2:0];st[i][1].stage=VK_SHADER_STAGE_FRAGMENT_BIT;st[i][1].module=m[3];ci[i].stageCount=i==4?1:2;ci[i].pStages=st[i];ci[i].pDynamicState=i==3?NULL:i==5?&y1:&y;}
 /* 0 the crowd, 1 instances without a table, 2 a player, 3 the crowd without dynamic state, 4 its depth alone, 5 with a rate of the host's own */
 assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,6,ci,NULL,p)==VK_SUCCESS);
 for(int i=0;i<6;i++){const uintptr_t k=(uintptr_t)p[i];const bool mine=i==0||i==3;assert(p151_has(&p151_pipes,P151_H(p[i]))==mine&&made[k].rate==(mine||i==5)&&made[k].n==(uint32_t)(i==3||i==5?1:mine?3:2));if(i==0)assert(made[k].d[0]==dy[0]&&made[k].d[1]==dy[1]);}
 assert(ci[0].pDynamicState==&y&&y.dynamicStateCount==2&&nsaid==2);
 fail_at=0;VkPipeline q6[6];const unsigned held_=atomic_load(&p151_pipes.used);assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,6,ci,NULL,q6)==VK_ERROR_OUT_OF_HOST_MEMORY&&atomic_load(&p151_pipes.used)==held_);fail_at=-1;   /* the driver's refusal is passed on */
 const VkCommandBuffer cb=(VkCommandBuffer)(uintptr_t)0x10,cb2=(VkCommandBuffer)(uintptr_t)0x20;
#define BIND(c_,i) vkCmdBindPipeline_(c_,VK_PIPELINE_BIND_POINT_GRAPHICS,p[i])
#define IS(W,H) assert(drawn.width==(W)&&drawn.height==(H))
 /* play, and passes nobody has named: one to one */
 BIND(cb,0);vkCmdDraw_(cb,3,257,0,0);IS(1,1);vkCmdDrawIndexedIndirect_(cb,VK_NULL_HANDLE,0,1,0);IS(1,1);assert(nsets==1);
 /* a close shot: the people coarser, each way of drawing; few of them, players and all else as they were */
 p151_pass(cb,true);vkCmdDraw_(cb,3,257,0,0);IS(2,2);vkCmdDrawIndexed_(cb,3,40,0,0,0);IS(2,2);assert(nsets==2);vkCmdDrawIndirect_(cb,VK_NULL_HANDLE,0,1,0);IS(2,2);vkCmdDrawIndirectCount_(cb,VK_NULL_HANDLE,0,VK_NULL_HANDLE,0,9,0);IS(2,2);vkCmdDrawIndexedIndirectCount_(cb,VK_NULL_HANDLE,0,VK_NULL_HANDLE,0,9,0);IS(2,2);
 vkCmdDrawIndexed_(cb,3,1,0,0,0);IS(1,1);vkCmdDrawIndexed_(cb,3,15,0,0,0);IS(1,1);vkCmdDrawIndexed_(cb,3,16,0,0,0);IS(2,2);assert(nsets==4);
 for(int i=1;i<5;i++)if(i!=3){BIND(cb,i);vkCmdDrawIndexed_(cb,3,300,0,0,0);IS(1,1);}assert(nsets==4);
 BIND(cb,3);vkCmdDraw_(cb,3,257,0,0);IS(2,2);BIND(cb,3);vkCmdDraw_(cb,3,257,0,0);IS(2,2);vkCmdBindPipeline_(cb,VK_PIPELINE_BIND_POINT_COMPUTE,p[1]);vkCmdDraw_(cb,3,257,0,0);IS(2,2);
 /* the next pass is no such shot, with the pipeline still bound; another command buffer knows nothing of this one */
 p151_pass(cb,false);vkCmdDraw_(cb,3,257,0,0);IS(1,1);p151_pass(cb,true);BIND(cb2,0);vkCmdDraw_(cb2,3,257,0,0);IS(1,1);
 /* a pixel shader that drops pixels by itself: coarser, but not where only what an earlier pass left is drawn */
 {st[0][1].module=m[4];VkPipeline q;assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,1,ci,NULL,&q)==VK_SUCCESS&&p151_has(&p151_dpipes,P151_H(q)));st[0][1].module=m[3];p151_pass(cb,true);vkCmdBindPipeline_(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,q);vkCmdDraw_(cb,3,257,0,0);IS(2,2);
 vkCmdSetDepthCompareOp_(cb,VK_COMPARE_OP_EQUAL);vkCmdDraw_(cb,3,257,0,0);IS(1,1);BIND(cb,0);vkCmdDraw_(cb,3,257,0,0);IS(2,2);vkCmdBindPipeline_(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,q);vkCmdSetDepthCompareOp_(cb,VK_COMPARE_OP_GREATER_OR_EQUAL);vkCmdDraw_(cb,3,257,0,0);IS(2,2);
 vkDestroyPipeline_(NULL,q,NULL);assert(nops==2&&!p151_has(&p151_dpipes,P151_H(q)));ngone=0;}
 /* half of it */
 setenv("MC7_FC_FAR_SHADE","1",1);p151_result(true);p151_pass(cb,true);BIND(cb,0);vkCmdDraw_(cb,3,257,0,0);IS(2,1);
 /* a handle that comes back as another shader or another pipeline */
 p151_module(m[0],w[2],n[2]);assert(!p151_has(&p151_mods,P151_H(m[0])));p151_module(m[0],w[0],n[0]);p151_forget(m[0]);assert(!p151_has(&p151_mods,P151_H(m[0])));p151_module(m[0],w[0],n[0]);
 vkDestroyPipeline_(NULL,p[0],NULL);assert(ngone==1&&!p151_has(&p151_pipes,P151_H(p[0])));
 /* more pipelines than there is room for: the rest as the host asked, none without a rate */
 for(int i=0;i<900;i++){VkPipeline q;assert(vkCreateGraphicsPipelines_(NULL,VK_NULL_HANDLE,1,ci,NULL,&q)==VK_SUCCESS);assert(p151_has(&p151_pipes,P151_H(q))==made[(uintptr_t)q].rate);vkCmdBindPipeline_(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,q);vkCmdDraw_(cb,3,257,0,0);}
 assert(ngone>100);printf("P151: %d draws, the rate said %d times, %d pipelines remade when the table was full\n",ndraws,nsets,ngone-1);
 for(int i=0;i<5;i++)free(w[i]);
 puts("P151 PASS");return 0;
}
