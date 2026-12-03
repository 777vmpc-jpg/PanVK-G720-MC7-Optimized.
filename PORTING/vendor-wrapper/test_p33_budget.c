/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "mc7_p33_budget.h"
int main(void){
    struct mc7_p33_budget b=mc7_p33_budget(0,-1.,-1.);
    assert(!b.ample&&!b.constrained&&!strcmp(b.compile_slots,"1")&&!strcmp(b.upload_workers,"2"));
    b=mc7_p33_budget(4096,-1.,-1.);
    assert(!b.ample&&!strcmp(b.upload_inflight,"64"));
    b=mc7_p33_budget(4096,0.,1.);
    assert(b.ample&&!b.constrained&&!strcmp(b.compile_slots,"2")&&!strcmp(b.upload_inflight,"96"));
    b=mc7_p33_budget(4096,5.,0.);
    assert(b.constrained&&!b.ample&&!strcmp(b.upload_batch,"16"));
    b=mc7_p33_budget(1024,-1.,-1.);
    assert(b.constrained&&!strcmp(b.upload_inflight,"48")&&!strcmp(b.compile_slots,"1"));
    b=mc7_p33_budget(4096,0.,10.);
    assert(!b.ample&&!b.constrained);
    puts("P33 MC7 M6G pressure and startup budget tests passed");
    return 0;
}
