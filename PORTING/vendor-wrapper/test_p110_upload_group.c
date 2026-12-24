/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p110_upload_group.h (118.40.192) with the driver's own mc7_bc_upload.h and shaders on a real Vulkan implementation (lavapipe in
 * CI): a random run of what the host records around texture uploads (new images' barriers, uploads of every kind of texture, barriers between
 * them, the same texels written twice, a source buffer written on the way, copies between images, the game's own dispatches whose bound state
 * must survive) with the uploads grouped or not. Every byte of every image and of the dispatches' buffer goes to a file; the two must be equal.
 * lavapipe has no ASTC: such an image is made here as one of 16-byte texels, a texel for a block and a layer for a level, so its blocks are compared.
 * argv: out-file seed db(0/1) scratch-failure(0/1) and the SPIR-V of test_p110_game.comp and, twice, of test_p110_convert.comp. MC7_UP_GROUP=0/1 picks the way. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <pthread.h>
#include <limits.h>
#include <unistd.h>
#include <vulkan/vulkan.h>
#define CK(x) do{VkResult r_=(x);if(r_){printf("FAIL %s = %d (line %d)\n",#x,r_,__LINE__);exit(1);}}while(0)
#define CHECK(x) do{if(!(x)){printf("FAIL %s (line %d)\n",#x,__LINE__);exit(1);}}while(0)
/* What mc7_bc_upload.h takes from the rest of the driver. */
static int t_db;
static void t_log(const char *f,...){if(getenv("T_LOG")){va_list a;va_start(a,f);vprintf(f,a);va_end(a);puts("");}}
#define LOGI(...) t_log(__VA_ARGS__)
#define LOGE(...) do{printf("LOGE ");printf(__VA_ARGS__);puts("");}while(0)
struct p76_cache;
struct tracked_device { VkDevice device;VkPhysicalDevice physical;VkPhysicalDeviceMemoryProperties memory;bool bc_enabled,etc_enabled,astc_enabled,astc_decode_mode,astc_hdr_enabled,
    probe_etc_pending,r58_push_enabled;struct tracked_device *next; };
static struct tracked_device *devices;
static pthread_mutex_t memory_lock=PTHREAD_MUTEX_INITIALIZER;
static _Atomic(VkDevice) r44_astc_device,r35_etc_inplace_device,p40_fc_etc_device,p63_blit_device;
static atomic_uint r45_astc_modes,r45_astc_inplace,r42_etc_runtime_modes,p40_fc_etc_blit_modes,p26_scratch_pressure;
static _Thread_local unsigned mc7_dt_flags;
enum { MC7_DT_SETS=1,MC7_DT_PIPE=2,MC7_DT_PC=4 };
static bool nx_compat_mode(void){return true;}
static bool mc7_cv2_texture_profile(const char *b){(void)b;return true;}
static bool p1_title(const char *t){return !strcmp(t,t_db?"/010035F022078000":"/0100C49025D3E000");}
static bool p1_new_host(const char *b){(void)b;return true;}
static bool p40_frame_host(const char *b){(void)b;return true;}
static bool mc7_db114_tex(void){return false;}
static bool p93_astc_narrow(const char *a,bool b,bool c,bool d){(void)a;(void)b;(void)c;(void)d;return false;}
static int mc7_dt_on(void){return 0;}
static uint64_t mc7_dt_now(void){return 0;}
static void mc7_dt_call(int a,uint64_t b){(void)a;(void)b;}
static uint64_t r101_now_us(void){return 0;}
static void p22_thread_policy(void){}
static void p23_cmd_sample(uint64_t a,VkResult r){(void)a;(void)r;}
static void mc7_d75_props(VkDevice d){(void)d;}
static void mc7_lg_tick(VkDevice d){(void)d;}
static void mc7_sd_init(VkDevice d){(void)d;}
static void mc7_fs_begin(VkDevice d,VkCommandBuffer c,const void *b){(void)d;(void)c;(void)b;}
static void mc7_tp_begin(VkDevice d,VkCommandBuffer c,const void *b){(void)d;(void)c;(void)b;}
static void mc7_fs_forget(VkImage i){(void)i;}
static void mc7_fs_note(VkDevice d,VkImage i,const VkImageCreateInfo *c){(void)d;(void)i;(void)c;}
static void mc7_ld_view(const void *c){(void)c;}
static void mc7_lg_view(const void *c){(void)c;}
/* The device's own commands, counted. */
static unsigned long n_bar,n_disp,n_b2i,n_i2i;static int t_fail;
static PFN_vkCmdPipelineBarrier real_bar;static PFN_vkCmdDispatch real_disp;static PFN_vkCmdCopyBufferToImage real_b2i;static PFN_vkCmdCopyImage real_i2i;
static VKAPI_ATTR void VKAPI_CALL c_bar(VkCommandBuffer cb,VkPipelineStageFlags s,VkPipelineStageFlags d,VkDependencyFlags f,uint32_t nm,const VkMemoryBarrier *m,uint32_t nb,
    const VkBufferMemoryBarrier *b,uint32_t ni,const VkImageMemoryBarrier *i){n_bar++;real_bar(cb,s,d,f,nm,m,nb,b,ni,i);}
