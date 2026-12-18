/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_p82_position.h"
int main(int argc,char **argv){
    if(argc==3){
        FILE *f=fopen(argv[1],"rb");assert(f);assert(!fseek(f,0,SEEK_END));
        long bytes=ftell(f);assert(bytes>=20&&!(bytes%4)&&bytes<=4L*P82_SPV_MAX_WORDS);
        rewind(f);uint32_t *word=malloc((size_t)bytes);assert(word);
        assert(fread(word,1,(size_t)bytes,f)==(size_t)bytes);assert(!fclose(f));
        size_t on=0;uint32_t *out=p82_invariant(word,(size_t)bytes/4,&on);assert(out&&on);
        f=fopen(argv[2],"wb");assert(f);assert(fwrite(out,4,on,f)==on);assert(!fclose(f));
        free(word);free(out);return 0;
    }
    assert(argc==1);
    const uint32_t w[]={0x07230203,0x10000,0,16,0,(4u<<16)|15,0,1,0,
        (4u<<16)|71,2,11,0,(5u<<16)|72,3,1,11,0,(2u<<16)|19,4};
    size_t n=sizeof w/sizeof *w,on=0;uint32_t *o=p82_invariant(w,n,&on);
    assert(o&&on==n+7&&o[3]==w[3]);
    assert(o[18]==((3u<<16)|71)&&o[19]==2&&o[20]==18);
    assert(o[21]==((4u<<16)|72)&&o[22]==3&&o[23]==1&&o[24]==18);
    size_t again=99;assert(!p82_invariant(o,on,&again)&&!again);free(o);
    uint32_t bad[sizeof w/sizeof *w];memcpy(bad,w,sizeof w);
    bad[6]=4;assert(!p82_invariant(bad,n,&on)&&!on); /* fragment */
    bad[6]=0;bad[9]=0;assert(!p82_invariant(bad,n,&on));
    memcpy(bad,w,sizeof w);bad[18]=(8u<<16)|19;assert(!p82_invariant(bad,n,&on));
    memcpy(bad,w,sizeof w);bad[18]=(2u<<16)|73;assert(!p82_invariant(bad,n,&on));
    assert(!p82_invariant(w,4,&on));
    puts("P82 Position invariant: direct/member, idempotence, fragment/unsafe/malformed refusal PASS");
    return 0;
}
