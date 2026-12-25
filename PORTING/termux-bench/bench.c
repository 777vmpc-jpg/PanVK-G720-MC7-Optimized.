/* SPDX-License-Identifier: GPL-3.0-or-later
 * Times a game's pixel shaders on the phone's own GPU, from Termux: one covering triangle of 1920x1080 for each, by GPU time stamps, each as the game's host made it (.frag)
 * and as the driver hands it on (.drv), in turns. The shaders are not part of this
 * repository: pack.py makes the package from the dump the driver wrote on the user's phone (MC7_SHADER_DUMP=1).
 * usage: bench <dir with list.txt> [first shader, 0] [width height]; ends with 3 when the GPU gave up, after "FALHOU <number>": go on with the next */
#include <dlfcn.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#define FNS(X) X(vkEnumeratePhysicalDevices)X(vkGetPhysicalDeviceProperties)X(vkGetPhysicalDeviceFeatures)X(vkGetPhysicalDeviceMemoryProperties)X(vkGetPhysicalDeviceQueueFamilyProperties)X(vkCreateDevice)X(vkGetDeviceQueue)\
 X(vkCreateBuffer)X(vkGetBufferMemoryRequirements)X(vkBindBufferMemory)X(vkAllocateMemory)X(vkMapMemory)X(vkCreateImage)X(vkGetImageMemoryRequirements)X(vkBindImageMemory)X(vkCreateImageView)X(vkCreateSampler)\
 X(vkCreateShaderModule)X(vkDestroyShaderModule)X(vkCreateDescriptorSetLayout)X(vkDestroyDescriptorSetLayout)X(vkCreatePipelineLayout)X(vkDestroyPipelineLayout)X(vkCreateDescriptorPool)X(vkResetDescriptorPool)X(vkAllocateDescriptorSets)\
 X(vkUpdateDescriptorSets)X(vkCreateRenderPass)X(vkCreateFramebuffer)X(vkCreateGraphicsPipelines)X(vkDestroyPipeline)X(vkCreateCommandPool)X(vkAllocateCommandBuffers)X(vkBeginCommandBuffer)X(vkEndCommandBuffer)X(vkQueueSubmit)\
 X(vkCreateFence)X(vkWaitForFences)X(vkResetFences)X(vkQueueWaitIdle)X(vkCreateQueryPool)X(vkGetQueryPoolResults)X(vkCmdResetQueryPool)X(vkCmdWriteTimestamp)X(vkCmdPipelineBarrier)X(vkCmdCopyBufferToImage)X(vkCmdClearDepthStencilImage)\
 X(vkCmdBeginRenderPass)X(vkCmdEndRenderPass)X(vkCmdBindPipeline)X(vkCmdBindDescriptorSets)X(vkCmdDraw)X(vkCmdBeginQuery)X(vkCmdEndQuery)X(vkEnumerateDeviceExtensionProperties)X(vkGetPhysicalDeviceFormatProperties)
