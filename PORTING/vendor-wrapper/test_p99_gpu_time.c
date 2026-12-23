/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_p99_gpu_time.h"
int main(void){
 assert(p99_percent(NULL)==P99_AUTO&&p99_percent("")==P99_AUTO&&p99_percent("x")==P99_AUTO&&p99_percent("110x")==P99_AUTO&&p99_percent("-5")==P99_AUTO);
 assert(p99_percent("0")==100&&p99_percent("100")==100&&p99_percent("140")==140&&p99_percent("900")==300);
 VkQueryPoolCreateInfo c={VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,.queryType=VK_QUERY_TYPE_TIMESTAMP,.queryCount=1024};
 assert(p99_pool(&c)&&!p99_pool(NULL));
 /* the host's other pools: frame time, profiler, barrier sites; and occlusion of the same size */
 const uint32_t other[]={528,8192,4096,1023};
 for(unsigned i=0;i<4;i++){c.queryCount=other[i];assert(!p99_pool(&c));}
 c.queryCount=1024;c.queryType=VK_QUERY_TYPE_OCCLUSION;assert(!p99_pool(&c));
 assert(p99_scale(0,125)==0&&p99_scale(1000,125)==1250&&p99_scale(1000,100)==1000&&p99_scale(UINT64_MAX/2,200)>=UINT64_MAX-3);
 /* differences grow by the factor (13 MHz ticks, weeks of uptime), order is kept */
 const uint64_t t0=UINT64_C(31449600000000)+7;uint64_t prev=0;
 for(uint64_t d=0;d<400000;d+=1777){
  const uint64_t s=p99_scale(t0+d,125)-p99_scale(t0,125),want=d*5/4;
  assert(s+1>=want&&s<=want+1&&s>=prev);prev=s;
 }
 uint64_t v[4]={100,0,300,55};p99_clock ck={0};
 assert(p99_results(v,8,1,8,VK_QUERY_RESULT_64_BIT,&ck,125)&&v[0]==125&&v[1]==0);
 assert(p99_results(v,32,2,16,VK_QUERY_RESULT_64_BIT,&(p99_clock){0},200)&&v[0]==250&&v[2]==600&&v[1]==0&&v[3]==55);
 assert(!p99_results(v,32,1,8,0,&ck,125)&&!p99_results(v,32,1,16,VK_QUERY_RESULT_64_BIT|VK_QUERY_RESULT_WITH_AVAILABILITY_BIT,&ck,125)&&!p99_results(v,4,1,8,VK_QUERY_RESULT_64_BIT,&ck,125));
 assert(v[0]==250&&p99_scene(1920,1080)&&p99_scene(1176,664)&&p99_scene(2400,1080)&&!p99_scene(2048,2048)&&!p99_scene(256,1)&&!p99_scene(480,270));
 p99_size s[P99_SIZES]={0};
 for(int i=0;i<50;i++)p99_note(s,1920,1080);
 for(int i=0;i<30;i++)p99_note(s,1600+(uint32_t)i,900);
 unsigned found=0;for(unsigned i=0;i<P99_SIZES;i++)if(s[i].w==1920)found=s[i].n;
 assert(found==50);
 /* the clock: the speed changes, a stamp once given does not, order and the size of the differences stay */
 p99_clock c2={0};uint64_t given[4000],raw=t0,last=0;uint32_t pct=180;
 for(unsigned i=0;i<4000;i++){
  if(i%37==0)pct=100+(i*7)%116;
  raw+=1000+i%900;given[i]=p99_map(&c2,raw,pct);
  assert(given[i]>last&&(!i||(given[i]-last>=(raw-c2.s[c2.n-1].t<1000?0:1000)&&given[i]-last<=1900u*216/100+2)));last=given[i];
  if(i>5){uint64_t r=raw;for(unsigned k=0;k<5;k++)r-=1000+(i-k)%900;assert(p99_map(&c2,r,pct)==given[i-5]);}   /* read again, a frame later */
 }
 assert(!p99_map(&c2,0,pct)&&p99_map(&c2,5,pct)>=1&&c2.n<=P99_SEGS);
 puts("P99 PASS");return 0;
}
