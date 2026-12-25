/* SPDX-License-Identifier: GPL-3.0-or-later
 * P157 (118.40.217): generated frames in FC 27's cutscenes and replays, and only there.
 *
 * In the 1080p cutscenes and replays the GPU needs 25 to 35 ms for a picture: 24 to 37 a
 * second, whatever is taken off a shader. Peanuts Native 0.2.x can put a picture of its
 * own between two of the game's (ZeroFG, Frame generation in its side panel), but only
 * for the whole game, also in play, where it would cost speed and answer later. The host
 * library exports what the panel calls; here it is called when the kind of the picture
 * shown (P101) changes:
 *
 *   a cutscene, a replay, a close shot    one generated picture after each of the game's
 *   play and menus at 40 a second or more none (the "target" of 40 is met without any)
 *   any scene that stays under 38         as a cutscene, until it is well over again
 *   a cutscene that would run at 57 or so none needed
 *
 * It is made once, in the first menu with a 3D scene (some 200 ms), and stays made: off
 * and on again would cost that at every shot.
 *
 * The user's own choice comes first: frame generation already on is left alone, and one
 * switched off in the panel meanwhile is not switched on again in that run. A host without
 * the functions, or whose generator does not start: nothing, one line in the log.
 * MC7_FC_GEN=0 off, 1 (default) as above. */
#ifndef MC7_P157_SCENE_FRAMES_H
#define MC7_P157_SCENE_FRAMES_H
#include <elf.h>
#include <link.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct{
 int (*enabled)(void);
 void (*set)(int on,int multiplier,int target_rate,int flow_pct);
 int (*status)(char *buf,int n);
 void (*generator)(const char *name);
}p157_host;

/* ---- the rule: what to do at each of the game's pictures. No calls, no clock: test_p157_scene_frames.c plays runs through it. */
enum{P157_MENU=1,P157_PLAY=2,P157_CLOSE=3};
enum{P157_NOTHING=0,P157_REST,P157_FILL};      /* change nothing; from now on none; from now on one after each */
typedef struct{int kind,next;unsigned same,since;float ms,plain,cost;uint64_t last;bool made,fill;}p157_state;
#define P157_SETTLE 30u   /* pictures the mean is taken over before it counts, and the least between two changes for speed */
static inline int p157_step(p157_state *s,int kind,uint64_t now_ms){
 const uint64_t gap=s->last&&now_ms>s->last?now_ms-s->last:0;
 s->last=now_ms;
 /* what the shot is: two pictures in a row to start one, three to leave it (a prepass that comes and goes) */
 if(kind==s->next)s->same++;else{s->next=kind;s->same=1;}
 if(kind!=s->kind&&s->same>=(s->kind==P157_CLOSE?3u:2u)){s->kind=kind;s->ms=0;s->since=0;}
 else if(gap&&gap<=100){s->ms=s->ms>0?s->ms+((float)gap-s->ms)*0.08f:(float)gap;if(s->since<1000000u)s->since++;}   /* over 100 ms: a wait, not a speed */
 if(!s->kind)return P157_NOTHING;
 if(!s->made){if(s->kind!=P157_MENU&&s->since<P157_SETTLE)return P157_NOTHING;s->made=true;s->since=0;s->fill=s->kind==P157_CLOSE;return s->fill?P157_FILL:P157_REST;}
 bool fill=s->fill;
 if(!s->since)fill=s->kind==P157_CLOSE;                       /* a new kind of shot: at once */
 else if(s->since>=P157_SETTLE){                              /* and by its speed, with room between the two so that the generator's own cost does not turn it round */
  if(s->kind==P157_CLOSE)fill=fill?s->ms>=23.5f:s->ms>22.0f;
  else{
   if(fill&&s->plain>0){const float had=s->plain*0.04f-1.0f,c=(s->ms-s->plain)/(1.0f-(had<0?0:had>0.6f?0.6f:had)),k=c<3?3:c>14?14:c;s->cost=s->cost>0?(s->cost+k)*0.5f:k;s->plain=0;}   /* what one between costs here (under 40 a second some had one already), so that play that has picked up again is seen */
   fill=fill?s->ms>=22.5f+(s->cost>0?s->cost:6.0f):s->ms>26.5f;
  }
 }
 if(fill==s->fill)return P157_NOTHING;
 s->plain=fill&&s->since?s->ms:0;
 s->fill=fill;if(s->since){s->since=1;s->ms=0;}
 return fill?P157_FILL:P157_REST;
}