#define X(n) static PFN_##n n;
FNS(X)
#undef X
static FILE *out;static void say(const char *f,...){va_list a;va_start(a,f);vprintf(f,a);va_end(a);fflush(stdout);if(out){va_start(a,f);vfprintf(out,f,a);va_end(a);fflush(out);}}
#define CK(x) do{VkResult r_=(x);if(r_){say("ERRO %s = %d (linha %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static VkPhysicalDevice pd;static VkDevice dev;static VkQueue queue;static VkPhysicalDeviceMemoryProperties mp;static VkCommandBuffer cb;static VkFence fence;static VkQueryPool qp;static double tick;static uint64_t tmask=~0ull;
static int W=1920,H=1080;
static VkDeviceMemory mem_for(VkMemoryRequirements q,VkMemoryPropertyFlags want){for(int k=0;k<2;k++,want=0)for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((q.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&want)==want){VkMemoryAllocateInfo a={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,NULL,q.size,i};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}exit(2);}
static VkBuffer buffer(VkDeviceSize n,VkBufferUsageFlags u,void *p){VkBufferCreateInfo i={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=u};VkBuffer b;CK(vkCreateBuffer(dev,&i,NULL,&b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,b,&q);
 VkDeviceMemory m=mem_for(q,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkBindBufferMemory(dev,b,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,p));memset(*(void **)p,0,n);return b;}
/* the pictures a shader may ask for */
enum{T2D,TARRAY,TCUBE,TCUBES,T3D,TDEPTH,TDEPTHS,TUINT,TMS,TN};
typedef struct{VkImage im;VkImageView v;int w,layers,depth,mips;VkFormat f;}tex;
static tex tx[TN];
static tex image(VkImageType ty,VkImageViewType vt,VkFormat f,int w,int h,int d,int layers,int mips,int samples,VkImageUsageFlags u){
 tex t={.w=w,.layers=layers,.depth=d,.mips=mips,.f=f};const int cube=vt==VK_IMAGE_VIEW_TYPE_CUBE||vt==VK_IMAGE_VIEW_TYPE_CUBE_ARRAY,z=f==VK_FORMAT_D32_SFLOAT;
 VkImageCreateInfo i={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.flags=cube?VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT:0,.imageType=ty,.format=f,.extent={(uint32_t)w,(uint32_t)h,(uint32_t)d},.mipLevels=(uint32_t)mips,.arrayLayers=(uint32_t)layers,.samples=(VkSampleCountFlagBits)samples,.usage=u};
 CK(vkCreateImage(dev,&i,NULL,&t.im));VkMemoryRequirements q;vkGetImageMemoryRequirements(dev,t.im,&q);CK(vkBindImageMemory(dev,t.im,mem_for(q,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT),0));
 VkImageViewCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,.image=t.im,.viewType=vt,.format=f,.subresourceRange={z?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT,0,(uint32_t)mips,0,(uint32_t)layers}};CK(vkCreateImageView(dev,&c,NULL,&t.v));return t;}
