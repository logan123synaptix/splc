/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Constant-time generic Montgomery reduction (uECC_vli_mont_redc) and fused
   8-word CIOS Montgomery multiplication (uECC_vli_mont_mult on UMAAL) for ARM,
   Thumb-2, and Thumb-1. Included by asm_arm.inc when uECC_USE_MONT_REDC != 0. */

#ifndef _UECC_ASM_ARM_MONT_H_
#define _UECC_ASM_ARM_MONT_H_

#if (uECC_PLATFORM != uECC_arm_thumb) && uECC_USE_UNIFIED_MONT && \
    (!uECC_ARM_USE_UMAAL || !uECC_ASM_MULT_UNROLL || uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7)
/* Compact 1-word-per-iteration UMAAL/UMLAL Montgomery reduction for ARM/Thumb-2:
   handles any num_words (5, 6, 7, 8, 12) in ~100 bytes of code. */
uECC_MAYBE_UNUSED __attribute__((noinline))
static void arm_mont_redc_generic(uECC_word_t *result,
                                  uECC_word_t *product,
                                  const uECC_word_t *mod,
                                  uECC_mont_inv_t m0inv,
                                  wordcount_t num_words) {
    uECC_word_t tmp[uECC_MAX_WORDS];
    uint32_t top_carry = 0;
    uint32_t borrow, mask;
    wordcount_t i;
    for (i = 0; i < num_words; ++i) {
        uint32_t q = product[i] * m0inv;
        register uint32_t *r0 __asm__("r0") = product + i;
        register const uint32_t *r1 __asm__("r1") = mod;
        register uint32_t r2 __asm__("r2") = q;
        register uint32_t r3 __asm__("r3") = (uint32_t)(uint8_t)num_words;
        __asm__ volatile (
            ".syntax unified \n\t"
            "mov   r4, #0 \n\t"
            "1: \n\t"
            "ldr   r5, [r1], #4 \n\t"
            "ldr   r6, [r0] \n\t"
#if uECC_ARM_USE_UMAAL
            "umaal r6, r4, r2, r5 \n\t"
#else
            "mov   r7, #0 \n\t"
            "umlal r6, r7, r2, r5 \n\t"
            "adds  r6, r6, r4 \n\t"
            "adc   r4, r7, #0 \n\t"
#endif
            "str   r6, [r0], #4 \n\t"
            "subs  r3, r3, #1 \n\t"
            "bne   1b \n\t"
            "mov   r3, r4 \n\t"
            RESUME_SYNTAX
            : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
            :
            : "r4", "r5", "r6", "r7", "cc", "memory"
        );
        {
            uint32_t s = product[i + num_words];
            uint32_t c;
            __asm__ volatile (
                ".syntax unified \n\t"
                "mov  %[c], #0 \n\t"
                "adds %[s], %[s], %[k] \n\t"
                "adc  %[c], %[c], #0 \n\t"
                "adds %[s], %[s], %[tc] \n\t"
                "adc  %[tc], %[c], #0 \n\t"
                RESUME_SYNTAX
                : [s] "+r" (s), [tc] "+r" (top_carry), [c] "=&r" (c)
                : [k] "r" (r3)
                : "cc"
            );
            product[i + num_words] = s;
        }
    }
    borrow = uECC_vli_sub(tmp, product + num_words, mod, num_words);
    mask = (uint32_t)0 - (borrow & (top_carry ^ 1u));
    uECC_BARRIER_R(mask);
    for (i = 0; i < num_words; ++i) {
        result[i] = (product[num_words + i] & mask) | (tmp[i] & ~mask);
    }
}
#endif

#if (uECC_PLATFORM != uECC_arm_thumb) && uECC_USE_UNIFIED_MONT && \
    (!uECC_ARM_USE_UMAAL || !uECC_ASM_MULT_UNROLL)
#define uECC_vli_mont_redc arm_mont_redc_generic
#define asm_mont_redc 1
#elif (uECC_PLATFORM != uECC_arm_thumb) && uECC_ARM_USE_UMAAL

#if uECC_ARM_NEED_8
#if (__ARM_ARCH >= 5) || (uECC_PLATFORM == uECC_arm_thumb2)
#define uECC_MONT_POP_RET      "pop   {r4-r11, pc} \n\t"
#define uECC_MONT_CORE_POP_RET "pop   {pc} \n\t"
#else
#define uECC_MONT_POP_RET      "pop   {r4-r11, lr} \n\t" "bx    lr \n\t"
#define uECC_MONT_CORE_POP_RET "pop   {lr} \n\t" "bx    lr \n\t"
#endif
#if (uECC_PLATFORM == uECC_arm_thumb2)
#define uECC_MONT_STR2(ra, rb, off0, off4) "strd  " #ra ", " #rb ", [sp, #" #off0 "] \n\t"
#else
#define uECC_MONT_STR2(ra, rb, off0, off4) \
    "str   " #ra ", [sp, #" #off0 "] \n\t" \
    "str   " #rb ", [sp, #" #off4 "] \n\t"
#endif

/* Shared 8-word UMAAL Montgomery reduction core (2-block 4-word-batched core,
   single Flash copy shared by arm_mont_redc_8 and fused arm_mont_square_8).
   Entry: r0=result, r1=product (16 mutable words), r2=mod, r3=m0inv; caller saved r4-r11. */
