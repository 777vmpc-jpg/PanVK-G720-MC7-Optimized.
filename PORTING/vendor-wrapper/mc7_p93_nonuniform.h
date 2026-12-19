/* P93: make explicit at the Vulkan SPIR-V boundary the descriptor
 * NonUniform data flow addressed in Mesa commit 6c96fd1ce45f.
 * Independent implementation, limited to direct OpSampledImage -> OpImage.
 * Never introduce a new capability, change descriptors, arithmetic or I/O.
 * Caller validates the resulting module before handing it to native ID9. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#define P93_NU_DEC 5300u
#define P93_NU_CAP 5301u
#define P93_NU_MAX_IDS 262144u
#define P93_NU_MAX_WORDS (1u<<20)
static inline uint32_t *p93_nonuniform(const uint32_t *w,size_t n,size_t *on,unsigned *added){
    if(on)*on=0;
    if(added)*added=0;
    if(!w||!on||!added||n<5||n>P93_NU_MAX_WORDS||w[0]!=0x07230203u||
       w[3]<2||w[3]>P93_NU_MAX_IDS)return NULL;
    uint32_t bound=w[3];bool cap=false,has_image=false;size_t insert=0;
    /* No allocations for the common module without this instruction pair. */
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(!len||len>n-i)return NULL;
        if(op==17&&len==2&&w[i+1]==P93_NU_CAP)cap=true;
        if(op==71&&len==3&&w[i+2]==P93_NU_DEC){
            if(!w[i+1]||w[i+1]>=bound)return NULL;
            insert=i+len;
        }
        if(op==100&&len==4)has_image=true;
        i+=len;
    }
    if(!cap||!has_image||!insert)return NULL;
    uint8_t *state=calloc(bound,1);if(!state)return NULL;
    enum { DECORATED=1, PROPAGATED=2, ADD=4 };
    unsigned count=0;
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(op==71&&len==3&&w[i+2]==P93_NU_DEC)state[w[i+1]]|=DECORATED;
        i+=len;
    }
    /* Restrict the repair to directly decorated loads or sampled image
     * results. Complex phi, group decorations and indirect aliases remain
     * exactly as received; a new decoration is never inferred from uniform data. */
    for(size_t i=5;i<n;){
        uint32_t len=w[i]>>16,op=w[i]&65535u;
        if(op==86&&len==5){
            uint32_t id=w[i+2],im=w[i+3],sam=w[i+4];
            if(!id||!im||!sam||id>=bound||im>=bound||sam>=bound)goto invalid;
            if((state[im]|state[sam])&DECORATED)state[id]|=PROPAGATED;
        }else if(op==100&&len==4){
            uint32_t id=w[i+2],src=w[i+3];
            if(!id||!src||id>=bound||src>=bound)goto invalid;
            if((state[src]&(DECORATED|PROPAGATED))&&!(state[id]&(DECORATED|ADD))){
                state[id]|=ADD;if(++count>1024)goto invalid;
            }
        }
        i+=len;
    }
    if(!count)goto invalid;
    uint32_t *out=malloc((n+(size_t)count*3)*sizeof(uint32_t));
    if(!out)goto invalid;
    memcpy(out,w,insert*4);
    size_t k=insert;
    for(uint32_t id=1;id<bound;id++)if(state[id]&ADD){
        out[k++]=(3u<<16)|71u;out[k++]=id;out[k++]=P93_NU_DEC;
    }
    memcpy(out+k,w+insert,(n-insert)*4);
    free(state);*on=n+(size_t)count*3;*added=count;return out;
invalid:
    free(state);return NULL;
}
