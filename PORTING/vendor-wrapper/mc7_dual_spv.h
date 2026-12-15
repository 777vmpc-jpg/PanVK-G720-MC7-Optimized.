/* P45 real dual-source blending for NVN pixel shaders (FC 27 crowd).
 *
 * The host translates a Maxwell pixel shader that writes colours 0 and 1 as
 * two ordinary outputs, Location 0 and Location 1. NVN (Maxwell) feeds
 * output 1 to target 0's second blend source when the blend reads SRC1.
 * MaliPeanutGPT builds a second entry point for listed shaders (fs_dual,
 * dual_want.tsv); Peanuts Native's FC 27 pack has none, so SRC1 reads zero
 * and the crowd flickers.
 *
 * Here: every fragment module that writes exactly Location 0 and Location 1
 * (no Index) keeps a copy of its words. A pipeline whose attachment 0 blends
 * with a SRC1 factor gets, for that one vkCreateGraphicsPipelines call, a
 * copy of the module with output 1 redecorated Location 0 / Index 1: the
 * same thing fs_dual does. MC7_DUAL_SPV=0 turns it off (the old blend-factor
 * approximation is then used). */
#ifndef MC7_DUAL_SPV_H
#define MC7_DUAL_SPV_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <stdatomic.h>

struct mc7_ds_entry{VkShaderModule m;uint32_t *w;size_t n;struct mc7_ds_entry *next;};
static struct mc7_ds_entry *mc7_ds_map[256];
static pthread_mutex_t mc7_ds_mu=PTHREAD_MUTEX_INITIALIZER;
static size_t mc7_ds_total;
static atomic_int mc7_ds_state=-1;

static unsigned mc7_ds_key(VkShaderModule m){return (unsigned)(((uintptr_t)m^((uintptr_t)m>>9)^((uintptr_t)m>>17))&255u);}

/* Returns a malloc'd dual copy (output 1 -> Location 0 Index 1) or NULL
 * when the module is not a fragment shader writing exactly colours 0 and 1. */
static uint32_t *mc7_ds_patch(const uint32_t *w,size_t n,size_t *on){
    if(!w||n<6||w[0]!=0x07230203u)return NULL;
    bool frag=false;
    enum{MAXV=64};
    uint32_t loc_id[MAXV],loc_val[MAXV];size_t loc_at[MAXV];unsigned nl=0;
    uint32_t idx_id[MAXV];unsigned ni=0;
    uint32_t outv[MAXV];unsigned no=0;
    for(size_t i=5;i<n;){
        uint32_t op=w[i]&0xffffu,len=w[i]>>16;
        if(!len||i+len>n)return NULL;
        if(op==15&&len>=3&&w[i+1]==4)frag=true;                         /* OpEntryPoint Fragment */
        else if(op==71&&len>=4&&w[i+2]==30){if(nl<MAXV){loc_id[nl]=w[i+1];loc_val[nl]=w[i+3];loc_at[nl]=i;nl++;}else return NULL;}
        else if(op==71&&len>=4&&w[i+2]==32){if(ni<MAXV)idx_id[ni++]=w[i+1];else return NULL;}
        else if(op==59&&len>=4&&w[i+3]==3){if(no<MAXV)outv[no++]=w[i+2];else return NULL;} /* OpVariable Output */
        else if(op==54)break;                                           /* OpFunction: past globals */
        i+=len;
    }
    if(!frag||ni)return NULL;
    int has0=0,has1=0;size_t at1=0;uint32_t id1=0;
    for(unsigned a=0;a<nl;a++){
        bool isout=false;
        for(unsigned b=0;b<no;b++)if(outv[b]==loc_id[a]){isout=true;break;}
        if(!isout)continue;
        if(loc_val[a]==0)has0++;
        else if(loc_val[a]==1){has1++;at1=loc_at[a];id1=loc_id[a];}
        else return NULL;                                               /* a third colour: not dual */
    }
    if(has0!=1||has1!=1)return NULL;
    uint32_t *o=malloc((n+4)*4);
    if(!o)return NULL;
    size_t cut=at1+4;
    memcpy(o,w,cut*4);
    o[at1+3]=0;                                                         /* Location 1 -> 0 */
    o[cut]=(4u<<16)|71u;o[cut+1]=id1;o[cut+2]=32u;o[cut+3]=1u;          /* Index 1 */
    memcpy(o+cut+4,w+cut,(n-cut)*4);
    *on=n+4;
    return o;
}
static int mc7_ds_on(void){
    int s=atomic_load(&mc7_ds_state);
    if(s>=0)return s;
    const char *e=getenv("MC7_DUAL_SPV");
    if(!e&&!getenv("DM_TEMP"))return 0;
    s=e?strcmp(e,"0")!=0:1;
    atomic_store(&mc7_ds_state,s);
    LOGI("P45 dual-source modules (output 1 as Location 0 Index 1 for SRC1 blends): %s (MC7_DUAL_SPV=0/1)",s?"on":"off");
    return s;
}
static void mc7_ds_remember(VkShaderModule m,const uint32_t *w,size_t bytes){
    if(!m||!w||bytes%4||mc7_ds_on()<=0)return;
    size_t on=0;uint32_t *d=mc7_ds_patch(w,bytes/4,&on);
    if(!d)return;
    struct mc7_ds_entry *e=malloc(sizeof(*e));
    if(!e){free(d);return;}
    pthread_mutex_lock(&mc7_ds_mu);
    if(mc7_ds_total+on*4>(64u<<20)){pthread_mutex_unlock(&mc7_ds_mu);free(e);free(d);return;}
    e->m=m;e->w=d;e->n=on;unsigned k=mc7_ds_key(m);e->next=mc7_ds_map[k];mc7_ds_map[k]=e;mc7_ds_total+=on*4;
    pthread_mutex_unlock(&mc7_ds_mu);
}
static void mc7_ds_forget(VkShaderModule m){
    if(atomic_load(&mc7_ds_state)<=0)return;
    pthread_mutex_lock(&mc7_ds_mu);
    struct mc7_ds_entry **p=&mc7_ds_map[mc7_ds_key(m)];while(*p&&(*p)->m!=m)p=&(*p)->next;
    if(*p){struct mc7_ds_entry *e=*p;*p=e->next;mc7_ds_total-=e->n*4;free(e->w);free(e);}
    pthread_mutex_unlock(&mc7_ds_mu);
}
/* B8: P54 needs only membership, not a duplicate SPIR-V allocation.
 * Check under the same lock as the copy path; the real dual-source
 * pipeline still takes its own owned copy and retains its fallback. */
static bool mc7_ds_contains(VkShaderModule m){
    bool found=false;
    pthread_mutex_lock(&mc7_ds_mu);
    for(struct mc7_ds_entry *e=mc7_ds_map[mc7_ds_key(m)];e;e=e->next)
        if(e->m==m){found=e->w!=NULL&&e->n!=0;break;}
    pthread_mutex_unlock(&mc7_ds_mu);
    return found;
}
static uint32_t *mc7_ds_words(VkShaderModule m,size_t *n){
    uint32_t *r=NULL;
    pthread_mutex_lock(&mc7_ds_mu);
    for(struct mc7_ds_entry *e=mc7_ds_map[mc7_ds_key(m)];e;e=e->next)if(e->m==m){r=malloc(e->n*4);if(r){memcpy(r,e->w,e->n*4);*n=e->n;}break;}
    pthread_mutex_unlock(&mc7_ds_mu);
    return r;
}
#endif