__attribute__((naked, noinline, used, visibility("hidden")))
void uECC_arm_mont_redc8_core(void) __asm__("uECC_arm_mont_redc8_core");
__attribute__((naked, noinline, used, visibility("hidden")))
void uECC_arm_mont_redc8_core(void) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {lr} \n\t"
        "push  {r0} \n\t"
        "ldmia r2, {r8, r9, r10, r11} \n\t"
        "ldmia r1, {r4, r5, r6, r7} \n\t"
        "mul   r12, r4, r3 \n\t"
        "str   r12, [r1, #0] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r12, r8 \n\t"
        "umaal r5, lr, r12, r9 \n\t"
        "umaal r6, lr, r12, r10 \n\t"
        "umaal r7, lr, r12, r11 \n\t"
        "mov   r4, lr \n\t"
        "mul   r12, r5, r3 \n\t"
        "str   r12, [r1, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r12, r8 \n\t"
        "umaal r6, lr, r12, r9 \n\t"
        "umaal r7, lr, r12, r10 \n\t"
        "umaal r4, lr, r12, r11 \n\t"
        "mov   r5, lr \n\t"
        "mul   r12, r6, r3 \n\t"
        "str   r12, [r1, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r12, r8 \n\t"
        "umaal r7, lr, r12, r9 \n\t"
        "umaal r4, lr, r12, r10 \n\t"
        "umaal r5, lr, r12, r11 \n\t"
        "mov   r6, lr \n\t"
        "mul   r12, r7, r3 \n\t"
        "str   r12, [r1, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r12, r8 \n\t"
        "umaal r4, lr, r12, r9 \n\t"
        "umaal r5, lr, r12, r10 \n\t"
        "umaal r6, lr, r12, r11 \n\t"
        "mov   r7, lr \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldr   r12, [r2, #16] \n\t"
        "ldr   lr, [r1, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r1, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r2, #20] \n\t"
        "ldr   lr, [r1, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r1, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r2, #24] \n\t"
        "ldr   lr, [r1, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r1, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r2, #28] \n\t"
        "ldr   lr, [r1, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r1, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "add   r12, r1, #32 \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "adds  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "adcs  r7, r7, r11 \n\t"
        "mov   r0, #0 \n\t"
        "adc   r0, r0, #0 \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        "add   r1, r1, #16 \n\t"
        "ldmia r2, {r8, r9, r10, r11} \n\t"
        "ldmia r1, {r4, r5, r6, r7} \n\t"
        "mul   r12, r4, r3 \n\t"
        "str   r12, [r1, #0] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r12, r8 \n\t"
        "umaal r5, lr, r12, r9 \n\t"
        "umaal r6, lr, r12, r10 \n\t"
        "umaal r7, lr, r12, r11 \n\t"
        "mov   r4, lr \n\t"
        "mul   r12, r5, r3 \n\t"
        "str   r12, [r1, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r12, r8 \n\t"
        "umaal r6, lr, r12, r9 \n\t"
        "umaal r7, lr, r12, r10 \n\t"
        "umaal r4, lr, r12, r11 \n\t"
        "mov   r5, lr \n\t"
        "mul   r12, r6, r3 \n\t"
        "str   r12, [r1, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r12, r8 \n\t"
        "umaal r7, lr, r12, r9 \n\t"
        "umaal r4, lr, r12, r10 \n\t"
        "umaal r5, lr, r12, r11 \n\t"
        "mov   r6, lr \n\t"
        "mul   r12, r7, r3 \n\t"
        "str   r12, [r1, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r12, r8 \n\t"
        "umaal r4, lr, r12, r9 \n\t"
        "umaal r5, lr, r12, r10 \n\t"
        "umaal r6, lr, r12, r11 \n\t"
        "mov   r7, lr \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldr   r12, [r2, #16] \n\t"
        "ldr   lr, [r1, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r1, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r2, #20] \n\t"
        "ldr   lr, [r1, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r1, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r2, #24] \n\t"
        "ldr   lr, [r1, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r1, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r2, #28] \n\t"
        "ldr   lr, [r1, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r1, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "add   r12, r1, #32 \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "lsrs  r0, r0, #1 \n\t"
        "adcs  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "adcs  r7, r7, r11 \n\t"
        "mov   r0, #0 \n\t"
        "adc   r0, r0, #0 \n\t"
        "add   r1, r1, #16 \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldmia r2!, {r1, r3, r12, lr} \n\t"
        "subs  r1, r8, r1 \n\t"
        "sbcs  r3, r9, r3 \n\t"
        "sbcs  r12, r10, r12 \n\t"
        "sbcs  lr, r11, lr \n\t"
        "ldmia r2, {r1, r3, r12, lr} \n\t"
        "sbcs  r1, r4, r1 \n\t"
        "sbcs  r3, r5, r3 \n\t"
        "sbcs  r12, r6, r12 \n\t"
        "sbcs  lr, r7, lr \n\t"
        "sbc   r12, r12, r12 \n\t"
        "subs  r0, r0, #1 \n\t"
        "sbc   r0, r0, r0 \n\t"
        "and   r12, r12, r0 \n\t"
        "mvn   r12, r12 \n\t"
        "sub   r2, r2, #16 \n\t"
        "ldmia r2!, {r0, r1, r3, lr} \n\t"
        "and   r0, r0, r12 \n\t"
        "and   r1, r1, r12 \n\t"
        "and   r3, r3, r12 \n\t"
        "and   lr, lr, r12 \n\t"
        "subs  r8, r8, r0 \n\t"
        "sbcs  r9, r9, r1 \n\t"
        "sbcs  r10, r10, r3 \n\t"
        "sbcs  r11, r11, lr \n\t"
        "pop   {r0} \n\t"
        "stmia r0!, {r8, r9, r10, r11} \n\t"
        "ldmia r2, {r8, r9, r10, r11} \n\t"
        "and   r8, r8, r12 \n\t"
        "and   r9, r9, r12 \n\t"
        "and   r10, r10, r12 \n\t"
        "and   r11, r11, r12 \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbc   r7, r7, r11 \n\t"
        "stm   r0, {r4, r5, r6, r7} \n\t"
        uECC_MONT_CORE_POP_RET
        RESUME_SYNTAX
    );
}

__attribute__((naked, noinline))
static void arm_mont_redc_8(uint32_t *result uECC_MAYBE_UNUSED,
                            uint32_t *product uECC_MAYBE_UNUSED,
                            const uint32_t *mod uECC_MAYBE_UNUSED,
                            uint32_t m0inv uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r11, lr} \n\t"
        "bl    uECC_arm_mont_redc8_core \n\t"
        uECC_MONT_POP_RET
        RESUME_SYNTAX
    );
}

#if uECC_SQUARE_FUNC
/* Fused 8-word UMAAL symmetric squaring + Montgomery reduction (shares uECC_arm_mont_redc8_core):
   result = left^2 * 2^-256 mod mod. Alias-safe for result == left or result == mod. */
