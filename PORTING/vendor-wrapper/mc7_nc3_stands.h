#pragma once
#include <stdbool.h>
#include <stdint.h>
/* Repeated P44 audit signatures in the user's FC27 sessions.
 * These are crowd candidates, not visually confirmed object identities.
 * No wildcard, generic alpha material or draw-number filtering. */
static inline bool nc3_stands_signature(uint64_t fs,unsigned attachment_count,
    bool blend,unsigned src_color,unsigned dst_color,unsigned src_alpha,unsigned dst_alpha,
    unsigned color_op,unsigned alpha_op){
    return (fs==UINT64_C(0x447b673fb63da36f)||fs==UINT64_C(0x3eb031d7ba5afc5f))&&
        attachment_count==1&&blend&&src_color==1u&&dst_color==15u&&src_alpha==1u&&dst_alpha==7u&&
        color_op==0u&&alpha_op==0u;
}