static VKAPI_ATTR void VKAPI_CALL c_disp(VkCommandBuffer cb,uint32_t x,uint32_t y,uint32_t z){n_disp++;real_disp(cb,x,y,z);}
static struct { VkImage i;uint32_t layers; } blk[256];static unsigned nblk;
static bool is_astc(VkFormat f){return f>=VK_FORMAT_ASTC_4x4_UNORM_BLOCK&&f<=VK_FORMAT_ASTC_4x4_SRGB_BLOCK;}
static VkBufferImageCopy blocks(VkImage i,VkBufferImageCopy r){
    for(unsigned k=0;k<nblk;k++)if(blk[k].i==i){
        r.bufferRowLength=(r.bufferRowLength+3)/4;r.bufferImageHeight=(r.bufferImageHeight+3)/4;r.imageOffset.x/=4;r.imageOffset.y/=4;
        r.imageExtent.width=(r.imageExtent.width+3)/4;r.imageExtent.height=(r.imageExtent.height+3)/4;
        r.imageSubresource.baseArrayLayer+=r.imageSubresource.mipLevel*blk[k].layers;r.imageSubresource.mipLevel=0;}
    return r;}
static VKAPI_ATTR void VKAPI_CALL c_b2i(VkCommandBuffer cb,VkBuffer b,VkImage i,VkImageLayout l,uint32_t n,const VkBufferImageCopy *r){
    VkBufferImageCopy v[256];CHECK(n<=256);n_b2i++;for(uint32_t k=0;k<n;k++)v[k]=blocks(i,r[k]);real_b2i(cb,b,i,l,n,v);}
static VKAPI_ATTR void VKAPI_CALL c_i2i(VkCommandBuffer cb,VkImage a,VkImageLayout la,VkImage b,VkImageLayout lb,uint32_t n,const VkImageCopy *r){
    VkImageCopy v[64];CHECK(n<=64);n_i2i++;
    for(uint32_t k=0;k<n;k++){
        const VkBufferImageCopy s=blocks(a,(VkBufferImageCopy){.imageSubresource=r[k].srcSubresource,.imageOffset=r[k].srcOffset,.imageExtent=r[k].extent}),
            d=blocks(b,(VkBufferImageCopy){.imageSubresource=r[k].dstSubresource,.imageOffset=r[k].dstOffset,.imageExtent=r[k].extent});
        v[k]=(VkImageCopy){s.imageSubresource,s.imageOffset,d.imageSubresource,d.imageOffset,s.imageExtent};}
    real_i2i(cb,a,la,b,lb,n,v);}
static VKAPI_ATTR VkResult VKAPI_CALL c_image(VkDevice d,const VkImageCreateInfo *i,const VkAllocationCallbacks *a,VkImage *o){
    if(!is_astc(i->format))return vkCreateImage(d,i,a,o);
    VkImageCreateInfo c=*i;c.pNext=NULL;c.format=VK_FORMAT_R32G32B32A32_UINT;c.extent.width=(c.extent.width+3)/4;c.extent.height=(c.extent.height+3)/4;c.arrayLayers*=c.mipLevels;c.mipLevels=1;
    VkResult r=vkCreateImage(d,&c,a,o);if(!r){CHECK(nblk<256);blk[nblk].i=*o;blk[nblk++].layers=i->arrayLayers;}return r;}
static VKAPI_ATTR VkResult VKAPI_CALL c_ifp(VkPhysicalDevice p,VkFormat f,VkImageType t,VkImageTiling g,VkImageUsageFlags u,VkImageCreateFlags c,VkImageFormatProperties *o){
    return vkGetPhysicalDeviceImageFormatProperties(p,is_astc(f)?VK_FORMAT_R8G8B8A8_UNORM:f,t,g,u,c,o);}
