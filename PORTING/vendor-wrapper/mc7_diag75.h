/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.75): one run, every reading (Hogwarts by default).
 *
 * 1. Device facts the host does not log: the float controls (whether the
 *    driver flushes or keeps denormals, NaN and signed zero) and the buffer
 *    limits, once at the first command buffer.
 * 2. Fog volume scan: Hogwarts' volumetric fog lives in 3D RGBA16F images
 *    (28x16x64, written by compute). Every 20 s, all session, the first command
 *    buffer the host begins copies up to 8 float 3D images to a host buffer;
 *    the next tick counts NaN, infinity, negative and huge values per image
 *    (and which columns of the volume hold them) and writes the texels to
 *    Download/MC7/fog_<n>_<k>_<w>x<h>x<d>_f<format>.bin (<n>: file slot 1..20
 *    reused in turn: the files are the last 20 scans). The host keeps its
 *    images in GENERAL layout, so the copy reads them as they are.
 * 3. Light records: RGBA32 texel buffer views (107/109) are remembered; each
 *    light grid snapshot also dumps the newest four and summarizes them as
 *    7-vec4 light records (position / inverse radius, colour / falloff, ...).
 * MC7_FOG_SCAN=1 (118.40.76: opt-in; the 118.40.75 scans found no NaN or
 * infinity in the fog volumes). */
#pragma once

/* ---------- 1. device facts ---------- */
static void mc7_d75_props(VkDevice dev){
    static atomic_int done;
    if(atomic_exchange(&done,1))return;
    VkPhysicalDevice pd=VK_NULL_HANDLE;(void)r32_etc_device(dev,&pd);
    PFN_vkGetPhysicalDeviceProperties2 fn=atomic_load(&native_props2);
    if(!pd||!fn){LOGI("P41 device facts: no physical device");return;}
    VkPhysicalDeviceVulkan12Properties v12={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_PROPERTIES};
    VkPhysicalDeviceProperties2 p2={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,.pNext=&v12};
    fn(pd,&p2);
    const VkPhysicalDeviceLimits *L=&p2.properties.limits;
    LOGI("P41 device facts: float controls denorm independence %d rounding independence %d; fp32 denorm preserve %u flush %u, "
         "signed zero/inf/nan preserve %u, RTE %u RTZ %u; fp16 denorm preserve %u flush %u",
         (int)v12.denormBehaviorIndependence,(int)v12.roundingModeIndependence,v12.shaderDenormPreserveFloat32,v12.shaderDenormFlushToZeroFloat32,
         v12.shaderSignedZeroInfNanPreserveFloat32,v12.shaderRoundingModeRTEFloat32,v12.shaderRoundingModeRTZFloat32,
         v12.shaderDenormPreserveFloat16,v12.shaderDenormFlushToZeroFloat16);
    LOGI("P41 device facts: texel buffer elements %u, uniform range %u, storage range %u, texel offset align %llu, uniform align %llu, storage align %llu, "
         "push constants %u, compute shared %u, invocations %u",
         L->maxTexelBufferElements,L->maxUniformBufferRange,L->maxStorageBufferRange,(unsigned long long)L->minTexelBufferOffsetAlignment,
         (unsigned long long)L->minUniformBufferOffsetAlignment,(unsigned long long)L->minStorageBufferOffsetAlignment,
         L->maxPushConstantsSize,L->maxComputeSharedMemorySize,L->maxComputeWorkGroupInvocations);
}

