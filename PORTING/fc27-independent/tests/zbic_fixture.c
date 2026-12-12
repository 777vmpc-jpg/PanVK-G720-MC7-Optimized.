#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "zstd.h"
int main(void) {
    enum { n = 524288 };
    unsigned char* plain = malloc(n);
    const size_t bound = ZSTD_compressBound(n);
    void* packed = malloc(bound);
    if (!plain || !packed) return 1;
    uint32_t seed = 421;
    for (size_t i = 0; i < n; ++i) {
        seed = seed * 1664525u + 1013904223u;
        plain[i] = i % 128 < 80 ? (unsigned char)(i % 11) : (unsigned char)(seed >> 24);
    }
    const size_t size = ZSTD_compress(packed, bound, plain, n, 5);
    int ok = !ZSTD_isError(size) && fwrite(packed, 1, size, stdout) == size;
    free(packed);
    free(plain);
    return ok ? 0 : 1;
}
