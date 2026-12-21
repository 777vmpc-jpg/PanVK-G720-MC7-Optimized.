/* SPDX-License-Identifier: GPL-3.0-or-later
 * MC7 151. Independently implemented from the R32ui grid failure described
 * in MaliPeanutGPT CP3.1 ADR-017. No guest shader data in this source.
 * Keep the old texel view for queries. Only change the pointer used by
 * relaxed atomic OR. Caller validates the complete variant with SPIRV-Tools.
 */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define MC7_GRID_BYTES (245760u * 4u)
static inline bool grid_binding(uint32_t b){return b==5 || b==7 || b==8;}
static inline bool grid_range(uint64_t size,uint64_t off,uint64_t n,uint64_t align){
    return n==MC7_GRID_BYTES && align && off%align==0 && off<=size && n<=size-off;
}
struct grid_code {uint32_t *w,binding;size_t n,set_word;};
static bool grid_lower(const uint32_t *w,size_t n,struct grid_code *out){
    if(!w||!out||n<16||n>262144||w[0]!=0x07230203||w[1]<0x10000||
       w[1]>0x10600||!w[3]||w[3]>262144)return false;
    uint32_t dim=w[3],entry=0,var=0,u=0,ptr=0,image=0,zero=0,binding=~0u,set=~0u;
    uint32_t touched[64]={0},uses[64]={0},nt=0;
    size_t types=0,func=0;
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535;
        const uint32_t *a=w+i;
        if(!len||len>n-i)return false;
        if(op==15){
            if(len<4||len==65535||entry||a[1]!=5)return false;
            entry=a[2];
        }
        if(!types&&op>=19&&op<=39)types=i;
        if(op==54&&!func)func=i;
        if(op==60){
            if(len!=6||nt==64||!a[2]||!a[3]||(var&&a[3]!=var))return false;
            var=a[3];touched[nt++]=a[2];
        }
        i+=len;
    }
    if(!entry||!nt||!types||types>=func)return false;
    /* Types precede variables, so resolve the three links backwards by
     * separate scans. No allocations proportional to the SPIR-V id bound. */
    for(size_t i=5;i<func;i+=w[i]>>16){
        const uint32_t *a=w+i;uint32_t op=*a&65535,len=*a>>16;
        if(op==59&&len==4&&a[2]==var&&a[3]==0)ptr=a[1];
        if(op==71&&len>=3&&a[1]==var){
            if(len==4&&a[2]==33)binding=a[3];
            else if(len==4&&a[2]==34)set=a[3];
            else return false;
        }
    }
    if(!ptr||!grid_binding(binding)||set)return false;
    for(size_t i=types;i<func;i+=w[i]>>16)
        if(w[i]==((4u<<16)|32u)&&w[i+1]==ptr&&!w[i+2])image=w[i+3];
    if(!image)return false;
    for(size_t i=types;i<func;i+=w[i]>>16)
        if(w[i]==((9u<<16)|25u)&&w[i+1]==image&&w[i+3]==5&&!w[i+4]&&
           !w[i+5]&&!w[i+6]&&w[i+7]==2&&w[i+8]==33)u=w[i+2];
    if(!u)return false;
    bool uint32=false;
    for(size_t i=types;i<func;i+=w[i]>>16){
        if(w[i]==((4u<<16)|21u)&&w[i+1]==u&&w[i+2]==32&&!w[i+3])uint32=true;
        if(w[i]==((4u<<16)|43u)&&w[i+1]==u&&!w[i+3])zero=w[i+2];
    }
    if(!uint32||!zero)return false;
    for(size_t i=func;i<n;i+=w[i]>>16){
        const uint32_t *a=w+i;uint32_t op=*a&65535,len=*a>>16;
        if(op==60&&a[5]!=zero){
            bool literal=false;
            for(size_t j=types;j<func;j+=w[j]>>16)
                if(w[j]==((4u<<16)|43u)&&w[j+2]==a[5]&&!w[j+3])literal=true;
            if(!literal)return false;
        }
        if(op>=227&&op<=242){
            if(len<5)return false;
            for(uint32_t j=0;j<nt;j++)if(touched[j]==a[op==228?1:3]){
                if(op!=241||len!=7||a[1]!=u||a[5]!=zero)return false;
                uses[j]++;
            }
        }
    }
    for(uint32_t j=0;j<nt;j++)if(!uses[j])return false;
    uint32_t ar=dim,st=dim+1,ps=dim+2,pu=dim+3,buf=dim+4;
    bool modern=w[1]>=0x10300;
    uint32_t sc=modern?12u:2u;
    uint32_t *v=malloc((n+64)*sizeof(*v));
    if(!v)return false;
    memcpy(v,w,20);v[3]+=5;
    size_t k=5,patch=0;
    for(size_t i=5;i<n;i+=w[i]>>16){
        uint32_t len=w[i]>>16,op=w[i]&65535;
        if(i==types){
            const uint32_t ds[]={0x40047,ar,6,4, 0x30047,st,modern?2u:3u,
                0x50048,st,0,35,0, 0x40047,buf,33,0, 0x40047,buf,34,3};
            memcpy(v+k,ds,sizeof ds);k+=sizeof ds/4;patch=k-1;
        }
        if(i==func){
            const uint32_t ts[]={0x3001d,ar,u, 0x3001e,st,ar, 0x40020,ps,sc,st,
                0x40020,pu,sc,u, 0x4003b,ps,buf,sc};
            memcpy(v+k,ts,sizeof ts);k+=sizeof ts/4;
        }
        if(op==60){
            const uint32_t ac[]={0x60041,pu,w[i+2],buf,zero,w[i+4]};
            memcpy(v+k,ac,sizeof ac);k+=6;
        }else{
            memcpy(v+k,w+i,len*4);
            if(op==15&&w[1]>=0x10400){v[k]+=65536;v[k+len]=buf;k++;}
            k+=len;
        }
    }
    *out=(struct grid_code){v,binding,k,patch};
    return true;
}
