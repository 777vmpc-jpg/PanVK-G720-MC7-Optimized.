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
    b=mc7_p38_budget_for(0,true);assert(!strcmp(b.reserve,"1536")&&!strcmp(b.batch,"8")&&!strcmp(b.inflight,"16")&&!strcmp(b.prewarm,"256"));
    b=mc7_p38_budget_for(2047,true);assert(!strcmp(b.inflight,"16"));
    b=mc7_p38_budget_for(2048,true);assert(!strcmp(b.inflight,"24")&&!strcmp(b.prewarm,"1024"));
    b=mc7_p38_budget_for(2809,true);assert(!strcmp(b.reserve,"1536")&&!strcmp(b.batch,"8")&&!strcmp(b.inflight,"24"));
    b=mc7_p38_budget_for(3071,true);assert(!strcmp(b.inflight,"24"));
    b=mc7_p38_budget_for(3072,true);assert(!strcmp(b.reserve,"1408")&&!strcmp(b.batch,"16")&&!strcmp(b.inflight,"32"));
    b=mc7_p38_budget_for(3583,true);assert(!strcmp(b.reserve,"1408")&&!strcmp(b.inflight,"32"));
    b=mc7_p38_budget_for(3584,true);assert(!strcmp(b.reserve,"1280")&&!strcmp(b.batch,"24")&&!strcmp(b.inflight,"48"));
    assert(mc7_p38_pressure(388,0)==2&&mc7_p38_pressure(895,0)==2);
    assert(mc7_p38_pressure(896,0)==1&&mc7_p38_pressure(1151,2)==2);
    assert(mc7_p38_pressure(1152,2)==1&&mc7_p38_pressure(1535,1)==1);
    assert(mc7_p38_pressure(1791,1)==1&&mc7_p38_pressure(1792,1)==0);
    assert(mc7_p38_pressure(0,2)==2&&mc7_p38_pressure(0,0)==0);
    return 0;
}