static uint32_t *load(const char *d,const char *n,const char *e,size_t *c){char p[700];snprintf(p,sizeof p,"%s/%s.%s",d,n,e);FILE *f=fopen(p,"rb");if(!f)return NULL;fseek(f,0,SEEK_END);*c=(size_t)ftell(f);rewind(f);uint32_t *w=malloc(*c);if(fread(w,1,*c,f)!=*c){free(w);w=NULL;}fclose(f);return w;}
static void begin(void){VkCommandBufferBeginInfo b={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};CK(vkBeginCommandBuffer(cb,&b));}
/* false: the GPU did not finish in five seconds, or gave up */
static int run(void){CK(vkEndCommandBuffer(cb));VkSubmitInfo s={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};if(vkQueueSubmit(queue,1,&s,fence))return 0;if(vkWaitForFences(dev,1,&fence,VK_TRUE,5000000000ull))return 0;CK(vkResetFences(dev,1,&fence));return 1;}
static int cmp(const void *a,const void *b){const double x=*(const double *)a,y=*(const double *)b;return x<y?-1:x>y;}
enum{DRAWS=6,MAXB=64};
static int rule,stats,exact;static VkQueryPool lit,ran;
typedef struct{char name[40];int cost,drv;int n;struct{int b,t;}b[MAXB];}item;
static VkRenderPass rp[2];static VkFramebuffer fb[2];static VkBuffer ub,sb;static VkSampler smp,cmps;static VkDescriptorPool pool;
typedef struct{VkPipeline p;VkPipelineLayout l;VkDescriptorSetLayout sl;VkDescriptorSet ds;double made;}pipe_t;
static int make(const char *dir,const item *it,int targets,int ours,pipe_t *o){
 size_t vn,fn;uint32_t *vw=load(dir,it->name,"vert",&vn),*fw=load(dir,it->name,ours?"drv":"frag",&fn);if(!vw||!fw)return 0;
 VkShaderModuleCreateInfo mc={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=vn,.pCode=vw};VkShaderModule vm,fm;CK(vkCreateShaderModule(dev,&mc,NULL,&vm));mc.codeSize=fn;mc.pCode=fw;
 VkResult r=vkCreateShaderModule(dev,&mc,NULL,&fm);free(vw);free(fw);if(r)return 0;
 VkDescriptorSetLayoutBinding lb[MAXB];static const VkDescriptorType ty[]={VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER};
 for(int i=0;i<it->n;i++)lb[i]=(VkDescriptorSetLayoutBinding){(uint32_t)it->b[i].b,it->b[i].t<0?ty[-1-it->b[i].t]:VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_FRAGMENT_BIT,NULL};
 VkDescriptorSetLayoutCreateInfo lc={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=(uint32_t)it->n,.pBindings=lb};CK(vkCreateDescriptorSetLayout(dev,&lc,NULL,&o->sl));
 VkPipelineLayoutCreateInfo pc={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&o->sl};CK(vkCreatePipelineLayout(dev,&pc,NULL,&o->l));
 VkPipelineShaderStageCreateInfo st[2]={{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_VERTEX_BIT,.module=vm,.pName="main"},{.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_FRAGMENT_BIT,.module=fm,.pName="main"}};
 VkPipelineVertexInputStateCreateInfo vi={.sType=VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};VkPipelineInputAssemblyStateCreateInfo ia={.sType=VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
 VkViewport vp={0,0,(float)W,(float)H,0,1};VkRect2D sc={{0,0},{(uint32_t)W,(uint32_t)H}};VkPipelineViewportStateCreateInfo vw_={.sType=VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,.viewportCount=1,.pViewports=&vp,.scissorCount=1,.pScissors=&sc};
 VkPipelineRasterizationStateCreateInfo rs={.sType=VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,.lineWidth=1};VkPipelineMultisampleStateCreateInfo ms={.sType=VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT};
 VkPipelineColorBlendAttachmentState ba[2]={{.colorWriteMask=15},{.colorWriteMask=15}};VkPipelineColorBlendStateCreateInfo bs={.sType=VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,.attachmentCount=(uint32_t)targets,.pAttachments=ba};
 VkGraphicsPipelineCreateInfo c={.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,.stageCount=2,.pStages=st,.pVertexInputState=&vi,.pInputAssemblyState=&ia,.pViewportState=&vw_,.pRasterizationState=&rs,.pMultisampleState=&ms,.pColorBlendState=&bs,.layout=o->l,.renderPass=rp[targets-1]};
 /* the driver's own rule (P126): the pixel stage's uniform buffers without a guard, all else as the device has it */
 VkPipelineRobustnessCreateInfoEXT ro={.sType=VK_STRUCTURE_TYPE_PIPELINE_ROBUSTNESS_CREATE_INFO_EXT,.uniformBuffers=VK_PIPELINE_ROBUSTNESS_BUFFER_BEHAVIOR_DISABLED_EXT};if(ours&&rule)st[1].pNext=&ro;
 const double t0=now();r=vkCreateGraphicsPipelines(dev,VK_NULL_HANDLE,1,&c,NULL,&o->p);o->made=(now()-t0)*1e3;vkDestroyShaderModule(dev,vm,NULL);vkDestroyShaderModule(dev,fm,NULL);if(r)return 0;
 VkDescriptorSetAllocateInfo sa={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=pool,.descriptorSetCount=1,.pSetLayouts=&o->sl};CK(vkAllocateDescriptorSets(dev,&sa,&o->ds));
 for(int i=0;i<it->n;i++){const int t=it->b[i].t;VkDescriptorBufferInfo b={t==-1?ub:sb,0,t==-1?65536:1<<20};VkDescriptorImageInfo m={t==TDEPTH||t==TDEPTHS?cmps:smp,t<0?VK_NULL_HANDLE:tx[t].v,VK_IMAGE_LAYOUT_GENERAL};
  VkWriteDescriptorSet w={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,NULL,o->ds,(uint32_t)it->b[i].b,0,1,lb[i].descriptorType,&m,&b,NULL};vkUpdateDescriptorSets(dev,1,&w,0,NULL);}
 return 1;}
/* how many pixels were asked for, and how many came out */
static void count(const pipe_t *p,int targets,uint64_t *o){o[0]=o[1]=0;
 begin();vkCmdResetQueryPool(cb,lit,0,1);if(stats)vkCmdResetQueryPool(cb,ran,0,1);
 VkRenderPassBeginInfo b={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp[targets-1],.framebuffer=fb[targets-1],.renderArea={{0,0},{(uint32_t)W,(uint32_t)H}}};vkCmdBeginRenderPass(cb,&b,VK_SUBPASS_CONTENTS_INLINE);
 vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p->p);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p->l,0,1,&p->ds,0,NULL);vkCmdBeginQuery(cb,lit,0,exact?VK_QUERY_CONTROL_PRECISE_BIT:0);if(stats)vkCmdBeginQuery(cb,ran,0,0);vkCmdDraw(cb,3,1,0,0);if(stats)vkCmdEndQuery(cb,ran,0);vkCmdEndQuery(cb,lit,0);vkCmdEndRenderPass(cb);
 if(!run())return;if(stats)vkGetQueryPoolResults(dev,ran,0,1,8,o,8,VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT);vkGetQueryPoolResults(dev,lit,0,1,8,o+1,8,VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT);}