/* ---------- 3. light records ---------- */
enum { MC7_LD_N=16 };
static struct { VkBuffer b; VkDeviceSize off,range; uint32_t fmt; uint64_t seq; } mc7_ld_views[MC7_LD_N];
static unsigned mc7_ld_nv;
static void mc7_ld_view(const VkBufferViewCreateInfo *ci){
    if(!ci||(ci->format!=VK_FORMAT_R32G32B32A32_SFLOAT&&ci->format!=VK_FORMAT_R32G32B32A32_UINT)||
       ci->range==VK_WHOLE_SIZE||ci->range<112||ci->range>(4u<<20)||!mc7_lg_on())return;
    pthread_mutex_lock(&mc7_lg_mu);
    unsigned i=0;
    for(;i<MC7_LD_N;i++)if(mc7_ld_views[i].b==ci->buffer&&mc7_ld_views[i].off==ci->offset&&mc7_ld_views[i].range==ci->range)break;
    if(i==MC7_LD_N)i=mc7_ld_nv++%MC7_LD_N;
    mc7_ld_views[i].b=ci->buffer;mc7_ld_views[i].off=ci->offset;mc7_ld_views[i].range=ci->range;
    mc7_ld_views[i].fmt=(uint32_t)ci->format;mc7_ld_views[i].seq=++mc7_lg_seq;
    pthread_mutex_unlock(&mc7_lg_mu);
}
static int mc7_d75_fclass(uint32_t u){   /* 0 zero, 1 denormal, 2 normal, 3 inf, 4 nan */
    uint32_t e=(u>>23)&255u,m=u&0x7fffffu;
    return e==255?(m?4:3):e?2:m?1:0;
}
static void mc7_ld_dump(VkDevice dev,unsigned n){
    struct { VkBuffer b; VkDeviceSize off,range; uint32_t fmt; uint64_t seq; } v[MC7_LD_N];
    pthread_mutex_lock(&mc7_lg_mu);memcpy(v,mc7_ld_views,sizeof(v));pthread_mutex_unlock(&mc7_lg_mu);
    /* the newest four */
    for(unsigned pick=0;pick<4;pick++){
        int best=-1;
        for(int i=0;i<MC7_LD_N;i++)if(v[i].b&&(best<0||v[i].seq>v[best].seq))best=i;
        if(best<0)break;
        const uint8_t *p=mc7_lg_ptr(dev,v[best].b,v[best].off,v[best].range);
        VkDeviceSize range=v[best].range;uint32_t fmt=v[best].fmt;v[best].b=VK_NULL_HANDLE;
        if(!p){LOGI("P41 light records %u.%u: view VkFormat %u range %llu not in a placed mapping",n,pick,fmt,(unsigned long long)range);continue;}
        uint32_t *w=malloc(range);if(!w)return;
        memcpy(w,p,range);
        uint32_t recs=(uint32_t)(range/112),cls[5]={0},bad_rec=0,zero_rec=0,inv_bad=0,inv_neg=0,inv_zero=0,spot=0,type[4]={0};
        float rmin=1e30f,rmax=0.0f,cmax=0.0f;
        for(uint32_t r=0;r<recs;r++){
            const uint32_t *q=w+(size_t)r*28;bool bad=false,zero=true;
            for(int k=0;k<28;k++){int c=mc7_d75_fclass(q[k]);cls[c]++;if(q[k])zero=false;if(c>=3&&k!=11)bad=true;}
            if(zero){zero_rec++;continue;}
            if(bad)bad_rec++;
            float inv;memcpy(&inv,&q[3],4);
            int ic=mc7_d75_fclass(q[3]);
            if(ic>=3||ic==1)inv_bad++;else if(inv<0.0f)inv_neg++;else if(inv==0.0f)inv_zero++;
            else if(inv>0.0f){float rr=1.0f/inv;if(rr<rmin)rmin=rr;if(rr>rmax)rmax=rr;}
            for(int k=4;k<7;k++){float c;memcpy(&c,&q[k],4);if(c==c&&c>cmax)cmax=c;}
            float sa;memcpy(&sa,&q[12],4);if(sa>-2.0f)spot++;
            type[q[11]&3u]++;
        }
        LOGI("P41 light records %u.%u: view VkFormat %u range %llu = %u records of 7 vec4: zero %u, with NaN/inf %u, inverse radius bad %u negative %u zero %u, "
             "radius %.1f..%.1f, colour max %.3g, spot %u, type 0|1|2|3 %u|%u|%u|%u; words zero %u denormal %u normal %u inf %u NaN %u",
             n,pick,fmt,(unsigned long long)range,recs,zero_rec,bad_rec,inv_bad,inv_neg,inv_zero,rmin<1e30f?rmin:0.0f,rmax,cmax,spot,
             type[0],type[1],type[2],type[3],cls[0],cls[1],cls[2],cls[3],cls[4]);
        char name[64];snprintf(name,sizeof(name),"lgrid_%u_rgba32_%u_f%u.bin",n,pick,fmt);
        mc7_lg_write(name,w,range);
        free(w);
    }
}

