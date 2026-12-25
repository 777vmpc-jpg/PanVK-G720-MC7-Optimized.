#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include "mc7_p138_coords.h"
#include "mc7_p140_wide_reads.h"
#include "mc7_nan_bits.h"
/* FC's pixel shaders as 218 hands them on: out dir, files (name = the module's number) */
int main(int c,char **v){for(int i=2;i<c;i++){FILE *f=fopen(v[i],"rb");fseek(f,0,SEEK_END);size_t n=(size_t)ftell(f)/4;rewind(f);uint32_t *w=malloc(n*4);if(fread(w,4,n,f)!=n)return 1;fclose(f);
 const char *b=strrchr(v[i],'/')+1;const uint64_t h=strtoull(b,NULL,16);unsigned a=0,q=0,r=0;size_t on=0;
 const bool as_made=h==UINT64_C(0xe8168b95c6eede16),reads=as_made||h==UINT64_C(0x02a38d2de8db3a9c)||h==UINT64_C(0x42216138837f0759),tight=h==UINT64_C(0xb430be65e675fe4e)||h==UINT64_C(0xc4dad15c68193bc0);
 uint32_t *t;if(!as_made&&(t=p138_coords(w,n,&a)))w=t;if(!reads&&(t=p140_wide_reads(w,n,!tight,&on,&q,&r))){w=t;n=on;}if((t=mc7_nan_bits(w,n,&on,&a))){w=t;n=on;}
 char p[700];snprintf(p,sizeof p,"%s/%s",v[1],b);f=fopen(p,"wb");fwrite(w,4,n,f);fclose(f);}return 0;}