/* ---- the host's functions, by name from its own symbol table: the driver's namespace does not see the library through dlsym */
typedef struct{unsigned libs;void *fn[4];}p157_find;
static uint32_t p157_hash(const char *s){uint32_t h=5381;for(;*s;s++)h=h*33u+(uint8_t)*s;return h;}
static int p157_lib(struct dl_phdr_info *info,size_t size,void *arg){
 (void)size;p157_find *f=arg;
 static const char *const want[4]={"nxhost_framegen_enabled","nxhost_framegen_set","nxhost_framegen_status","nxhost_framegen_backend_set"};
 const char *b=info->dlpi_name?strrchr(info->dlpi_name,'/'):NULL;b=b?b+1:info->dlpi_name?info->dlpi_name:"";
 if(strncmp(b,"libnxhost",9))return 0;
 f->libs++;
 const uintptr_t base=(uintptr_t)info->dlpi_addr;const ElfW(Dyn) *d=NULL;
 for(unsigned i=0;i<info->dlpi_phnum;i++)if(info->dlpi_phdr[i].p_type==PT_DYNAMIC)d=(const ElfW(Dyn) *)(base+info->dlpi_phdr[i].p_vaddr);
 uintptr_t sym=0,str=0,gnu=0;
 for(;d&&d->d_tag!=DT_NULL;d++){
  const uintptr_t v=(uintptr_t)d->d_un.d_ptr,a=v<base?v+base:v;   /* glibc has relocated them, Android's linker has not */
  if(d->d_tag==DT_SYMTAB)sym=a;else if(d->d_tag==DT_STRTAB)str=a;else if(d->d_tag==DT_GNU_HASH)gnu=a;
 }
 if(!sym||!str||!gnu)return 0;
 const uint32_t *h=(const uint32_t *)gnu,buckets=h[0],first=h[1],bloom=h[2];
 if(!buckets)return 0;
 const uint32_t *bucket=(const uint32_t *)((const ElfW(Addr) *)(h+4)+bloom),*chain=bucket+buckets;
 for(unsigned k=0;k<4;k++){
  const uint32_t w=p157_hash(want[k]);uint32_t i=bucket[w%buckets];
  if(i<first)continue;
  for(;;i++){
   const uint32_t c=chain[i-first];const ElfW(Sym) *s=(const ElfW(Sym) *)sym+i;
   if((c|1u)==(w|1u)&&s->st_shndx!=SHN_UNDEF&&(s->st_info&15)==STT_FUNC&&!strcmp((const char *)str+s->st_name,want[k])){f->fn[k]=(void *)(base+s->st_value);break;}
   if(c&1u)break;
  }
 }
 return 0;
}
static inline bool p157_functions(p157_host *h){
 p157_find f={0};dl_iterate_phdr(p157_lib,&f);
 if(f.libs!=1)return false;
 for(unsigned k=0;k<4;k++)if(!f.fn[k])return false;
 memcpy(&h->enabled,&f.fn[0],sizeof(void *));memcpy(&h->set,&f.fn[1],sizeof(void *));memcpy(&h->status,&f.fn[2],sizeof(void *));memcpy(&h->generator,&f.fn[3],sizeof(void *));
 return true;
}

/* ---- one picture of the game's; say gets the few lines for the log */
typedef struct{p157_host h;p157_state s;int state;unsigned pictures,changes,filled;}p157_run;   /* state: 0 not looked, 1 ours, -1 left alone */
static inline void p157_picture(p157_run *r,int kind,uint64_t now_ms,void (*say)(const char *)){
 if(r->state<0)return;
 if(!r->state){
  if(!p157_functions(&r->h)){r->state=-1;say("P157 frames between in cutscenes: this version of the app does not offer them");return;}
  if(r->h.enabled()){r->state=-1;say("P157 frame generation is on in the app: left as you set it");return;}
  r->state=1;
 }
 const bool made=r->s.made;
 if(made&&!r->h.enabled()){r->state=-1;say("P157 frame generation was switched off in the app: left off");return;}
 r->pictures++;r->filled+=r->s.fill;
 if(made&&!(r->pictures%120)){
  char why[120]="";
  if(r->h.status(why,sizeof why)<0){r->state=-1;r->h.set(0,2,0,50);say("P157 the app's frame generator does not start here: off");return;}
 }
 const int what=p157_step(&r->s,kind,now_ms);
 if(what==P157_NOTHING)return;
 if(!made){r->h.generator("zerofg");say("P157 cutscenes and replays: the app's ZeroFG puts one picture between two of the game's; none in play and menus at 40 a second or more (MC7_FC_GEN=0 off)");}
 r->h.set(1,2,what==P157_FILL?0:40,50);r->changes++;
}
#endif