__attribute__((naked, noinline))
static void arm_mont_square_8(uint32_t *result uECC_MAYBE_UNUSED,
                              const uint32_t *left uECC_MAYBE_UNUSED,
                              const uint32_t *mod uECC_MAYBE_UNUSED,
                              uint32_t m0inv uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r2, r3, r4-r11, lr} \n\t"
        "sub   sp, sp, #64 \n\t"
        "ldmia r1!, {r2-r6} \n\t"
        "mov   r0, #2 \n\t"
        "umull r7, r8, r2, r3 \n\t"
        "mov   r9, #0 \n\t"
        "umaal r9, r8, r2, r4 \n\t"
        "mov   r10, #0 \n\t"
        "umaal r10, r8, r2, r5 \n\t"
        "mov   r11, #0 \n\t"
        "umaal r11, r8, r2, r6 \n\t"
        "umull r12, lr, r2, r2 \n\t"
        "mov   r2, #0 \n\t"
        "umaal lr, r2, r7, r0 \n\t"
        uECC_MONT_STR2(r12, lr, 0, 4)
        "mov   r7, #0 \n\t"
        "umaal r10, r7, r3, r4 \n\t"
        "umaal r11, r7, r3, r5 \n\t"
        "umaal r8, r7, r3, r6 \n\t"
        "umull r12, lr, r3, r3 \n\t"
        "umaal r12, r2, r9, r0 \n\t"
        "umaal lr, r2, r10, r0 \n\t"
        uECC_MONT_STR2(r12, lr, 8, 12)
        "mov   r9, #0 \n\t"
        "umaal r8, r9, r4, r5 \n\t"
        "umaal r7, r9, r4, r6 \n\t"
        "mov   r10, #0 \n\t"
        "umaal r9, r10, r5, r6 \n\t"
        "ldmia r1, {r3, r4, r5} \n\t"
        "ldr   r6, [r1, #-20] \n\t"
        "mov   r12, #0 \n\t"
        "umaal r8, r12, r6, r3 \n\t"
        "umaal r7, r12, r6, r4 \n\t"
        "umaal r9, r12, r6, r5 \n\t"
        "ldr   r6, [r1, #-12] \n\t"
        "umull r6, lr, r6, r6 \n\t"
        "umaal r6, r2, r11, r0 \n\t"
        "umaal lr, r2, r8, r0 \n\t"
        uECC_MONT_STR2(r6, lr, 16, 20)
        "ldr   r6, [r1, #-16] \n\t"
        "mov   r8, #0 \n\t"
        "umaal r7, r8, r6, r3 \n\t"
        "umaal r9, r8, r6, r4 \n\t"
        "umaal r12, r8, r6, r5 \n\t"
        "ldr   r6, [r1, #-12] \n\t"
        "mov   r11, #0 \n\t"
        "umaal r9, r11, r6, r3 \n\t"
        "umaal r12, r11, r6, r4 \n\t"
        "umaal r8, r11, r6, r5 \n\t"
        "ldr   r6, [r1, #-8] \n\t"
        "umaal r12, r10, r6, r3 \n\t"
        "umaal r8, r10, r6, r4 \n\t"
        "umaal r11, r10, r6, r5 \n\t"
        "umull r6, lr, r6, r6 \n\t"
        "umaal r6, r2, r7, r0 \n\t"
        "umaal lr, r2, r9, r0 \n\t"
        uECC_MONT_STR2(r6, lr, 24, 28)
        "ldr   r6, [r1, #-4] \n\t"
        "mov   r7, #0 \n\t"
        "umaal r8, r7, r6, r3 \n\t"
        "umaal r11, r7, r6, r4 \n\t"
        "umaal r10, r7, r6, r5 \n\t"
        "umull r6, lr, r6, r6 \n\t"
        "umaal r6, r2, r12, r0 \n\t"
        "umaal lr, r2, r8, r0 \n\t"
        uECC_MONT_STR2(r6, lr, 32, 36)
        "mov   r6, #0 \n\t"
        "umaal r10, r6, r3, r4 \n\t"
        "umaal r7, r6, r3, r5 \n\t"
        "umull r8, lr, r3, r3 \n\t"
        "umaal r8, r2, r11, r0 \n\t"
        "umaal lr, r2, r10, r0 \n\t"
        uECC_MONT_STR2(r8, lr, 40, 44)
        "mov   r9, #0 \n\t"
        "umaal r6, r9, r4, r5 \n\t"
        "umull r8, lr, r4, r4 \n\t"
        "umaal r8, r2, r7, r0 \n\t"
        "umaal lr, r2, r6, r0 \n\t"
        uECC_MONT_STR2(r8, lr, 48, 52)
        "umull r8, lr, r5, r5 \n\t"
        "umaal r8, r2, r9, r0 \n\t"
        "add   lr, lr, r2 \n\t"
        uECC_MONT_STR2(r8, lr, 56, 60)
        "ldr   r0, [sp, #64] \n\t"
        "mov   r1, sp \n\t"
        "ldr   r2, [sp, #68] \n\t"
        "ldr   r3, [sp, #72] \n\t"
        "bl    uECC_arm_mont_redc8_core \n\t"
        "add   sp, sp, #76 \n\t"
        uECC_MONT_POP_RET
        RESUME_SYNTAX
    );
}
#endif /* uECC_SQUARE_FUNC */

#undef uECC_MONT_STR2
#undef uECC_MONT_POP_RET
#undef uECC_MONT_CORE_POP_RET

/* 2-block 4-word-batched UMAAL 8-word CIOS Montgomery multiplication (no VFP):
   Processes 4 words of left at a time, cutting right/mod loads by 4x vs 8-row CIOS.
   Branchless constant-time final subtraction. Alias-safe for result == left, right, mod. */
