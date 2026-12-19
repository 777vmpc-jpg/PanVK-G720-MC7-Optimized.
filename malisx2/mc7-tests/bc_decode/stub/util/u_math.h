#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#define MIN2(a,b) ((a)<(b)?(a):(b))
#define MAX2(a,b) ((a)>(b)?(a):(b))
#define CLAMP(x,a,b) ((x)<(a)?(a):(x)>(b)?(b):(x))
static inline int64_t util_sign_extend(uint64_t v, unsigned w){ return (int64_t)(v << (64-w)) >> (64-w); }
