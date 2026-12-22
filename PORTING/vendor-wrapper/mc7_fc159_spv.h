/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
/* Keep B5's checked-in NaN guard unchanged. Limit its newly inserted
 * vector reductions to the actual target's color write mask. Unwritten
 * blue or alpha on RG16F must not discard a good adaptation sample. */
static uint32_t *fc159_limit_lanes(const uint32_t *w,size_t n,uint32_t base,unsigned lanes,
                                    unsigned sites,size_t *out_n){
    if(!lanes||!sites||sites>4096||n>1048576||!base||w[3]>0x3fffffu)return NULL;
    uint32_t *o=malloc((n+(size_t)sites*36u)*sizeof(*o));
    if(!o)return NULL;
    memcpy(o,w,5*sizeof(*o));
    size_t k=5;unsigned checks=0;
    uint32_t next=w[3],bool_vector[5]={0};
    for(size_t i=5;i<n;){
        uint32_t wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)goto fail;
        /* Remember all vector widths by scanning the declarations on
         * demand. Only handle a single output at location zero. */
        if(op==NH_OpDecorate&&wc>=3&&(w[i+2]==31||w[i+2]==32))goto fail;
        if(op==NH_OpAny&&wc==4&&w[i+2]>=base){
            if(++checks>sites||i<9||w[i-4]!=((4u<<16)|NH_OpIsNan)||w[i-2]!=w[i+3])goto fail;
            unsigned width=0;
            for(unsigned j=2;j<=4;j++)if(bool_vector[j]==w[i-3])width=j;
            if(!width){
                for(size_t j=5;j<i;j+=w[j]>>16){
                    if(w[j]==((4u<<16)|NH_OpTypeVector)&&w[j+1]==w[i-3]&&w[j+2]==w[i+1]){
                        width=w[j+3];break;
                    }
                }
                if(width<2||width>4)goto fail;
                bool_vector[width]=w[i-3];
            }
            unsigned live=lanes&((1u<<width)-1u);
            if(!live)goto fail;
            uint32_t acc=0;
            while(live){
                unsigned j=(unsigned)__builtin_ctz(live);live&=live-1;
                uint32_t part=(!live&&!acc)?w[i+2]:next++;
                o[k++]=(5u<<16)|81u; /* OpCompositeExtract */
                o[k++]=w[i+1];o[k++]=part;o[k++]=w[i+3];o[k++]=j;
                if(!acc)acc=part;
                else{
                    uint32_t id=live?next++:w[i+2];
                    o[k++]=(5u<<16)|NH_OpLogicalOr;o[k++]=w[i+1];o[k++]=id;o[k++]=acc;o[k++]=part;
                    acc=id;
                }
            }
        }else{
            memcpy(o+k,w+i,wc*sizeof(*w));k+=wc;
        }
        i+=wc;
    }
    if(checks!=sites)goto fail;
    o[3]=next;*out_n=k;return o;
fail:
    free(o);return NULL;
}
/* Shared with the software Vulkan pixel test. */
static uint32_t *fc159_hold_bits(const uint32_t *cur,size_t cn,size_t *on,unsigned *held,unsigned *sites,bool hold_inf,unsigned lanes){
    const uint32_t hold_base=cn>=4?cur[3]:0;
    uint32_t *o=mc7_nan_hold(cur,cn,on,held,sites);
    if(o&&lanes){
        uint32_t *limited=*held==1?fc159_limit_lanes(o,*on,hold_base,lanes,*sites,on):NULL;
        free(o);o=limited;
    }
    if(o){
        /* Newly inserted OpIsNan must receive the same bitwise lowering
         * as the original module hook. The prior pass ran before these
         * instructions existed. Upgrade P68's own checks (result >= hold_base)
         * to >= 0x7f800000 (OpUGreaterThanEqual) on 256x1 exposure targets
         * only, so 2D R32_SFLOAT depth/AO targets keep valid +Inf sky depth. */
        size_t bn=0;unsigned rewritten=0;
        uint32_t *bits=mc7_nan_bits(o,*on,&bn,&rewritten);
        if(bits){
            free(o);o=bits;*on=bn;
            if(hold_inf&&hold_base){
                for(size_t k=5;k<*on;){
                    uint32_t wc=o[k]>>16,op=o[k]&0xffffu;
                    if(!wc||wc>*on-k)break;
                    if(op==172u&&wc==5u&&o[k+2]>=hold_base)o[k]=(wc<<16)|174u;
                    k+=wc;
                }
            }
        }
        else{free(o);o=NULL;return NULL;}
    }
    return o;
}
