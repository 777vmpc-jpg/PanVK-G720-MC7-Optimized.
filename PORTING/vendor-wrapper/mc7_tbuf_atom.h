/* SPDX-License-Identifier: GPL-3.0-or-later
 * P41 (118.40.76): storage texel buffer atomics past element 65535.
 *
 * The Arm driver (r49p1, Mali-G720) drops an image atomic on a storage
 * texel buffer whose element index is 65536 or more: the 118.40.75 probe's
 * imageAtomicOr on a 262144-element R32_UINT view changed 0 of 16 words,
 * while plain loads and stores at the same indices were right (16/16).
 * Hogwarts builds its light grid with imageAtomicOr into 7680 cells of 32
 * slots (245760 elements): in every snapshot each cell whose slots lie below
 * element 65536 held its light indices and every cell above held only zeros,
 * so those cells lit with light 0 in place of their own (64-pixel blocks on
 * the bank floor, the sky's dark blue patch, the fog's far slices).
 *
 * Each atomic whose pointer is an OpImageTexelPointer into a Buffer image is
 * split: below element 65536 the atomic itself, at 65536 and past it a load,
 * the operation and a store of the same texel (reads and stores are right
 * there). The emulation is exact when one invocation owns the word, as the
 * light grid's cell-per-thread injection does; where several invocations
 * meet on a word past 65535 it can lose an update the driver would have
 * lost anyway. Blocks with a loop header are left as they are.
 * MC7_TBUF_ATOMIC=0 off (on by default in Peanuts' compatibility mode). */
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

enum { MC7_TA_LIMIT=65536 };
/* On in Peanuts' compatibility mode unless MC7_TBUF_ATOMIC=0. */
static int mc7_ta_on(void){
    static atomic_int on=-1;int v=atomic_load(&on);
    if(v>=0)return v;
    if(!nx_compat_mode())return 0;
    const char *e=getenv("MC7_TBUF_ATOMIC");
    if(!e&&!getenv("DM_TEMP"))return 0;
    v=e?strcmp(e,"0")!=0:!p1_title("/0100C49025D3E000");
    atomic_store(&on,v);
    LOGI("P41 texel buffer atomics past element 65535 done as load / op / store: %s (MC7_TBUF_ATOMIC=0/1)",v?"on":"off");
    return v;
}
/* Optional exact original module hash bypass, no approximate matching.
 * Keep the existing workaround by default; use this only to isolate
 * a suspected module whose operations require true atomicity. */
static inline bool mc7_ta_excluded(const char *list,uint64_t hash){
    if(!list||!hash)return false;
    while(*list){
        const char *end=list;
        while(*end&&*end!=',')++end;
        if(end-list==16){
            uint64_t v=0;bool valid=true;
            for(const char *p=list;p<end;p++){
                unsigned x;
                if(*p>='0'&&*p<='9')x=(unsigned)(*p-'0');
                else if(*p>='a'&&*p<='f')x=(unsigned)(*p-'a'+10);
                else if(*p>='A'&&*p<='F')x=(unsigned)(*p-'A'+10);
                else{valid=false;break;}
                v=(v<<4)|x;
            }
            if(valid&&v==hash)return true;
        }
        list=*end?end+1:end;
    }
    return false;
}
typedef struct { uint32_t *w; size_t n,cap; bool oom; } mc7_ta_vec;
static void mc7_ta_push(mc7_ta_vec *v,uint32_t x){
    if(v->oom)return;
    if(v->n==v->cap){size_t c=v->cap?v->cap*2:4096;uint32_t *p=realloc(v->w,c*4);if(!p){v->oom=true;return;}v->w=p;v->cap=c;}
    v->w[v->n++]=x;
}
static void mc7_ta_ins(mc7_ta_vec *v,uint32_t op,const uint32_t *o,unsigned n){
    mc7_ta_push(v,((uint32_t)(n+1)<<16)|op);
    for(unsigned i=0;i<n;i++)mc7_ta_push(v,o[i]);
}
static bool mc7_ta_is_atomic(uint32_t op){return op>=227&&op<=242;}
static bool mc7_ta_is_term(uint32_t op){
    return op==249||op==250||op==251||op==252||op==253||op==254||op==255||op==4416;
}
/* malloc'd module with the atomics split, or NULL (nothing to change, or a
 * shape not handled). *count: atomics split. */
