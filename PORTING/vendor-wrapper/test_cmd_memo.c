/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_cmd_memo.h"
int main(void){
    struct mc7_cmd_memo_set m[MC7_CMD_MEMO_SETS]={0};
    int a=1,b=2,c=3;
    uintptr_t k[3]={1,0,0},next=2;
    for(unsigned i=1;i<3;i++){
        do{assert(next<100000u);k[i]=next++;}while(mc7_cmd_memo_slot(k[i])!=mc7_cmd_memo_slot(k[0]));
    }
    assert(!mc7_cmd_memo_get(m,k[0],1));
    mc7_cmd_memo_put(m,k[0],1,&a);mc7_cmd_memo_put(m,k[1],1,&b);
    assert(mc7_cmd_memo_get(m,k[1],1)==&b);
    assert(mc7_cmd_memo_get(m,k[0],1)==&a);
    mc7_cmd_memo_put(m,k[2],1,&c);
    assert(!mc7_cmd_memo_get(m,k[1],1));
    assert(mc7_cmd_memo_get(m,k[0],1)==&a);
    assert(!mc7_cmd_memo_get(m,k[0],2));
    mc7_cmd_memo_put(m,k[0],2,&b);
    assert(!mc7_cmd_memo_get(m,k[0],1));
    assert(mc7_cmd_memo_get(m,k[0],2)==&b);
    mc7_cmd_memo_put(m,k[1],1,NULL);
    assert(!mc7_cmd_memo_get(m,k[1],1));
    assert(mc7_cmd_memo_get(m,k[2],1)==&c);
    puts("P10 command memo: collisions, LRU, epoch invalidation and no negative entries passed");
    return 0;
}