/* ---------- 2. fog volume scan ---------- */
enum { MC7_FS_N=64, MC7_FS_PICK=8, MC7_FS_BYTES=4u<<20 };
static struct mc7_fs_img { VkImage img; VkDevice dev; uint32_t w,h,d,fmt,usage; } mc7_fs_tab[MC7_FS_N];
static pthread_mutex_t mc7_fs_mu=PTHREAD_MUTEX_INITIALIZER;
static int mc7_fs_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_FOG_SCAN"),*b=getenv("DM_BUILD_COMMIT");
    if(!e&&!b&&!getenv("DM_TEMP"))return 0;
    v=e&&strcmp(e,"0")!=0;(void)b;
    atomic_store(&on,v);
    LOGI("P41 fog volume scan: %s (MC7_FOG_SCAN=0/1)",v?"on":"off");
    return v;
}
static uint32_t mc7_fs_bpp(uint32_t fmt){
    switch(fmt){
    case VK_FORMAT_R16G16B16A16_SFLOAT:return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT:return 16;
    case VK_FORMAT_R32_SFLOAT:case VK_FORMAT_B10G11R11_UFLOAT_PACK32:case VK_FORMAT_R16G16_SFLOAT:return 4;
    case VK_FORMAT_R16_SFLOAT:return 2;
    default:return 0;
    }
}
/* Creation publishes the first registered entry before the handle escapes.
 * Until then the disabled probe has no entries to remove. */
