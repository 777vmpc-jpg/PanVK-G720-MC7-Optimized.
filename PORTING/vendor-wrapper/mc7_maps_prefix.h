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
    /* P40: the host's file-backed pools (DM_MEM_FILEBACK_KINDS with
     * texture) leave the placement target as a shared, non-executable
     * mapping of the pool's file; VK_EXT_map_memory_placed replaces
     * whatever the caller reserved there. Off unless the caller sets it. */
    bool shared_target;
    uint64_t limit_prefix;
    size_t limit_digits;
};
static inline void mc7_maps_scan_limit(struct mc7_maps_scan *s){
    static const char digits[]="0123456789abcdef";
    char hex[2*sizeof(uintptr_t)];
    uintptr_t limit=s->src;
    if(s->source_ok||(!s->target_ok&&s->covered<limit))limit=s->covered;
    size_t left=sizeof(hex),n=0;
    do {
        hex[--left]=digits[limit&15u];
        limit>>=4;
        n++;
    } while(limit);
    /* Linux maps uses a minimum width of eight digits. The parser
     * still accepts other widths through the normal numeric path. */
    while(n<8){hex[--left]='0';n++;}
    uint64_t prefix=0;
    for(size_t i=0;i<8;i++)prefix=(prefix<<8)|(unsigned char)hex[left+i];
    s->limit_prefix=prefix;
    s->limit_digits=n;
}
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
    if(!s->limit_digits)mc7_maps_scan_limit(s);
    const size_t digits=s->limit_digits;
    /* For same-width addresses, the first eight ASCII hex digits order
     * their ranges. Normalize uppercase and leave ties to the parser. */
    if((size_t)(end-q)>digits&&(q[digits]==' '||q[digits]=='\t')){
        uint64_t prefix;
        memcpy(&prefix,q,sizeof(prefix));
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        prefix=__builtin_bswap64(prefix);
#endif
        if((prefix|UINT64_C(0x2020202020202020))<s->limit_prefix)return false;
    }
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
    if(!s->source_ok&&lo<=s->src&&s->src_end<=hi&&q[0]=='r'&&q[1]=='w'&&q[3]=='s'){
        s->source_ok=true;s->limit_digits=0;
    }
    if(!s->target_ok&&hi>s->covered){
        bool file_piece=s->shared_target&&q[3]=='s';
        if(lo>s->covered||q[2]!='-'||(!file_piece&&(s->alias?q[3]!='p':(q[0]!='-'||q[1]!='-')))){
            s->failed=true;return true;
        }
        s->covered=hi;s->limit_digits=0;
        if(hi>=s->dst_end)s->target_ok=true;
    }
    return s->source_ok&&s->target_ok;
}
