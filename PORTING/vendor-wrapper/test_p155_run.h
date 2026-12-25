/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Runs a vertex module on made-up inputs, for test_p155.c: whole numbers, truths, comparisons, halves and choices are worked out; every other operation gives a number
 * made of its name and its operands, so that two modules end alike only if they do the same sums on the same operands in the same order. What is read from memory is
 * made of the place it is read from. Notes every read done, and what depends on something never written. */
#ifndef TEST_P155_RUN_H
#define TEST_P155_RUN_H
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { RV=64 };
struct rval { uint32_t c[RV];uint64_t u; };                                               /* flat; u: which of them rest on something never written */
#define RBITS(s,off) ((((s)<64?1ull<<(s):0ull)-1ull)<<(off))
struct rmod { const uint32_t *w;size_t n;uint32_t bound,*def,*size;uint32_t main_id;size_t main_at,main_end;struct rval *v;uint64_t *where;uint32_t *at;struct rval **mem;
    uint64_t *reads;size_t nr,cr;unsigned long long steps;const char *bad; };
static uint64_t rmix(uint64_t h,uint64_t x){h^=x+0x9e3779b97f4a7c15ull+(h<<6)+(h>>2);h*=0xff51afd7ed558ccdull;return h^h>>33;}
static uint32_t rpick(uint64_t h){                                                         /* numbers that decide something come up often */
    static const uint32_t few[16]={0,1,2,0x3f800000,0xbf800000,0x80000000,0xffffffff,0x20000,0x40000,0x60000,0x80000,0xbc00,0xbc000000,3,0x100,0x3f000000};
    h=rmix(h,0x51);return (h&7)<3?few[h>>8&15]:(uint32_t)(h>>32);
}
static uint32_t rop(const struct rmod *m,uint32_t id){return id<m->bound&&m->def[id]?m->w[m->def[id]]&65535u:0;}
static const uint32_t *rin(const struct rmod *m,uint32_t id){return m->w+m->def[id];}
static uint32_t rsize(struct rmod *m,uint32_t t){
    if(m->size[t])return m->size[t];
    const uint32_t *q=rin(m,t),o=*q&65535u;uint32_t s=1;
    if(o==23||o==24)s=rsize(m,q[2])*q[3];else if(o==28)s=rsize(m,q[2])*rin(m,q[3])[3];else if(o==30){s=0;for(uint32_t i=2;i<*q>>16;i++)s+=rsize(m,q[i]);}
    else if(o==29)s=1;
    return m->size[t]=s?s:1;
}
static uint32_t rpart(struct rmod *m,uint32_t *t,uint32_t ix){                              /* where in its flat form a part begins */
    const uint32_t *q=rin(m,*t),o=*q&65535u;
    if(o==30){uint32_t s=0;for(uint32_t i=0;i<ix;i++)s+=rsize(m,q[2+i]);*t=q[2+ix];return s;}
    *t=q[2];return ix*rsize(m,q[2]);
}
static float rf(uint32_t u){float f;memcpy(&f,&u,4);return f;}
static uint32_t ru(float f){uint32_t u;memcpy(&u,&f,4);return u;}
static uint32_t rhalf(uint32_t f){                                                          /* toward the nearest, to even */
    const uint32_t s=f>>16&0x8000u,a=f&0x7fffffffu;if(a>0x7f800000u)return s|0x7e00u;
    if(a>=0x477ff000u)return s|0x7c00u;
    const float x=fabsf(rf(f));if(x<6.103515625e-5f)return s|(uint32_t)lrintf(x*16777216.0f);
    uint32_t r=((a>>23)-112)<<10|(a>>13&1023u);const uint32_t l=a&0x1fffu;if(l>0x1000u||(l==0x1000u&&(r&1)))r++;
    return s|r;
}
static uint32_t runhalf(uint32_t h){
    const uint32_t s=(h&0x8000u)<<16,e=h>>10&31u,x=h&1023u;if(e==31)return s|0x7f800000u|x<<13;
    if(!e)return s|ru((float)x/16777216.0f);
    return s|(e+112)<<23|x<<13;
}
static void rnote(struct rmod *m,uint64_t h){if(m->nr==m->cr){m->cr=m->cr*2+256;m->reads=realloc(m->reads,m->cr*8);}m->reads[m->nr++]=h;}
static bool ropen(struct rmod *m,const uint32_t *w,size_t n){
    memset(m,0,sizeof *m);m->w=w;m->n=n;m->bound=w[3];const size_t b=m->bound;
    m->def=calloc(b,4);m->size=calloc(b,4);m->v=calloc(b,sizeof *m->v);m->where=calloc(b,8);m->at=calloc(b,4);m->mem=calloc(b,sizeof *m->mem);size_t fn=0;
    for(size_t i=5;i<n;i+=w[i]>>16){const uint32_t o=w[i]&65535u;if(!(w[i]>>16))return false;
        if(o==15)m->main_id=w[i+2];
        if((o>=19&&o<=33)||o==248)m->def[w[i+1]]=(uint32_t)i;
        else if((o==1||o==54||o==55||o==57||(o>=41&&o<=52)||o==59||o==61||(o>=65&&o<=68)||o==12||(o>=77&&o<=205)||o==245||(o>=207&&o<=215))&&o!=0)m->def[w[i+2]]=(uint32_t)i;
        if(o==54){fn=i;if(w[i+2]==m->main_id)m->main_at=i;}
        if(o==56&&fn==m->main_at)m->main_end=i;}
    return m->main_at!=0;
}
static void rclose(struct rmod *m){for(uint32_t i=0;i<m->bound;i++)free(m->mem[i]);free(m->def);free(m->size);free(m->v);free(m->where);free(m->at);free(m->mem);free(m->reads);}
#define RNO(why) do{m->bad=why;return false;}while(0)
/* One run; outputs stay in m->mem of the variables handed on. */
static bool rrun(struct rmod *m,uint64_t seed){
    const uint32_t *w=m->w;m->nr=0;m->bad=NULL;
    for(size_t i=5;i<m->main_at;i+=w[i]>>16){const uint32_t o=w[i]&65535u,c=w[i]>>16;if(o==54)break;
        struct rval *r=c>2?&m->v[w[i+2]]:NULL;
        if(o==41||o==42)r->c[0]=o==41;else if(o==43)r->c[0]=w[i+3];else if(o==46)memset(r,0,sizeof *r);
        else if(o==44){uint32_t k=0;for(uint32_t j=3;j<c;j++){const uint32_t s=rsize(m,w[m->def[w[i+j]]+1]);if(k+s>RV)RNO("constant");memcpy(r->c+k,m->v[w[i+j]].c,s*4);k+=s;}}
        else if(o==1){memset(r,0,sizeof *r);r->u=~0ull;}
        else if(o==59){const uint32_t id=w[i+2],sc=w[i+3],t=rin(m,w[i+1])[3];m->where[id]=rmix(seed,rmix(77,id));
            if(sc==3||sc==6){const uint32_t s=rsize(m,t);if(!m->mem[id])m->mem[id]=malloc(s*sizeof(struct rval));for(uint32_t k=0;k<s;k++){memset(&m->mem[id][k],0,sizeof(struct rval));m->mem[id][k].u=true;}}}
    }
    uint32_t b=0,from=0;size_t i=m->main_at;
    for(unsigned guard=0;guard<400000;guard++,i+=w[i]>>16){
        const uint32_t o=w[i]&65535u,c=w[i]>>16;const uint32_t *a=w+i;m->steps++;
        if(o==54||o==8||o==317||o==247||o==0)continue;
        if(o==248){b=a[1];continue;}
        if(o==249){from=b;i=m->def[a[1]];b=a[1];continue;}
        if(o==250){const struct rval *x=&m->v[a[1]];if(x->u&1)RNO("asks something never written");from=b;b=x->c[0]?a[2]:a[3];i=m->def[b];continue;}
        if(o==253)return true;
        if(o==59){const uint32_t id=a[2],s=rsize(m,rin(m,a[1])[3]);if(!m->mem[id])m->mem[id]=malloc(s*sizeof(struct rval));
            for(uint32_t k=0;k<s;k++){m->mem[id][k].u=true;m->mem[id][k].c[0]=0;if(c>4)m->mem[id][k].u=m->v[a[4]].u>>k&1,m->mem[id][k].c[0]=m->v[a[4]].c[k];}
            continue;}
        if(o==62){uint32_t id=a[1];const uint32_t off=m->at[id];while(rop(m,id)!=59)id=rin(m,id)[3];
            if(!m->mem[id])RNO("writes memory");
            const uint32_t s=rsize(m,w[m->def[a[2]]+1]);for(uint32_t k=0;k<s;k++){m->mem[id][off+k].c[0]=m->v[a[2]].c[k];m->mem[id][off+k].u=m->v[a[2]].u>>k&1;}
            continue;}
        if(o==65||o==66){uint32_t root=a[3];while(rop(m,root)!=59)root=rin(m,root)[3];
            uint32_t t=rin(m,w[m->def[a[3]]+1])[3];
            if(m->mem[root]){uint32_t off=a[3]==root?0:m->at[a[3]];for(uint32_t j=4;j<c;j++)off+=rpart(m,&t,m->v[a[j]].c[0]);m->at[a[2]]=off;}
            else{uint64_t h=m->where[a[3]];bool u=false;for(uint32_t j=4;j<c;j++){h=rmix(h,m->v[a[j]].c[0]);u|=m->v[a[j]].u!=0;}m->where[a[2]]=h;m->at[a[2]]=u;}
            continue;}
        struct rval r;memset(&r,0,sizeof r);const uint32_t s=rsize(m,a[1]);if(s>RV)RNO("too wide a value");
        if(o==61){uint32_t id=a[3];while(rop(m,id)!=59)id=rin(m,id)[3];
            if(m->mem[id]){const uint32_t off=a[3]==id?0:m->at[a[3]];for(uint32_t k=0;k<s;k++){r.c[k]=m->mem[id][off+k].c[0];r.u|=(uint64_t)(m->mem[id][off+k].u!=0)<<k;}}
            else{const uint64_t h=m->where[a[3]];r.u=a[3]!=id&&m->at[a[3]]?~0ull:0;for(uint32_t k=0;k<s;k++)r.c[k]=rpick(rmix(h,k));
                const uint32_t sc=rin(m,id)[3];bool fixed=true;if(a[3]!=id)for(uint32_t j=4;j<rin(m,a[3])[0]>>16;j++)fixed&=rop(m,rin(m,a[3])[j])==43;
                if(!r.u&&sc!=1&&sc!=0&&!(sc==2&&fixed))rnote(m,h);}
            m->v[a[2]]=r;continue;}
        if(o==245){uint32_t j=3;for(;j<c&&a[j+1]!=from;j+=2){}
            if(j>=c)RNO("a phi without its block");
            m->v[a[2]]=m->v[a[j]];continue;}
        const uint32_t first=o==12?5:o==57?4:3;const bool image=o>=87&&o<=98;
        const uint32_t ids=o==79||o==82?5:o==81?4:image?(o==87||o==88||o==95||o==98?5:6):c;     /* the words before this one are ids */
        const struct rval *x=c>first?&m->v[a[first]]:NULL,*y=c>first+1&&ids>first+1?&m->v[a[first+1]]:NULL,*z=c>first+2&&ids>first+2?&m->v[a[first+2]]:NULL;
        if(o!=169&&(o<79||o>83)&&o!=124)for(uint32_t j=first;j<c;j++)if(j<ids||(image&&j>ids))if(m->v[a[j]].u&RBITS(rsize(m,w[m->def[a[j]]+1]),0))r.u=~0ull;
        const uint32_t xs=x&&o!=57?rsize(m,w[m->def[a[first]]+1]):1;
#define EACH(e) for(uint32_t k=0;k<s;k++){const uint32_t A=x->c[k],B=y?y->c[k]:0;(void)A;(void)B;r.c[k]=(e);}break
#define FL(op) ({const float f=rf(A),g=rf(B);f op g;})
#define NN ({const float f=rf(A),g=rf(B);f!=f||g!=g;})
        switch(o){
        case 77:if(y->c[0]>=xs)RNO("vector place");r.c[0]=x->c[y->c[0]];break;
        case 79:for(uint32_t j=5;j<c;j++){const struct rval *q=a[j]<xs?x:y;const uint32_t k=a[j]<xs?a[j]:a[j]-xs;if(a[j]==0xffffffffu){r.u|=1ull<<(j-5);continue;}r.c[j-5]=q->c[k];r.u|=(q->u>>k&1)<<(j-5);}break;
        case 80:{uint32_t k=0;for(uint32_t j=3;j<c;j++){const uint32_t q=rsize(m,w[m->def[a[j]]+1]);memcpy(r.c+k,m->v[a[j]].c,q*4);r.u|=(m->v[a[j]].u&RBITS(q,0))<<k;k+=q;}break;}
        case 81:{uint32_t t=w[m->def[a[3]]+1],off=0;for(uint32_t j=4;j<c;j++)off+=rpart(m,&t,a[j]);memcpy(r.c,x->c+off,s*4);r.u=x->u>>off;break;}
        case 82:{uint32_t t=a[1],off=0;for(uint32_t j=5;j<c;j++)off+=rpart(m,&t,a[j]);memcpy(r.c,y->c,s*4);memcpy(r.c+off,x->c,xs*4);r.u=(y->u&~RBITS(xs,off))|(x->u&RBITS(xs,0))<<off;break;}
        case 83:r=*x;break;
        case 124:if(xs!=s)RNO("bits of another shape");memcpy(r.c,x->c,s*4);r.u=x->u;break;
        case 126:EACH(0u-A);case 128:EACH(A+B);case 130:EACH(A-B);case 132:EACH(A*B);case 127:EACH(A^0x80000000u);
        case 154:{for(uint32_t k=0;k<xs;k++)r.c[0]|=x->c[k];break;}
        case 155:{r.c[0]=1;for(uint32_t k=0;k<xs;k++)r.c[0]&=x->c[k];break;}
        case 156:EACH(rf(A)!=rf(A));case 157:EACH((A&0x7fffffffu)==0x7f800000u);
        case 164:EACH(A==B);case 165:EACH(A!=B);case 166:EACH(A|B);case 167:EACH(A&B);case 168:EACH(!A);
        case 169:{const bool wide=rsize(m,w[m->def[a[3]]+1])>1;for(uint32_t k=0;k<s;k++){const uint32_t q=wide?k:0;const struct rval *g=x->c[q]?y:z;r.c[k]=g->c[k];r.u|=((g->u>>k|x->u>>q)&1)<<k;}break;}
        case 170:EACH(A==B);case 171:EACH(A!=B);case 172:EACH(A>B);case 173:EACH((int32_t)A>(int32_t)B);case 174:EACH(A>=B);case 175:EACH((int32_t)A>=(int32_t)B);
        case 176:EACH(A<B);case 177:EACH((int32_t)A<(int32_t)B);case 178:EACH(A<=B);case 179:EACH((int32_t)A<=(int32_t)B);
        case 180:EACH(FL(==));case 181:EACH(FL(==)||NN);case 182:EACH(FL(!=)&&!NN);case 183:EACH(FL(!=));case 184:EACH(FL(<));case 185:EACH(FL(<)||NN);
        case 186:EACH(FL(>));case 187:EACH(FL(>)||NN);case 188:EACH(FL(<=));case 189:EACH(FL(<=)||NN);case 190:EACH(FL(>=));case 191:EACH(FL(>=)||NN);
        case 194:EACH(B<32?A>>B:0);case 195:EACH(B<32?(uint32_t)((int32_t)A>>B):0);case 196:EACH(B<32?A<<B:0);
        case 197:EACH(A|B);case 198:EACH(A^B);case 199:EACH(A&B);case 200:EACH(~A);
        case 202:case 203:{const uint32_t f=y->c[0],q=z->c[0];for(uint32_t k=0;k<s;k++){const uint32_t A=x->c[k];if(!q||f+q>32||f>31){r.c[k]=0;continue;}
            const uint32_t t=A<<(32-f-q);r.c[k]=o==203?t>>(32-q):(uint32_t)((int32_t)t>>(32-q));}break;}
        case 12:if(a[4]==58){r.c[0]=rhalf(x->c[0])|rhalf(x->c[1])<<16;break;}
            if(a[4]==62){r.c[0]=runhalf(x->c[0]&0xffffu);r.c[1]=runhalf(x->c[0]>>16);break;}
            /* fall through */
        default:{uint64_t h=rmix(o,o==12?a[4]:o==57?a[3]:0);for(uint32_t j=first;j<c;j++){if(j<ids||(image&&j>ids)){const uint32_t q=rsize(m,w[m->def[a[j]]+1]);for(uint32_t k=0;k<q;k++)h=rmix(h,m->v[a[j]].c[k]);}else h=rmix(h,a[j]);}
            const uint32_t t=rop(m,a[1]),e=t==23?rop(m,rin(m,a[1])[2]):t;for(uint32_t k=0;k<s;k++)r.c[k]=e==20?rmix(h,k)&1:rpick(rmix(h,k));
            if(image&&!r.u)rnote(m,h);}
        }
#undef EACH
        m->v[a[2]]=r;
    }
    RNO("does not end");
}
static int rcmp(const void *a,const void *b){const uint64_t x=*(const uint64_t *)a,y=*(const uint64_t *)b;return x<y?-1:x>y;}
struct rsum { unsigned long long runs,skipped,before,after,sb,sa,open; };
/* Both on `runs` made-up inputs. NULL if they end alike and b reads nothing a does not. */
static const char *rsame(const uint32_t *a,size_t na,const uint32_t *b,size_t nb,unsigned runs,struct rsum *sum){
    static char msg[200];struct rmod x,y;const char *bad=NULL;if(!ropen(&x,a,na))return "a: not read";
    if(!ropen(&y,b,nb)){rclose(&x);return "b: not read";}
    for(unsigned i=0;i<runs&&!bad;i++){
        const uint64_t seed=rmix(0x216,i);
        if(!rrun(&x,seed)){if(!strcmp(x.bad,"asks something never written")){sum->skipped++;continue;}snprintf(msg,sizeof msg,"a: %s",x.bad);bad=msg;break;}
        if(!rrun(&y,seed)){snprintf(msg,sizeof msg,"b: %s (run %u)",y.bad,i);bad=msg;break;}
        sum->runs++;sum->before+=x.nr;sum->after+=y.nr;
        for(uint32_t id=0;id<x.bound&&!bad;id++)if(rop(&x,id)==59&&rin(&x,id)[3]==3){const uint32_t s=rsize(&x,rin(&x,rin(&x,id)[1])[3]);
            for(uint32_t k=0;k<s;k++){if(x.mem[id][k].u){sum->open++;continue;}
                if(y.mem[id][k].u||x.mem[id][k].c[0]!=y.mem[id][k].c[0]){snprintf(msg,sizeof msg,"run %u: output %u part %u is %08x%s, was %08x",i,id,k,y.mem[id][k].c[0],y.mem[id][k].u?" (never written)":"",x.mem[id][k].c[0]);bad=msg;break;}}}
        if(x.nr)qsort(x.reads,x.nr,8,rcmp);
        for(size_t k=0;k<y.nr&&!bad;k++)if(!x.nr||!bsearch(&y.reads[k],x.reads,x.nr,8,rcmp)){snprintf(msg,sizeof msg,"run %u: read %zu of %zu was not done before (%zu)",i,k,y.nr,x.nr);bad=msg;}
    }
    sum->sb+=x.steps;sum->sa+=y.steps;rclose(&x);rclose(&y);return bad;
}
#endif
