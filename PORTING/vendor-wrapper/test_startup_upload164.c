/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <assert.h>
#include <stdio.h>
#include "mc7_startup_upload164.h"
int main(void){
 assert(mc7_startup_upload_try(true,2783,NULL,"32",true));
 assert(!mc7_startup_upload_try(false,4000,NULL,"32",true)); /* DB / other host */
 assert(!mc7_startup_upload_try(true,2783,"32","32",true)); /* explicit */
 assert(!mc7_startup_upload_try(true,2559,NULL,"32",true));
 assert(!mc7_startup_upload_try(true,4000,NULL,"48",true));
 assert(!mc7_startup_upload_try(true,2783,NULL,"32",false)); /* no notification */
 assert(!mc7_startup_upload_stop(69000000,1536,0));
 assert(mc7_startup_upload_stop(70000000,2000,0));
 assert(mc7_startup_upload_stop(1000000,1535,0));
 assert(mc7_startup_upload_stop(1000000,0,0));
 assert(mc7_startup_upload_stop(1000000,2000,1));
 puts("PASS bounded FC startup upload budget, explicit override, restore");
}
