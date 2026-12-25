/* SPDX-License-Identifier: GPL-3.0-or-later */
/* P138 (118.40.207): the texture reads of FC 27's pixel shaders without a test in front of each.
 *
 * The host's translator puts one before every read: coordinates that are not a number become 0 (OpSelect on OpIsNan). Since 118 P40 has written every such test as
 * bit arithmetic, so that ARM's compiler keeps it; it was the light that needed that, and there the tests stay. Before a texture read they protect nothing: a read
 * at such a place gives some texel, never a value that is not a number. The scenes' main materials have 15 to 43 of them. Counted with Mesa's compiler for this
 * family they are 6 to 12 % of the work of the unit that is busiest there (shifts, masks, reciprocals) and 4 to 6 % of the next one.
 *
 * Here the read takes the coordinates as they came; a test nothing uses any more goes when the driver compiles. Only pixel shaders. MC7_FC_COORDS=0 off. */
#ifndef MC7_P138_COORDS_H
#define MC7_P138_COORDS_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
enum { P138_ENTRY=15,P138_FUNCTION=54,P138_IS_NAN=156,P138_SELECT=169,P138_READ0=87,P138_READ1=97,P138_FETCH=95 };
/* A copy (malloc'd, as long as the module) with the reads changed, their number in *reads; NULL: not a pixel shader, nothing to change, or not understood. */
static uint32_t *p138_coords(const uint32_t *w,size_t n,unsigned *reads){
    *reads=0;
    if(!w||n<6||w[0]!=0x07230203u||w[3]<2||w[3]>(1u<<22))return NULL;
    const uint32_t bound=w[3];size_t i;bool pixel=false,other=false;
    for(i=5;i<n;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,op=w[i]&65535u;
        if(!c||c>n-i)return NULL;
        if(op==P138_ENTRY&&c>2){if(w[i+1]==4)pixel=true;else other=true;}
        if(op==P138_FUNCTION)break;
    }
    if(!pixel||other)return NULL;
    uint32_t *from=calloc(bound,4),*o=NULL;   /* for a test's result x the value tested, for a select's result the coordinates as they came */
    if(!from)return NULL;
    for(;i<n;i+=w[i]>>16){
        const uint32_t c=w[i]>>16,op=w[i]&65535u;
        if(!c||c>n-i){free(from);free(o);*reads=0;return NULL;}
        if(op==P138_IS_NAN&&c==4&&w[i+2]<bound)from[w[i+2]]=w[i+3];
        else if(op==P138_SELECT&&c==6&&w[i+2]<bound&&w[i+3]<bound&&from[w[i+3]]&&from[w[i+3]]==w[i+5])from[w[i+2]]=w[i+5];
        else if(op>=P138_READ0&&op<=P138_READ1&&op!=P138_FETCH&&c>4&&w[i+4]<bound&&from[w[i+4]]){
            if(!o){o=malloc(n*4);if(!o){free(from);return NULL;}memcpy(o,w,n*4);}
            o[i+4]=from[w[i+4]];++*reads;
        }
    }
    free(from);return o;
}
#endif