/* the middle of several draws, each a render pass of its own so that none hides another; ms, or below 0 */
static double draw(const pipe_t *p,int targets,int draws){
 begin();vkCmdResetQueryPool(cb,qp,0,(uint32_t)draws+1);vkCmdWriteTimestamp(cb,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,qp,0);
 for(int i=0;i<draws;i++){VkRenderPassBeginInfo b={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,.renderPass=rp[targets-1],.framebuffer=fb[targets-1],.renderArea={{0,0},{(uint32_t)W,(uint32_t)H}}};
  vkCmdBeginRenderPass(cb,&b,VK_SUBPASS_CONTENTS_INLINE);vkCmdBindPipeline(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p->p);vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,p->l,0,1,&p->ds,0,NULL);vkCmdDraw(cb,3,1,0,0);vkCmdEndRenderPass(cb);
  VkMemoryBarrier m={VK_STRUCTURE_TYPE_MEMORY_BARRIER,NULL,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&m,0,NULL,0,NULL);
  vkCmdWriteTimestamp(cb,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,qp,(uint32_t)i+1);}
 if(!run())return -1;
 uint64_t t[65];if(vkGetQueryPoolResults(dev,qp,0,(uint32_t)draws+1,sizeof t,t,8,VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WAIT_BIT))return -1;
 double d[64];for(int i=0;i<draws;i++)d[i]=(double)((t[i+1]-t[i])&tmask)*tick*1e-6;qsort(d,(size_t)draws,sizeof *d,cmp);return d[draws/2];}
