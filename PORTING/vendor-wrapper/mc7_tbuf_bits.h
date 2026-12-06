/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.68): texel buffers the host types float but reads only as
 * integer bits (floatBitsToInt / floatBitsToUint of every fetched lane).
 * On the Switch a texel fetch moves the texel's 32 bits; on this GPU a
 * float-typed fetch may flush denormals and quiet NaNs, and converts an
 * integer view's texels to float, so small integers (light counts, list
 * offsets, -1 terminators) come back wrong. Such bindings are retyped uint
 * with vka_spv_img_retype (the host's own rewrite; each fetch bit-cast back
 * to the float vector the body expects): the bits pass unchanged. */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "vka_spvpatch.h"

/* Set-0 bindings (one bit per binding, 1024 bindings) of non-arrayed float
 * texel buffers whose every fetched lane is only bit-cast to an integer.
 * Returns how many, 0 when none or the module cannot be read. */
static int mc7_tbits_scan(const uint32_t *w,size_t n,uint64_t mask[16]){
    memset(mask,0,16*sizeof(uint64_t));
    if(!w||n<5||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return 0;
    uint32_t b=w[3];
    /* per id: kind (1 float scalar type, 2 int scalar type, 3 vector of int,
     * 4 float texel buffer image, 5 sampled image of 4, 6 pointer to 4/5,
     * 7 var, 8 tracked value, 9 fetch result, 10 lane), aux */
    uint8_t *k=calloc(b,1);uint32_t *aux=calloc(b,4),*bind=malloc(b*4),*set=malloc(b*4);
    uint8_t *bad=calloc(b,1);
    int cnt=0;
    if(!k||!aux||!bind||!set||!bad)goto out;
    memset(bind,0xff,b*4);memset(set,0xff,b*4);
    for(int pass=0;pass<2;pass++)
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;const uint32_t *a=w+i+1;
        if(!wc||wc>n-i){cnt=-1;goto out;}
        if(pass==0){
            if(op==22&&wc>=3&&a[0]<b&&a[1]==32)k[a[0]]=1;
            else if(op==21&&wc>=4&&a[0]<b&&a[1]==32)k[a[0]]=2;
            else if(op==23&&wc>=4&&a[0]<b&&a[1]<b&&k[a[1]]==2)k[a[0]]=3;
            else if(op==25&&wc>=9&&a[0]<b&&a[1]<b&&k[a[1]]==1&&a[2]==5&&a[6]==1&&a[3]!=1&&!a[4]&&!a[5])k[a[0]]=4;
            else if(op==27&&wc>=3&&a[0]<b&&a[1]<b&&k[a[1]]==4)k[a[0]]=5;
            else if(op==32&&wc>=4&&a[0]<b&&a[2]<b&&a[1]==0&&(k[a[2]]==4||k[a[2]]==5))k[a[0]]=6;
            else if(op==59&&wc>=4&&a[1]<b&&a[0]<b&&k[a[0]]==6&&a[2]==0)k[a[1]]=7;
            else if(op==71&&wc>=4&&a[0]<b){if(a[1]==33)bind[a[0]]=a[2];else if(a[1]==34)set[a[0]]=a[2];}
        }else{
            /* value flow from the variables: load / copy / OpImage keep the
             * variable in aux; a fetch makes a result; extract / shuffle /
             * copy of a result keep it; bitcast to int ends it; any other use
             * of a tracked id marks its variable bad */
            uint32_t res=0,src=0;int flow=0;
            if((op==61||op==83||op==100)&&wc>=4){res=a[1];src=a[2];flow=1;}
            else if(op==95&&wc>=5){res=a[1];src=a[2];flow=2;}
            else if(op==81&&wc>=4){res=a[1];src=a[2];flow=3;}
            else if(op==79&&wc>=5){res=a[1];src=a[2];flow=4;}
            else if(op==124&&wc>=4){res=a[1];src=a[2];flow=5;}
            if(flow&&src<b&&res<b&&(k[src]==7||k[src]==8||k[src]==9||k[src]==10)){
                uint32_t v=k[src]==7?src:aux[src];
                if(flow==1&&k[src]!=9&&k[src]!=10){k[res]=8;aux[res]=v;}
                else if(flow==1&&op==83){k[res]=k[src];aux[res]=v;}
                else if(flow==2&&k[src]==8){k[res]=9;aux[res]=v;}
                else if((flow==3||flow==4)&&(k[src]==9||k[src]==10)){k[res]=10;aux[res]=v;
                    if(flow==4&&a[3]<b&&a[3]!=src&&(k[a[3]]>=7))bad[v]=1;}
                else if(flow==5&&(k[src]==9||k[src]==10)&&a[0]<b&&(k[a[0]]==2||k[a[0]]==3)){}
                else bad[v]=1;
                /* other operands of the same instruction */
                for(uint32_t j=3;j<wc-1;j++){uint32_t x=a[j];if(x<b&&(k[x]>=7&&k[x]<=10)&&x!=src)bad[k[x]==7?x:aux[x]]=1;}
            }else if(op!=71&&op!=72&&op!=5&&op!=6&&op!=15&&op!=59){
                /* any other instruction that names a tracked id */
                for(uint32_t j=0;j<wc-1;j++){uint32_t x=a[j];if(x<b&&k[x]>=7&&k[x]<=10)bad[k[x]==7?x:aux[x]]=1;}
            }
        }
        i+=wc;
    }
    for(uint32_t v=1;v<b;v++)if(k[v]==7&&!bad[v]&&set[v]==0&&bind[v]<1024){mask[bind[v]>>6]|=1ull<<(bind[v]&63);cnt++;}
out:
    free(k);free(aux);free(bind);free(set);free(bad);
    return cnt<0?0:cnt;
}
/* The module with those bindings retyped, malloc'd (*out_n words), or NULL. */
static uint32_t *mc7_tbits_apply(const uint32_t *w,size_t n,size_t *out_n,int *count){
    uint64_t m[16];*count=mc7_tbits_scan(w,n,m);
    if(*count<=0)return NULL;
    uint32_t *cur=NULL;const uint32_t *in=w;size_t in_n=n;
    for(uint32_t r=0;r<16;r++){
        if(!m[r])continue;
        char err[160];size_t on=0;
        uint32_t *o=vka_spv_img_retype(in,in_n,r*64,m[r],0,&on,err,sizeof(err));
        if(!o){free(cur);return NULL;}
        free(cur);cur=o;in=o;in_n=on;
    }
    *out_n=in_n;return cur;
}