static uint32_t *t_conv[2];static size_t t_convn[2];
static VKAPI_ATTR VkResult VKAPI_CALL c_shader(VkDevice d,const VkShaderModuleCreateInfo *i,const VkAllocationCallbacks *a,VkShaderModule *o);
static PFN_vkVoidFunction r56_cached_proc(VkDevice d,const char *n){
    PFN_vkVoidFunction f=vkGetDeviceProcAddr(d,n);
    if(!strcmp(n,"vkCmdPipelineBarrier")){real_bar=(PFN_vkCmdPipelineBarrier)f;return (PFN_vkVoidFunction)c_bar;}
    if(!strcmp(n,"vkCmdDispatch")){real_disp=(PFN_vkCmdDispatch)f;return (PFN_vkVoidFunction)c_disp;}
    if(!strcmp(n,"vkCmdCopyBufferToImage")){real_b2i=(PFN_vkCmdCopyBufferToImage)f;return (PFN_vkVoidFunction)c_b2i;}
    if(!strcmp(n,"vkCmdCopyImage")){real_i2i=(PFN_vkCmdCopyImage)f;return (PFN_vkVoidFunction)c_i2i;}
    if(!strcmp(n,"vkCreateImage"))return (PFN_vkVoidFunction)c_image;
    if(!strcmp(n,"vkCreateShaderModule")&&t_conv[0])return (PFN_vkVoidFunction)c_shader;
    return f;}
static VkResult p76_compute_call(PFN_vkCreateComputePipelines f,VkDevice d,VkPipelineCache c,uint32_t n,const VkComputePipelineCreateInfo *i,const VkAllocationCallbacks *a,VkPipeline *p){return f(d,c,n,i,a,p);}
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "mc7_bc_upload.h"
static bool r32_etc_device(VkDevice dev,VkPhysicalDevice *pd){(void)dev;if(pd)*pd=devices->physical;return false;}
static void mc7_tw_created(VkDevice d,const VkBufferViewCreateInfo *c,VkBufferView v){(void)d;(void)c;(void)v;}
static void p40_push_pools_reset(struct bc_cmd *c){(void)c;}
static void p40_push_pools_free(struct bc_cmd *c){(void)c;}
#include "mc7_etc_copy_guard.h"
/* argv[4]: every other group gets no scratch, an upload on its own always does */
static VkResult t_group_scratch(struct bc_cmd *c,struct bc_device *d,uint64_t n,struct bc_temp **o){
    static unsigned k;return t_fail&&k++%2?VK_ERROR_OUT_OF_DEVICE_MEMORY:bc_temp_alloc(c,d,n,o);}
#define bc_temp_alloc t_group_scratch
#include "mc7_p111_overlap.h"
#include "mc7_p110_upload_group.h"
#undef bc_temp_alloc
#pragma GCC diagnostic pop

/* test_p110_convert.comp in place of a converter, unless the real ones were asked for (they take lavapipe minutes to compile). */
static VKAPI_ATTR VkResult VKAPI_CALL c_shader(VkDevice d,const VkShaderModuleCreateInfo *i,const VkAllocationCallbacks *a,VkShaderModule *o){
    const bool texels=i->pCode==panvk_bc_s3tc_spv||i->pCode==panvk_bc_rgtc_spv||i->pCode==panvk_bc_bc6_spv||i->pCode==panvk_bc_bc7_spv;
    VkShaderModuleCreateInfo c=*i;c.pCode=t_conv[texels];c.codeSize=t_convn[texels];return vkCreateShaderModule(d,&c,a,o);}
