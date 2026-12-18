/* SPDX-License-Identifier: GPL-3.0-or-later */
/* A library that imports malloc but not free: the pool must refuse to patch it (blocks would leave through a path that never comes back). */
#include <stdlib.h>
void *host_alloc_only(size_t n) { return malloc(n); }