static atomic_bool mc7_fs_used;
static void mc7_fs_note(VkDevice dev,VkImage img,const VkImageCreateInfo *ci){
    if(!img||!ci||ci->imageType!=VK_IMAGE_TYPE_3D||!(ci->usage&VK_IMAGE_USAGE_TRANSFER_SRC_BIT)||ci->samples!=VK_SAMPLE_COUNT_1_BIT||
       !mc7_fs_bpp((uint32_t)ci->format)||!mc7_fs_on())return;
    pthread_mutex_lock(&mc7_fs_mu);
    for(int k=0;k<MC7_FS_N;k++)if(!mc7_fs_tab[k].img){
        atomic_store_explicit(&mc7_fs_used,true,memory_order_release);
        mc7_fs_tab[k]=(struct mc7_fs_img){img,dev,ci->extent.width,ci->extent.height,ci->extent.depth,(uint32_t)ci->format,ci->usage};break;}
    pthread_mutex_unlock(&mc7_fs_mu);
}
static void mc7_fs_forget(VkImage img){
    if(!img||!atomic_load_explicit(&mc7_fs_used,memory_order_acquire))return;
    pthread_mutex_lock(&mc7_fs_mu);
    for(int k=0;k<MC7_FS_N;k++)if(mc7_fs_tab[k].img==img)mc7_fs_tab[k].img=VK_NULL_HANDLE;
    pthread_mutex_unlock(&mc7_fs_mu);
}
static struct {
    VkDevice dev;VkBuffer buf;VkDeviceMemory mem;uint8_t *ptr;
    unsigned shot,pending,count;bool dead;
    struct { uint32_t w,h,d,fmt,usage; VkDeviceSize off; } pick[MC7_FS_PICK];
} mc7_fs;
static float mc7_fs_half(uint16_t h){
    uint32_t s=(uint32_t)(h>>15)<<31,e=(h>>10)&31u,m=h&1023u,u;
    if(e==31)u=s|0x7f800000u|(m<<13);
    else if(e)u=s|((e+112u)<<23)|(m<<13);
    else if(m){e=113;while(!(m&1024u)){m<<=1;e--;}u=s|(e<<23)|((m&1023u)<<13);}
    else u=s;
    float f;memcpy(&f,&u,4);return f;
}
static float mc7_fs_uf(uint32_t v,int mbits){   /* unsigned 11/10-bit float, 5-bit exponent */
    uint32_t e=(v>>mbits)&31u,m=v&((1u<<mbits)-1u);
    if(e==31)return m?__builtin_nanf(""):__builtin_inff();
    float f=e?ldexpf(1.0f+(float)m/(float)(1u<<mbits),(int)e-15):ldexpf((float)m/(float)(1u<<mbits),-14);
    return f;
}
static void mc7_fs_analyze(void){
    const uint32_t *done=(const uint32_t *)(mc7_fs.ptr+MC7_FS_BYTES-4);
    atomic_thread_fence(memory_order_seq_cst);
    if(*done!=mc7_fs.shot){
        if(++mc7_fs.pending>4){LOGI("P41 fog volume scan %u: the copies never ran (marker %08x); dropped",mc7_fs.shot,*done);mc7_fs.count=0;}
        else LOGI("P41 fog volume scan %u: copies not done yet (marker %08x)",mc7_fs.shot,*done);
        return;
    }
    for(unsigned k=0;k<mc7_fs.count;k++){
        uint32_t w=mc7_fs.pick[k].w,h=mc7_fs.pick[k].h,d=mc7_fs.pick[k].d,fmt=mc7_fs.pick[k].fmt,bpp=mc7_fs_bpp(fmt);
        const uint8_t *p=mc7_fs.ptr+mc7_fs.pick[k].off;
        uint64_t texels=(uint64_t)w*h*d,nan=0,inf=0,neg=0,huge=0,zero=0;
        unsigned chans=fmt==VK_FORMAT_R16G16B16A16_SFLOAT||fmt==VK_FORMAT_R32G32B32A32_SFLOAT?4:fmt==VK_FORMAT_B10G11R11_UFLOAT_PACK32?3:
                       fmt==VK_FORMAT_R16G16_SFLOAT?2:1;
        float mx[4]={0},mn[4]={0};
        uint32_t slice_bad[8]={0};
        char cols[300];int cl=0;unsigned ncol=0;
        static uint8_t colbad[65536];
        uint32_t ncols=w*h<=65536?w*h:65536;memset(colbad,0,ncols);
        for(uint64_t t=0;t<texels;t++){
            const uint8_t *q=p+t*bpp;float c[4]={0};
            if(fmt==VK_FORMAT_R16G16B16A16_SFLOAT||fmt==VK_FORMAT_R16G16_SFLOAT||fmt==VK_FORMAT_R16_SFLOAT){
                for(unsigned i=0;i<chans;i++){uint16_t hv;memcpy(&hv,q+2*i,2);c[i]=mc7_fs_half(hv);}
            }else if(fmt==VK_FORMAT_B10G11R11_UFLOAT_PACK32){
                uint32_t u;memcpy(&u,q,4);c[0]=mc7_fs_uf(u&2047u,6);c[1]=mc7_fs_uf((u>>11)&2047u,6);c[2]=mc7_fs_uf(u>>22,5);
            }else for(unsigned i=0;i<chans;i++)memcpy(&c[i],q+4*i,4);
            bool bad=false,allz=true;
            for(unsigned i=0;i<chans;i++){
                float v=c[i];
                if(v!=v){nan++;bad=true;continue;}
                if(__builtin_isinf(v)){inf++;bad=true;continue;}
                if(v!=0.0f)allz=false;
                if(v<0.0f)neg++;
                if(fabsf(v)>60000.0f)huge++;
                if(v>mx[i])mx[i]=v;if(v<mn[i])mn[i]=v;
            }
            if(allz)zero++;
            if(bad){
                uint32_t z=(uint32_t)(t/((uint64_t)w*h));slice_bad[z*8/d]++;
                uint32_t col=(uint32_t)(t%((uint64_t)w*h));
                if(col<ncols&&!colbad[col]){colbad[col]=1;ncol++;
                    if(cl<(int)sizeof(cols)-12)cl+=snprintf(cols+cl,sizeof(cols)-cl," %u,%u",col%w,col/w);}
            }
        }
        if(!cl)snprintf(cols,sizeof(cols)," -");
        LOGI("P41 fog volume scan %u.%u: %ux%ux%u VkFormat %u usage 0x%x: values NaN %llu inf %llu negative %llu huge %llu, all-zero texels %llu of %llu; "
             "max %.4g %.4g %.4g %.4g min %.4g %.4g %.4g %.4g; bad texels by depth eighth %u|%u|%u|%u|%u|%u|%u|%u; columns with them %u:%s",
             mc7_fs.shot,k,w,h,d,fmt,mc7_fs.pick[k].usage,(unsigned long long)nan,(unsigned long long)inf,(unsigned long long)neg,(unsigned long long)huge,
             (unsigned long long)zero,(unsigned long long)texels,mx[0],mx[1],mx[2],mx[3],mn[0],mn[1],mn[2],mn[3],
             slice_bad[0],slice_bad[1],slice_bad[2],slice_bad[3],slice_bad[4],slice_bad[5],slice_bad[6],slice_bad[7],ncol,cols);
        char name[96];snprintf(name,sizeof(name),"fog_%u_%u_%ux%ux%u_f%u.bin",(mc7_fs.shot-1)%20+1,k,w,h,d,fmt);
        mc7_lg_write(name,p,(size_t)(texels*bpp));
    }
    mc7_fs.count=0;mc7_fs.pending=0;
}
/* After the host's vkBeginCommandBuffer succeeded (a primary command buffer, no pass open). */
static atomic_uint mc7_fs_calls;static _Atomic int64_t mc7_fs_next_ms;
static void mc7_fs_begin(VkDevice dev,VkCommandBuffer cb,const VkCommandBufferBeginInfo *bi){
    if((atomic_fetch_add_explicit(&mc7_fs_calls,1,memory_order_relaxed)&63u)||!bi||bi->pInheritanceInfo||!mc7_fs_on())return;
    struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);int64_t now=(int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
    int64_t due=atomic_load(&mc7_fs_next_ms);
    if(!due){atomic_store(&mc7_fs_next_ms,now+20000);return;}
    if(now<due)return;
    if(pthread_mutex_trylock(&mc7_fs_mu))return;
    atomic_store(&mc7_fs_next_ms,now+20000);
    if(mc7_fs.count){mc7_fs_analyze();if(mc7_fs.count){pthread_mutex_unlock(&mc7_fs_mu);return;}}
    if(mc7_fs.dead||(mc7_fs.dev&&mc7_fs.dev!=dev)){pthread_mutex_unlock(&mc7_fs_mu);return;}
#define FSG(type,var,name) type var=(type)vendor_device_proc(dev,name)
    FSG(PFN_vkCmdPipelineBarrier,cbar,"vkCmdPipelineBarrier");FSG(PFN_vkCmdCopyImageToBuffer,ccopy,"vkCmdCopyImageToBuffer");
    FSG(PFN_vkCmdFillBuffer,cfill,"vkCmdFillBuffer");
#undef FSG
    if(!cbar||!ccopy||!cfill){pthread_mutex_unlock(&mc7_fs_mu);return;}
    if(!mc7_fs.buf){
        VkPhysicalDeviceMemoryProperties mp;bool have=false;
        pthread_mutex_lock(&memory_lock);
        for(struct tracked_device *d=devices;d;d=d->next)if(d->device==dev){mp=d->memory;have=true;break;}
        pthread_mutex_unlock(&memory_lock);
#define FSG(type,var,name) type var=(type)vendor_device_proc(dev,name)
        FSG(PFN_vkCreateBuffer,mkbuf,"vkCreateBuffer");FSG(PFN_vkGetBufferMemoryRequirements,req,"vkGetBufferMemoryRequirements");
        FSG(PFN_vkAllocateMemory,alloc,"vkAllocateMemory");FSG(PFN_vkBindBufferMemory,bindm,"vkBindBufferMemory");FSG(PFN_vkMapMemory,mapm,"vkMapMemory");
#undef FSG
        const char *why=NULL;VkResult r=VK_SUCCESS;void *ptr=NULL;
        if(!have||!mkbuf||!req||!alloc||!bindm||!mapm)why="entry points";
        VkBufferCreateInfo bci={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=MC7_FS_BYTES,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
        if(!why&&(r=mkbuf(dev,&bci,NULL,&mc7_fs.buf)))why="buffer";
        if(!why){
            VkMemoryRequirements mr;req(dev,mc7_fs.buf,&mr);uint32_t type=UINT32_MAX;
            VkMemoryPropertyFlags need=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
            for(uint32_t i=0;i<mp.memoryTypeCount;i++)if((mr.memoryTypeBits&(1u<<i))&&(mp.memoryTypes[i].propertyFlags&need)==need){type=i;break;}
            VkMemoryAllocateInfo mai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=mr.size,.memoryTypeIndex=type};
            if(type==UINT32_MAX)why="memory type";
            else if((r=alloc(dev,&mai,NULL,&mc7_fs.mem))||(r=bindm(dev,mc7_fs.buf,mc7_fs.mem,0))||(r=mapm(dev,mc7_fs.mem,0,VK_WHOLE_SIZE,0,&ptr))||!ptr)why="memory";
        }
        if(why){LOGI("P41 fog volume scan not run: %s (%d)",why,r);mc7_fs.dead=true;pthread_mutex_unlock(&mc7_fs_mu);return;}
        mc7_fs.ptr=(uint8_t *)ptr;mc7_fs.dev=dev;
    }
    /* pick: storage volumes first (the fog), then the largest (the table is ours: mc7_fs_mu held) */
    VkDeviceSize off=0;unsigned np=0;VkImage imgs[MC7_FS_PICK];bool taken[MC7_FS_N]={false};
    for(unsigned pass=0;pass<2;pass++)
        while(np<MC7_FS_PICK){
            int best=-1;uint64_t bb=0;
            for(int k=0;k<MC7_FS_N;k++){
                const struct mc7_fs_img *e=&mc7_fs_tab[k];
                if(taken[k]||!e->img||e->dev!=dev||((e->usage&VK_IMAGE_USAGE_STORAGE_BIT)!=0)!=(pass==0))continue;
                uint64_t bytes=(uint64_t)e->w*e->h*e->d*mc7_fs_bpp(e->fmt);
                if(bytes>bb){bb=bytes;best=k;}
            }
            if(best<0)break;
            taken[best]=true;
            if(off+bb+256>MC7_FS_BYTES-256)continue;
            const struct mc7_fs_img *e=&mc7_fs_tab[best];
            imgs[np]=e->img;
            mc7_fs.pick[np].w=e->w;mc7_fs.pick[np].h=e->h;mc7_fs.pick[np].d=e->d;mc7_fs.pick[np].fmt=e->fmt;
            mc7_fs.pick[np].usage=e->usage;mc7_fs.pick[np].off=off;
            off=(off+bb+255)&~(VkDeviceSize)255;np++;
        }
    if(!np){pthread_mutex_unlock(&mc7_fs_mu);return;}
    mc7_fs.shot++;mc7_fs.count=np;mc7_fs.pending=0;
    *(volatile uint32_t *)(mc7_fs.ptr+MC7_FS_BYTES-4)=0;
    VkMemoryBarrier before={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT|VK_ACCESS_TRANSFER_WRITE_BIT};
    cbar(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&before,0,NULL,0,NULL);
    for(unsigned k=0;k<np;k++){
        VkBufferImageCopy rg={.bufferOffset=mc7_fs.pick[k].off,.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},
            .imageExtent={mc7_fs.pick[k].w,mc7_fs.pick[k].h,mc7_fs.pick[k].d}};
        ccopy(cb,imgs[k],VK_IMAGE_LAYOUT_GENERAL,mc7_fs.buf,1,&rg);
    }
    VkMemoryBarrier mid={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT};
    cbar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&mid,0,NULL,0,NULL);
    cfill(cb,mc7_fs.buf,MC7_FS_BYTES-4,4,mc7_fs.shot);
    VkMemoryBarrier after={.sType=VK_STRUCTURE_TYPE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT,.dstAccessMask=VK_ACCESS_HOST_READ_BIT|VK_ACCESS_MEMORY_READ_BIT};
    cbar(cb,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT|VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&after,0,NULL,0,NULL);
    LOGI("P41 fog volume scan %u: %u volumes copied at the start of a command buffer",mc7_fs.shot,np);
    pthread_mutex_unlock(&mc7_fs_mu);
}
