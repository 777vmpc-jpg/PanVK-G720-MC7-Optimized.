/* SPDX-License-Identifier: GPL-3.0-or-later
 * Test of mc7_env_log.h (118.40.84): the switches are listed sorted, once,
 * paths, long values and unrelated variables stay out. */
#include <stdatomic.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char g_out[8192];
static unsigned g_lines;
static void test_log(const char *fmt,...) __attribute__((format(printf,1,2)));
static void test_log(const char *fmt,...){
    char b[768];
    va_list ap;va_start(ap,fmt);vsnprintf(b,sizeof(b),fmt,ap);va_end(ap);
    g_lines++;
    strncat(g_out,b,sizeof(g_out)-strlen(g_out)-2);
    strcat(g_out,"\n");
}
#define LOGI(...) test_log(__VA_ARGS__)
#include "mc7_env_log.h"
int main(void){
    setenv("MC7_TBUF_REFRESH","2",1);
    setenv("DM_VK_TBUF_GW","0",1);
    setenv("DM_VK_DRIVER","/data/app/x/y",1);         /* a path: left out */
    setenv("DM_TEMP","/data/game/0100C49025D3E000",1);  /* not a switch prefix */
    setenv("UNRELATED_SWITCH","1",1);
    setenv("MC7_LONG","0123456789012345678901234567890123456789012345678901234567890123456789",1);
    setenv("PN_LOCK_SPIN","50",1);
    setenv("DM_RES_SCALE","0.75",1);
    mc7_env_snapshot_log();
    unsigned first=g_lines;
    mc7_env_snapshot_log();   /* once per process */
    if(g_lines!=first||first<1){printf("lines %u then %u\n",first,g_lines);return 1;}
    const char *must[]={"DM_RES_SCALE=0.75","DM_VK_TBUF_GW=0","MC7_TBUF_REFRESH=2","PN_LOCK_SPIN=50"};
    const char *never[]={"/data","UNRELATED","MC7_LONG","DM_TEMP","DM_VK_DRIVER"};
    for(size_t i=0;i<sizeof(must)/sizeof(must[0]);i++)if(!strstr(g_out,must[i])){printf("missing %s in:\n%s",must[i],g_out);return 1;}
    for(size_t i=0;i<sizeof(never)/sizeof(never[0]);i++)if(strstr(g_out,never[i])){printf("%s must not be logged:\n%s",never[i],g_out);return 1;}
    /* sorted: DM_RES < DM_VK < MC7 < PN */
    const char *a=strstr(g_out,"DM_RES_SCALE"),*b=strstr(g_out,"DM_VK_TBUF_GW"),*c=strstr(g_out,"MC7_TBUF_REFRESH"),*d=strstr(g_out,"PN_LOCK_SPIN");
    if(!(a<b&&b<c&&c<d)){printf("not sorted:\n%s",g_out);return 1;}
    if(strncmp(g_out,"P46 environment 1: ",19)){printf("format:\n%s",g_out);return 1;}
    fputs(g_out,stdout);
    puts("environment snapshot: PASS");
    return 0;
}
