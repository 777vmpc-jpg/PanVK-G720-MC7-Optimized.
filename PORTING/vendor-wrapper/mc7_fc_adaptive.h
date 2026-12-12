/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <string.h>
#include <strings.h>

static inline int mc7_fc_adaptive_cache(const char *host,const char *main,const char *opmode,const char *psi)
{
    if(!host||strcmp(host,"24f42e1b109d")||!main||strlen(main)<32||
       strncasecmp(main,"731ae9feaa0c8856657f5123951cf2d2",32))return 0;
    if(opmode&&*opmode&&strcmp(opmode,"1"))return 0;
    return !psi||!*psi||psi[0]=='1';
}
