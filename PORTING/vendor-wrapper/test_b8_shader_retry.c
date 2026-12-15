#include <assert.h>
#include <stdio.h>
#include "mc7_b8_shader_retry.h"
int main(void){
    assert(!mc7_b8_shader_retry(VK_SUCCESS));
    assert(!mc7_b8_shader_retry(VK_ERROR_DEVICE_LOST));
    assert(!mc7_b8_shader_retry(VK_ERROR_OUT_OF_HOST_MEMORY));
    assert(!mc7_b8_shader_retry(VK_ERROR_OUT_OF_DEVICE_MEMORY));
    assert(mc7_b8_shader_retry(VK_ERROR_UNKNOWN));
    assert(mc7_b8_shader_retry(VK_ERROR_INVALID_SHADER_NV));
    puts("B8 terminal shader errors preserved; optional fallback retained PASS");
    return 0;
}
