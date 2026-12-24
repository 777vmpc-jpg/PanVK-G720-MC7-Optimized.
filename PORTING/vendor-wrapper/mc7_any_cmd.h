/* SPDX-License-Identifier: GPL-3.0-or-later
 * Any vkCmd* of any signature with something done first (118.40.193).
 *
 * P110 has to record its kept uploads before the next command, whatever that command is. 192 had a wrapper written out for each name it knew and turned
 * itself off at the first other one: the phone's Vulkan loader asks a driver for every command there is, so it was off from the first second of all three runs.
 * Every vkCmd* has the command buffer as its first argument, and that is all that is needed: mc7_any_cmd(f,next) returns code that calls f with it and then
 * goes on to next with every argument register and the stack as they came. NULL when its places are used up. */
#pragma once
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <vulkan/vulkan.h>
enum { MC7_ANY_MAX=1024 };
struct mc7_any { void (*first)(VkCommandBuffer);PFN_vkVoidFunction next; };
__attribute__((used,visibility("hidden"))) struct mc7_any mc7_any_slot[MC7_ANY_MAX] __asm__("mc7_any_slot");
extern const char mc7_any_code[] __asm__("mc7_any_code") __attribute__((visibility("hidden")));
#if defined(__aarch64__)
enum { MC7_ANY_STEP=8 };
__asm__(".text\n.p2align 4\n.hidden mc7_any_code\n.globl mc7_any_code\nmc7_any_code:\n"
    ".set mc7_any_i,0\n.rept 1024\n\tmov w17,#mc7_any_i\n\tb mc7_any_go\n.set mc7_any_i,mc7_any_i+1\n.endr\n"
    ".type mc7_any_go,%function\nmc7_any_go:\n"
    "\tstp x29,x30,[sp,#-240]!\n\tmov x29,sp\n"
    "\tstp x0,x1,[sp,#16]\n\tstp x2,x3,[sp,#32]\n\tstp x4,x5,[sp,#48]\n\tstp x6,x7,[sp,#64]\n"
    "\tadrp x16,mc7_any_slot\n\tadd x16,x16,:lo12:mc7_any_slot\n\tadd x16,x16,x17,lsl #4\n\tstp x8,x16,[sp,#80]\n"
    "\tstp q0,q1,[sp,#96]\n\tstp q2,q3,[sp,#128]\n\tstp q4,q5,[sp,#160]\n\tstp q6,q7,[sp,#192]\n"
    "\tldr x16,[x16]\n\tblr x16\n"
    "\tldp q6,q7,[sp,#192]\n\tldp q4,q5,[sp,#160]\n\tldp q2,q3,[sp,#128]\n\tldp q0,q1,[sp,#96]\n"
    "\tldp x8,x16,[sp,#80]\n\tldr x16,[x16,#8]\n"
    "\tldp x6,x7,[sp,#64]\n\tldp x4,x5,[sp,#48]\n\tldp x2,x3,[sp,#32]\n\tldp x0,x1,[sp,#16]\n"
    "\tldp x29,x30,[sp],#240\n\tbr x16\n.size mc7_any_go,.-mc7_any_go\n");
#elif defined(__x86_64__)
enum { MC7_ANY_STEP=16 };
__asm__(".text\n.p2align 4\n.hidden mc7_any_code\n.globl mc7_any_code\nmc7_any_code:\n"
    ".set mc7_any_i,0\n.rept 1024\n\t.p2align 4\n\tmovl $mc7_any_i,%r11d\n\tjmp mc7_any_go\n.set mc7_any_i,mc7_any_i+1\n.endr\n\t.p2align 4\n"
    ".type mc7_any_go,@function\nmc7_any_go:\n"
    "\tshlq $4,%r11\n\tleaq mc7_any_slot(%rip),%r10\n\taddq %r10,%r11\n"
    "\tsubq $200,%rsp\n\tmovq %rdi,(%rsp)\n\tmovq %rsi,8(%rsp)\n\tmovq %rdx,16(%rsp)\n\tmovq %rcx,24(%rsp)\n\tmovq %r8,32(%rsp)\n\tmovq %r9,40(%rsp)\n\tmovq %r11,48(%rsp)\n"
    "\tmovups %xmm0,64(%rsp)\n\tmovups %xmm1,80(%rsp)\n\tmovups %xmm2,96(%rsp)\n\tmovups %xmm3,112(%rsp)\n\tmovups %xmm4,128(%rsp)\n\tmovups %xmm5,144(%rsp)\n\tmovups %xmm6,160(%rsp)\n\tmovups %xmm7,176(%rsp)\n"
    "\tcall *(%r11)\n"
    "\tmovups 64(%rsp),%xmm0\n\tmovups 80(%rsp),%xmm1\n\tmovups 96(%rsp),%xmm2\n\tmovups 112(%rsp),%xmm3\n\tmovups 128(%rsp),%xmm4\n\tmovups 144(%rsp),%xmm5\n\tmovups 160(%rsp),%xmm6\n\tmovups 176(%rsp),%xmm7\n"
    "\tmovq (%rsp),%rdi\n\tmovq 8(%rsp),%rsi\n\tmovq 16(%rsp),%rdx\n\tmovq 24(%rsp),%rcx\n\tmovq 32(%rsp),%r8\n\tmovq 40(%rsp),%r9\n\tmovq 48(%rsp),%r11\n"
    "\taddq $200,%rsp\n\tjmp *8(%r11)\n.size mc7_any_go,.-mc7_any_go\n");
#else
#error "no code for this processor"
#endif
static PFN_vkVoidFunction mc7_any_cmd(void (*first)(VkCommandBuffer),PFN_vkVoidFunction next){
    static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;static unsigned n;
    if(!next)return NULL;
    pthread_mutex_lock(&mu);
    unsigned i=0;
    while(i<n&&!(mc7_any_slot[i].first==first&&mc7_any_slot[i].next==next))i++;
    if(i==n&&n<MC7_ANY_MAX)mc7_any_slot[n++]=(struct mc7_any){first,next};
    pthread_mutex_unlock(&mu);
    if(i>=MC7_ANY_MAX)return NULL;
    PFN_vkVoidFunction f;const char *at=mc7_any_code+(size_t)i*MC7_ANY_STEP;memcpy(&f,&at,sizeof f);
    return f;
}
