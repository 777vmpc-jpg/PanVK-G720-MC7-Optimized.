#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <vulkan/vulkan.h>
static inline unsigned p40_format(VkFormat f){
    switch(f){
    case VK_FORMAT_R32_UINT:case VK_FORMAT_R32G32_UINT:case VK_FORMAT_R32G32B32_UINT:case VK_FORMAT_R32G32B32A32_UINT:return 1;
    case VK_FORMAT_R32_SINT:case VK_FORMAT_R32G32_SINT:case VK_FORMAT_R32G32B32_SINT:case VK_FORMAT_R32G32B32A32_SINT:return 2;
    default:return 0;
    }
}
/* Single direct set-0 float32 uniform texel binding, single compute entry.
 * The P37 transformer separately validates both input and output. */
static inline int p40_binding(const uint32_t *w,size_t n){
    if(!w||n<5||n>65536||w[0]!=0x07230203u||!w[3]||w[3]>65536)return -1;
    struct node {uint32_t type,ptr,combined,dim,sampled,set,binding,f32;} *id=calloc(w[3],sizeof(*id));
    if(!id)return -1;
    uint32_t b=w[3];unsigned entries=0;int found=-1;
    for(uint32_t j=0;j<b;j++)id[j].set=id[j].binding=id[j].dim=~0u;
    for(size_t i=5;i<n;){
        const uint32_t *p=w+i;unsigned len=p[0]>>16,op=p[0]&65535u;
        if(!len||len>n-i)goto reject;
        if(op==15){if(len<4||p[1]!=5)goto reject;entries++;}
        if(op==22&&len==3&&p[1]<b)id[p[1]].f32=p[2]==32;
        if(op==25&&len>=9&&p[1]<b&&p[2]<b){id[p[1]].type=p[2];id[p[1]].dim=p[3];id[p[1]].sampled=p[7];}
        if(op==27&&len==3&&p[1]<b&&p[2]<b)id[p[1]].combined=p[2];
        if(op==32&&len==4&&p[1]<b&&p[2]==0&&p[3]<b)id[p[1]].ptr=p[3];
        if(op==59&&len>=4&&p[2]<b&&p[1]<b&&p[3]==0)id[p[2]].type=p[1];
        if(op==71&&len>=4&&p[1]<b){if(p[2]==33)id[p[1]].binding=p[3];if(p[2]==34)id[p[1]].set=p[3];}
        i+=len;
    }
    if(entries!=1)goto reject;
    for(uint32_t j=1;j<b;j++){
        if(id[j].binding==~0u||id[j].set==~0u)continue;
        uint32_t t=id[id[j].type].ptr;if(id[t].combined)t=id[t].combined;
        if(id[t].dim!=5||id[t].sampled!=1||!id[id[t].type].f32)continue;
        if(found>=0||id[j].set!=0||id[j].binding>=64)goto reject;
        found=(int)id[j].binding;
    }
    free(id);return found;
reject:free(id);return -1;
}
