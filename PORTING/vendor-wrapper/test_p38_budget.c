#include <assert.h>
#include <string.h>
#include "mc7_p38_budget.h"
int main(void){
    struct mc7_p38_budget b=mc7_p38_budget_for(2449,false);
    assert(!strcmp(b.reserve,"1024")&&!strcmp(b.batch,"16")&&!strcmp(b.inflight,"48")&&!strcmp(b.prewarm,"2048"));
    b=mc7_p38_budget_for(0,false);assert(!strcmp(b.inflight,"32"));
    b=mc7_p38_budget_for(3110,false);assert(!strcmp(b.batch,"16")&&!strcmp(b.inflight,"48")&&!strcmp(b.prewarm,"2048"));
    b=mc7_p38_budget_for(3584,false);assert(!strcmp(b.batch,"24")&&!strcmp(b.inflight,"64"));
    b=mc7_p38_budget_for(4000,false);assert(!strcmp(b.reserve,"896")&&!strcmp(b.inflight,"64"));
    b=mc7_p38_budget_for(0,true);assert(!strcmp(b.reserve,"1280")&&!strcmp(b.inflight,"32")&&!strcmp(b.prewarm,"1024"));
    b=mc7_p38_budget_for(3082,true);assert(!strcmp(b.reserve,"1280")&&!strcmp(b.batch,"16")&&!strcmp(b.inflight,"32")&&!strcmp(b.prewarm,"2048"));
    b=mc7_p38_budget_for(3583,true);assert(!strcmp(b.reserve,"1280")&&!strcmp(b.inflight,"32"));
    b=mc7_p38_budget_for(3584,true);assert(!strcmp(b.reserve,"1152")&&!strcmp(b.batch,"24")&&!strcmp(b.inflight,"48"));
    b=mc7_b2_fc_budget(3082,true,true);assert(!strcmp(b.reserve,"1536")&&!strcmp(b.prewarm,"1024")&&!strcmp(b.inflight,"32"));
    b=mc7_b2_fc_budget(3082,true,false);assert(!strcmp(b.reserve,"1280")&&!strcmp(b.prewarm,"2048"));
    b=mc7_b2_fc_budget(3584,true,true);assert(!strcmp(b.reserve,"1152")&&!strcmp(b.prewarm,"3072"));
    b=mc7_b2_fc_budget(3082,false,true);assert(!strcmp(b.reserve,"1024")&&!strcmp(b.prewarm,"2048"));
    assert(mc7_p38_pressure(296,0)==2&&mc7_p38_pressure(550,2)==2);
    assert(mc7_p38_pressure(700,2)==1&&mc7_p38_pressure(1100,1)==1);
    assert(mc7_p38_pressure(1280,1)==0&&mc7_p38_pressure(0,2)==2);
    return 0;
}
