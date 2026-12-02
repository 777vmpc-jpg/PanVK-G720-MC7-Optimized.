/* SPDX-License-Identifier: GPL-3.0-or-later
 * Bounded parser for fresh /proc/self/maps prefixes, not a VMA cache.
 * Kernel mappings are sorted; parse the lower address only for ranges
 * that could intersect the remaining source or target. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
struct mc7_maps_scan {
    uintptr_t src,src_end,covered,dst_end;
    bool alias,source_ok,target_ok,failed;
};
static inline bool mc7_maps_hex(const char **p,const char *end,uintptr_t *out){
    uintptr_t v=0;const char *start=*p;
    while(*p<end){
        unsigned c=(unsigned char)**p,d;
        if(c>='0'&&c<='9')d=c-'0';
        else if((c|32u)>='a'&&(c|32u)<='f')d=(c|32u)-'a'+10u;
        else break;
        if(v>(UINTPTR_MAX>>4))return false;
        v=(v<<4)|d; ++*p;
    }
    *out=v;return *p!=start;
}
static inline bool mc7_maps_prefix(struct mc7_maps_scan *s,const char *p,size_t n){
    const char *end=p+n;
    /* Only the first two native-width hexadecimal addresses and perms
     * matter. A path can contain arbitrary characters; never parse it. */
    size_t max=n<2*sizeof(uintptr_t)+1?n:2*sizeof(uintptr_t)+1;
    const char *dash=memchr(p,'-',max);
    if(!dash)return false;
    const char *q=dash+1;uintptr_t hi=0,lo=0;
    if(!mc7_maps_hex(&q,end,&hi)||q>=end||(*q!=' '&&*q!='\t'))return false;
    if((s->source_ok||hi<=s->src)&&(s->target_ok||hi<=s->covered))return false;
    const char *a=p;
    if(!mc7_maps_hex(&a,dash,&lo)||a!=dash||hi<=lo)return false;
    if(!s->source_ok&&lo>s->src){s->failed=true;return true;}
    while(q<end&&(*q==' '||*q=='\t'))++q;
    if(end-q<4)return false;
    /* Do not accept a malformed permissions prefix as a valid reservation. */
    if((q[0]!='r'&&q[0]!='-')||(q[1]!='w'&&q[1]!='-')||
       (q[2]!='x'&&q[2]!='-')||(q[3]!='s'&&q[3]!='p'))return false;
    if(!s->source_ok&&lo<=s->src&&s->src_end<=hi&&q[0]=='r'&&q[1]=='w'&&q[3]=='s')s->source_ok=true;
    if(!s->target_ok&&hi>s->covered){
        if(lo>s->covered||q[2]!='-'||(s->alias?q[3]!='p':(q[0]!='-'||q[1]!='-'))){
            s->failed=true;return true;
        }
        s->covered=hi;if(hi>=s->dst_end)s->target_ok=true;
    }
    return s->source_ok&&s->target_ok;
}
