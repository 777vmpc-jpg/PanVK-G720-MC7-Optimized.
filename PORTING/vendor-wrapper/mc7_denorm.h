/* P41 (118.40.54): DenormPreserve for every shader (opt-in, MC7_DENORM=1).
 * FC 27's pixel shaders read an instance index from a flat varying that the
 * vertex shader wrote as intBitsToFloat(index): every small index is a
 * denormal float. The Arm driver flushes denormals unless the module asks to
 * keep them (SPV_KHR_float_controls, OpExecutionMode DenormPreserve 32), and a
 * flushed index reads the wrong record of the shader's storage buffer. The
 * module is made again without the mode when the driver refuses it. */
#include <stdlib.h>
#include <string.h>
static atomic_int mc7_dn_state=-1;
static int mc7_dn_on(void){
    int s=atomic_load(&mc7_dn_state);
    if(s<0){
        const char *e=getenv("MC7_DENORM");
        if(!e&&!getenv("DM_TEMP"))return 0;
        s=e&&strcmp(e,"0")!=0;atomic_store(&mc7_dn_state,s);
        if(s)LOGI("P41 DenormPreserve for every shader: on (MC7_DENORM=1)");
    }
    return s;
}
/* malloc'd copy with the mode added, or NULL (module already sets float controls, or not SPIR-V). */
static uint32_t *mc7_dn_inject(const uint32_t *w,size_t nw,size_t *out_nw){
    if(nw<8||w[0]!=0x07230203u)return NULL;
    uint32_t ent[8];unsigned ne=0;size_t cap_end=0,mode_at=0;
    size_t i=5;
    for(;i<nw;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;
        if(!len||i+len>nw)return NULL;
        if(op==17)cap_end=i+len;                       /* OpCapability */
        else if(op==15){if(ne<8)ent[ne++]=w[i+2];}     /* OpEntryPoint: model, id */
        else if(op==16){if(len>=3&&(w[i+2]>=4459&&w[i+2]<=4463))return NULL;}   /* float controls already set */
        else if(op!=10&&op!=11&&op!=14&&op!=331)break; /* extension, import, memory model, ExecutionModeId pass */
        i+=len;
    }
    mode_at=i;
    if(!ne||!cap_end||mode_at<cap_end)return NULL;
    static const char name[]="SPV_KHR_float_controls";
    size_t nwords=(sizeof(name)+3)/4;
    uint32_t ext[1+8]={0};
    ext[0]=(uint32_t)((1+nwords)<<16)|10u;
    memcpy(&ext[1],name,sizeof(name));
    uint32_t cap[2]={(2u<<16)|17u,4464u};              /* DenormPreserve */
    size_t add=2+(1+nwords)+(size_t)ne*4;
    uint32_t *o=malloc((nw+add)*4);if(!o)return NULL;
    size_t k=0;
    memcpy(o,w,cap_end*4);k=cap_end;
    memcpy(o+k,cap,sizeof(cap));k+=2;
    memcpy(o+k,ext,(1+nwords)*4);k+=1+nwords;
    memcpy(o+k,w+cap_end,(mode_at-cap_end)*4);k+=mode_at-cap_end;
    for(unsigned e=0;e<ne;e++){uint32_t m[4]={(4u<<16)|16u,ent[e],4459u,32u};memcpy(o+k,m,sizeof(m));k+=4;}
    memcpy(o+k,w+mode_at,(nw-mode_at)*4);k+=nw-mode_at;
    *out_nw=k;
    return o;
}
