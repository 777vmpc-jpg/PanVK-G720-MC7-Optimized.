/* SPDX-License-Identifier: GPL-3.0-or-later
 * P157: finds the functions in a library named as the host's, and plays runs through the rule.
 * usage: test <libnxhost_new.so> <libnxhost_old.so> */
#include "mc7_p157_scene_frames.h"
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c) do{if(!(c)){printf("FAIL %s (line %d)\n",#c,__LINE__);exit(1);}}while(0)
static char last[200];static void say(const char *s){snprintf(last,sizeof last,"%s",s);}
static double at=1000,cost=6;
/* n pictures of a kind the GPU needs raw ms for; one between costs 6 more. Returns how many had one, and the changes by way of out. */
static unsigned run(p157_state *s,int kind,double raw,int n,int *fill,unsigned *changes){
 unsigned with=0;
 for(int i=0;i<n;i++){
  double ms=raw+(*fill?cost:0)+(i%5-2)*0.6;if(ms<16.7)ms=16.7;
  at+=ms;const int w=p157_step(s,kind,(uint64_t)at);
  if(w){CHECK((w==P157_FILL)!=*fill||!*changes);*fill=w==P157_FILL;++*changes;}
  with+=*fill;
 }
 return with;
}
int main(int argc,char **argv){
 CHECK(argc==3);
 p157_state s={0};int fill=0;unsigned ch=0;
 CHECK(!run(&s,P157_MENU,14,300,&fill,&ch)&&s.made&&ch==1);                       /* made in the menu, nothing between */
 CHECK(!run(&s,P157_PLAY,20,600,&fill,&ch)&&ch==1);                               /* play at 50 */
 CHECK(run(&s,P157_CLOSE,28,150,&fill,&ch)>=148&&ch==2);                          /* a cutscene: from the second picture on */
 CHECK(run(&s,P157_PLAY,21,600,&fill,&ch)<=2&&ch==3);                             /* back in play: gone after the third */
 for(int i=0;i<40;i++){run(&s,P157_CLOSE,30,1,&fill,&ch);run(&s,P157_PLAY,20,20,&fill,&ch);}
 CHECK(ch==3);                                                                    /* a lone picture is no cutscene */
 CHECK(run(&s,P157_CLOSE,38,100,&fill,&ch)>=98&&ch==4);
 for(int i=0;i<40;i++){run(&s,P157_PLAY,38,2,&fill,&ch);run(&s,P157_CLOSE,38,20,&fill,&ch);}
 CHECK(ch==4);                                                                    /* and a cutscene whose depth pass is missed twice stays one */
 CHECK(run(&s,P157_PLAY,32,300,&fill,&ch)>=260&&ch==6);                           /* a corner at 31: after a second */
 CHECK(run(&s,P157_PLAY,20,300,&fill,&ch)<=40&&ch==7);                            /* and over again */
 for(cost=3;cost<=13;cost+=2)for(double raw=16;raw<45;raw+=0.25)for(int k=P157_MENU;k<=P157_CLOSE;k++){       /* at no speed does it turn round and round */
  p157_state t={0};int f=0;unsigned c=0;run(&t,k,raw,900,&f,&c);CHECK(c<=3);
  if(k==P157_CLOSE&&raw>=22.5)CHECK(f);
  if(k!=P157_CLOSE)CHECK(raw>=27.5?f:raw<=25.5?!f:true);
  if(k==P157_PLAY){run(&t,k,33,300,&f,&c);CHECK(f);run(&t,k,20,300,&f,&c);CHECK(!f);}   /* slow, and well again: whatever one costs */
 }
 cost=6;
 {p157_state t={0};int f=0;unsigned c=0;run(&t,P157_CLOSE,17,900,&f,&c);CHECK(!f);}      /* a cutscene at 60 needs none */
 {p157_state t={0};int f=0;unsigned c=0;run(&t,P157_PLAY,20,200,&f,&c);at+=4000;run(&t,P157_PLAY,20,200,&f,&c);CHECK(!f&&c==1);}   /* a long wait is no speed */

 p157_run none={0};p157_picture(&none,P157_MENU,1,say);CHECK(none.state==-1&&strstr(last,"does not offer"));
 void *o=dlopen(argv[2],RTLD_NOW);CHECK(o);
 p157_run old={0};p157_picture(&old,P157_MENU,1,say);CHECK(old.state==-1);dlclose(o);
 void *l=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);CHECK(l);
 int *on=dlsym(l,"fake_on"),*target=dlsym(l,"fake_target"),*sets=dlsym(l,"fake_sets"),*state=dlsym(l,"fake_state"),*z=dlsym(l,"fake_zerofg");
 p157_host h;CHECK(p157_functions(&h)&&(void *)h.set==dlsym(l,"nxhost_framegen_set")&&(void *)h.status==dlsym(l,"nxhost_framegen_status")&&(void *)h.enabled==dlsym(l,"nxhost_framegen_enabled")&&(void *)h.generator==dlsym(l,"nxhost_framegen_backend_set"));
 *on=1;p157_run user={0};p157_picture(&user,P157_MENU,1,say);CHECK(user.state==-1&&!*sets&&strstr(last,"as you set it"));
 *on=0;p157_run r={0};uint64_t t=1;
 for(int i=0;i<100;i++)p157_picture(&r,P157_MENU,t+=17,say);
 CHECK(*on==1&&*target==40&&*sets==1&&*z);
 for(int i=0;i<100;i++)p157_picture(&r,P157_CLOSE,t+=30,say);
 CHECK(*on==1&&*target==0&&*sets==2);
 for(int i=0;i<100;i++)p157_picture(&r,P157_PLAY,t+=20,say);
 CHECK(*on==1&&*target==40&&*sets==3);
 *on=0;for(int i=0;i<100;i++)p157_picture(&r,P157_CLOSE,t+=30,say);
 CHECK(!*on&&*sets==3&&r.state==-1&&strstr(last,"switched off"));
 p157_run bad={0};*state=-1;for(int i=0;i<300;i++)p157_picture(&bad,P157_MENU,t+=17,say);
 CHECK(!*on&&*sets==5&&bad.state==-1&&strstr(last,"does not start"));
 puts("P157 PASS");return 0;
}