static uint64_t rng;
static uint32_t rnd(uint32_t n){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return (uint32_t)((rng>>20)%n);}
/* As intercept_device + bridge_gdpa do for these names. */
static PFN_vkVoidFunction get(VkDevice dev,const char *n){
    PFN_vkVoidFunction f=r56_cached_proc(dev,n);
    CHECK(f);
#define REC(name,mine,slot) if(!strcmp(n,#name)){atomic_store(&slot,(PFN_##name)f);f=(PFN_vkVoidFunction)mine;}
    REC(vkCmdBindPipeline,bc_bind,bc_native_bind) REC(vkCmdBindDescriptorSets,bc_sets,bc_native_sets) REC(vkCmdPushConstants,bc_push,bc_native_push)
    if(!strcmp(n,"vkBeginCommandBuffer"))f=(PFN_vkVoidFunction)bc_begin;
    REC(vkEndCommandBuffer,bc_end,bc_native_end) REC(vkCmdCopyBufferToImage,bc_copy,bc_native_copy)
    REC(vkCmdCopyImage,r32_copy_image,r32_native_copy_image)
#undef REC
    return p110_route(dev,n,p111_route(n,f));
}
static VkDevice dev;static VkPhysicalDeviceMemoryProperties mp;
static VkDeviceMemory mem_for(VkMemoryRequirements q,VkMemoryPropertyFlags want){
    for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((q.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&want)==want){
        VkMemoryAllocateInfo a={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=q.size,.memoryTypeIndex=i};VkDeviceMemory m;CK(vkAllocateMemory(dev,&a,NULL,&m));return m;}
    printf("FAIL no memory type\n");exit(1);
}
static VkBuffer buffer(VkDeviceSize n,uint8_t **p){
    VkBufferCreateInfo i={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=n,.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkBuffer b;CK(vkCreateBuffer(dev,&i,NULL,&b));VkMemoryRequirements q;vkGetBufferMemoryRequirements(dev,b,&q);
    VkDeviceMemory m=mem_for(q,VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);CK(vkBindBufferMemory(dev,b,m,0));CK(vkMapMemory(dev,m,0,VK_WHOLE_SIZE,0,(void **)p));
    return b;
}
struct img { VkImage i;VkFormat f;uint32_t w,h,d,levels,layers,block,bw;bool made; };
static uint32_t mip(uint32_t v,uint32_t l){return v>>l?v>>l:1;}
static void *load(const char *p,size_t *n){FILE *f=fopen(p,"rb");if(!f){printf("cannot read %s\n",p);exit(2);}fseek(f,0,SEEK_END);*n=(size_t)ftell(f);rewind(f);void *b=malloc(*n);CHECK(fread(b,1,*n,f)==*n);fclose(f);return b;}
enum { IMGS=60,SRC=48<<20 };
static VKAPI_ATTR void VKAPI_CALL no_command(VkCommandBuffer cb){(void)cb;CHECK(!"called");}
int main(int argc,char **argv){
    if(argc!=6&&argc!=8){printf("usage: %s out seed db fail game.spv [blocks.spv texels.spv]\n",argv[0]);return 2;}
    if(argc==8)for(int k=0;k<2;k++)t_conv[k]=load(argv[6+k],&t_convn[k]);
    rng=strtoull(argv[2],NULL,0)*0x9e3779b97f4a7c15ull+1;t_db=atoi(argv[3]);const int fail=atoi(argv[4]);
    setenv("DM_TEMP","/tmp",1);setenv("DM_BUILD_COMMIT","b208b0cc8ca4",1);
    VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_3};
    VkInstanceCreateInfo ii={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.pApplicationInfo=&app};
    VkInstance inst;CK(vkCreateInstance(&ii,NULL,&inst));uint32_t np=1;VkPhysicalDevice pd;vkEnumeratePhysicalDevices(inst,&np,&pd);CHECK(np);
    vkGetPhysicalDeviceMemoryProperties(pd,&mp);
    float prio=1;VkDeviceQueueCreateInfo qi={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueCount=1,.pQueuePriorities=&prio};
    VkDeviceCreateInfo di={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qi};
    CK(vkCreateDevice(pd,&di,NULL,&dev));VkQueue q;vkGetDeviceQueue(dev,0,0,&q);
    struct tracked_device td={.device=dev,.physical=pd,.memory=mp,.bc_enabled=true,.astc_enabled=true};devices=&td;
    atomic_store(&r44_astc_device,dev);atomic_store(&r45_astc_modes,0x35fu);atomic_store(&r45_astc_inplace,0x35fu);
    atomic_store(&bc_native_format,vkGetPhysicalDeviceFormatProperties);atomic_store(&bc_native_image_format,c_ifp);
    atomic_store(&bc_native_format2,vkGetPhysicalDeviceFormatProperties2);
    PFN_vkCmdCopyBufferToImage up=(PFN_vkCmdCopyBufferToImage)get(dev,"vkCmdCopyBufferToImage");
    PFN_vkCmdPipelineBarrier bar=(PFN_vkCmdPipelineBarrier)get(dev,"vkCmdPipelineBarrier");
    PFN_vkCmdCopyBuffer copy=(PFN_vkCmdCopyBuffer)get(dev,"vkCmdCopyBuffer");
    PFN_vkCmdCopyImage ci2i=(PFN_vkCmdCopyImage)get(dev,"vkCmdCopyImage");
    PFN_vkCmdBindPipeline bind=(PFN_vkCmdBindPipeline)get(dev,"vkCmdBindPipeline");
    PFN_vkCmdBindDescriptorSets sets=(PFN_vkCmdBindDescriptorSets)get(dev,"vkCmdBindDescriptorSets");
    PFN_vkCmdPushConstants push=(PFN_vkCmdPushConstants)get(dev,"vkCmdPushConstants");
    PFN_vkCmdDispatch disp=(PFN_vkCmdDispatch)get(dev,"vkCmdDispatch");
    PFN_vkBeginCommandBuffer begin=(PFN_vkBeginCommandBuffer)get(dev,"vkBeginCommandBuffer");PFN_vkEndCommandBuffer end=(PFN_vkEndCommandBuffer)get(dev,"vkEndCommandBuffer");
    /* P121: the GPU's times of the groups, which change nothing */
    VkPhysicalDeviceProperties lim;vkGetPhysicalDeviceProperties(pd,&lim);
    p121_start(dev,lim.limits.timestampPeriod,vkCreateQueryPool,vkDestroyQueryPool,vkGetQueryPoolResults,vkCmdResetQueryPool,vkCmdWriteTimestamp);CHECK(atomic_load(&p121_ready));
    CHECK(get(dev,"vkCmdDraw")&&get(dev,"vkCmdSetViewport")&&!atomic_load(&p110_off));
    /* T_NAMES: every vkCmd* there is, one a line. The phone's Vulkan loader asks for all of them (192 turned itself off at the first one it did not know). */
    const char *nf=getenv("T_NAMES");
    if(nf){
        FILE *f=fopen(nf,"r");char n[128];unsigned k=0;CHECK(f);
        while(fscanf(f,"%127s",n)==1){k++;
            PFN_vkVoidFunction g=vkGetDeviceProcAddr(dev,n)?get(dev,n):p110_route(dev,n,p111_route(n,(PFN_vkVoidFunction)no_command));
            CHECK(g&&(p110_on()==!!strcmp(getenv("MC7_UP_GROUP")?getenv("MC7_UP_GROUP"):"1","0")));
            if(p110_on()&&!p110_free_of_uploads(n))CHECK(g!=(PFN_vkVoidFunction)no_command);
        }
        fclose(f);CHECK(k>=250&&!atomic_load(&p110_off)&&!atomic_load(&p111_off));
    }
    uint8_t *src_p,*src2_p,*game_p;VkBuffer src=buffer(SRC,&src_p),src2=buffer(4<<20,&src2_p),game=buffer(4096,&game_p);
    for(size_t i=0;i<SRC;i+=4){uint32_t v=(uint32_t)rng*2654435761u;rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;memcpy(src_p+i,&v,4);}
    for(size_t i=0;i<4<<20;i++)src2_p[i]=(uint8_t)(i*7+(i>>9));
    memset(game_p,0,4096);
    /* the game's compute pass */
    size_t sn;uint32_t *spv=load(argv[5],&sn);VkShaderModuleCreateInfo smi={.sType=VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,.codeSize=sn,.pCode=spv};VkShaderModule sm;CK(vkCreateShaderModule(dev,&smi,NULL,&sm));
    VkDescriptorSetLayoutBinding lb={.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.descriptorCount=1,.stageFlags=VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo li={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,.bindingCount=1,.pBindings=&lb};VkDescriptorSetLayout sl;CK(vkCreateDescriptorSetLayout(dev,&li,NULL,&sl));
    VkPushConstantRange pr={VK_SHADER_STAGE_COMPUTE_BIT,0,4};
    VkPipelineLayoutCreateInfo pli={.sType=VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,.setLayoutCount=1,.pSetLayouts=&sl,.pushConstantRangeCount=1,.pPushConstantRanges=&pr};VkPipelineLayout pl;CK(vkCreatePipelineLayout(dev,&pli,NULL,&pl));
    VkComputePipelineCreateInfo cpi={.sType=VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,.stage={.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,.stage=VK_SHADER_STAGE_COMPUTE_BIT,.module=sm,.pName="main"},.layout=pl};
    VkPipeline pipe;CK(vkCreateComputePipelines(dev,VK_NULL_HANDLE,1,&cpi,NULL,&pipe));
    VkDescriptorPoolSize ps={VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};VkDescriptorPoolCreateInfo dpi={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,.maxSets=1,.poolSizeCount=1,.pPoolSizes=&ps};VkDescriptorPool dp;CK(vkCreateDescriptorPool(dev,&dpi,NULL,&dp));
    VkDescriptorSetAllocateInfo dai={.sType=VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,.descriptorPool=dp,.descriptorSetCount=1,.pSetLayouts=&sl};VkDescriptorSet ds;CK(vkAllocateDescriptorSets(dev,&dai,&ds));
    VkDescriptorBufferInfo dbi={game,0,VK_WHOLE_SIZE};VkWriteDescriptorSet wr={.sType=VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,.dstSet=ds,.descriptorCount=1,.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,.pBufferInfo=&dbi};vkUpdateDescriptorSets(dev,1,&wr,0,NULL);
    /* the textures */
    static const struct {VkFormat f;uint32_t block,bw;} kinds[]={{VK_FORMAT_BC1_RGBA_UNORM_BLOCK,8,4},{VK_FORMAT_BC1_RGB_SRGB_BLOCK,8,4},{VK_FORMAT_BC3_SRGB_BLOCK,16,4},{VK_FORMAT_BC4_UNORM_BLOCK,8,4},
        {VK_FORMAT_BC5_UNORM_BLOCK,16,4},{VK_FORMAT_BC7_UNORM_BLOCK,16,4},{VK_FORMAT_BC7_SRGB_BLOCK,16,4},{VK_FORMAT_BC5_SNORM_BLOCK,16,4},{VK_FORMAT_BC4_SNORM_BLOCK,8,4},{VK_FORMAT_R8G8B8A8_UNORM,4,1},{VK_FORMAT_R8_UNORM,1,1}};
    static struct img im[IMGS];static unsigned per_kind[11];
    for(int i=0;i<IMGS;i++){
        unsigned k=rnd(11);struct img *m=&im[i];
        *m=(struct img){.f=kinds[k].f,.block=kinds[k].block,.bw=kinds[k].bw,.w=4u<<rnd(7),.h=4u<<rnd(7),.d=1,.layers=rnd(3)?1:1+rnd(6)};
        if(!rnd(4)){m->w=1+rnd(180);m->h=1+rnd(90);}
        if(!rnd(12)&&kinds[k].bw==1){m->d=4;m->layers=1;}
        uint32_t s=m->w>m->h?m->w:m->h;m->levels=1;while(s>>m->levels&&m->levels<8)m->levels++;
        VkImageCreateInfo c={.sType=VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,.imageType=m->d>1?VK_IMAGE_TYPE_3D:VK_IMAGE_TYPE_2D,.format=m->f,.extent={m->w,m->h,m->d},.mipLevels=m->levels,.arrayLayers=m->layers,
            .samples=VK_SAMPLE_COUNT_1_BIT,.usage=VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT};
        VkResult r=bc_create_image(dev,&c,NULL,&m->i);
        if(r){printf("FAIL image format %d = %d\n",m->f,r);return 1;}
        VkMemoryRequirements mr;vkGetImageMemoryRequirements(dev,m->i,&mr);CK(vkBindImageMemory(dev,m->i,mem_for(mr,0),0));per_kind[k]++;
    }
    VkCommandPoolCreateInfo cp={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT};VkCommandPool pool;CK(vkCreateCommandPool(dev,&cp,NULL,&pool));
    VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.commandBufferCount=1};VkCommandBuffer cb;CK(bc_alloc_cmd(dev,&ca,&cb));
    VkCommandBufferBeginInfo bi={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    const VkMemoryBarrier full={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT};
#define BAR() bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&full,0,NULL,0,NULL)
    unsigned long uploads=0,copies=0;uint32_t game_n=0;
    t_fail=fail;
    for(int part=0;part<4;part++){
        /* a recording given up half way must leave nothing behind */
        if(part==2){CK(begin(cb,&bi));VkBufferImageCopy z={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={im[0].w,im[0].h,1}};
            VkImageMemoryBarrier b0={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.dstAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.oldLayout=VK_IMAGE_LAYOUT_GENERAL,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.image=im[0].i,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,VK_REMAINING_MIP_LEVELS,0,VK_REMAINING_ARRAY_LAYERS}};
            bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b0);
            up(cb,src,im[0].i,VK_IMAGE_LAYOUT_GENERAL,1,&z);CK(bc_reset(cb,0));CHECK(!atomic_load(&p110_open));}
        CK(begin(cb,&bi));
        bind(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pipe);sets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&ds,0,NULL);
        uint32_t k=rnd(1000);push(cb,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&k);
        BAR();
        for(int op=0;op<900;op++){
            const uint32_t what=rnd(100);
            struct img *m=&im[rnd(IMGS)];
            if(!m->made){
                VkImageMemoryBarrier b={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT,
                    .oldLayout=VK_IMAGE_LAYOUT_UNDEFINED,.newLayout=VK_IMAGE_LAYOUT_GENERAL,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=m->i,
                    .subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,VK_REMAINING_MIP_LEVELS,0,VK_REMAINING_ARRAY_LAYERS}};
                bar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,NULL,0,NULL,1,&b);m->made=true;
                /* every texel once, as the host does for a new texture */
                for(uint32_t l=0;l<m->levels;l++)for(uint32_t y=0;y<m->layers;y++){
                    uint32_t w=mip(m->w,l),h=mip(m->h,l),d=mip(m->d,l),bx=(w+m->bw-1)/m->bw,by=(h+m->bw-1)/m->bw;
                    VkBufferImageCopy r={.bufferOffset=16*(VkDeviceSize)rnd((SRC-(1<<20))/16),.bufferRowLength=bx*m->bw,.bufferImageHeight=by*m->bw,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,l,y,1},.imageExtent={w,h,d}};
                    up(cb,src,m->i,VK_IMAGE_LAYOUT_GENERAL,1,&r);uploads++;
                    if(rnd(2))BAR();
                }
                BAR();
            }else if(what<76){
                /* the game's own copy: a part of a level, rows apart, one or more regions; then the host's barrier */
                VkBufferImageCopy r[4];uint32_t n=1+(rnd(6)==0?rnd(4):0);uint32_t l=rnd(m->levels);n=n>m->layers?m->layers:n;
                uint32_t w=mip(m->w,l),h=mip(m->h,l),x=0,y=0;
                if(w>8&&rnd(3)==0){x=4*rnd(w/4);w-=x;if(w>4&&rnd(2))w=4*(1+rnd(w/4));}
                if(h>8&&rnd(3)==0){y=4*rnd(h/4);h-=y;if(h>4&&rnd(2))h=4*(1+rnd(h/4));}
                uint32_t row=(w+3)/4*4+(rnd(4)?0:4*rnd(9)),first=rnd(m->layers-n+1);
                for(uint32_t j=0;j<n;j++)r[j]=(VkBufferImageCopy){.bufferOffset=16*(VkDeviceSize)rnd(((4<<20)-(1<<18))/16),.bufferRowLength=row,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,l,first+j,1},.imageOffset={(int32_t)x,(int32_t)y,0},.imageExtent={w,h,1}};
                up(cb,rnd(5)?src2:src,m->i,VK_IMAGE_LAYOUT_GENERAL,n,r);uploads++;
                BAR();   /* always: the next upload may write the same texels */
            }else if(what<80){
                VkBufferCopy v={16*(VkDeviceSize)rnd(1<<20),16*(VkDeviceSize)rnd(((4<<20)-65536)/16),65536};
                copy(cb,src,src2,1,&v);BAR();
            }else if(what<96){
                /* the game's copies from texture to texture, a few in a row and often from what the one before wrote */
                for(uint32_t j=0,t=1+rnd(12);j<t;j++){
                    uint32_t at=rnd(IMGS),z=0;
                    while(z<IMGS&&!(im[(at+z)%IMGS].made&&&im[(at+z)%IMGS]!=m&&im[(at+z)%IMGS].f==m->f&&im[(at+z)%IMGS].d==1))z++;
                    if(z==IMGS||m->d>1)break;
                    struct img *o=&im[(at+z)%IMGS];
                    const uint32_t l=rnd(m->levels),lo=rnd(o->levels),w0=mip(m->w,l),h0=mip(m->h,l),w1=mip(o->w,lo),h1=mip(o->h,lo);
                    uint32_t w=(w0<w1?w0:w1)&~3u,h=(h0<h1?h0:h1)&~3u;if(!w||!h)continue;
                    if(rnd(2)){w=4*(1+rnd(w/4));h=4*(1+rnd(h/4));}
                    const VkImageCopy v={{VK_IMAGE_ASPECT_COLOR_BIT,l,rnd(m->layers),1},{(int32_t)(4*rnd((w0-w)/4+1)),(int32_t)(4*rnd((h0-h)/4+1)),0},
                        {VK_IMAGE_ASPECT_COLOR_BIT,lo,rnd(o->layers),1},{(int32_t)(4*rnd((w1-w)/4+1)),(int32_t)(4*rnd((h1-h)/4+1)),0},{w,h,1}};
                    ci2i(cb,m->i,VK_IMAGE_LAYOUT_GENERAL,o->i,VK_IMAGE_LAYOUT_GENERAL,1,&v);BAR();copies++;
                    if(rnd(2))m=o;
                }
            }else{
                /* with what was bound before the uploads, or a new constant */
                if(rnd(2)){k=rnd(1000);push(cb,pl,VK_SHADER_STAGE_COMPUTE_BIT,0,4,&k);}
                disp(cb,1,1,1);game_n++;BAR();
            }
        }
        CK(end(cb));CHECK(!atomic_load(&p110_open));
        VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&cb};CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));
    }
    t_fail=0;CHECK(!fail||!atomic_load(&p110_groups)||atomic_load(&p110_alone));
    /* every image, as the device holds it */
    FILE *out=fopen(argv[1],"wb");CHECK(out);
    uint8_t *back_p;VkBuffer back=buffer(16<<20,&back_p);uint32_t shown=0;
    for(int i=0;i<IMGS;i++){
        struct img *m=&im[i];if(!m->made)continue;
        shown++;
        VkFormat nf=VK_FORMAT_UNDEFINED;for(const struct bc_image *b=bc_images[bc_image_bucket(m->i)];b;b=b->next)if(b->image==m->i)nf=b->etc_format?b->etc_format:b->native_format;
        for(uint32_t l=0;l<m->levels;l++){
            memset(back_p,0,16<<20);
            VkCommandBufferAllocateInfo c2=ca;VkCommandBuffer rc;CK(vkAllocateCommandBuffers(dev,&c2,&rc));CK(vkBeginCommandBuffer(rc,&bi));
            VkBufferImageCopy r={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,l,0,m->layers},.imageExtent={mip(m->w,l),mip(m->h,l),mip(m->d,l)}};
            r=blocks(m->i,r);
            vkCmdCopyImageToBuffer(rc,m->i,VK_IMAGE_LAYOUT_GENERAL,back,1,&r);
            CK(vkEndCommandBuffer(rc));VkSubmitInfo si={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&rc};CK(vkQueueSubmit(q,1,&si,VK_NULL_HANDLE));CK(vkQueueWaitIdle(q));vkFreeCommandBuffers(dev,pool,1,&rc);
            size_t n=(size_t)((mip(m->w,l)+3)/4)*((mip(m->h,l)+3)/4)*m->layers*mip(m->d,l)*(nf==VK_FORMAT_ASTC_4x4_UNORM_BLOCK||nf==VK_FORMAT_ASTC_4x4_SRGB_BLOCK?16:64);
            fprintf(out,"%d.%u %d:",i,l,nf);CHECK(fwrite(back_p,1,n,out)==n);
        }
    }
    CHECK(fwrite(game_p,1,4096,out)==4096);fclose(out);
    printf("%s seed %s %s%s: %lu uploads into %u images, %lu copies between them, %u game dispatches; device barriers %lu, dispatches %lu, uploads %lu, copies %lu; groups %llu, largest %llu, alone %llu\n",
        getenv("MC7_UP_GROUP"),argv[2],t_db?"DB":"FC",fail?" without group scratch":"",uploads,shown,copies,game_n,n_bar,n_disp,n_b2i,n_i2i,(unsigned long long)atomic_load(&p110_groups),(unsigned long long)atomic_load(&p110_largest),(unsigned long long)atomic_load(&p110_alone));
    uint64_t timed=0,spent=0;for(uint32_t i=0;i<p121.nrec;i++){timed+=p121.rec[i].uploads;spent+=p121.rec[i].g[0]+p121.rec[i].g[1]+p121.rec[i].g[2];CHECK(p121.rec[i].t1>=p121.rec[i].t0);}
    timed+=p121.uploads;spent+=p121.g[0]+p121.g[1]+p121.g[2];CHECK(p110_on()?timed&&spent:!timed);p121_stop(dev);CHECK(!atomic_load(&p121_ready));
    if(atomic_load(&bc_errors)){printf("FAIL %u rejected\n",atomic_load(&bc_errors));return 1;}
    bc_free_cmd(dev,pool,1,&cb);CHECK(!atomic_load(&bc_bytes));
    return 0;
}
