/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_maps_prefix.h"
#define LINE(s,l) mc7_maps_prefix(&(s),l,sizeof(l)-1)
static struct mc7_maps_scan initial(bool alias){
    return (struct mc7_maps_scan){.src=0x3000,.src_end=0x4000,.covered=0x6000,.dst_end=0x8000,.alias=alias,.source_ok=alias};
}
int main(void){
    struct mc7_maps_scan s=initial(false);
    assert(!LINE(s,"1000-2000 rw-p 00000000 00:00 0"));
    assert(!LINE(s,"3000-4000 rw-s 00000000 00:00 0"));
    assert(s.source_ok&&!s.target_ok);
    assert(!LINE(s,"6000-7000 ---p 00000000 00:00 0"));
    assert(LINE(s,"7000-9000 ---p 00000000 00:00 0"));
    assert(s.source_ok&&s.target_ok&&!s.failed);
    s=initial(false);
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(LINE(s,"7000-9000 ---p "));
    assert(s.failed&&!s.target_ok);
    s=initial(false);
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(LINE(s,"6000-9000 rw-p "));
    assert(s.failed);
    s=initial(true);
    assert(LINE(s,"6000-9000 rw-p "));
    assert(s.source_ok&&s.target_ok&&!s.failed);
    s=initial(true);
    assert(LINE(s,"6000-9000 rw-s "));
    assert(s.failed);
    s=initial(true);
    assert(LINE(s,"6000-9000 r-xp "));
    assert(s.failed);
    s=initial(false);
    assert(!LINE(s,"3000-3800 rw-s "));
    assert(LINE(s,"3800-4000 rw-s "));
    assert(s.failed&&!s.source_ok);
    s=initial(false);
    s.src=0x9000;s.src_end=0xa000;
    assert(!LINE(s,"6000-8000 ---p "));
    assert(LINE(s,"9000-a000 rw-s "));
    assert(s.source_ok&&s.target_ok&&!s.failed);
    s=initial(false);
    assert(!LINE(s,"00001000-00003000 rw-p "));
    assert(!LINE(s,"00003000-00004000 rw-s "));
    assert(LINE(s,"00006000-0000a000 ---p "));
    assert(s.source_ok&&s.target_ok&&!s.failed);
    s=initial(true);
    s.covered=0xa000;s.dst_end=0xc000;
    assert(!LINE(s,"00009000-0000a000 rw-s "));
    assert(LINE(s,"0000a000-0000c000 rw-p "));
    assert(s.target_ok&&!s.failed);
    s=initial(false);
    assert(!LINE(s,"3000-4000 rw-"));
    assert(!s.source_ok);
    assert(!LINE(s,"3000-fffffffffffffffff rw-s "));
    assert(!s.source_ok);
    /* Malformed flags must never be accepted as an alias target. */
    s=initial(true);
    assert(!LINE(s,"6000-9000 zz-p "));
    assert(!s.target_ok);
    s=initial(false);
    assert(!LINE(s,"3000-4000 rw?s "));
    assert(!s.source_ok);
    s=initial(true);
    assert(LINE(s,"6000-9000 ---p "));
    assert(s.target_ok&&!s.failed);
    s=initial(false);
    char raw[]={'3','0','0','0','-','4','0','0','0',' ','r','w','-','s'};
    assert(!mc7_maps_prefix(&s,raw,sizeof(raw))&&s.source_ok);
    /* P40: shared non-executable file pieces only with shared_target. */
    s=initial(false);
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(LINE(s,"6000-9000 r--s "));
    assert(s.failed);
    s=initial(false);s.shared_target=true;
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(!LINE(s,"6000-7000 r--s "));
    assert(LINE(s,"7000-9000 ---p "));
    assert(s.source_ok&&s.target_ok&&!s.failed);
    s=initial(true);s.shared_target=true;
    assert(LINE(s,"6000-9000 rw-s "));
    assert(s.target_ok&&!s.failed);
    s=initial(false);s.shared_target=true;
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(LINE(s,"6000-9000 r-xs "));
    assert(s.failed);
    s=initial(false);s.shared_target=true;
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(LINE(s,"6000-9000 rw-p "));
    assert(s.failed);
    s=initial(false);s.shared_target=true;
    assert(!LINE(s,"3000-4000 rw-s "));
    assert(!LINE(s,"6000-7000 r--s "));
    assert(LINE(s,"7800-9000 ---p "));
    assert(s.failed&&!s.target_ok);
    puts("R70 maps parser: source identity permissions, target coverage, gaps, overflow, bounded reads passed");
    return 0;
}
