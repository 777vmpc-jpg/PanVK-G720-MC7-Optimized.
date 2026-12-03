#include "vka_spvpatch.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
    if(argc!=3)return 1;
    FILE *f=fopen(argv[1],"rb");if(!f)return 2;
    if(fseek(f,0,SEEK_END))return 3;
    long n=ftell(f);if(n<20||n%4||n>262144)return 4;
    rewind(f);uint32_t *w=malloc((size_t)n);if(!w)return 5;
    if(fread(w,1,(size_t)n,f)!=(size_t)n)return 6;
    fclose(f);size_t nn=0;char err[256]={0};
    uint32_t *p=vka_spv_img_retype(w,(size_t)n/4,0,5,2,&nn,err,sizeof(err));
    free(w);if(!p){fprintf(stderr,"%s\n",err);return 7;}
    f=fopen(argv[2],"wb");if(!f)return 8;
    int ok=fwrite(p,4,nn,f)==nn;free(p);return fclose(f)||!ok;
}
