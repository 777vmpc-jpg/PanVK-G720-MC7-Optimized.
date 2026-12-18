/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The stand-in for the host's library in test_host_pool.c: it calls malloc and free through its GOT, as libnxhost*.so does. */
#include <stdlib.h>
void *host_alloc(size_t n) { return malloc(n); }
void host_free(void *p) { free(p); }
