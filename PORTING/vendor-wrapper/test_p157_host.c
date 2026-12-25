/* SPDX-License-Identifier: GPL-3.0-or-later
 * Stands in for the app's host library in test_p157_scene_frames.c: only the functions mc7_p157_scene_frames.h looks for. */
#include <stdio.h>
int fake_on,fake_target,fake_sets,fake_state,fake_zerofg;
#ifndef OLD_HOST
int nxhost_framegen_enabled(void){return fake_on;}
void nxhost_framegen_set(int on,int m,int t,int f){(void)m;(void)f;fake_on=on;fake_target=t;fake_sets++;}
int nxhost_framegen_status(char *b,int n){if(b&&n>0)snprintf(b,(size_t)n,"x");return fake_state;}
void nxhost_framegen_backend_set(const char *s){fake_zerofg=s&&s[0]=='z';}
#endif
int other_function(void){return 1;}
