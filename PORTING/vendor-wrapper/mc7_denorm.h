/* P41 (118.40.54): DenormPreserve for every shader (opt-in, MC7_DENORM=1).
 * FC 27's pixel shaders read an instance index from a flat varying that the
 * vertex shader wrote as intBitsToFloat(index): every small index is a
 * denormal float. The Arm driver flushes denormals unless the module asks to
 * keep them (SPV_KHR_float_controls, OpExecutionMode DenormPreserve 32), and a
 * flushed index reads the wrong record of the shader's storage buffer. The
 * module is made again without the mode when the driver refuses it. */
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static atomic_int mc7_dn_state=-1;
static int mc7_dn_on(void){
    int s=atomic_load(&mc7_dn_state);
    if(s<0){const char *e=getenv("MC7_DENORM");s=e&&strcmp(e,"0")!=0;atomic_store(&mc7_dn_state,s);
        if(s)LOGI("P41 DenormPreserve for every shader: on (MC7_DENORM=1)");}
    return s;
}
/* NC3 DENORM2: preserve missing FP32 denorm mode without dropping modules
 * merely because they already specify rounding, signed-zero or FP16/64
 * controls. Respect every explicit FP32 denorm choice; do not duplicate
 * capability or extension. No type/descriptor/interface rewrite. */
static uint32_t *mc7_dn_inject(const uint32_t *w,size_t nw,size_t *out_nw){
    if(!w||!out_nw||nw<8||w[0]!=0x07230203u)return NULL;
    static const char name[]="SPV_KHR_float_controls";
    const size_t nwords=(sizeof(name)+3)/4;
    uint32_t ent[8]={0};bool explicit32[8]={0};
    unsigned ne=0,missing=0;size_t cap_end=0,mode_at=0;
    bool has_cap=false,has_ext=false;
    size_t i=5;
    for(;i<nw;){
        const uint32_t op=w[i]&65535u,len=w[i]>>16;
        if(!len||len>nw-i)return NULL;
        if(op==17){
            if(len!=2)return NULL;
            cap_end=i+len;
            if(w[i+1]==4464u)has_cap=true;
        }else if(op==10){
            if(len==1+nwords&&!memcmp(w+i+1,name,sizeof(name)))has_ext=true;
        }else if(op==15){
            if(len<4)return NULL;
            unsigned e=0;for(;e<ne&&ent[e]!=w[i+2];e++){}
            if(e==ne){if(ne==8)return NULL;ent[ne++]=w[i+2];}
        }else if(op==16){
            if(len<3)return NULL;
            if(w[i+2]==4459u||w[i+2]==4460u){
                if(len!=4)return NULL;
                if(w[i+3]==32u)
                    for(unsigned e=0;e<ne;e++)if(ent[e]==w[i+1])explicit32[e]=true;
            }
        }else if(op!=11&&op!=14&&op!=331)break;
        i+=len;
    }
    mode_at=i;
    if(!ne||!cap_end||mode_at<cap_end)return NULL;
    for(unsigned e=0;e<ne;e++)if(!explicit32[e])missing++;
    if(!missing)return NULL;
    /* SPIR-V 1.4+ has core float controls; earlier versions need extension. */
    bool add_ext=!has_ext&&w[1]<0x00010400u;
    size_t add=(has_cap?0:2)+(add_ext?1+nwords:0)+(size_t)missing*4;
    if(nw>SIZE_MAX/4-add)return NULL;
    uint32_t *o=malloc((nw+add)*4);if(!o)return NULL;
    size_t k=0;
    memcpy(o,w,cap_end*4);k=cap_end;
    if(!has_cap){o[k++]=(2u<<16)|17u;o[k++]=4464u;}
    if(add_ext){
        o[k++]=(uint32_t)((1+nwords)<<16)|10u;
        memset(o+k,0,nwords*4);memcpy(o+k,name,sizeof(name));k+=nwords;
    }
    memcpy(o+k,w+cap_end,(mode_at-cap_end)*4);k+=mode_at-cap_end;
    for(unsigned e=0;e<ne;e++)if(!explicit32[e]){
        uint32_t m[4]={(4u<<16)|16u,ent[e],4459u,32u};
        memcpy(o+k,m,sizeof(m));k+=4;
    }
    memcpy(o+k,w+mode_at,(nw-mode_at)*4);k+=nw-mode_at;
    *out_nw=k;
    return o;
}