__attribute__((noinline))
static void arm_mont_mult_8(uint32_t *result, const uint32_t *left,
                            const uint32_t *right, const uint32_t *mod,
                            uint32_t m0inv) {
    uint32_t T[12];
    uint32_t args[4];
    args[0] = (uint32_t)(uintptr_t)left;
    args[1] = (uint32_t)(uintptr_t)right;
    args[2] = (uint32_t)(uintptr_t)mod;
    args[3] = (uint32_t)(uintptr_t)result;
    {
    register uint32_t *r0 __asm__("r0") = T;
    register uint32_t *r1 __asm__("r1") = args;
    register uint32_t r2 __asm__("r2") = 0u;
    register uint32_t r3 __asm__("r3") = m0inv;
    __asm__ volatile (
        ".syntax unified \n\t"
        /* Push {left, right, mod, result} -> [sp,#0]=left, [sp,#4]=right, [sp,#8]=mod, [sp,#12]=result. */
        "ldmia r1, {r4, r5, r6, r7} \n\t"
        "push  {r4, r5, r6, r7} \n\t"
        /* Block 0 Phase 1: T[0..11] = left[0..3] * right[0..7] (T starts at 0; no T loads!). */
        "ldmia r4!, {r8, r9, r10, r11} \n\t"
        "str   r4, [sp, #0] \n\t"
        "mov   r1, r5 \n\t"
        "ldr   r12, [r1, #0] \n\t"
        "umull r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #0] \n\t"
        "mov   r5, #0 \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "mov   r6, #0 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "mov   r7, #0 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #4] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #8] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #12] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "add   r12, r0, #32 \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        /* Block 0 Phase 2A: 4x4 mini-reduction on T[0..3] with mod[0..3]. */
        "ldr   r1, [sp, #8] \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldmia r0, {r4, r5, r6, r7} \n\t"
        "mul   r12, r4, r3 \n\t"
        "str   r12, [r0, #0] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r12, r8 \n\t"
        "umaal r5, lr, r12, r9 \n\t"
        "umaal r6, lr, r12, r10 \n\t"
        "umaal r7, lr, r12, r11 \n\t"
        "mov   r4, lr \n\t"
        "mul   r12, r5, r3 \n\t"
        "str   r12, [r0, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r12, r8 \n\t"
        "umaal r6, lr, r12, r9 \n\t"
        "umaal r7, lr, r12, r10 \n\t"
        "umaal r4, lr, r12, r11 \n\t"
        "mov   r5, lr \n\t"
        "mul   r12, r6, r3 \n\t"
        "str   r12, [r0, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r12, r8 \n\t"
        "umaal r7, lr, r12, r9 \n\t"
        "umaal r4, lr, r12, r10 \n\t"
        "umaal r5, lr, r12, r11 \n\t"
        "mov   r6, lr \n\t"
        "mul   r12, r7, r3 \n\t"
        "str   r12, [r0, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r12, r8 \n\t"
        "umaal r4, lr, r12, r9 \n\t"
        "umaal r5, lr, r12, r10 \n\t"
        "umaal r6, lr, r12, r11 \n\t"
        "mov   r7, lr \n\t"
        /* Block 0 Phase 2B: sweep q[0..3] across mod[4..7], T[4..7] -> T_new[0..3]. */
        "ldmia r0, {r8, r9, r10, r11} \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "ldr   lr, [r0, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #0] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "ldr   lr, [r0, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #4] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "ldr   lr, [r0, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #8] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "ldr   lr, [r0, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #12] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        /* Block 0 Phase 2C: fold r4..r7 into T[8..11] -> T_new[4..7], top_carry -> r2. */
        "add   r12, r0, #32 \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "adds  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "adcs  r7, r7, r11 \n\t"
        "mov   r2, #0 \n\t"
        "adc   r2, r2, #0 \n\t"
        "add   r12, r0, #16 \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        /* Block 1 Phase 1: T[0..11] += left[4..7] * right[0..7] + top_carry(r2) at T[8]. */
        "ldr   r12, [sp, #0] \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "ldr   r1, [sp, #4] \n\t"
        "mov   r4, #0 \n\t"
        "mov   r5, #0 \n\t"
        "mov   r6, #0 \n\t"
        "mov   r7, #0 \n\t"
        "ldr   r12, [r1, #0] \n\t"
        "ldr   lr, [r0, #0] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #0] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #4] \n\t"
        "ldr   lr, [r0, #4] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #4] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #8] \n\t"
        "ldr   lr, [r0, #8] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #8] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #12] \n\t"
        "ldr   lr, [r0, #12] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #12] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "ldr   lr, [r0, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "ldr   lr, [r0, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "ldr   lr, [r0, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "ldr   lr, [r0, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "adds  r4, r4, r2 \n\t"
        "adcs  r5, r5, #0 \n\t"
        "adcs  r6, r6, #0 \n\t"
        "adcs  r7, r7, #0 \n\t"
        "mov   r2, #0 \n\t"
        "adc   r2, r2, #0 \n\t"
        "add   r12, r0, #32 \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        /* Block 1 Phase 2A: 4x4 mini-reduction on T[0..3] with mod[0..3]. */
        "ldr   r1, [sp, #8] \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldmia r0, {r4, r5, r6, r7} \n\t"
        "mul   r12, r4, r3 \n\t"
        "str   r12, [r0, #0] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r12, r8 \n\t"
        "umaal r5, lr, r12, r9 \n\t"
        "umaal r6, lr, r12, r10 \n\t"
        "umaal r7, lr, r12, r11 \n\t"
        "mov   r4, lr \n\t"
        "mul   r12, r5, r3 \n\t"
        "str   r12, [r0, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r12, r8 \n\t"
        "umaal r6, lr, r12, r9 \n\t"
        "umaal r7, lr, r12, r10 \n\t"
        "umaal r4, lr, r12, r11 \n\t"
        "mov   r5, lr \n\t"
        "mul   r12, r6, r3 \n\t"
        "str   r12, [r0, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r12, r8 \n\t"
        "umaal r7, lr, r12, r9 \n\t"
        "umaal r4, lr, r12, r10 \n\t"
        "umaal r5, lr, r12, r11 \n\t"
        "mov   r6, lr \n\t"
        "mul   r12, r7, r3 \n\t"
        "str   r12, [r0, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r12, r8 \n\t"
        "umaal r4, lr, r12, r9 \n\t"
        "umaal r5, lr, r12, r10 \n\t"
        "umaal r6, lr, r12, r11 \n\t"
        "mov   r7, lr \n\t"
        /* Block 1 Phase 2B: sweep q[0..3] across mod[4..7] -> res[0..3] at T[0..3]. */
        "ldmia r0, {r8, r9, r10, r11} \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "ldr   lr, [r0, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #0] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "ldr   lr, [r0, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #4] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "ldr   lr, [r0, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #8] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "ldr   lr, [r0, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #12] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        /* Block 1 Phase 2C: fold r4..r7 into T[8..11] -> res[4..7] in r4..r7, top_carry in r2. */
        "add   r12, r0, #32 \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "adds  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "adcs  r7, r7, r11 \n\t"
        "adc   r2, r2, #0 \n\t"
        /* Final branchless CT conditional subtraction: res[0..3] in r8..r11, res[4..7] in r4..r7, mod in r1. */
        "ldmia r0, {r8, r9, r10, r11} \n\t"
        "add   sp, sp, #12 \n\t"
        "ldmia r1!, {r0, r3, r12, lr} \n\t"
        "subs  r0, r8, r0 \n\t"
        "sbcs  r3, r9, r3 \n\t"
        "sbcs  r12, r10, r12 \n\t"
        "sbcs  lr, r11, lr \n\t"
        "ldmia r1, {r0, r3, r12, lr} \n\t"
        "sbcs  r0, r4, r0 \n\t"
        "sbcs  r3, r5, r3 \n\t"
        "sbcs  r12, r6, r12 \n\t"
        "sbcs  lr, r7, lr \n\t"
        "sbc   r12, r12, r12 \n\t"
        "subs  r2, r2, #1 \n\t"
        "sbc   r2, r2, r2 \n\t"
        "and   r12, r12, r2 \n\t"
        "mvn   r12, r12 \n\t"
        "sub   r1, r1, #16 \n\t"
        "ldmia r1!, {r0, r2, r3, lr} \n\t"
        "and   r0, r0, r12 \n\t"
        "and   r2, r2, r12 \n\t"
        "and   r3, r3, r12 \n\t"
        "and   lr, lr, r12 \n\t"
        "subs  r8, r8, r0 \n\t"
        "sbcs  r9, r9, r2 \n\t"
        "sbcs  r10, r10, r3 \n\t"
        "sbcs  r11, r11, lr \n\t"
        "pop   {r0} \n\t"
        "stmia r0!, {r8, r9, r10, r11} \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "and   r8, r8, r12 \n\t"
        "and   r9, r9, r12 \n\t"
        "and   r10, r10, r12 \n\t"
        "and   r11, r11, r12 \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbc   r7, r7, r11 \n\t"
        "stm   r0, {r4, r5, r6, r7} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
        :
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
    );
    }
}

#endif /* uECC_ARM_NEED_8 */

#if uECC_ARM_NEED_12
/* 3-block 4-word-batched UMAAL 12-word (384-bit) Montgomery reduction.
   Each block computes 4 quotients q0..q3 against mod[0..3], sweeps q0..q3 across
   mod[4..11] using a 4-word sliding UMAAL window (7 insns per 4 products), and
   folds the 4-word carry + previous block top carry into T[12+4b..15+4b]. */
__attribute__((noinline))
static void arm_mont_redc_12(uint32_t *result, uint32_t *product,
                             const uint32_t *mod, uint32_t m0inv) {
    register uint32_t *r0 __asm__("r0") = product;
    register const uint32_t *r1 __asm__("r1") = mod;
    register uint32_t r2 __asm__("r2") = 3u;
    register uint32_t r3 __asm__("r3") = m0inv;
    uint32_t carry_out;
    __asm__ volatile (
        ".syntax unified \n\t"
        "mov   r4, #0 \n\t"
        "push  {r4} \n\t"
        "1: \n\t"
        /* Step A: 4x4 diagonal mini-reduction on T[4b..4b+3] with mod[0..3]. */
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldmia r0, {r4, r5, r6, r7} \n\t"
        "mul   r12, r4, r3 \n\t"
        "str   r12, [r0, #0] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r12, r8 \n\t"
        "umaal r5, lr, r12, r9 \n\t"
        "umaal r6, lr, r12, r10 \n\t"
        "umaal r7, lr, r12, r11 \n\t"
        "mov   r4, lr \n\t"
        "mul   r12, r5, r3 \n\t"
        "str   r12, [r0, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r12, r8 \n\t"
        "umaal r6, lr, r12, r9 \n\t"
        "umaal r7, lr, r12, r10 \n\t"
        "umaal r4, lr, r12, r11 \n\t"
        "mov   r5, lr \n\t"
        "mul   r12, r6, r3 \n\t"
        "str   r12, [r0, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r12, r8 \n\t"
        "umaal r7, lr, r12, r9 \n\t"
        "umaal r4, lr, r12, r10 \n\t"
        "umaal r5, lr, r12, r11 \n\t"
        "mov   r6, lr \n\t"
        "mul   r12, r7, r3 \n\t"
        "str   r12, [r0, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r12, r8 \n\t"
        "umaal r4, lr, r12, r9 \n\t"
        "umaal r5, lr, r12, r10 \n\t"
        "umaal r6, lr, r12, r11 \n\t"
        "mov   r7, lr \n\t"
        /* Step B: sweep q0..q3 (r8..r11) across mod[4..11] with window r4..r7. */
        "ldmia r0, {r8, r9, r10, r11} \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "ldr   lr,  [r0, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "ldr   lr,  [r0, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "ldr   lr,  [r0, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "ldr   lr,  [r0, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "ldr   r12, [r1, #32] \n\t"
        "ldr   lr,  [r0, #32] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #32] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #36] \n\t"
        "ldr   lr,  [r0, #36] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #36] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #40] \n\t"
        "ldr   lr,  [r0, #40] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #40] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #44] \n\t"
        "ldr   lr,  [r0, #44] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #44] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        /* Step C: fold window r4..r7 + prev top_carry into T[4b+12..4b+15]. */
        "add   r12, r0, #48 \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "ldr   lr, [sp, #0] \n\t"
        "lsrs  lr, lr, #1 \n\t"
        "adcs  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "adcs  r7, r7, r11 \n\t"
        "mov   lr, #0 \n\t"
        "adc   lr, lr, #0 \n\t"
        "str   lr, [sp, #0] \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        "add   r0, r0, #16 \n\t"
        "subs  r2, r2, #1 \n\t"
        "bne   1b \n\t"
        "pop   {r2} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
        :
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
    );
    carry_out = r2;
    /* Final constant-time reduction: result = T[12..23] - mod if (carry_out || !borrow). */
    {
        uint32_t tmp[12];
        uint32_t borrow = uECC_vli_sub(tmp, product + 12, mod, 12);
        uint32_t mask = (uint32_t)0 - (borrow & (carry_out ^ 1u));
        wordcount_t i;
        uECC_BARRIER_R(mask);
        for (i = 0; i < 12; ++i) {
            result[i] = (product[12 + i] & mask) | (tmp[i] & ~mask);
        }
    }
}
#if uECC_ASM_384_OPT
/* Fused 3-block 4-word-batched UMAAL 12-word (384-bit) CIOS Montgomery multiplication:
   result = left * right * 2^-384 mod mod. Alias-safe for result == left or result == right.
   Uses only T[16] (64 B) scratch on stack vs 192+ B for separate Karatsuba + mont_redc. */
__attribute__((noinline))
static void arm_mont_mult_12(uint32_t *result, const uint32_t *left,
                             const uint32_t *right, const uint32_t *mod,
                             uint32_t m0inv) {
    uint32_t T[16];
    uint32_t args[4];
    args[0] = (uint32_t)(uintptr_t)left;
    args[1] = (uint32_t)(uintptr_t)right;
    args[2] = (uint32_t)(uintptr_t)mod;
    args[3] = (uint32_t)(uintptr_t)result;
    {
    register uint32_t *r0 __asm__("r0") = T;
    register uint32_t *r1 __asm__("r1") = args;
    register uint32_t r2 __asm__("r2") = 3u;
    register uint32_t r3 __asm__("r3") = m0inv;
    __asm__ volatile (
        ".syntax unified \n\t"
        /* Zero T[0..11] and push {top_carry=0, left, right, mod}. */
        "mov   r4, #0 \n\t"
        "mov   r5, #0 \n\t"
        "mov   r6, #0 \n\t"
        "mov   r7, #0 \n\t"
        "stmia r0, {r4, r5, r6, r7} \n\t"
        "add   r12, r0, #16 \n\t"
        "stmia r12!, {r4, r5, r6, r7} \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        "ldmia r1, {r5, r6, r7, r8} \n\t"
        "push  {r4, r5, r6, r7, r8} \n\t"
        "1: \n\t"
        /* Phase 1: T[0..15] += left[4b..4b+3] * right[0..11], plus top_carry at T[12]. */
        "ldr   r12, [sp, #4] \n\t"
        "ldmia r12!, {r8, r9, r10, r11} \n\t"
        "str   r12, [sp, #4] \n\t"
        "ldr   r1, [sp, #8] \n\t"
        "mov   r4, #0 \n\t"
        "mov   r5, #0 \n\t"
        "mov   r6, #0 \n\t"
        "mov   r7, #0 \n\t"
        "ldr   r12, [r1, #0] \n\t"
        "ldr   lr,  [r0, #0] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #0] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #4] \n\t"
        "ldr   lr,  [r0, #4] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #4] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #8] \n\t"
        "ldr   lr,  [r0, #8] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #8] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #12] \n\t"
        "ldr   lr,  [r0, #12] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #12] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "ldr   lr,  [r0, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "ldr   lr,  [r0, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "ldr   lr,  [r0, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "ldr   lr,  [r0, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "ldr   r12, [r1, #32] \n\t"
        "ldr   lr,  [r0, #32] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #32] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #36] \n\t"
        "ldr   lr,  [r0, #36] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #36] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #40] \n\t"
        "ldr   lr,  [r0, #40] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #40] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #44] \n\t"
        "ldr   lr,  [r0, #44] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #44] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        /* Fold top_carry into window r4..r7 -> T[12..15], save mid_carry at [sp, #0]. */
        "ldr   lr, [sp, #0] \n\t"
        "adds  r4, r4, lr \n\t"
        "adcs  r5, r5, #0 \n\t"
        "adcs  r6, r6, #0 \n\t"
        "adcs  r7, r7, #0 \n\t"
        "mov   lr, #0 \n\t"
        "adc   lr, lr, #0 \n\t"
        "str   lr, [sp, #0] \n\t"
        "add   r12, r0, #48 \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        /* Phase 2 Step A: 4x4 diagonal mini-reduction on T[0..3] with mod[0..3]. */
        "ldr   r1, [sp, #12] \n\t"
        "ldmia r1, {r8, r9, r10, r11} \n\t"
        "ldmia r0, {r4, r5, r6, r7} \n\t"
        "mul   r12, r4, r3 \n\t"
        "str   r12, [r0, #0] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r4, lr, r12, r8 \n\t"
        "umaal r5, lr, r12, r9 \n\t"
        "umaal r6, lr, r12, r10 \n\t"
        "umaal r7, lr, r12, r11 \n\t"
        "mov   r4, lr \n\t"
        "mul   r12, r5, r3 \n\t"
        "str   r12, [r0, #4] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r5, lr, r12, r8 \n\t"
        "umaal r6, lr, r12, r9 \n\t"
        "umaal r7, lr, r12, r10 \n\t"
        "umaal r4, lr, r12, r11 \n\t"
        "mov   r5, lr \n\t"
        "mul   r12, r6, r3 \n\t"
        "str   r12, [r0, #8] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r6, lr, r12, r8 \n\t"
        "umaal r7, lr, r12, r9 \n\t"
        "umaal r4, lr, r12, r10 \n\t"
        "umaal r5, lr, r12, r11 \n\t"
        "mov   r6, lr \n\t"
        "mul   r12, r7, r3 \n\t"
        "str   r12, [r0, #12] \n\t"
        "mov   lr, #0 \n\t"
        "umaal r7, lr, r12, r8 \n\t"
        "umaal r4, lr, r12, r9 \n\t"
        "umaal r5, lr, r12, r10 \n\t"
        "umaal r6, lr, r12, r11 \n\t"
        "mov   r7, lr \n\t"
        /* Phase 2 Step B: sweep q0..q3 across mod[4..11], shifting T[4..11] down to T[0..7]. */
        "ldmia r0, {r8, r9, r10, r11} \n\t"
        "ldr   r12, [r1, #16] \n\t"
        "ldr   lr,  [r0, #16] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #0] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #20] \n\t"
        "ldr   lr,  [r0, #20] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #4] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #24] \n\t"
        "ldr   lr,  [r0, #24] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #8] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #28] \n\t"
        "ldr   lr,  [r0, #28] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #12] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        "ldr   r12, [r1, #32] \n\t"
        "ldr   lr,  [r0, #32] \n\t"
        "umaal r4, lr, r8, r12 \n\t"
        "str   r4, [r0, #16] \n\t"
        "umaal r5, lr, r9, r12 \n\t"
        "umaal r6, lr, r10, r12 \n\t"
        "umaal r7, lr, r11, r12 \n\t"
        "mov   r4, lr \n\t"
        "ldr   r12, [r1, #36] \n\t"
        "ldr   lr,  [r0, #36] \n\t"
        "umaal r5, lr, r8, r12 \n\t"
        "str   r5, [r0, #20] \n\t"
        "umaal r6, lr, r9, r12 \n\t"
        "umaal r7, lr, r10, r12 \n\t"
        "umaal r4, lr, r11, r12 \n\t"
        "mov   r5, lr \n\t"
        "ldr   r12, [r1, #40] \n\t"
        "ldr   lr,  [r0, #40] \n\t"
        "umaal r6, lr, r8, r12 \n\t"
        "str   r6, [r0, #24] \n\t"
        "umaal r7, lr, r9, r12 \n\t"
        "umaal r4, lr, r10, r12 \n\t"
        "umaal r5, lr, r11, r12 \n\t"
        "mov   r6, lr \n\t"
        "ldr   r12, [r1, #44] \n\t"
        "ldr   lr,  [r0, #44] \n\t"
        "umaal r7, lr, r8, r12 \n\t"
        "str   r7, [r0, #28] \n\t"
        "umaal r4, lr, r9, r12 \n\t"
        "umaal r5, lr, r10, r12 \n\t"
        "umaal r6, lr, r11, r12 \n\t"
        "mov   r7, lr \n\t"
        /* Phase 2 Step C: fold window r4..r7 into T[12..15] -> T[8..11], update top_carry. */
        "add   r12, r0, #48 \n\t"
        "ldmia r12, {r8, r9, r10, r11} \n\t"
        "adds  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "adcs  r7, r7, r11 \n\t"
        "ldr   lr, [sp, #0] \n\t"
        "adc   lr, lr, #0 \n\t"
        "str   lr, [sp, #0] \n\t"
        "add   r12, r0, #32 \n\t"
        "stmia r12, {r4, r5, r6, r7} \n\t"
        "subs  r2, r2, #1 \n\t"
        "bne   1b \n\t"
        /* Pop {top_carry, left_end, right, mod, result}:
           r2 = top_carry, r1 = mod, r3 = result, r0 = &T[0].
           Compute borrow of T[0..11] - mod[0..11] without writing result,
           then sub_mask = (!borrow || top_carry) ? 0xFFFFFFFF : 0,
           then result[0..11] = T[0..11] - (mod[0..11] & sub_mask). */
        "pop   {r2, r4, r5, r6, r7} \n\t"
        "mov   r1, r6 \n\t"
        "mov   r3, r7 \n\t"
        "mov   r12, r0 \n\t"
        "mov   lr,  r1 \n\t"
        "ldmia r12!, {r4, r5, r6, r7} \n\t"
        "ldmia lr!,  {r8, r9, r10, r11} \n\t"
        "subs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        "ldmia r12!, {r4, r5, r6, r7} \n\t"
        "ldmia lr!,  {r8, r9, r10, r11} \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        "ldmia r12!, {r4, r5, r6, r7} \n\t"
        "ldmia lr!,  {r8, r9, r10, r11} \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        /* C=0 => borrow (T < mod), C=1 => no borrow (T >= mod).
           sbc r12, r12, r12 => -1 if borrow else 0.
           subs r2, r2, #1; sbc r2, r2, r2 => -1 if top_carry==0 else 0.
           keep_T = r12 & r2 (-1 iff borrow && !top_carry); sub_mask = ~keep_T. */
        "sbc   r12, r12, r12 \n\t"
        "subs  r2, r2, #1 \n\t"
        "sbc   r2, r2, r2 \n\t"
        "and   r12, r12, r2 \n\t"
        "mvn   r12, r12 \n\t"
        /* result[0..11] = T[0..11] - (mod[0..11] & r12), 3 blocks of 4 words. */
        "ldmia r0!, {r4, r5, r6, r7} \n\t"
        "ldmia r1!, {r8, r9, r10, r11} \n\t"
        "and   r8,  r8,  r12 \n\t"
        "and   r9,  r9,  r12 \n\t"
        "and   r10, r10, r12 \n\t"
        "and   r11, r11, r12 \n\t"
        "subs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        "stmia r3!, {r4, r5, r6, r7} \n\t"
        "ldmia r0!, {r4, r5, r6, r7} \n\t"
        "ldmia r1!, {r8, r9, r10, r11} \n\t"
        "and   r8,  r8,  r12 \n\t"
        "and   r9,  r9,  r12 \n\t"
        "and   r10, r10, r12 \n\t"
        "and   r11, r11, r12 \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        "stmia r3!, {r4, r5, r6, r7} \n\t"
        "ldmia r0!, {r4, r5, r6, r7} \n\t"
        "ldmia r1!, {r8, r9, r10, r11} \n\t"
        "and   r8,  r8,  r12 \n\t"
        "and   r9,  r9,  r12 \n\t"
        "and   r10, r10, r12 \n\t"
        "and   r11, r11, r12 \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        "stmia r3!, {r4, r5, r6, r7} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
        :
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
    );
    }
}
#endif /* uECC_ASM_384_OPT */
#endif /* uECC_ARM_NEED_12 */

#if uECC_ARM_NEED_8 || uECC_ARM_NEED_12 || uECC_USE_UNIFIED_MONT
uECC_MAYBE_UNUSED static void uECC_vli_mont_redc(uECC_word_t *result,
                                                 uECC_word_t *product,
                                                 const uECC_word_t *mod,
                                                 uECC_mont_inv_t m0inv,
                                                 wordcount_t num_words) {
#if uECC_ARM_NEED_8
#if uECC_ARM_NEED_12 || (uECC_USE_UNIFIED_MONT && (uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7))
    if (num_words == 8)
#else
    (void)num_words;
#endif
    {
        arm_mont_redc_8(result, product, mod, m0inv);
        return;
    }
#endif
#if uECC_ARM_NEED_12
#if uECC_USE_UNIFIED_MONT && (uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7)
    if (num_words == 12) {
        arm_mont_redc_12(result, product, mod, m0inv);
        return;
    }
#else
    (void)num_words;
    arm_mont_redc_12(result, product, mod, m0inv);
#endif
#endif
#if uECC_USE_UNIFIED_MONT && (uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7)
    arm_mont_redc_generic(result, product, mod, m0inv, num_words);
#endif
}
#define asm_mont_redc 1

#if uECC_ASM_384_OPT
#if uECC_ARM_NEED_8 || uECC_ARM_NEED_12
uECC_MAYBE_UNUSED static void uECC_vli_mont_mult(uECC_word_t *result,
                                                 const uECC_word_t *left,
                                                 const uECC_word_t *right,
                                                 const uECC_word_t *mod,
                                                 uECC_mont_inv_t m0inv,
                                                 wordcount_t num_words) {
#if uECC_ARM_NEED_8
#if uECC_ARM_NEED_12 || (uECC_USE_UNIFIED_MONT && (uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7))
    if (num_words == 8)
#else
    (void)num_words;
#endif
    {
        arm_mont_mult_8(result, left, right, mod, m0inv);
        return;
    }
#endif
#if uECC_ARM_NEED_12
#if uECC_USE_UNIFIED_MONT && (uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7)
    if (num_words == 12) {
        arm_mont_mult_12(result, left, right, mod, m0inv);
        return;
    }
#else
    (void)num_words;
    arm_mont_mult_12(result, left, right, mod, m0inv);
    return;
#endif
#endif
#if uECC_USE_UNIFIED_MONT && (uECC_ARM_NEED_5 || uECC_ARM_NEED_6 || uECC_ARM_NEED_7)
    {
        uECC_word_t product[2 * uECC_MAX_WORDS];
        uECC_vli_mult(product, left, right, num_words);
        arm_mont_redc_generic(result, product, mod, m0inv, num_words);
    }
#endif
}
#define asm_mont_mult 1
#endif /* uECC_ARM_NEED_8 || uECC_ARM_NEED_12 */
#else /* !uECC_ASM_384_OPT */
#if uECC_ARM_NEED_8
uECC_MAYBE_UNUSED static void uECC_vli_mont_mult(uECC_word_t *result,
                                                 const uECC_word_t *left,
                                                 const uECC_word_t *right,
                                                 const uECC_word_t *mod,
                                                 uECC_mont_inv_t m0inv,
                                                 wordcount_t num_words) {
    (void)num_words;
    arm_mont_mult_8(result, left, right, mod, m0inv);
}
#define asm_mont_mult 1
#define asm_mont_mult_8_only 1
#endif /* uECC_ARM_NEED_8 */
#endif /* uECC_ASM_384_OPT */
#if uECC_ARM_NEED_8 && uECC_SQUARE_FUNC
uECC_MAYBE_UNUSED static void uECC_vli_mont_square(uECC_word_t *result,
                                                   const uECC_word_t *left,
                                                   const uECC_word_t *mod,
                                                   uECC_mont_inv_t m0inv,
                                                   wordcount_t num_words) {
    (void)num_words;
    arm_mont_square_8(result, left, mod, m0inv);
}
#define asm_mont_square 1
#define asm_mont_square_8_only 1
#endif /* uECC_ARM_NEED_8 && uECC_SQUARE_FUNC */
#endif /* uECC_ARM_NEED_8 || uECC_ARM_NEED_12 || uECC_USE_UNIFIED_MONT */

#elif (uECC_PLATFORM != uECC_arm_thumb)

/* 4-word-unrolled UMLAL operand-scanning Montgomery reduction for ARM/Thumb-2
   without UMAAL. Handles any num_words that is a multiple of 4 (e.g. 8, 12). */
uECC_MAYBE_UNUSED __attribute__((noinline))
static void uECC_vli_mont_redc(uECC_word_t *result,
                               uECC_word_t *product,
                               const uECC_word_t *mod,
                               uECC_mont_inv_t m0inv,
                               wordcount_t num_words) {
    uECC_word_t tmp[uECC_MAX_WORDS];
    uint32_t top_carry = 0;
    uint32_t chunks = (uint32_t)(uint8_t)num_words >> 2;
    uint32_t borrow, mask;
    wordcount_t i;
    for (i = 0; i < num_words; ++i) {
        uint32_t q = product[i] * m0inv;
        register uint32_t *r0 __asm__("r0") = product + i;
        register const uint32_t *r1 __asm__("r1") = mod;
        register uint32_t r2 __asm__("r2") = q;
        register uint32_t r3 __asm__("r3") = chunks;
        __asm__ volatile (
            ".syntax unified \n\t"
            "mov   r11, #0 \n\t"
            "1: \n\t"
            "ldmia r1!, {r8, r9, r10, r12} \n\t"
            "ldmia r0,  {r4, r5, r6, r7} \n\t"
            "mov   lr, #0 \n\t"
            "umlal r4, lr, r2, r8 \n\t"
            "adds  r4, r4, r11 \n\t"
            "adc   r11, lr, #0 \n\t"
            "mov   lr, #0 \n\t"
            "umlal r5, lr, r2, r9 \n\t"
            "adds  r5, r5, r11 \n\t"
            "adc   r11, lr, #0 \n\t"
            "mov   lr, #0 \n\t"
            "umlal r6, lr, r2, r10 \n\t"
            "adds  r6, r6, r11 \n\t"
            "adc   r11, lr, #0 \n\t"
            "mov   lr, #0 \n\t"
            "umlal r7, lr, r2, r12 \n\t"
            "adds  r7, r7, r11 \n\t"
            "adc   r11, lr, #0 \n\t"
            "stmia r0!, {r4, r5, r6, r7} \n\t"
            "subs  r3, r3, #1 \n\t"
            "bne   1b \n\t"
            "mov   r3, r11 \n\t"
            RESUME_SYNTAX
            : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
            :
            : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
        );
        /* Fold carry (r3) + top_carry into product[i + num_words] branchlessly. */
        {
            uint32_t s = product[i + num_words];
            uint32_t c;
            __asm__ volatile (
                ".syntax unified \n\t"
                "mov  %[c], #0 \n\t"
                "adds %[s], %[s], %[k] \n\t"
                "adc  %[c], %[c], #0 \n\t"
                "adds %[s], %[s], %[tc] \n\t"
                "adc  %[tc], %[c], #0 \n\t"
                RESUME_SYNTAX
                : [s] "+r" (s), [tc] "+r" (top_carry), [c] "=&r" (c)
                : [k] "r" (r3)
                : "cc"
            );
            product[i + num_words] = s;
        }
    }
    borrow = uECC_vli_sub(tmp, product + num_words, mod, num_words);
    mask = (uint32_t)0 - (borrow & (top_carry ^ 1u));
    uECC_BARRIER_R(mask);
    for (i = 0; i < num_words; ++i) {
        result[i] = (product[num_words + i] & mask) | (tmp[i] & ~mask);
    }
}
#define asm_mont_redc 1

#else /* uECC_PLATFORM == uECC_arm_thumb */

/* Row-wise Thumb-1 (Cortex-M0) Montgomery reduction: splits q = product[i] * m0inv
   into 16-bit halves once per row and accumulates product[i + j] += q * mod[j]. */
uECC_MAYBE_UNUSED __attribute__((noinline))
static void uECC_vli_mont_redc(uECC_word_t *result,
                               uECC_word_t *product,
                               const uECC_word_t *mod,
                               uECC_mont_inv_t m0inv,
                               wordcount_t num_words) {
    uECC_word_t tmp[uECC_MAX_WORDS];
    uint32_t top_carry = 0;
    uint32_t borrow, mask;
    wordcount_t i;
    for (i = 0; i < num_words; ++i) {
        uint32_t *tp = product + i;
        const uint32_t *mp = mod;
        uint32_t q = product[i] * m0inv;
        uint32_t r4 = (uint32_t)(uintptr_t)(mod + num_words);
        uint32_t r5, r6, r7;
        __asm__ volatile (
            ".syntax unified \n\t"
            "mov  r10, %[r4] \n\t"
            "uxth %[r4], %[q] \n\t"
            "mov  r8, %[r4] \n\t"
            "lsrs %[r4], %[q], #16 \n\t"
            "mov  r9, %[r4] \n\t"
            "movs %[r4], #0 \n\t"
            "1: \n\t"
            "ldmia %[m]!, {%[r5]} \n\t"
            "ldr  %[q], [%[t]] \n\t"
            "uxth %[r6], %[r5] \n\t"
            "lsrs %[r5], %[r5], #16 \n\t"
            "adds %[q], %[q], %[r4] \n\t"
            "mov  %[r4], r9 \n\t"
            "muls %[r4], %[r5] \n\t"
            "movs %[r7], #0 \n\t"
            "adcs %[r4], %[r7] \n\t"
            "mov  %[r7], r8 \n\t"
            "muls %[r5], %[r7] \n\t"
            "muls %[r7], %[r6] \n\t"
            "adds %[q], %[q], %[r7] \n\t"
            "mov  %[r7], r9 \n\t"
            "muls %[r6], %[r7] \n\t"
            "movs %[r7], #0 \n\t"
            "adcs %[r4], %[r7] \n\t"
            "adds %[r5], %[r5], %[r6] \n\t"
            "adcs %[r7], %[r7] \n\t"
            "lsls %[r7], %[r7], #16 \n\t"
            "lsrs %[r6], %[r5], #16 \n\t"
            "lsls %[r5], %[r5], #16 \n\t"
            "adds %[q], %[q], %[r5] \n\t"
            "stmia %[t]!, {%[q]} \n\t"
            "adcs %[r4], %[r6] \n\t"
            "adds %[r4], %[r4], %[r7] \n\t"
            "cmp  %[m], r10 \n\t"
            "bne  1b \n\t"
            /* Fold carry (r4) + top_carry into product[i + num_words] branchlessly. */
            "ldr  %[q], [%[t]] \n\t"
            "movs %[r5], #0 \n\t"
            "adds %[q], %[q], %[r4] \n\t"
            "adcs %[r5], %[r5] \n\t"
            "adds %[q], %[q], %[tc] \n\t"
            "movs %[r6], #0 \n\t"
            "adcs %[r5], %[r6] \n\t"
            "str  %[q], [%[t]] \n\t"
            "movs %[tc], %[r5] \n\t"
            RESUME_SYNTAX
            : [t] "+l" (tp), [m] "+l" (mp), [q] "+l" (q), [tc] "+l" (top_carry),
              [r4] "+l" (r4), [r5] "=&l" (r5), [r6] "=&l" (r6), [r7] "=&l" (r7)
            :
            : "r8", "r9", "r10", "cc", "memory"
        );
    }
    borrow = uECC_vli_sub(tmp, product + num_words, mod, num_words);
    mask = (uint32_t)0 - (borrow & (top_carry ^ 1u));
    uECC_BARRIER_R(mask);
    for (i = 0; i < num_words; ++i) {
        result[i] = (product[num_words + i] & mask) | (tmp[i] & ~mask);
    }
}
#define asm_mont_redc 1

#endif /* ARM sub-architecture */
#endif /* _UECC_ASM_ARM_MONT_H_ */
