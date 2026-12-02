/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Protect explicit dual-source interfaces before consulting optimized caches.
 * SPIR-V Index decoration = 32, OpDecorate=71, OpMemberDecorate=72.
 * Return false on malformed instructions and multi-entry modules.
 * This is an isolation guard, not synthesis of missing shader outputs. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
static inline bool mc7_shader_safe_candidate(const uint32_t *w,size_t n){
    if(!w||n<5||w[0]!=0x07230203u)return false;
    unsigned entries=0;
    for(size_t i=5;i<n;){
        unsigned wc=w[i]>>16,op=w[i]&65535u;
        if(!wc||wc>n-i)return false;
        if(op==15){
            if(wc<4||(w[i+1]!=0&&w[i+1]!=4)||++entries>1)return false;
        }
        if((op==71&&wc>=3&&w[i+2]==32)||(op==72&&wc>=4&&w[i+3]==32))return false;
        i+=wc;
    }
    return entries==1;
}