static uint32_t *mc7_ta_apply(const uint32_t *w,size_t nw,size_t *out_n,int *count){
    *count=0;
    if(!w||nw<6||w[0]!=0x07230203u)return NULL;
    /* 118.40.78: quick look first: no OpImageTexelPointer (60), nothing to do */
    {   bool tp=false;
        for(size_t i=5;i<nw&&!tp;){uint32_t l=w[i]>>16;if(!l||l>nw-i)break;tp=(w[i]&0xffffu)==60;i+=l;}
        if(!tp)return NULL; }
    uint32_t bound=w[3];
    if(!bound||bound>(1u<<22))return NULL;
    /* per id: type of the value (pointers, images), and for types their shape */
    uint32_t *tyof=calloc(bound,4),*tkind=calloc(bound,4),*ta=calloc(bound,4),*tb=calloc(bound,4),*tc=calloc(bound,4);
    uint8_t *loophdr=calloc(bound,1);
    /* texel pointers: id -> (image pointer, coordinate) */
    uint32_t *tp_img=calloc(bound,4),*tp_crd=calloc(bound,4),*basevar=calloc(bound,4);
    uint32_t *out=NULL;
    if(!tyof||!tkind||!ta||!tb||!tc||!loophdr||!tp_img||!tp_crd||!basevar)goto done;
    uint32_t t_bool=0,t_u32=0,c_limit=0;size_t first_fn=0;
    int cand=0;
    {
        uint32_t label=0;
        for(size_t i=5;i<nw;){
            uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
            if(!len||i+len>nw)goto done;
            switch(op){
            case 20: if(len>=2&&a[0]<bound&&!t_bool)t_bool=a[0];break;                        /* OpTypeBool */
            case 21: if(len>=4&&a[0]<bound){tkind[a[0]]=21;ta[a[0]]=a[1];tb[a[0]]=a[2];
                         if(a[1]==32&&a[2]==0&&!t_u32)t_u32=a[0];}break;                      /* OpTypeInt */
            case 23: if(len>=4&&a[0]<bound){tkind[a[0]]=23;ta[a[0]]=a[1];tb[a[0]]=a[2];}break; /* OpTypeVector */
            case 25: if(len>=9&&a[0]<bound){tkind[a[0]]=25;ta[a[0]]=a[1];tb[a[0]]=a[2];tc[a[0]]=a[7];}break; /* OpTypeImage */
            case 32: if(len>=4&&a[0]<bound){tkind[a[0]]=32;ta[a[0]]=a[1];tb[a[0]]=a[2];}break; /* OpTypePointer */
            case 43: if(len>=4&&a[1]<bound&&a[0]==t_u32&&t_u32&&a[2]==MC7_TA_LIMIT&&!c_limit)c_limit=a[1];break; /* OpConstant */
            case 59: if(len>=3&&a[1]<bound){tyof[a[1]]=a[0];basevar[a[1]]=a[1];}break;        /* OpVariable */
            case 65: case 66: case 67: case 83:                                                /* access chains, OpCopyObject */
                if(len>=4&&a[1]<bound&&a[2]<bound){tyof[a[1]]=a[0];basevar[a[1]]=basevar[a[2]];}break;
            case 54: if(!first_fn)first_fn=i;break;                                            /* OpFunction */
            case 248: if(len>=2)label=a[0];break;                                              /* OpLabel */
            case 246: if(label<bound)loophdr[label]=1;break;                                   /* OpLoopMerge */
            case 60:                                                                            /* OpImageTexelPointer */
                if(len>=6&&a[1]<bound&&a[2]<bound){
                    uint32_t pt=tyof[a[2]];
                    uint32_t it=pt<bound&&tkind[pt]==32?tb[pt]:0;
                    if(it&&it<bound&&tkind[it]==25&&tb[it]==5){tp_img[a[1]]=a[2];tp_crd[a[1]]=a[3];}
                }
                break;
            default:
                if(mc7_ta_is_atomic(op)){
                    uint32_t ptr=op==228?(len>=2?a[0]:0):(len>=4?a[2]:0);
                    if(ptr&&ptr<bound&&tp_img[ptr])cand++;
                }
                break;
            }
            i+=len;
        }
    }
    if(!cand||!first_fn)goto done;
    /* new ids */
    uint32_t next=bound;
    uint32_t new_bool=0,new_u32=0,new_limit=0;
    if(!t_bool){new_bool=t_bool=next++;}
    if(!t_u32){new_u32=t_u32=next++;}
    if(!c_limit){new_limit=c_limit=next++;}
    /* per scalar type used: vec4 and the constant 1 (made on demand below; at most 4 scalar types) */
    uint32_t sc_ty[4]={0},sc_v4[4]={0},sc_one[4]={0},sc_newv4[4]={0},sc_newone[4]={0};int nsc=0;
    /* second pass: the scalar types the atomics use */
    for(size_t i=first_fn;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(mc7_ta_is_atomic(op)){
            uint32_t ptr=op==228?a[0]:a[2];
            if(ptr<bound&&tp_img[ptr]){
                uint32_t pt=tyof[tp_img[ptr]],it=tb[pt],T=ta[it];
                int k=0;while(k<nsc&&sc_ty[k]!=T)k++;
                if(k==nsc){if(nsc==4)goto done;sc_ty[nsc++]=T;}
            }
        }
        i+=len;
    }
    for(int k=0;k<nsc;k++){
        uint32_t T=sc_ty[k];
        if(!T||T>=bound||tkind[T]!=21||ta[T]!=32)goto done;   /* 32-bit integer texels only */
        for(size_t i=5;i<first_fn;){
            uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
            if(op==23&&len>=4&&a[1]==T&&a[2]==4&&!sc_v4[k])sc_v4[k]=a[0];
            if(op==43&&len>=4&&a[0]==T&&a[2]==1&&!sc_one[k])sc_one[k]=a[1];
            i+=len;
        }
        if(!sc_v4[k]){sc_newv4[k]=sc_v4[k]=next++;}
        if(!sc_one[k]){sc_newone[k]=sc_one[k]=next++;}
    }
    /* output */
    mc7_ta_vec v={0};
    uint32_t *remap_from=NULL,*remap_to=NULL;size_t nremap=0,capremap=0;
    for(size_t i=0;i<5;i++)mc7_ta_push(&v,w[i]);
    for(size_t i=5;i<first_fn;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        /* Preserve access qualifiers. NonWritable=24, NonReadable=25.
         * AtomicLoad emits only a read; AtomicStore emits only a write;
         * read/modify/write requires both in the original valid module.
         * Removing either qualifier is unnecessary and can broaden access. */
        (void)op;(void)a;
        for(uint32_t k=0;k<len;k++)mc7_ta_push(&v,w[i+k]);
        i+=len;
    }
    if(new_bool){uint32_t o[1]={new_bool};mc7_ta_ins(&v,20,o,1);}
    if(new_u32){uint32_t o[3]={new_u32,32,0};mc7_ta_ins(&v,21,o,3);}
    if(new_limit){uint32_t o[3]={t_u32,new_limit,MC7_TA_LIMIT};mc7_ta_ins(&v,43,o,3);}
    for(int k=0;k<nsc;k++){
        if(sc_newv4[k]){uint32_t o[3]={sc_newv4[k],sc_ty[k],4};mc7_ta_ins(&v,23,o,3);}
        if(sc_newone[k]){uint32_t o[3]={sc_ty[k],sc_newone[k],1};mc7_ta_ins(&v,43,o,3);}
    }
    uint32_t orig_label=0,owner=0;
    for(size_t i=first_fn;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;const uint32_t *a=w+i+1;
        if(op==248){orig_label=owner=a[0];}
        uint32_t ptr=0;
        if(mc7_ta_is_atomic(op))ptr=op==228?a[0]:a[2];
        if(ptr&&ptr<bound&&tp_img[ptr]&&orig_label<bound&&!loophdr[orig_label]&&!v.oom){
            uint32_t ip=tp_img[ptr],crd=tp_crd[ptr],it=tb[tyof[ip]],T=ta[it];
            int k=0;while(k<nsc&&sc_ty[k]!=T)k++;
            uint32_t v4=sc_v4[k],one=sc_one[k];
            bool has_res=op!=228;
            uint32_t R=has_res?a[1]:0,Rn=has_res?next++:0;
            uint32_t lt=next++,N=next++,E=next++,M=next++;
            { uint32_t o[4]={t_bool,lt,crd,c_limit};mc7_ta_ins(&v,176,o,4); }          /* OpULessThan */
            { uint32_t o[2]={M,0};mc7_ta_ins(&v,247,o,2); }                            /* OpSelectionMerge */
            { uint32_t o[3]={lt,N,E};mc7_ta_ins(&v,250,o,3); }                        /* OpBranchConditional */
            { uint32_t o[1]={N};mc7_ta_ins(&v,248,o,1); }
            /* the atomic as it was, its result renamed */
            mc7_ta_push(&v,w[i]);
            for(uint32_t q=1;q<len;q++)mc7_ta_push(&v,(has_res&&q==2)?Rn:w[i+q]);
            { uint32_t o[1]={M};mc7_ta_ins(&v,249,o,1); }
            { uint32_t o[1]={E};mc7_ta_ins(&v,248,o,1); }
            uint32_t img=next++;
            { uint32_t o[3]={it,img,ip};mc7_ta_ins(&v,61,o,3); }                       /* OpLoad the image */
            uint32_t old=0,nv=0;
            if(op!=228){
                uint32_t old4=next++;old=next++;
                { uint32_t o[4]={v4,old4,img,crd};mc7_ta_ins(&v,98,o,4); }             /* OpImageRead */
                { uint32_t o[4]={T,old,old4,0};mc7_ta_ins(&v,81,o,4); }               /* OpCompositeExtract */
            }
            switch(op){
            case 228:nv=a[3];break;                                                    /* Store */
            case 227:nv=0;break;                                                       /* Load: no write */
            case 229:nv=a[5];break;                                                    /* Exchange */
            case 230:case 231:{uint32_t c=next++;nv=next++;                            /* CompareExchange */
                uint32_t o1[4]={t_bool,c,old,a[7]};mc7_ta_ins(&v,170,o1,4);
                uint32_t o2[5]={T,nv,c,a[6],old};mc7_ta_ins(&v,169,o2,5);break;}
            case 232:case 233:{nv=next++;uint32_t o[4]={T,nv,old,one};mc7_ta_ins(&v,op==232?128:130,o,4);break;}
            case 234:case 235:case 240:case 241:case 242:{
                nv=next++;uint32_t bop=op==234?128:op==235?130:op==240?199:op==241?197:198;
                uint32_t o[4]={T,nv,old,a[5]};mc7_ta_ins(&v,bop,o,4);break;}
            case 236:case 237:case 238:case 239:{                                      /* S/U Min/Max */
                uint32_t c=next++;nv=next++;
                uint32_t o1[4]={t_bool,c,old,a[5]};mc7_ta_ins(&v,(op==236||op==238)?177:176,o1,4);
                bool mn=op==236||op==237;
                uint32_t o2[5]={T,nv,c,mn?old:a[5],mn?a[5]:old};mc7_ta_ins(&v,169,o2,5);break;}
            default:goto fail;
            }
            if(nv){
                uint32_t n4=next++;
                { uint32_t o[6]={v4,n4,nv,nv,nv,nv};mc7_ta_ins(&v,80,o,6); }           /* OpCompositeConstruct */
                { uint32_t o[3]={img,crd,n4};mc7_ta_ins(&v,99,o,3); }                  /* OpImageWrite */
            }
            { uint32_t o[1]={M};mc7_ta_ins(&v,249,o,1); }
            { uint32_t o[1]={M};mc7_ta_ins(&v,248,o,1); }
            if(has_res){uint32_t o[6]={a[0],R,Rn,N,old,E};mc7_ta_ins(&v,245,o,6);}     /* OpPhi */
            owner=M;(*count)++;
            i+=len;continue;
        }
        if(mc7_ta_is_term(op)&&owner!=orig_label){
            if(nremap==capremap){size_t c=capremap?capremap*2:64;
                uint32_t *f=realloc(remap_from,c*4),*t=f?realloc(remap_to,c*4):NULL;
                if(!f||!t){if(f)remap_from=f;goto fail;}
                remap_from=f;remap_to=t;capremap=c;}
            remap_from[nremap]=orig_label;remap_to[nremap]=owner;nremap++;
        }
        for(uint32_t q=0;q<len;q++)mc7_ta_push(&v,w[i+q]);
        i+=len;
    }
    if(v.oom||!*count)goto fail;
    /* OpPhi parents: a split block's edges now leave from its last part */
    for(size_t i=5;i<v.n;){
        uint32_t op=v.w[i]&0xffffu,len=v.w[i]>>16;
        if(!len)goto fail;
        if(op==245)for(uint32_t q=4;q<len;q+=2)for(size_t r=0;r<nremap;r++)if(v.w[i+q]==remap_from[r]){v.w[i+q]=remap_to[r];break;}
        i+=len;
    }
    v.w[3]=next;
    free(remap_from);free(remap_to);
    out=v.w;*out_n=v.n;goto done;
fail:
    free(v.w);free(remap_from);free(remap_to);*count=0;out=NULL;
done:
    free(tyof);free(tkind);free(ta);free(tb);free(tc);free(loophdr);free(tp_img);free(tp_crd);free(basevar);
    return out;
}
