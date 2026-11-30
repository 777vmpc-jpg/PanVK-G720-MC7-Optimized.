/* SPDX-License-Identifier: GPL-3.0-or-later
 * Native opaque cache for the bridge's own compute pipelines, not game
 * pipelines. No compiler library, no bypass of GPU validation. */
#pragma once
#define R68_CACHE_MAX (4u*1024u*1024u)
struct r68_decode_cache { VkPipelineCache cache; int dir; VkPhysicalDeviceProperties props; };
static bool r68_cache_io(int fd,void *ptr,size_t n,bool write_mode){
    unsigned char *p=ptr;
    while(n){
        ssize_t k=write_mode?write(fd,p,n):read(fd,p,n);
        if(k<0&&errno==EINTR)continue;
        if(k<=0)return false;
        p+=k;n-=(size_t)k;
    }
    return true;
}
static bool r68_cache_header(const void *data,size_t n,const VkPhysicalDeviceProperties *p){
    VkPipelineCacheHeaderVersionOne h;
    if(n<sizeof(h)||n>R68_CACHE_MAX)return false;
    memcpy(&h,data,sizeof(h));
    return h.headerSize==sizeof(h)&&h.headerVersion==VK_PIPELINE_CACHE_HEADER_VERSION_ONE&&
        h.vendorID==p->vendorID&&h.deviceID==p->deviceID&&
        !memcmp(h.pipelineCacheUUID,p->pipelineCacheUUID,VK_UUID_SIZE);
}
static struct r68_decode_cache r68_decode_cache_open(VkDevice dev,VkPhysicalDevice pd){
    struct r68_decode_cache c={.dir=-1};
    const char *off=getenv("MC7_DECODE_CACHE");
    if(off&&!strcmp(off,"0"))return c;
    PFN_vkCreatePipelineCache create=(PFN_vkCreatePipelineCache)r56_cached_proc(dev,"vkCreatePipelineCache");
    PFN_vkGetPhysicalDeviceProperties2 props=atomic_load(&native_props2);
    if(!create||!props||!pd||!r56_cached_proc(dev,"vkDestroyPipelineCache"))return c;
    VkPhysicalDeviceProperties2 p={.sType=VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    props(pd,&p);c.props=p.properties;
    if(c.props.vendorID!=0x13b5u)return c;
    char path[160];uid_t uid=getuid();
    snprintf(path,sizeof(path),"/data/user/%u/dev.nxnative.android.peanuts/cache",(unsigned)(uid/100000u));
    int parent=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    struct stat st;
    if(parent>=0){
        if(!fstat(parent,&st)&&st.st_uid==uid&&
            (!mkdirat(parent,"mc7-decode-v1",0700)||errno==EEXIST)){
            c.dir=openat(parent,"mc7-decode-v1",O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
            if(c.dir>=0&&(fstat(c.dir,&st)||st.st_uid!=uid||(st.st_mode&077))){close(c.dir);c.dir=-1;}
        }
        close(parent);
    }
    void *data=NULL;size_t n=0;
    if(c.dir>=0){
        int fd=openat(c.dir,"pipelines.bin",O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(fd>=0){
            if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==uid&&!(st.st_mode&077)&&
                st.st_size>=(off_t)sizeof(VkPipelineCacheHeaderVersionOne)&&st.st_size<=R68_CACHE_MAX){
                n=(size_t)st.st_size;data=malloc(n);
                if(!data||!r68_cache_io(fd,data,n,false)||!r68_cache_header(data,n,&c.props)){free(data);data=NULL;n=0;}
            }
            close(fd);
        }
    }
    VkPipelineCacheCreateInfo ci={.sType=VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO,.initialDataSize=n,.pInitialData=data};
    VkResult r=create(dev,&ci,NULL,&c.cache);
    if(r!=VK_SUCCESS&&n&&r!=VK_ERROR_DEVICE_LOST){c.cache=VK_NULL_HANDLE;ci.initialDataSize=0;ci.pInitialData=NULL;r=create(dev,&ci,NULL,&c.cache);n=0;}
    if(r!=VK_SUCCESS)c.cache=VK_NULL_HANDLE;
    LOGI("R68 private decode cache loaded=%zu result=%d storage=%d",n,r,c.dir>=0);
    free(data);return c;
}
static void r68_decode_cache_close(VkDevice dev,struct r68_decode_cache *c,bool save){
    if(!c->cache){if(c->dir>=0)close(c->dir);c->dir=-1;return;}
    PFN_vkGetPipelineCacheData get=(PFN_vkGetPipelineCacheData)r56_cached_proc(dev,"vkGetPipelineCacheData");
    PFN_vkDestroyPipelineCache destroy=(PFN_vkDestroyPipelineCache)r56_cached_proc(dev,"vkDestroyPipelineCache");
    size_t n=0;
    if(save&&c->cache&&c->dir>=0&&get&&get(dev,c->cache,&n,NULL)==VK_SUCCESS&&
        n>=sizeof(VkPipelineCacheHeaderVersionOne)&&n<=R68_CACHE_MAX){
        void *data=malloc(n);
        if(data&&get(dev,c->cache,&n,data)==VK_SUCCESS&&r68_cache_header(data,n,&c->props)){
            char tmp[64];static atomic_uint serial;
            snprintf(tmp,sizeof(tmp),".tmp-%ld-%u",(long)getpid(),atomic_fetch_add(&serial,1));
            int fd=openat(c->dir,tmp,O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
            if(fd>=0){
                bool ok=r68_cache_io(fd,data,n,true);
                if(close(fd))ok=false;
                if(ok)ok=renameat(c->dir,tmp,c->dir,"pipelines.bin")==0;
                if(!ok)unlinkat(c->dir,tmp,0);
                LOGI("R68 private decode cache saved=%zu success=%d",n,ok);
            }
        }
        free(data);
    }
    if(c->cache&&destroy)destroy(dev,c->cache,NULL);
    if(c->dir>=0)close(c->dir);
    c->cache=VK_NULL_HANDLE;c->dir=-1;
}
