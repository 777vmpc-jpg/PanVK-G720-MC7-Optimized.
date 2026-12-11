/* P66 (118.40.120): NaN, infinities and the sign of zero kept in every
 * shader (SPV_KHR_float_controls, OpExecutionMode SignedZeroInfNanPreserve
 * 32 on each entry point), and GLSL.std.450 FMin / FMax / FClamp made
 * NMin / NMax / NClamp.
 * The translator reproduces Maxwell's NaN rules with selects on isnan and
 * with min / max / clamp (Maxwell's FMNMX returns the other operand of a
 * NaN, saturation gives 0). Vulkan lets the vendor compiler assume a shader
 * meets no NaN or infinity unless its entry point asks to keep them, so it
 * may fold those selects and treat NMin / NMax / NClamp as FMin / FMax /
 * FClamp: a NaN then gets through to the exposure and the lighting. The
 * host's iOS libraries are built with relaxed math for the same reason, and
 * its Android pack build already writes NMin / NMax / NClamp (the rewrite
 * here only matters for a pack built without it). FC 27's field light still
 * flickered on 118.40.119 with the NaN bit tests (P40) on.
 * mc7_nk_apply is the module rewrite alone (no Vulkan); the HAL decides
 * where it applies and makes the module again without it when the driver
 * refuses it. */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct mc7_nk_stats {
    unsigned entries;   /* entry points */
    unsigned modes;     /* SignedZeroInfNanPreserve 32 added */
    unsigned minmax;    /* FMin / FMax / FClamp made NMin / NMax / NClamp */
    unsigned relaxed;   /* RelaxedPrecision decorations (counted, left as they are) */
    bool f16;           /* the module declares Float16 (its 16-bit math is not covered) */
};

/* a literal string of nwords words equal to s (with its terminating zero) */
static bool mc7_nk_str_is(const uint32_t *w,size_t nwords,const char *s){
    const size_t n=strlen(s)+1;
    return nwords*4>=n&&!memcmp(w,s,n);
}

/* malloc'd copy of the module (nw words) with the changes above, or NULL:
 * nothing to change, or not a module this reads (it then stays as it is). */
static uint32_t *mc7_nk_apply(const uint32_t *w,size_t nw,size_t *out_nw,struct mc7_nk_stats *st){
    enum { NE=16, NG=4 };
    memset(st,0,sizeof(*st));
    if(!w||!out_nw||nw<6||w[0]!=0x07230203u)return NULL;
    uint32_t ent[NE];bool has[NE];unsigned ne=0;
    uint32_t glsl[NG];unsigned ng=0;
    bool cap=false,ext=false;
    size_t cap_end=0,i=5;
    for(;i<nw;){                                       /* capabilities .. execution modes */
        const uint32_t op=w[i]&0xffffu,len=w[i]>>16;
        if(!len||len>nw-i)return NULL;
        if(op==17){                                    /* OpCapability */
            if(len<2)return NULL;
            cap_end=i+len;
            if(w[i+1]==4466u)cap=true;                 /* SignedZeroInfNanPreserve */
            else if(w[i+1]==9u)st->f16=true;           /* Float16 */
        }else if(op==10){                              /* OpExtension */
            if(mc7_nk_str_is(w+i+1,len-1,"SPV_KHR_float_controls"))ext=true;
        }else if(op==11){                              /* OpExtInstImport */
            if(len>=3&&ng<NG&&mc7_nk_str_is(w+i+2,len-2,"GLSL.std.450"))glsl[ng++]=w[i+1];
        }else if(op==15){                              /* OpEntryPoint model id name ... */
            if(len<4||ne==NE)return NULL;
            ent[ne]=w[i+2];has[ne]=false;ne++;
        }else if(op==16){                              /* OpExecutionMode id mode ... */
            if(len>=4&&w[i+2]==4461u&&w[i+3]==32u)
                for(unsigned e=0;e<ne;e++)if(ent[e]==w[i+1])has[e]=true;
        }else if(op!=14&&op!=331)break;                /* OpMemoryModel, OpExecutionModeId */
        i+=len;
    }
    const size_t mode_at=i;
    if(!cap_end||mode_at<cap_end)return NULL;
    unsigned need=0,mm=0,rp=0;
    for(unsigned e=0;e<ne;e++)if(!has[e])need++;
    for(size_t k=mode_at;k<nw;){                       /* the rest: what to rewrite, what to count */
        const uint32_t op=w[k]&0xffffu,len=w[k]>>16;
        if(!len||len>nw-k)return NULL;
        if(op==12&&len>=5){                            /* OpExtInst type id set instruction ... */
            for(unsigned g=0;g<ng;g++)
                if(w[k+3]==glsl[g]&&(w[k+4]==37u||w[k+4]==40u||w[k+4]==43u)){mm++;break;}
        }else if(op==71&&len>=3&&w[k+2]==0u)rp++;      /* OpDecorate x RelaxedPrecision */
        else if(op==72&&len>=4&&w[k+3]==0u)rp++;       /* OpMemberDecorate s m RelaxedPrecision */
        k+=len;
    }
    st->entries=ne;st->relaxed=rp;
    if(!need&&!mm)return NULL;
    static const char name[]="SPV_KHR_float_controls";
    const size_t nn=(sizeof(name)+3)/4;
    const size_t add=(need?(cap?0u:2u)+(ext?0u:1u+nn):0u)+(size_t)need*4u;
    uint32_t *o=malloc((nw+add)*4);
    if(!o)return NULL;
    size_t k=cap_end;
    memcpy(o,w,cap_end*4);
    if(need&&!cap){o[k++]=(2u<<16)|17u;o[k++]=4466u;}
    if(need&&!ext){
        o[k++]=(uint32_t)((1u+nn)<<16)|10u;
        memset(o+k,0,nn*4);memcpy(o+k,name,sizeof(name));k+=nn;
    }
    memcpy(o+k,w+cap_end,(mode_at-cap_end)*4);k+=mode_at-cap_end;
    for(unsigned e=0;e<ne;e++)if(!has[e]){o[k++]=(4u<<16)|16u;o[k++]=ent[e];o[k++]=4461u;o[k++]=32u;}
    const size_t body=k;
    memcpy(o+k,w+mode_at,(nw-mode_at)*4);k+=nw-mode_at;
    for(size_t q=body;mm&&q<k;){
        const uint32_t op=o[q]&0xffffu,len=o[q]>>16;
        if(op==12&&len>=5)
            for(unsigned g=0;g<ng;g++)if(o[q+3]==glsl[g]){
                o[q+4]=o[q+4]==37u?79u:o[q+4]==40u?80u:o[q+4]==43u?81u:o[q+4];
                break;
            }
        q+=len;
    }
    st->modes=need;st->minmax=mm;
    *out_nw=k;
    return o;
}
