/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_maps_prefix.h"
#define LINE(s,l) mc7_maps_prefix(&(s),l,sizeof(l)-1)
static struct mc7_maps_scan initial(bool alias){
    return (struct mc7_maps_scan){.src=0x3000,.src_end=0x4000,.covered=0x6000,.dst_end=0x8000,.alias=alias,.source_ok=alias};
}
int main(void){
    const char hex[]="0123456789aAbBcCdDeEfF";
    for(unsigned i=0;i<sizeof(hex)-1;i++){
        const char *p=hex+i;uintptr_t v=0;
        assert(mc7_maps_hex(&p,hex+i+1,&v)&&p==hex+i+1);
        assert(v==(i<10?i:10+(i-10)/2));
    }
    for(unsigned i=0;i<256;i++){
        char ch=(char)i;const char *p=&ch;uintptr_t v=0;
        bool valid=(i>='0'&&i<='9')||(i>='a'&&i<='f')||(i>='A'&&i<='F');
        assert(mc7_maps_hex(&p,&ch+1,&v)==valid);
    }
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
    assert(!LINE(s,"3000-4000 rw-"));
    assert(!s.source_ok);
    assert(!LINE(s,"3000-fffffffffffffffff rw-s "));
    assert(!s.source_ok);
    char raw[]={'3','0','0','0','-','4','0','0','0',' ','r','w','-','s'};
    assert(!mc7_maps_prefix(&s,raw,sizeof(raw))&&s.source_ok);
    puts("R70 maps parser: source identity permissions, target coverage, gaps, overflow, bounded reads passed");
    return 0;
}
