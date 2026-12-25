/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_p143_unknown.h (118.40.209): asked for once each, and what the log then holds is the module, whole. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
static uint8_t z[1<<17];static size_t zn;static unsigned lines,of;
static int b64(char c){static const char t[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";const char *p=strchr(t,c);return p&&c?(int)(p-t):0;}
static void LOGI(const char *f,...){char s[900];va_list a;va_start(a,f);int n=vsnprintf(s,sizeof s,f,a);va_end(a);if(n>=700)exit(2);
    unsigned k,m;char data[700];unsigned long long h;if(sscanf(s,"P143 %16llx.zst %u/%u %690s",&h,&k,&m,data)!=4||k!=++lines)exit(3);of=m;
    for(const char *p=data;*p;p+=4){const uint32_t v=(uint32_t)b64(p[0])<<18|(uint32_t)b64(p[1])<<12|(uint32_t)b64(p[2])<<6|(uint32_t)b64(p[3]);z[zn++]=(uint8_t)(v>>16);if(p[2]!='=')z[zn++]=(uint8_t)(v>>8);if(p[3]!='=')z[zn++]=(uint8_t)v;}}
#include "mc7_p143_unknown.h"
#define CHECK(c) do{if(!(c)){printf("FAIL %s (line %d)\n",#c,__LINE__);return 1;}}while(0)
int main(void){
    CHECK(!p143_wanted(1)&&!p143_wanted(0));
    for(uint32_t i=0;i<sizeof p143_key/sizeof *p143_key;i++)CHECK(p143_wanted(p143_key[i])&&!p143_wanted(p143_key[i]));
    static uint32_t w[9000],r[9000];uint32_t x=1;
    for(size_t n=1;n<9000;n+=1+n/3){
        for(size_t i=0;i<n;i++){x^=x<<13;x^=x>>17;x^=x<<5;w[i]=i&1?x&0xffffu:(uint32_t)i;}
        zn=0;lines=of=0;p143_dump(p143_key[0],w,n);CHECK(lines&&lines==of);CHECK(ZSTD_decompress(r,sizeof r,z,zn)==n*4&&!memcmp(w,r,n*4));
    }
    setenv("MC7_FC_DUMP","0",1);lines=0;p143_dump(p143_key[0],w,100);CHECK(!lines);
    puts("P143 PASS");return 0;
}
