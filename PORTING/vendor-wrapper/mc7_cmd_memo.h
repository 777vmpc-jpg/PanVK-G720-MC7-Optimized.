/* SPDX-License-Identifier: GPL-3.0-or-later
 * Two-way thread-local command buffer memo. Only live positive entries;
 * externally synchronized Vulkan command buffers and bucket epochs govern
 * lifetime. A collision never changes command state. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#define MC7_CMD_MEMO_SETS 64u
struct mc7_cmd_memo_entry { uintptr_t key; void *value; uint64_t epoch; };
struct mc7_cmd_memo_set { struct mc7_cmd_memo_entry way[2]; unsigned next; };
static inline unsigned mc7_cmd_memo_slot(uintptr_t key){
    uint64_t h=(uint64_t)key;
    h^=h>>33;h*=UINT64_C(0xff51afd7ed558ccd);h^=h>>33;
    return (unsigned)(h&(MC7_CMD_MEMO_SETS-1));
}
static inline void *mc7_cmd_memo_get(struct mc7_cmd_memo_set *m,uintptr_t key,uint64_t epoch){
    struct mc7_cmd_memo_set *s=&m[mc7_cmd_memo_slot(key)];
    for(unsigned i=0;i<2;i++){
        struct mc7_cmd_memo_entry *e=&s->way[i];
        if(e->value&&e->key==key&&e->epoch==epoch){s->next=i^1u;return e->value;}
    }
    return NULL;
}
static inline void mc7_cmd_memo_put(struct mc7_cmd_memo_set *m,uintptr_t key,uint64_t epoch,void *value){
    if(!value)return;
    struct mc7_cmd_memo_set *s=&m[mc7_cmd_memo_slot(key)];
    unsigned i=s->next;
    for(unsigned j=0;j<2;j++){
        if(s->way[j].value&&s->way[j].key==key){i=j;break;}
        if(!s->way[j].value){i=j;break;}
    }
    s->way[i]=(struct mc7_cmd_memo_entry){key,value,epoch};s->next=i^1u;
}
