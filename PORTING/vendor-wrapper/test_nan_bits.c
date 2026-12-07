/* Rewrites each .spv given; writes <out_dir>/<name> for spirv-val. */
#include <stdio.h>
#include "mc7_nan_bits.h"

int main(int argc,char **argv){
    if(argc<3){fprintf(stderr,"usage: %s out_dir file.spv...\n",argv[0]);return 2;}
    unsigned files=0,changed=0,tests=0;
    for(int a=2;a<argc;a++){
        FILE *f=fopen(argv[a],"rb");if(!f)return 1;
        fseek(f,0,SEEK_END);long sz=ftell(f);fseek(f,0,SEEK_SET);
        uint32_t *w=malloc(sz);if(fread(w,1,sz,f)!=(size_t)sz)return 1;fclose(f);
        size_t on=0;unsigned r=0;
        uint32_t *o=mc7_nan_bits(w,sz/4,&on,&r);
        files++;
        if(o){
            changed++;tests+=r;
            const char *b=strrchr(argv[a],'/');b=b?b+1:argv[a];
            char p[1024];snprintf(p,sizeof(p),"%s/%s",argv[1],b);
            FILE *g=fopen(p,"wb");fwrite(o,4,on,g);fclose(g);free(o);
        }
        free(w);
    }
    printf("files=%u rewritten=%u tests=%u\n",files,changed,tests);
    return 0;
}