int main(int argc,char **argv){
 if(argc<2)return 1;
 const char *dir=argv[1];const int first=argc>2?atoi(argv[2]):0;if(argc>4){W=atoi(argv[3]);H=atoi(argv[4]);}
 char p[700];snprintf(p,sizeof p,"%s/resultado.txt",dir);out=NULL;
 void *l=dlopen("/system/lib64/libvulkan.so",RTLD_NOW);if(!l)l=dlopen("libvulkan.so",RTLD_NOW);if(!l)l=dlopen("libvulkan.so.1",RTLD_NOW);if(!l){say("ERRO: o Vulkan do celular nao abre daqui: %s\n",dlerror());return 1;}
 PFN_vkGetInstanceProcAddr gi=(PFN_vkGetInstanceProcAddr)dlsym(l,"vkGetInstanceProcAddr");PFN_vkCreateInstance ci=gi?(PFN_vkCreateInstance)gi(NULL,"vkCreateInstance"):NULL;if(!ci){say("ERRO: sem vkCreateInstance\n");return 1;}
 VkApplicationInfo ai={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};VkInstanceCreateInfo ic={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&ai};VkInstance in;CK(ci(&ic,NULL,&in));
#define X(n) n=(PFN_##n)gi(in,#n);if(!n){say("ERRO: falta %s\n",#n);return 1;}
 FNS(X)
#undef X
 uint32_t n=1;vkEnumeratePhysicalDevices(in,&n,&pd);if(!n){say("ERRO: nenhuma GPU\n");return 1;}
 VkPhysicalDeviceProperties pr;vkGetPhysicalDeviceProperties(pd,&pr);vkGetPhysicalDeviceMemoryProperties(pd,&mp);tick=pr.limits.timestampPeriod;
 if(!first)say("GPU: %s, Vulkan %u.%u.%u, driver %#x\n",pr.deviceName,VK_VERSION_MAJOR(pr.apiVersion),VK_VERSION_MINOR(pr.apiVersion),VK_VERSION_PATCH(pr.apiVersion),pr.driverVersion);
 VkQueueFamilyProperties qf[8];uint32_t qn=8,q=0;vkGetPhysicalDeviceQueueFamilyProperties(pd,&qn,qf);while(q<qn&&!(qf[q].queueFlags&VK_QUEUE_GRAPHICS_BIT))q++;if(q==qn||!qf[q].timestampValidBits){say("ERRO: a GPU nao da o tempo\n");return 1;}
 if(qf[q].timestampValidBits<64)tmask=(1ull<<qf[q].timestampValidBits)-1;
 VkPhysicalDeviceFeatures have,fe={0};vkGetPhysicalDeviceFeatures(pd,&have);fe.robustBufferAccess=VK_TRUE;fe.imageCubeArray=have.imageCubeArray;fe.shaderImageGatherExtended=have.shaderImageGatherExtended;fe.shaderStorageImageExtendedFormats=have.shaderStorageImageExtendedFormats;fe.fragmentStoresAndAtomics=have.fragmentStoresAndAtomics;fe.samplerAnisotropy=have.samplerAnisotropy;fe.sampleRateShading=have.sampleRateShading;
 float one=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=q,.queueCount=1,.pQueuePriorities=&one};fe.pipelineStatisticsQuery=stats=have.pipelineStatisticsQuery;fe.occlusionQueryPrecise=exact=have.occlusionQueryPrecise;
 uint32_t en=0;vkEnumerateDeviceExtensionProperties(pd,NULL,&en,NULL);VkExtensionProperties *ex=calloc(en+1,sizeof *ex);vkEnumerateDeviceExtensionProperties(pd,NULL,&en,ex);for(uint32_t i=0;i<en;i++)rule|=!strcmp(ex[i].extensionName,VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME);free(ex);
 static const char *const want[]={VK_EXT_PIPELINE_ROBUSTNESS_EXTENSION_NAME};VkPhysicalDevicePipelineRobustnessFeaturesEXT rf={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_ROBUSTNESS_FEATURES_EXT,.pipelineRobustness=VK_TRUE};
 VkPhysicalDeviceVulkan12Features v12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,.pNext=rule?&rf:NULL,.scalarBlockLayout=VK_TRUE};
 VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.pNext=&v12,.enabledExtensionCount=(uint32_t)rule,.ppEnabledExtensionNames=want,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi,.pEnabledFeatures=&fe};CK(vkCreateDevice(pd,&dc,NULL,&dev));vkGetDeviceQueue(dev,q,0,&queue);
 VkCommandPoolCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,.queueFamilyIndex=q};VkCommandPool cpool;CK(vkCreateCommandPool(dev,&cp,NULL,&cpool));VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=cpool,.commandBufferCount=1};CK(vkAllocateCommandBuffers(dev,&ca,&cb));
 VkFenceCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};CK(vkCreateFence(dev,&fc,NULL,&fence));VkQueryPoolCreateInfo qc={.sType=VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_TIMESTAMP,.queryCount=65};CK(vkCreateQueryPool(dev,&qc,NULL,&qp));
 qc.queryCount=1;qc.queryType=VK_QUERY_TYPE_OCCLUSION;CK(vkCreateQueryPool(dev,&qc,NULL,&lit));qc.queryType=VK_QUERY_TYPE_PIPELINE_STATISTICS;qc.pipelineStatistics=VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;if(stats)CK(vkCreateQueryPool(dev,&qc,NULL,&ran));
 float *uv;void *sv;uint32_t *up;ub=buffer(65536,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,&uv);sb=buffer(1<<20,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_SRC_BIT,&sv);const int TS=1024;VkBuffer staging=buffer((VkDeviceSize)TS*TS*4,VK_BUFFER_USAGE_TRANSFER_SRC_BIT,&up);
 uint32_t r=2463534242u;for(int i=0;i<TS*TS;i++){r^=r<<13;r^=r>>17;r^=r<<5;up[i]=(r&0x3f3f3f3f)+0x60606060u;}
 const VkImageUsageFlags su=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT;const VkFormat C8=VK_FORMAT_R8G8B8A8_UNORM,Z=VK_FORMAT_D32_SFLOAT;
 tx[T2D]=image(1,1,C8,TS,TS,1,1,10,1,su);tx[TARRAY]=image(1,5,C8,256,256,1,8,8,1,su);tx[TCUBE]=image(1,3,C8,128,128,1,6,7,1,su);tx[TCUBES]=have.imageCubeArray?image(1,6,C8,128,128,1,24,7,1,su):tx[TCUBE];tx[T3D]=image(2,2,C8,64,64,64,1,1,1,su);
 tx[TDEPTH]=image(1,1,Z,1024,1024,1,1,1,1,su);tx[TDEPTHS]=image(1,5,Z,1024,1024,1,4,1,1,su);tx[TUINT]=image(1,1,VK_FORMAT_R32_UINT,256,256,1,1,1,1,su);tx[TMS]=image(1,1,C8,64,64,1,1,1,4,VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
 begin();for(int i=0;i<TN;i++)if(tx[i].im){const int z=tx[i].f==Z;const VkImageSubresourceRange all={z?VK_IMAGE_ASPECT_DEPTH_BIT:VK_IMAGE_ASPECT_COLOR_BIT,0,VK_REMAINING_MIP_LEVELS,0,VK_REMAINING_ARRAY_LAYERS};
  VkImageMemoryBarrier b={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,NULL,0,VK_ACCESS_MEMORY_WRITE_BIT|VK_ACCESS_MEMORY_READ_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,tx[i].im,all};vkCmdPipelineBarrier(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b);
  if(z){VkClearDepthStencilValue c={.5f,0};vkCmdClearDepthStencilImage(cb,tx[i].im,VK_IMAGE_LAYOUT_GENERAL,&c,1,&all);}
  else if(i!=TMS&&i!=TUINT)for(int m=0;m<tx[i].mips;m++){const uint32_t w=(uint32_t)(tx[i].w>>m?tx[i].w>>m:1),d=tx[i].depth>1?w:1;VkBufferImageCopy c={0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,(uint32_t)m,0,1},{0,0,0},{w,w,d}};for(int a=0;a<tx[i].layers;a++){c.imageSubresource.baseArrayLayer=(uint32_t)a;vkCmdCopyBufferToImage(cb,staging,tx[i].im,VK_IMAGE_LAYOUT_GENERAL,1,&c);}}
  else if(i==TUINT){VkBufferImageCopy c={0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{256,256,1}};vkCmdCopyBufferToImage(cb,sb,tx[i].im,VK_IMAGE_LAYOUT_GENERAL,1,&c);}}
 if(!run()){say("ERRO: a GPU nao terminou de preparar as imagens\n");return 1;}
 VkSamplerCreateInfo sc={.sType=VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,.magFilter=1,.minFilter=1,.mipmapMode=1,.maxLod=16};CK(vkCreateSampler(dev,&sc,NULL,&smp));sc.compareEnable=VK_TRUE;sc.compareOp=VK_COMPARE_OP_LESS_OR_EQUAL;sc.mipmapMode=0;CK(vkCreateSampler(dev,&sc,NULL,&cmps));
 VkDescriptorPoolSize ps[3]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,256},{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,256},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,256}};VkDescriptorPoolCreateInfo dp={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=8,.poolSizeCount=3,.pPoolSizes=ps};CK(vkCreateDescriptorPool(dev,&dp,NULL,&pool));
 /* what the game draws its scene into (R11G11B10) and, where a shader has two outputs, RGBA8 beside it */
 VkFormatProperties fp;vkGetPhysicalDeviceFormatProperties(pd,VK_FORMAT_B10G11R11_UFLOAT_PACK32,&fp);const VkFormat hdr=fp.optimalTilingFeatures&VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT?VK_FORMAT_B10G11R11_UFLOAT_PACK32:VK_FORMAT_R16G16B16A16_SFLOAT;
 tex a0=image(1,1,hdr,W,H,1,1,1,1,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT),a1=image(1,1,C8,W,H,1,1,1,1,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
 for(int k=0;k<2;k++){VkAttachmentDescription ad[2]={{0,hdr,1,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_STORE,2,1,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{0,C8,1,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_STORE,2,1,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};
  VkAttachmentReference ar[2]={{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL},{1,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}};VkSubpassDescription sd={.colorAttachmentCount=(uint32_t)k+1,.pColorAttachments=ar};VkRenderPassCreateInfo rc={.sType=VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,.attachmentCount=(uint32_t)k+1,.pAttachments=ad,.subpassCount=1,.pSubpasses=&sd};CK(vkCreateRenderPass(dev,&rc,NULL,&rp[k]));
  VkImageView v[2]={a0.v,a1.v};VkFramebufferCreateInfo f={.sType=VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,.renderPass=rp[k],.attachmentCount=(uint32_t)k+1,.pAttachments=v,.width=(uint32_t)W,.height=(uint32_t)H,.layers=1};CK(vkCreateFramebuffer(dev,&f,NULL,&fb[k]));}
 /* list.txt: name, outputs, data (0 zeros only; 1 zeros, ones and numbers between), whether the driver changes it, cycles by ARM's compiler in hundredths as made, count of bindings, then binding and kind */
 snprintf(p,sizeof p,"%s/list.txt",dir);FILE *f=fopen(p,"r");if(!f){say("ERRO: falta %s\n",p);return 1;}
 item it;int targets,data,at=0,bad=0;const double t0=now();float *bv=sv;
 if(!first)say("numero nome alvos dado ms_jogo ms_driver ciclos_arm rodou%% saiu%% compilar_jogo compilar_driver (%dx%d; guarda por parte %d, contagem %d)\n",W,H,rule,stats);
 while(fscanf(f,"%39s %d %d %d %d %d",it.name,&targets,&data,&it.drv,&it.cost,&it.n)==6){
  if(it.n>MAXB||targets<1||targets>2)return 1;
  for(int i=0;i<it.n;i++)if(fscanf(f,"%d %d",&it.b[i].b,&it.b[i].t)!=2)return 1;
  const int no=at++,plain=!strcmp(it.name,"nada");if(no<first&&!plain)continue;
  pipe_t pp[2];const int kinds=it.drv?2:1;if(!make(dir,&it,targets,0,pp)||(it.drv&&!make(dir,&it,targets,1,pp+1))){say("%d %s nao compilou\n",no,it.name);bad++;continue;}
  if(plain&&targets==1)for(const double s=now();now()-s<1.5;)if(draw(pp,1,64)<0)break;    /* the GPU up to its speed first */
  for(int d=0;d<(data?3:1);d++){
   uint32_t x=88172645u;for(int i=0;i<16384;i++){x^=x<<13;x^=x>>17;x^=x<<5;uv[i]=d==2?(float)(x>>8)/16777216.0f:(float)d;}
   for(int i=0;i<1<<18;i++){x^=x<<13;x^=x>>17;x^=x<<5;bv[i]=d==2?(float)(x>>8)/16777216.0f:(float)d;}
   double ms[2][2]={{0}};static const int turn[4]={0,1,1,0};int fail=0,k[2]={0,0};
   for(int i=0;i<4&&!fail;i++)if(turn[i]<kinds){const double m=draw(&pp[turn[i]],targets,DRAWS);if(m<0)fail=1;ms[turn[i]][k[turn[i]]++]=m;}
   uint64_t c[2];if(!fail)count(&pp[0],targets,c);
   if(fail){say("%d %s dado %d: a GPU nao terminou\nFALHOU %d\n",no,it.name,d,no);_exit(3);}
   say("%d %s %d %d %.3f %.3f %.1f %d %d %.0f %.0f\n",no,it.name,targets,d,(ms[0][0]+ms[0][1])/2,kinds>1?(ms[1][0]+ms[1][1])/2:0,it.cost/100.0,stats?(int)(c[0]*100/(uint64_t)(W*H)):-1,exact?(int)(c[1]*100/(uint64_t)(W*H)):c[1]?100:0,pp[0].made,kinds>1?pp[1].made:0);
  }
  for(int i=0;i<kinds;i++){vkDestroyPipeline(dev,pp[i].p,NULL);vkDestroyPipelineLayout(dev,pp[i].l,NULL);vkDestroyDescriptorSetLayout(dev,pp[i].sl,NULL);}CK(vkResetDescriptorPool(dev,pool,0));
 }
 fclose(f);say("parte de %d a %d em %.0f s, %d nao compilaram\nFIM\n",first,at,now()-t0,bad);return 0;
}
