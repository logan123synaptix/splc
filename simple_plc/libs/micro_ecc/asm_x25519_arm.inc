/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Per-architecture ARM32 / Thumb-2 / Thumb-1 assembly kernels for X25519
   arithmetic over F_{2^255 - 19} (packed 8 x 32-bit limbs, semi-reduced).
   Included by x25519.inc when uECC_IS_ARM32_OR_THUMB2 || uECC_IS_ARM_THUMB. */

#ifndef _UECC_ASM_X25519_ARM_H_
#define _UECC_ASM_X25519_ARM_H_

#if uECC_X25519_ASM_FE

/* ============================================================================
 * ARM32 / Thumb-2 (Cortex-M3, Cortex-M4/M7/M33, ARMv4T..ARMv7-A)
 * ============================================================================ */
#if uECC_IS_ARM32_OR_THUMB2

#if (__ARM_ARCH >= 5) || (uECC_PLATFORM == uECC_arm_thumb2)
#define uECC_X25519_ARM_POP_RET  "pop   {r4-r11, pc} \n\t"
#else
#define uECC_X25519_ARM_POP_RET  "pop   {r4-r11, lr} \n\t" "bx    lr \n\t"
#endif

#if (uECC_PLATFORM == uECC_arm_thumb2)
#define uECC_X25519_STR2(ra, rb, off0, off4) "strd  " #ra ", " #rb ", [sp, #" #off0 "] \n\t"
#else
#define uECC_X25519_STR2(ra, rb, off0, off4) \
    "str   " #ra ", [sp, #" #off0 "] \n\t" \
    "str   " #rb ", [sp, #" #off4 "] \n\t"
#endif

#if uECC_ARM_USE_UMAAL && (uECC_OPTIMIZATION_LEVEL >= 2)
/* 4+4 burst-load fe25519_add / fe25519_sub (replaces 8 single ldrs with 2x ldm4).
   Alias-safe for r == a, r == b, a == b. */
uECC_NOINLINE uECC_MAYBE_UNUSED static void fe25519_add(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    register const uint32_t *r2 __asm__("r2") = b;
    __asm__ volatile (
        ".syntax unified \n\t"
        "ldmia r1!, {r3, r4, r5, r6} \n\t"
        "ldmia r2!, {r7, r8, r9, r10} \n\t"
        "adds  r3, r3, r7 \n\t"
        "adcs  r4, r4, r8 \n\t"
        "adcs  r5, r5, r9 \n\t"
        "adcs  r6, r6, r10 \n\t"
        "ldmia r1,  {r7, r8, r9, r10} \n\t"
        "ldmia r2,  {r1, r2, r11, r12} \n\t"
        "adcs  r7, r7, r1 \n\t"
        "adcs  r8, r8, r2 \n\t"
        "adcs  r9, r9, r11 \n\t"
        "adcs  r10, r10, r12 \n\t"
        "sbc   r12, r12, r12 \n\t"
        "mov   r11, #38 \n\t"
        "bic   r12, r11, r12 \n\t"
        "adds  r3, r3, r12 \n\t"
        "adcs  r4, r4, #0 \n\t"
        "adcs  r5, r5, #0 \n\t"
        "adcs  r6, r6, #0 \n\t"
        "adcs  r7, r7, #0 \n\t"
        "adcs  r8, r8, #0 \n\t"
        "adcs  r9, r9, #0 \n\t"
        "adcs  r10, r10, #0 \n\t"
        "sbc   r12, r12, r12 \n\t"
        "bic   r12, r11, r12 \n\t"
        "add   r3, r3, r12 \n\t"
        "stm   r0, {r3-r10} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2)
        :
        : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "cc", "memory"
    );
}
#define asm_fe25519_add 1

uECC_NOINLINE uECC_MAYBE_UNUSED static void fe25519_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    register const uint32_t *r2 __asm__("r2") = b;
    __asm__ volatile (
        ".syntax unified \n\t"
        "ldmia r1!, {r3, r4, r5, r6} \n\t"
        "ldmia r2!, {r7, r8, r9, r10} \n\t"
        "subs  r3, r3, r7 \n\t"
        "sbcs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "ldmia r1,  {r7, r8, r9, r10} \n\t"
        "ldmia r2,  {r1, r2, r11, r12} \n\t"
        "sbcs  r7, r7, r1 \n\t"
        "sbcs  r8, r8, r2 \n\t"
        "sbcs  r9, r9, r11 \n\t"
        "sbcs  r10, r10, r12 \n\t"
        "sbc   r12, r12, r12 \n\t"
        "and   r12, r12, #38 \n\t"
        "subs  r3, r3, r12 \n\t"
        "sbcs  r4, r4, #0 \n\t"
        "sbcs  r5, r5, #0 \n\t"
        "sbcs  r6, r6, #0 \n\t"
        "sbcs  r7, r7, #0 \n\t"
        "sbcs  r8, r8, #0 \n\t"
        "sbcs  r9, r9, #0 \n\t"
        "sbcs  r10, r10, #0 \n\t"
        "sbc   r12, r12, r12 \n\t"
        "and   r12, r12, #38 \n\t"
        "sub   r3, r3, r12 \n\t"
        "stm   r0, {r3-r10} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2)
        :
        : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "cc", "memory"
    );
}
#define asm_fe25519_sub 1

#if uECC_SUPPORTS_x25519
/* Burst-load UMAAL fe25519_mul_small with single-pass bit-255 reduction (k <= 121665). */
uECC_NOINLINE uECC_MAYBE_UNUSED
static void fe25519_mul_small_arm(uint32_t *r, const uint32_t *a, uint32_t k) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    register uint32_t r2 __asm__("r2") = k;
    __asm__ volatile (
        ".syntax unified \n\t"
        "ldmia r1!, {r7, r8, r9, r10} \n\t"
        "umull r3, r11, r7, r2 \n\t"
        "mov   r4, #0 \n\t"
        "umaal r4, r11, r8, r2 \n\t"
        "mov   r5, #0 \n\t"
        "umaal r5, r11, r9, r2 \n\t"
        "mov   r6, #0 \n\t"
        "umaal r6, r11, r10, r2 \n\t"
        "ldmia r1,  {r1, r10, r12, lr} \n\t"
        "mov   r7, #0 \n\t"
        "umaal r7, r11, r1, r2 \n\t"
        "mov   r8, #0 \n\t"
        "umaal r8, r11, r10, r2 \n\t"
        "mov   r9, #0 \n\t"
        "umaal r9, r11, r12, r2 \n\t"
        "mov   r10, #0 \n\t"
        "umaal r10, r11, lr, r2 \n\t"
        "adds  r10, r10, r10 \n\t"
        "adc   r11, r11, r11 \n\t"
        "lsr   r10, r10, #1 \n\t"
        "mov   r12, #19 \n\t"
        "mul   r11, r11, r12 \n\t"
        "adds  r3, r3, r11 \n\t"
        "adcs  r4, r4, #0 \n\t"
        "adcs  r5, r5, #0 \n\t"
        "adcs  r6, r6, #0 \n\t"
        "adcs  r7, r7, #0 \n\t"
        "adcs  r8, r8, #0 \n\t"
        "adcs  r9, r9, #0 \n\t"
        "adc   r10, r10, #0 \n\t"
        "stm   r0, {r3-r10} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2)
        :
        : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
    );
}
#define fe25519_mul121665(r, a) fe25519_mul_small_arm((r), (a), 121665u)
#define fe25519_mul9(r, a)      fe25519_mul_small_arm((r), (a), 9u)
#define asm_fe25519_mul121665 1
#define asm_fe25519_mul9 1

#if !uECC_POINT_VM
/* Fused X25519 ladder step tail: computes E = (AA - BB) mod (2^256 - 38) and
   tmp1 = (AA + 121665 * E) mod (2^255 - 19) keeping E in registers across UMAAL.
   Contract: E, tmp1, AA, BB are pairwise distinct buffers. */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_sub_mul121665_add(uint32_t *E,
                                                    uint32_t *tmp1,
                                                    const uint32_t *AA,
                                                    const uint32_t *BB) {
    register uint32_t *r0 __asm__("r0") = E;
    register uint32_t *r1 __asm__("r1") = tmp1;
    register const uint32_t *r2 __asm__("r2") = AA;
    register const uint32_t *r3 __asm__("r3") = BB;
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r1, r2} \n\t"
        "ldmia r2!, {r4, r5, r6, r7} \n\t"
        "ldmia r3!, {r8, r9, r10, r11} \n\t"
        "subs  r4, r4, r8 \n\t"
        "sbcs  r5, r5, r9 \n\t"
        "sbcs  r6, r6, r10 \n\t"
        "sbcs  r7, r7, r11 \n\t"
        "ldmia r2,  {r8, r9, r10, r11} \n\t"
        "ldmia r3,  {r1, r2, r12, lr} \n\t"
        "sbcs  r8,  r8,  r1 \n\t"
        "sbcs  r9,  r9,  r2 \n\t"
        "sbcs  r10, r10, r12 \n\t"
        "sbcs  r11, r11, lr \n\t"
        "sbc   r12, r12, r12 \n\t"
        "and   r12, r12, #38 \n\t"
        "subs  r4,  r4,  r12 \n\t"
        "sbcs  r5,  r5,  #0 \n\t"
        "sbcs  r6,  r6,  #0 \n\t"
        "sbcs  r7,  r7,  #0 \n\t"
        "sbcs  r8,  r8,  #0 \n\t"
        "sbcs  r9,  r9,  #0 \n\t"
        "sbcs  r10, r10, #0 \n\t"
        "sbcs  r11, r11, #0 \n\t"
        "sbc   r12, r12, r12 \n\t"
        "and   r12, r12, #38 \n\t"
        "sub   r4,  r4,  r12 \n\t"
        "stm   r0,  {r4-r11} \n\t"
        /* Step 2: tmp1 = (AA + 121665 * E) via UMAAL with E still in r4..r11. */
        "ldr   r2,  [sp, #4] \n\t"
        "mov   r12, #0x1d800 \n\t"
        "orr   r12, r12, #0x340 \n\t"
        "orr   r12, r12, #1 \n\t"
        "mov   lr,  #0 \n\t"
        "ldmia r2!, {r0, r1, r3} \n\t"
        "umaal r0,  lr, r4, r12 \n\t"
        "umaal r1,  lr, r5, r12 \n\t"
        "umaal r3,  lr, r6, r12 \n\t"
        "ldmia r2!, {r4, r5, r6} \n\t"
        "umaal r4,  lr, r7, r12 \n\t"
        "umaal r5,  lr, r8, r12 \n\t"
        "umaal r6,  lr, r9, r12 \n\t"
        "ldmia r2,  {r7, r8} \n\t"
        "umaal r7,  lr, r10, r12 \n\t"
        "umaal r8,  lr, r11, r12 \n\t"
        "adds  r8,  r8, r8 \n\t"
        "adc   lr,  lr, lr \n\t"
        "lsr   r8,  r8, #1 \n\t"
        "mov   r12, #19 \n\t"
        "mul   lr,  lr, r12 \n\t"
        "adds  r0,  r0, lr \n\t"
        "adcs  r1,  r1, #0 \n\t"
        "adcs  r3,  r3, #0 \n\t"
        "adcs  r4,  r4, #0 \n\t"
        "adcs  r5,  r5, #0 \n\t"
        "adcs  r6,  r6, #0 \n\t"
        "adcs  r7,  r7, #0 \n\t"
        "adc   r8,  r8, #0 \n\t"
        "pop   {r9, r10} \n\t"
        "stm   r9,  {r0, r1, r3, r4, r5, r6, r7, r8} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
        :
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
    );
}
#define asm_fe25519_sub_mul121665_add 1
#endif /* !uECC_POINT_VM */
#endif /* uECC_SUPPORTS_x25519 */
#endif /* uECC_ARM_USE_UMAAL && (uECC_OPTIMIZATION_LEVEL >= 2) */

/* ---- Fused fe25519_addsub(sum, diff, a, b) from a single load pass ---- */
#if uECC_X25519_ASM_ADDSUB
/* Contract: sum != diff, and neither aliases a or b.
   Computes sum = (a + b) mod (2^256 - 38) and diff = (a - b) mod (2^256 - 38). */
uECC_NOINLINE static void fe25519_addsub(uint32_t *sum,
                                         uint32_t *diff,
                                         const uint32_t *a,
                                         const uint32_t *b) {
    register uint32_t *r0 __asm__("r0") = sum;
    register uint32_t *r1 __asm__("r1") = diff;
    register const uint32_t *r2 __asm__("r2") = a;
    register const uint32_t *r3 __asm__("r3") = b;
    __asm__ volatile (
        ".syntax unified \n\t"
        /* Lower 4 words: load a[0..3] and b[0..3] once. */
        "ldmia r2!, {r4, r5, r6, r7} \n\t"
        "ldmia r3!, {r8, r9, r10, r11} \n\t"
        "subs  r12, r4, r8 \n\t"
        "sbcs  lr,  r5, r9 \n\t"
        "stmia r1!, {r12, lr} \n\t"
        "sbcs  r12, r6, r10 \n\t"
        "sbcs  lr,  r7, r11 \n\t"
        "stmia r1!, {r12, lr} \n\t"
        "sbc   r12, r12, r12 \n\t"      /* r12 = C_sub_lo - 1 (0 if C=1, -1 if C=0) */
        "adds  r4,  r4, r8 \n\t"
        "adcs  r5,  r5, r9 \n\t"
        "adcs  r6,  r6, r10 \n\t"
        "adcs  r7,  r7, r11 \n\t"
#if (uECC_PLATFORM == uECC_arm_thumb2)
        "stm   r0,  {r4, r5, r6, r7} \n\t"
        /* Upper 4 words: C flag still holds C_add_lo. */
        "ldmia r2,  {r4, r5, r6, r7} \n\t"
        "ldmia r3,  {r8, r9, r10, r11} \n\t"
        "adcs  r2,  r4, r8 \n\t"
        "adcs  r3,  r5, r9 \n\t"
        "strd  r2,  r3, [r0, #16] \n\t" /* store sum[4..5] at sum+16; r0 stays sum */
#else
        "stmia r0!, {r4, r5, r6, r7} \n\t"
        /* Upper 4 words: C flag still holds C_add_lo. */
        "ldmia r2,  {r4, r5, r6, r7} \n\t"
        "ldmia r3,  {r8, r9, r10, r11} \n\t"
        "adcs  r2,  r4, r8 \n\t"
        "adcs  r3,  r5, r9 \n\t"
        "stmia r0,  {r2, r3} \n\t"      /* store sum[4..5] at sum+16; r0 stays sum+16 */
#endif
        "adcs  r2,  r6, r10 \n\t"       /* keep sum[6..7] in r2, r3 */
        "adcs  r3,  r7, r11 \n\t"
        "sbc   lr,  lr, lr \n\t"        /* lr = C_add - 1 (0 if carry, -1 if no carry) */
        /* Restore C_sub_lo from r12: 0 - 0 -> C=1; 0 - (-1) -> C=0. */
        "rsbs  r12, r12, #0 \n\t"
        "sbcs  r8,  r4, r8 \n\t"
        "sbcs  r9,  r5, r9 \n\t"
        "sbcs  r10, r6, r10 \n\t"
        "sbcs  r11, r7, r11 \n\t"
        "sbc   r12, r12, r12 \n\t"      /* r12 = -1 if borrow, 0 if no borrow */
        /* Reload diff[0..3] (rewinding r1 to diff), fold borrow * 38, store diff[0..7]. */
        "ldmdb r1!, {r4, r5, r6, r7} \n\t"
        "and   r12, r12, #38 \n\t"
        "subs  r4,  r4, r12 \n\t"
        "sbcs  r5,  r5, #0 \n\t"
        "sbcs  r6,  r6, #0 \n\t"
        "sbcs  r7,  r7, #0 \n\t"
        "sbcs  r8,  r8, #0 \n\t"
        "sbcs  r9,  r9, #0 \n\t"
        "sbcs  r10, r10, #0 \n\t"
        "sbcs  r11, r11, #0 \n\t"
        "sbc   r12, r12, r12 \n\t"
        "and   r12, r12, #38 \n\t"
        "sub   r4,  r4, r12 \n\t"
        "stm   r1,  {r4-r11} \n\t"
        /* Reload sum[0..5], fold carry * 38 into {r4-r9, r2, r3}, store sum[0..7]. */
#if (uECC_PLATFORM != uECC_arm_thumb2)
        "sub   r0,  r0, #16 \n\t"
#endif
        "ldm   r0,  {r4-r9} \n\t"
        "mov   r12, #38 \n\t"
        "bic   lr,  r12, lr \n\t"       /* lr = 38 if carry, 0 otherwise */
        "adds  r4,  r4, lr \n\t"
        "adcs  r5,  r5, #0 \n\t"
        "adcs  r6,  r6, #0 \n\t"
        "adcs  r7,  r7, #0 \n\t"
        "adcs  r8,  r8, #0 \n\t"
        "adcs  r9,  r9, #0 \n\t"
        "adcs  r2,  r2, #0 \n\t"
        "adcs  r3,  r3, #0 \n\t"
        "sbc   lr,  lr, lr \n\t"
        "bic   lr,  r12, lr \n\t"
        "add   r4,  r4, lr \n\t"
        "stmia r0!, {r4-r9} \n\t"
        "stmia r0,  {r2, r3} \n\t"
        RESUME_SYNTAX
        : "+r" (r0), "+r" (r1), "+r" (r2), "+r" (r3)
        :
        : "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "r14", "cc", "memory"
    );
}
#define asm_fe25519_addsub 1
#endif /* uECC_X25519_ASM_ADDSUB */

/* ---- Dedicated fused fe25519_mul / fe25519_sq ---- */
#if uECC_X25519_FUSED_MUL

#if uECC_ARM_USE_UMAAL

/* Next-gen 4+4 stackless-hi UMAAL fe25519_mul: 2x ldm4 of a[0..7] in Pass 1,
   keeps lo[4..7] & hi[0..2] in registers across passes and lo[7] in r3 into the
   single-pass bit-255 reduction (32 B scratch vs 36 B). Alias-safe for r==a, r==b. */
__attribute__((naked, noinline))
static void fe25519_mul(uint32_t *r uECC_MAYBE_UNUSED, const uint32_t *a uECC_MAYBE_UNUSED, const uint32_t *b uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r2, r4-r11, lr} \n\t"
        "sub   sp, sp, #32 \n\t"
        "ldmia r2, {r4, r5, r6, r7} \n\t"
        "ldmia r1!, {r0, r2, r3, lr} \n\t"
        "umull r8, r9, r4, r0 \n\t"
        "mov   r10, #0 \n\t"
        "umaal r9, r10, r5, r0 \n\t"
        "mov   r11, #0 \n\t"
        "umaal r10, r11, r6, r0 \n\t"
        "mov   r12, #0 \n\t"
        "umaal r11, r12, r7, r0 \n\t"
        "mov   r0, #0 \n\t"
        "umaal r0, r9, r4, r2 \n\t"
        "umaal r9, r10, r5, r2 \n\t"
        "umaal r10, r11, r6, r2 \n\t"
        "umaal r11, r12, r7, r2 \n\t"
        uECC_X25519_STR2(r8, r0, 0, 4)
        "mov   r2, #0 \n\t"
        "umaal r2, r9, r4, r3 \n\t"
        "umaal r9, r10, r5, r3 \n\t"
        "umaal r10, r11, r6, r3 \n\t"
        "umaal r11, r12, r7, r3 \n\t"
        "mov   r3, #0 \n\t"
        "umaal r3, r9, r4, lr \n\t"
        "umaal r9, r10, r5, lr \n\t"
        "umaal r10, r11, r6, lr \n\t"
        "umaal r11, r12, r7, lr \n\t"
        uECC_X25519_STR2(r2, r3, 8, 12)
        "ldmia r1, {r0, r2, r3, lr} \n\t"
        "mov   r8, #0 \n\t"
        "umaal r8, r9, r4, r0 \n\t"
        "umaal r9, r10, r5, r0 \n\t"
        "umaal r10, r11, r6, r0 \n\t"
        "umaal r11, r12, r7, r0 \n\t"
        "mov   r0, #0 \n\t"
        "umaal r0, r9, r4, r2 \n\t"
        "umaal r9, r10, r5, r2 \n\t"
        "umaal r10, r11, r6, r2 \n\t"
        "umaal r11, r12, r7, r2 \n\t"
        "mov   r2, #0 \n\t"
        "umaal r2, r9, r4, r3 \n\t"
        "umaal r9, r10, r5, r3 \n\t"
        "umaal r10, r11, r6, r3 \n\t"
        "umaal r11, r12, r7, r3 \n\t"
        "mov   r3, #0 \n\t"
        "umaal r3, r9, r4, lr \n\t"
        "umaal r9, r10, r5, lr \n\t"
        "umaal r10, r11, r6, lr \n\t"
        "umaal r11, r12, r7, lr \n\t"
        /* Pass 2: spill only hi[3] (r12); load b[4..7] into r4-r7. */
        "str   r12, [sp, #28] \n\t"
        "ldr   r12, [sp, #36] \n\t"
        "add   r12, r12, #16 \n\t"
        "ldmia r12, {r4, r5, r6, r7} \n\t"
        "sub   r1, r1, #16 \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "mov   r12, #0 \n\t"
        "umaal r8, r12, r4, lr \n\t"
        "umaal r0, r12, r5, lr \n\t"
        "umaal r2, r12, r6, lr \n\t"
        "umaal r3, r12, r7, lr \n\t"
        "str   r8, [sp, #16] \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "mov   r8, #0 \n\t"
        "umaal r0, r8, r4, lr \n\t"
        "umaal r2, r8, r5, lr \n\t"
        "umaal r3, r8, r6, lr \n\t"
        "umaal r12, r8, r7, lr \n\t"
        "str   r0, [sp, #20] \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "mov   r0, #0 \n\t"
        "umaal r2, r0, r4, lr \n\t"
        "umaal r3, r0, r5, lr \n\t"
        "umaal r12, r0, r6, lr \n\t"
        "umaal r8, r0, r7, lr \n\t"
        "str   r2, [sp, #24] \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "mov   r2, #0 \n\t"
        "umaal r3, r2, r4, lr \n\t"
        "umaal r12, r2, r5, lr \n\t"
        "umaal r8, r2, r6, lr \n\t"
        "umaal r0, r2, r7, lr \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "umaal r12, r9, r4, lr \n\t"
        "umaal r8, r9, r5, lr \n\t"
        "umaal r0, r9, r6, lr \n\t"
        "umaal r2, r9, r7, lr \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "umaal r8, r10, r4, lr \n\t"
        "umaal r0, r10, r5, lr \n\t"
        "umaal r2, r10, r6, lr \n\t"
        "umaal r9, r10, r7, lr \n\t"
        "ldr   lr, [r1], #4 \n\t"
        "umaal r0, r11, r4, lr \n\t"
        "umaal r2, r11, r5, lr \n\t"
        "umaal r9, r11, r6, lr \n\t"
        "umaal r10, r11, r7, lr \n\t"
        "ldr   lr, [r1] \n\t"
        "ldr   r1, [sp, #28] \n\t"
        "umaal r2, r1, r4, lr \n\t"
        "umaal r9, r1, r5, lr \n\t"
        "umaal r10, r1, r6, lr \n\t"
        "umaal r11, r1, r7, lr \n\t"
        /* Single-pass bit-255 reduction: lo[7] already in r3, hi[7] in r1. */
        "mov   r6, #38 \n\t"
        "mov   r7, #0 \n\t"
        "umaal r3, r7, r1, r6 \n\t"
        "adds  r3, r3, r3 \n\t"
        "adc   r7, r7, r7 \n\t"
        "lsr   lr, r3, #1 \n\t"
        "mov   r5, #19 \n\t"
        "mul   r7, r7, r5 \n\t"
        "pop   {r1, r3, r4, r5} \n\t"
        "umaal r1, r7, r12, r6 \n\t"
        "umaal r3, r7, r8, r6 \n\t"
        "umaal r4, r7, r0, r6 \n\t"
        "umaal r5, r7, r2, r6 \n\t"
        "pop   {r0, r2, r8} \n\t"
        "umaal r0, r7, r9, r6 \n\t"
        "umaal r2, r7, r10, r6 \n\t"
        "umaal r8, r7, r11, r6 \n\t"
        "add   r9, lr, r7 \n\t"
        "pop   {r10, r11, r12} \n\t"
        "stmia r11!, {r1, r3, r4, r5} \n\t"
        "stm   r11, {r0, r2, r8, r9} \n\t"
        uECC_X25519_ARM_POP_RET
        RESUME_SYNTAX
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Stackless-hi UMAAL fe25519_sq: keeps hi[0..7] directly in registers with
   single-pass bit-255 + 38*hi folding (only 32 bytes scratch). */
__attribute__((naked, noinline))
static void fe25519_sq(uint32_t *r uECC_MAYBE_UNUSED, const uint32_t *a uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r4-r11, lr} \n\t"
        "sub   sp, sp, #32 \n\t"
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
        uECC_X25519_STR2(r12, lr, 0, 4)
        "mov   r7, #0 \n\t"
        "umaal r10, r7, r3, r4 \n\t"
        "umaal r11, r7, r3, r5 \n\t"
        "umaal r8, r7, r3, r6 \n\t"
        "umull r12, lr, r3, r3 \n\t"
        "umaal r12, r2, r9, r0 \n\t"
        "umaal lr, r2, r10, r0 \n\t"
        uECC_X25519_STR2(r12, lr, 8, 12)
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
        uECC_X25519_STR2(r6, lr, 16, 20)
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
        uECC_X25519_STR2(r6, lr, 24, 28)
        /* Produce hi[0..7] directly in {r1, r9, r8, r12, r10, r11, r6, lr}. */
        "ldr   r6, [r1, #-4] \n\t"
        "mov   r7, #0 \n\t"
        "umaal r8, r7, r6, r3 \n\t"
        "umaal r11, r7, r6, r4 \n\t"
        "umaal r10, r7, r6, r5 \n\t"
        "umull r1, r9, r6, r6 \n\t"
        "umaal r1, r2, r12, r0 \n\t"
        "umaal r9, r2, r8, r0 \n\t"
        "mov   r6, #0 \n\t"
        "umaal r10, r6, r3, r4 \n\t"
        "umaal r7, r6, r3, r5 \n\t"
        "umull r8, r12, r3, r3 \n\t"
        "umaal r8, r2, r11, r0 \n\t"
        "umaal r12, r2, r10, r0 \n\t"
        "mov   r3, #0 \n\t"
        "umaal r6, r3, r4, r5 \n\t"
        "umull r10, r11, r4, r4 \n\t"
        "umaal r10, r2, r7, r0 \n\t"
        "umaal r11, r2, r6, r0 \n\t"
        "umull r6, lr, r5, r5 \n\t"
        "umaal r6, r2, r3, r0 \n\t"
        "add   lr, lr, r2 \n\t"
        /* Single-pass bit-255 reduction into ascending {r0, r2, r3, r7, r8, r9, r12, lr}. */
        "mov   r4, #38 \n\t"
        "mov   r5, #0 \n\t"
        "ldr   r7, [sp, #28] \n\t"
        "umaal r7, r5, lr, r4 \n\t"
        "adds  r7, r7, r7 \n\t"
        "adc   r5, r5, r5 \n\t"
        "lsr   lr, r7, #1 \n\t"
        "mov   r7, #19 \n\t"
        "mul   r5, r5, r7 \n\t"
        "pop   {r0, r2, r3, r7} \n\t"
        "umaal r0, r5, r1, r4 \n\t"
        "umaal r2, r5, r9, r4 \n\t"
        "umaal r3, r5, r8, r4 \n\t"
        "umaal r7, r5, r12, r4 \n\t"
        "pop   {r8, r9, r12} \n\t"
        "umaal r8, r5, r10, r4 \n\t"
        "umaal r9, r5, r11, r4 \n\t"
        "umaal r12, r5, r6, r4 \n\t"
        "add   lr, lr, r5 \n\t"
        "pop   {r4, r5} \n\t"
        "stm   r5, {r0, r2, r3, r7, r8, r9, r12, lr} \n\t"
        uECC_X25519_ARM_POP_RET
        RESUME_SYNTAX
    );
}
#if uECC_ARM_USE_UMAAL && (uECC_OPTIMIZATION_LEVEL >= 2) && (!uECC_X25519_USE_SAFEGCD || uECC_SUPPORTS_ed25519)
/* Dedicated looped UMAAL fe25519_sq_n(out, in, count): eliminates (count-1) call/push/pop frames. */
__attribute__((naked, noinline))
static void fe25519_sq_n(uint32_t *out uECC_MAYBE_UNUSED, const uint32_t *in uECC_MAYBE_UNUSED, unsigned count uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r2, r4-r11, lr} \n\t"
        "sub   sp, sp, #32 \n\t"
        "1: \n\t"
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
        uECC_X25519_STR2(r12, lr, 0, 4)
        "mov   r7, #0 \n\t"
        "umaal r10, r7, r3, r4 \n\t"
        "umaal r11, r7, r3, r5 \n\t"
        "umaal r8, r7, r3, r6 \n\t"
        "umull r12, lr, r3, r3 \n\t"
        "umaal r12, r2, r9, r0 \n\t"
        "umaal lr, r2, r10, r0 \n\t"
        uECC_X25519_STR2(r12, lr, 8, 12)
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
        uECC_X25519_STR2(r6, lr, 16, 20)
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
        uECC_X25519_STR2(r6, lr, 24, 28)
        "ldr   r6, [r1, #-4] \n\t"
        "mov   r7, #0 \n\t"
        "umaal r8, r7, r6, r3 \n\t"
        "umaal r11, r7, r6, r4 \n\t"
        "umaal r10, r7, r6, r5 \n\t"
        "umull r1, r9, r6, r6 \n\t"
        "umaal r1, r2, r12, r0 \n\t"
        "umaal r9, r2, r8, r0 \n\t"
        "mov   r6, #0 \n\t"
        "umaal r10, r6, r3, r4 \n\t"
        "umaal r7, r6, r3, r5 \n\t"
        "umull r8, r12, r3, r3 \n\t"
        "umaal r8, r2, r11, r0 \n\t"
        "umaal r12, r2, r10, r0 \n\t"
        "mov   r3, #0 \n\t"
        "umaal r6, r3, r4, r5 \n\t"
        "umull r10, r11, r4, r4 \n\t"
        "umaal r10, r2, r7, r0 \n\t"
        "umaal r11, r2, r6, r0 \n\t"
        "umull r6, lr, r5, r5 \n\t"
        "umaal r6, r2, r3, r0 \n\t"
        "add   lr, lr, r2 \n\t"
        "mov   r4, #38 \n\t"
        "mov   r5, #0 \n\t"
        "ldr   r7, [sp, #28] \n\t"
        "umaal r7, r5, lr, r4 \n\t"
        "adds  r7, r7, r7 \n\t"
        "adc   r5, r5, r5 \n\t"
        "lsr   lr, r7, #1 \n\t"
        "mov   r7, #19 \n\t"
        "mul   r5, r5, r7 \n\t"
        "ldm   sp, {r0, r2, r3, r7} \n\t"
        "umaal r0, r5, r1, r4 \n\t"
        "umaal r2, r5, r9, r4 \n\t"
        "umaal r3, r5, r8, r4 \n\t"
        "umaal r7, r5, r12, r4 \n\t"
        "add   r1, sp, #16 \n\t"
        "ldm   r1, {r8, r9, r12} \n\t"
        "umaal r8, r5, r10, r4 \n\t"
        "umaal r9, r5, r11, r4 \n\t"
        "umaal r12, r5, r6, r4 \n\t"
        "add   lr, lr, r5 \n\t"
        "ldr   r1, [sp, #32] \n\t"
        "stm   r1, {r0, r2, r3, r7, r8, r9, r12, lr} \n\t"
        "ldr   r4, [sp, #36] \n\t"
        "subs  r4, r4, #1 \n\t"
        "str   r4, [sp, #36] \n\t"
        "bne   1b \n\t"
        "add   sp, sp, #40 \n\t"
        uECC_X25519_ARM_POP_RET
        RESUME_SYNTAX
    );
}
#define asm_fe25519_sq_n 1
#endif /* uECC_ARM_USE_UMAAL && (uECC_OPTIMIZATION_LEVEL >= 2) && (!uECC_X25519_USE_SAFEGCD || uECC_SUPPORTS_ed25519) */
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#else /* !uECC_ARM_USE_UMAAL (Cortex-M3 / ARMv4T..ARMv5TE) */

/* Self-contained non-UMAAL schoolbook macros (ARMv4T-legal operands). */
#define uECC_X25519_M3_P1_ROW0 \
    "ldr   r6, [r1], #4 \n\t" \
    "umull r7, r8, r6, r2 \n\t" \
    "str   r7, [r0], #4 \n\t" \
    "umull r9, r10, r6, r4 \n\t" \
    "umull r11, r12, r6, r3 \n\t" \
    "adds  r8, r8, r11 \n\t" \
    "adcs  r9, r9, r12 \n\t" \
    "umull r11, r12, r5, r6 \n\t" \
    "adcs  r10, r10, r11 \n\t" \
    "adc   r7, r12, #0 \n\t"

#define uECC_X25519_M3_P1_ROW(acc0, acc1, acc2, acc3) \
    "ldr   r6, [r1], #4 \n\t" \
    "umull r11, r12, r6, r2 \n\t" \
    "adds  " #acc0 ", " #acc0 ", r11 \n\t" \
    "str   " #acc0 ", [r0], #4 \n\t" \
    "adcs  " #acc1 ", " #acc1 ", r12 \n\t" \
    "umull r11, r12, r6, r4 \n\t" \
    "adcs  " #acc2 ", " #acc2 ", r11 \n\t" \
    "adcs  " #acc3 ", " #acc3 ", r12 \n\t" \
    "umull r11, " #acc0 ", r6, r5 \n\t" \
    "adc   " #acc0 ", " #acc0 ", #0 \n\t" \
    "umull r12, r6, r3, r6 \n\t" \
    "adds  " #acc1 ", " #acc1 ", r12 \n\t" \
    "adcs  " #acc2 ", " #acc2 ", r6 \n\t" \
    "adcs  " #acc3 ", " #acc3 ", r11 \n\t" \
    "adc   " #acc0 ", " #acc0 ", #0 \n\t"

#define uECC_X25519_M3_P2_ROW(acc0, acc1, acc2, acc3) \
    "ldr   r14, [r1], #4 \n\t" \
    "umull r11, r12, r14, r2 \n\t" \
    "adds  " #acc0 ", " #acc0 ", r11 \n\t" \
    "adcs  " #acc1 ", " #acc1 ", r12 \n\t" \
    "umull r11, r12, r14, r4 \n\t" \
    "adcs  " #acc2 ", " #acc2 ", r11 \n\t" \
    "adcs  " #acc3 ", " #acc3 ", r12 \n\t" \
    "ldr   r6, [r0] \n\t" \
    "umull r11, r12, r14, r5 \n\t" \
    "adc   r12, r12, #0 \n\t" \
    "adds  " #acc0 ", " #acc0 ", r6 \n\t" \
    "str   " #acc0 ", [r0], #4 \n\t" \
    "umull r6, " #acc0 ", r3, r14 \n\t" \
    "adcs  " #acc1 ", " #acc1 ", r6 \n\t" \
    "adcs  " #acc2 ", " #acc2 ", " #acc0 " \n\t" \
    "adcs  " #acc3 ", " #acc3 ", r11 \n\t" \
    "adc   " #acc0 ", r12, #0 \n\t"

/* Fused non-UMAAL fe25519_mul: 4+4 schoolbook keeping hi[4..7] in registers
   (only 48 bytes scratch) + inline single-pass bit-255 umlal reduction. */
__attribute__((naked, noinline))
static void fe25519_mul(uint32_t *r uECC_MAYBE_UNUSED, const uint32_t *a uECC_MAYBE_UNUSED, const uint32_t *b uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r4-r11, lr} \n\t"
        "sub   sp, sp, #48 \n\t"
        "mov   r0, sp \n\t"
        /* Pass 1: a[0..7] * b[0..3] -> [sp+0..47]. */
        "add   r14, r2, #16 \n\t"
        "ldmia r2, {r2, r3, r4, r5} \n\t"
        uECC_X25519_M3_P1_ROW0
        uECC_X25519_M3_P1_ROW(r8, r9, r10, r7)
        uECC_X25519_M3_P1_ROW(r9, r10, r7, r8)
        uECC_X25519_M3_P1_ROW(r10, r7, r8, r9)
        uECC_X25519_M3_P1_ROW(r7, r8, r9, r10)
        uECC_X25519_M3_P1_ROW(r8, r9, r10, r7)
        uECC_X25519_M3_P1_ROW(r9, r10, r7, r8)
        uECC_X25519_M3_P1_ROW(r10, r7, r8, r9)
        "stmia r0, {r7, r8, r9, r10} \n\t"
        /* Pass 2: a[0..7] * b[4..7] into [sp+16..47]; hi[4..7] stay in {r7..r10}. */
        "sub   r0, r0, #16 \n\t"
        "sub   r1, r1, #32 \n\t"
        "ldmia r14, {r2, r3, r4, r5} \n\t"
        "ldr   r14, [r1], #4 \n\t"
        "ldr   r6, [r0] \n\t"
        "umull r7, r8, r14, r2 \n\t"
        "umull r9, r10, r14, r4 \n\t"
        "adds  r7, r7, r6 \n\t"
        "str   r7, [r0], #4 \n\t"
        "umull r11, r12, r14, r3 \n\t"
        "adcs  r8, r8, r11 \n\t"
        "adcs  r9, r9, r12 \n\t"
        "umull r11, r12, r14, r5 \n\t"
        "adcs  r10, r10, r11 \n\t"
        "adc   r7, r12, #0 \n\t"
        uECC_X25519_M3_P2_ROW(r8, r9, r10, r7)
        uECC_X25519_M3_P2_ROW(r9, r10, r7, r8)
        uECC_X25519_M3_P2_ROW(r10, r7, r8, r9)
        uECC_X25519_M3_P2_ROW(r7, r8, r9, r10)
        uECC_X25519_M3_P2_ROW(r8, r9, r10, r7)
        uECC_X25519_M3_P2_ROW(r9, r10, r7, r8)
        uECC_X25519_M3_P2_ROW(r10, r7, r8, r9)
        /* Direct single-pass bit-255 umlal reduction:
           r0 = sp+48, [sp+0..28] = lo[0..7], [sp+32..44] = hi[0..3], {r7..r10} = hi[4..7]. */
        "mov   r5, #38 \n\t"
        "ldr   r3, [sp, #28] \n\t"
        "mov   r4, #0 \n\t"
        "umlal r3, r4, r10, r5 \n\t"
        "adds  r3, r3, r3 \n\t"
        "adc   r4, r4, r4 \n\t"
        "lsr   lr, r3, #1 \n\t"
        "mov   r3, #19 \n\t"
        "mul   r4, r3, r4 \n\t"
        "ldmdb r0, {r6, r10, r11, r12} \n\t"
        "pop   {r0, r1, r2, r3} \n\t"
        "adds  r0, r0, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r0, r4, r6, r5 \n\t"
        "adcs  r1, r1, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r1, r4, r10, r5 \n\t"
        "adcs  r2, r2, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r2, r4, r11, r5 \n\t"
        "adcs  r3, r3, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r3, r4, r12, r5 \n\t"
        "pop   {r6, r10, r11} \n\t"
        "adcs  r6, r6, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r6, r4, r7, r5 \n\t"
        "adcs  r10, r10, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r10, r4, r8, r5 \n\t"
        "adcs  r11, r11, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r11, r4, r9, r5 \n\t"
        "adc   r12, lr, r4 \n\t"
        "ldr   r7, [sp, #20] \n\t"
        "stm   r7, {r0, r1, r2, r3, r6, r10, r11, r12} \n\t"
        "add   sp, sp, #24 \n\t"
        uECC_X25519_ARM_POP_RET
        RESUME_SYNTAX
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Fused non-UMAAL fe25519_sq: 8-word schoolbook squaring keeping hi[0..7] in
   {r6..r12, lr} (60 bytes scratch, zero store/reload of hi[0..7]) + inline
   single-pass bit-255 umlal reduction. 100% ARMv4T-legal operands. */
__attribute__((naked, noinline))
static void fe25519_sq(uint32_t *r uECC_MAYBE_UNUSED, const uint32_t *a uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r4-r11, lr} \n\t"
        "sub   sp, sp, #60 \n\t"
        "mov   r0, sp \n\t"
        /* Step 1: off-diagonal products among a[0..3]. */
        "ldmia r1!, {r2, r3, r4, r5} \n\t"
        "umull r6, r7, r2, r3 \n\t"
        "umull r8, r9, r2, r5 \n\t"
        "umull r10, r11, r4, r5 \n\t"
        "umull r12, r14, r2, r4 \n\t"
        "adds  r7, r7, r12 \n\t"
        "adcs  r8, r8, r14 \n\t"
        "umull r12, r14, r3, r5 \n\t"
        "adcs  r9, r9, r12 \n\t"
        "adcs  r10, r10, r14 \n\t"
        "adc   r11, r11, #0 \n\t"
        "umull r12, r14, r3, r4 \n\t"
        "adds  r8, r8, r12 \n\t"
        "add   r0, r0, #4 \n\t"
        "stmia r0!, {r6, r7, r8} \n\t"
        "mov   r7, #0 \n\t"
        "adcs  r8, r9, r14 \n\t"
        "adcs  r9, r10, #0 \n\t"
        "adcs  r10, r11, #0 \n\t"
        "adc   r7, r7, #0 \n\t"
        /* Rows a[4..7] * a[0..3]. */
        uECC_X25519_M3_P1_ROW(r8, r9, r10, r7)
        uECC_X25519_M3_P1_ROW(r9, r10, r7, r8)
        uECC_X25519_M3_P1_ROW(r10, r7, r8, r9)
        uECC_X25519_M3_P1_ROW(r7, r8, r9, r10)
        /* Store col 8; add off-diagonal products among a[4..7], store cols 9..14. */
        "str   r8, [r0], #4 \n\t"
        "ldmdb r1, {r2, r3, r4, r5} \n\t"
        "umull r6, r8, r2, r3 \n\t"
        "adds  r6, r6, r9 \n\t"
        "adcs  r8, r8, r10 \n\t"
        "umull r9, r10, r2, r5 \n\t"
        "adcs  r9, r9, r7 \n\t"
        "umull r11, r12, r4, r5 \n\t"
        "adcs  r10, r10, #0 \n\t"
        "adcs  r11, r11, #0 \n\t"
        "adc   r12, r12, #0 \n\t"
        "umull r7, r14, r2, r4 \n\t"
        "adds  r8, r8, r7 \n\t"
        "adcs  r9, r9, r14 \n\t"
        "umull r7, r14, r3, r5 \n\t"
        "adcs  r10, r10, r7 \n\t"
        "adcs  r11, r11, r14 \n\t"
        "adc   r12, r12, #0 \n\t"
        "umull r7, r14, r3, r4 \n\t"
        "adds  r9, r9, r7 \n\t"
        "adcs  r10, r10, r14 \n\t"
        "adcs  r11, r11, #0 \n\t"
        "adc   r12, r12, #0 \n\t"
        "stmia r0, {r6, r8, r9, r10, r11, r12} \n\t"
        /* Lower half lo[0..7] -> [sp+0..28]; carry into col 8 in r2 (0..2). */
        "sub   r0, r0, #36 \n\t"
        "sub   r1, r1, #32 \n\t"
        "ldmia r1!, {r2, r3, r4, r5} \n\t"
        "umull r6, r14, r2, r2 \n\t"
        "str   r6, [r0], #4 \n\t"
        "ldmia r0, {r6, r7, r8, r9, r10, r11, r12} \n\t"
        "adds  r6, r6, r6 \n\t"
        "adcs  r7, r7, r7 \n\t"
        "adcs  r8, r8, r8 \n\t"
        "adcs  r9, r9, r9 \n\t"
        "adcs  r10, r10, r10 \n\t"
        "adcs  r11, r11, r11 \n\t"
        "adcs  r12, r12, r12 \n\t"
        "mov   r2, #0 \n\t"
        "adc   r2, r2, #0 \n\t"
        "adds  r6, r6, r14 \n\t"
        "str   r6, [r0], #4 \n\t"
        "umull r6, r14, r3, r3 \n\t"
        "adcs  r7, r7, r6 \n\t"
        "adcs  r8, r8, r14 \n\t"
        "umull r3, r14, r4, r4 \n\t"
        "adcs  r9, r9, r3 \n\t"
        "adcs  r10, r10, r14 \n\t"
        "umull r4, r14, r5, r5 \n\t"
        "adcs  r11, r11, r4 \n\t"
        "adcs  r12, r12, r14 \n\t"
        "adc   r2, r2, #0 \n\t"
        "stmia r0!, {r7, r8, r9, r10, r11, r12} \n\t"
        /* Upper half hi[0..7] directly in {r6, r7, r8, r9, r10, r11, r12, lr}. */
        "ldmia r1, {r1, r3, r4, r5} \n\t"
        "umull r6, r14, r1, r1 \n\t"
        "add   r1, r6, r2 \n\t"
        "ldmia r0, {r6, r7, r8, r9, r10, r11, r12} \n\t"
        "adds  r6, r6, r6 \n\t"
        "adcs  r7, r7, r7 \n\t"
        "adcs  r8, r8, r8 \n\t"
        "adcs  r9, r9, r9 \n\t"
        "adcs  r10, r10, r10 \n\t"
        "adcs  r11, r11, r11 \n\t"
        "adcs  r12, r12, r12 \n\t"
        "mov   r2, #0 \n\t"
        "adc   r2, r2, #0 \n\t"
        "adds  r6, r6, r1 \n\t"
        "adcs  r7, r7, r14 \n\t"
        "umull r1, r14, r3, r3 \n\t"
        "adcs  r8, r8, r1 \n\t"
        "adcs  r9, r9, r14 \n\t"
        "umull r1, r14, r4, r4 \n\t"
        "adcs  r10, r10, r1 \n\t"
        "adcs  r11, r11, r14 \n\t"
        "umull r1, r14, r5, r5 \n\t"
        "adcs  r12, r12, r1 \n\t"
        "adc   r14, r14, r2 \n\t"
        /* Direct single-pass bit-255 umlal reduction from {r6..r12, lr}. */
        "mov   r5, #38 \n\t"
        "ldr   r3, [sp, #28] \n\t"
        "mov   r4, #0 \n\t"
        "umlal r3, r4, lr, r5 \n\t"
        "adds  r3, r3, r3 \n\t"
        "adc   r4, r4, r4 \n\t"
        "lsr   lr, r3, #1 \n\t"
        "mov   r3, #19 \n\t"
        "mul   r4, r3, r4 \n\t"
        "pop   {r0, r1, r2, r3} \n\t"
        "adds  r0, r0, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r0, r4, r6, r5 \n\t"
        "adcs  r1, r1, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r1, r4, r7, r5 \n\t"
        "adcs  r2, r2, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r2, r4, r8, r5 \n\t"
        "adcs  r3, r3, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r3, r4, r9, r5 \n\t"
        "pop   {r6, r7, r8} \n\t"
        "adcs  r6, r6, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r6, r4, r10, r5 \n\t"
        "adcs  r7, r7, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r7, r4, r11, r5 \n\t"
        "adcs  r8, r8, r4 \n\t"
        "mov   r4, #0 \n\t"
        "umlal r8, r4, r12, r5 \n\t"
        "adc   r9, lr, r4 \n\t"
        "ldr   r10, [sp, #32] \n\t"
        "stm   r10, {r0, r1, r2, r3, r6, r7, r8, r9} \n\t"
        "add   sp, sp, #36 \n\t"
        uECC_X25519_ARM_POP_RET
        RESUME_SYNTAX
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#undef uECC_X25519_M3_P1_ROW0
#undef uECC_X25519_M3_P1_ROW
#undef uECC_X25519_M3_P2_ROW

#endif /* uECC_ARM_USE_UMAAL */
#endif /* uECC_X25519_FUSED_MUL */

/* ---- Constant-time Niels comb table selection (mul/mla on ARM32/Thumb-2) ---- */
#if uECC_X25519_COMB && uECC_X25519_ASM_HELPERS && !uECC_USE_ARM_NEON

#define uECC_X25519_SC_STRIDE "#96"

#define uECC_X25519_SC_LD(off) \
    "ldr   %[mk], [%[ms], #" #off "] \n\t" \
    "ldm   %[p], {r4, r5, r6, r8} \n\t" \
    "add   %[p], %[p], " uECC_X25519_SC_STRIDE " \n\t"

#define uECC_X25519_SC_FIRST \
    uECC_X25519_SC_LD(0) \
    "mul   %[a0], r4, %[mk] \n\t" \
    "mul   %[a1], r5, %[mk] \n\t" \
    "mul   %[a2], r6, %[mk] \n\t" \
    "mul   %[a3], r8, %[mk] \n\t"
#define uECC_X25519_SC_NEXT(off) \
    uECC_X25519_SC_LD(off) \
    "mla   %[a0], r4, %[mk], %[a0] \n\t" \
    "mla   %[a1], r5, %[mk], %[a1] \n\t" \
    "mla   %[a2], r6, %[mk], %[a2] \n\t" \
    "mla   %[a3], r8, %[mk], %[a3] \n\t"

#if (uECC_X25519_COMB_PTS == 16)
#define uECC_X25519_SC_ALL \
    uECC_X25519_SC_FIRST uECC_X25519_SC_NEXT(4) uECC_X25519_SC_NEXT(8) uECC_X25519_SC_NEXT(12) \
    uECC_X25519_SC_NEXT(16) uECC_X25519_SC_NEXT(20) uECC_X25519_SC_NEXT(24) uECC_X25519_SC_NEXT(28) \
    uECC_X25519_SC_NEXT(32) uECC_X25519_SC_NEXT(36) uECC_X25519_SC_NEXT(40) uECC_X25519_SC_NEXT(44) \
    uECC_X25519_SC_NEXT(48) uECC_X25519_SC_NEXT(52) uECC_X25519_SC_NEXT(56) uECC_X25519_SC_NEXT(60)
#else
#define uECC_X25519_SC_ALL \
    uECC_X25519_SC_FIRST uECC_X25519_SC_NEXT(4) uECC_X25519_SC_NEXT(8) uECC_X25519_SC_NEXT(12) \
    uECC_X25519_SC_NEXT(16) uECC_X25519_SC_NEXT(20) uECC_X25519_SC_NEXT(24) uECC_X25519_SC_NEXT(28)
#endif

uECC_NOINLINE static void fe25519_comb_select(uint32_t *niels_out,
                                              uint32_t *tmp,
                                              const uint32_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    uint32_t masks[uECC_X25519_COMB_PTS];
    unsigned j;
    uint8_t m;
    (void)tmp;

    for (m = 0; m < (uint8_t)uECC_X25519_COMB_PTS; ++m) {
        uint32_t d = (uint32_t)(m ^ idx);
        uint32_t mk = (uint32_t)(d - 1u) >> 31;
        uECC_BARRIER_G(mk);
        masks[m] = mk;
    }

    for (j = 0; j < (unsigned)(8u * 3); j += 4u) {
        const uint32_t *p = tbl + j;
        uint32_t a0, a1, a2, a3, mk;
        __asm__ volatile (
            ".syntax unified \n\t"
            uECC_X25519_SC_ALL
            RESUME_SYNTAX
            : [a0] "=&r" (a0), [a1] "=&r" (a1), [a2] "=&r" (a2), [a3] "=&r" (a3),
              [mk] "=&r" (mk), [p] "+&r" (p)
            : [ms] "r" (masks)
            : "r4", "r5", "r6", "r8", "memory"
        );
        niels_out[j] = a0;
        niels_out[j + 1u] = a1;
        niels_out[j + 2u] = a2;
        niels_out[j + 3u] = a3;
    }

    /* Constant-time negate Niels point when neg == 1:
       swap yp (niels_out[0..7]) <-> ym (niels_out[8..15]), and replace
       d2xy (niels_out[16..23]) with (2^256 - 38) - d2xy. */
    {
        register uint32_t *r0 __asm__("r0") = niels_out;
        register uint32_t *r1 __asm__("r1") = niels_out + 8;
        register uint32_t r2 __asm__("r2") = (uint32_t)neg;
        __asm__ volatile (
            ".syntax unified \n\t"
            "rsbs  r2, r2, #0 \n\t"
            /* Swap yp[0..3] <-> ym[0..3]. */
            "ldm   r0, {r3-r6} \n\t"
            "ldm   r1, {r7-r10} \n\t"
            "eor   r11, r3, r7 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r3, r3, r11 \n\t"
            "eor   r7, r7, r11 \n\t"
            "eor   r11, r4, r8 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r4, r4, r11 \n\t"
            "eor   r8, r8, r11 \n\t"
            "eor   r11, r5, r9 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r5, r5, r11 \n\t"
            "eor   r9, r9, r11 \n\t"
            "eor   r11, r6, r10 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r6, r6, r11 \n\t"
            "eor   r10, r10, r11 \n\t"
            "stm   r0!, {r3-r6} \n\t"
            "stm   r1!, {r7-r10} \n\t"
            /* Swap yp[4..7] <-> ym[4..7]; r1 advances to d2xy = niels_out + 16. */
            "ldm   r0, {r3-r6} \n\t"
            "ldm   r1, {r7-r10} \n\t"
            "eor   r11, r3, r7 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r3, r3, r11 \n\t"
            "eor   r7, r7, r11 \n\t"
            "eor   r11, r4, r8 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r4, r4, r11 \n\t"
            "eor   r8, r8, r11 \n\t"
            "eor   r11, r5, r9 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r5, r5, r11 \n\t"
            "eor   r9, r9, r11 \n\t"
            "eor   r11, r6, r10 \n\t"
            "and   r11, r11, r2 \n\t"
            "eor   r6, r6, r11 \n\t"
            "eor   r10, r10, r11 \n\t"
            "stm   r0, {r3-r6} \n\t"
            "stm   r1!, {r7-r10} \n\t"
            /* Negate d2xy[0..7] mod (2^256 - 38) when r2 == -1 (table entries < p < 2^256 - 38). */
            "ldm   r1, {r3-r6} \n\t"
            "mvn   r11, #37 \n\t"
            "subs  r7, r11, r3 \n\t"
            "mvn   r11, #0 \n\t"
            "sbcs  r8, r11, r4 \n\t"
            "sbcs  r9, r11, r5 \n\t"
            "sbcs  r10, r11, r6 \n\t"
            "eor   r7, r7, r3 \n\t"
            "and   r7, r7, r2 \n\t"
            "eor   r3, r3, r7 \n\t"
            "eor   r8, r8, r4 \n\t"
            "and   r8, r8, r2 \n\t"
            "eor   r4, r4, r8 \n\t"
            "eor   r9, r9, r5 \n\t"
            "and   r9, r9, r2 \n\t"
            "eor   r5, r5, r9 \n\t"
            "eor   r10, r10, r6 \n\t"
            "and   r10, r10, r2 \n\t"
            "eor   r6, r6, r10 \n\t"
            "stm   r1!, {r3-r6} \n\t"
            "ldm   r1, {r3-r6} \n\t"
            "sbcs  r7, r11, r3 \n\t"
            "sbcs  r8, r11, r4 \n\t"
            "sbcs  r9, r11, r5 \n\t"
            "sbc   r10, r11, r6 \n\t"
            "eor   r7, r7, r3 \n\t"
            "and   r7, r7, r2 \n\t"
            "eor   r3, r3, r7 \n\t"
            "eor   r8, r8, r4 \n\t"
            "and   r8, r8, r2 \n\t"
            "eor   r4, r4, r8 \n\t"
            "eor   r9, r9, r5 \n\t"
            "and   r9, r9, r2 \n\t"
            "eor   r5, r5, r9 \n\t"
            "eor   r10, r10, r6 \n\t"
            "and   r10, r10, r2 \n\t"
            "eor   r6, r6, r10 \n\t"
            "stm   r1, {r3-r6} \n\t"
            RESUME_SYNTAX
            : "+r" (r0), "+r" (r1), "+r" (r2)
            :
            : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "cc", "memory"
        );
    }
}
#define asm_fe25519_comb_select 1

#undef uECC_X25519_SC_LD
#undef uECC_X25519_SC_STRIDE
#undef uECC_X25519_SC_FIRST
#undef uECC_X25519_SC_NEXT
#undef uECC_X25519_SC_ALL
#endif /* uECC_X25519_COMB && uECC_X25519_ASM_HELPERS */

#undef uECC_X25519_STR2
#undef uECC_X25519_ARM_POP_RET

/* ============================================================================
 * ARM Thumb-1 (ARMv6-M / Cortex-M0 / Cortex-M0+)
 * ============================================================================ */
#elif uECC_IS_ARM_THUMB

/* Shared building blocks for Thumb-1 add and sub (r0 = dst, r1 = a, r2 = b). */
#define uECC_T1_FE25519_ADD_BODY \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "adds  r3, r5 \n\t" \
    "adcs  r4, r6 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "adcs  r3, r5 \n\t" \
    "adcs  r4, r6 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "adcs  r3, r5 \n\t" \
    "adcs  r4, r6 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "adcs  r3, r5 \n\t" \
    "adcs  r4, r6 \n\t" \
    "mov   r8, r3 \n\t" \
    "mov   r9, r4 \n\t" \
    "movs  r5, #0 \n\t" \
    "adcs  r5, r5 \n\t" \
    "movs  r6, #38 \n\t" \
    "muls  r5, r6, r5 \n\t" \
    "subs  r0, #24 \n\t" \
    "movs  r1, r0 \n\t" \
    "movs  r7, #0 \n\t" \
    "ldmia r0!, {r2, r3, r4} \n\t" \
    "adds  r2, r2, r5 \n\t" \
    "adcs  r3, r7 \n\t" \
    "adcs  r4, r7 \n\t" \
    "stmia r1!, {r2, r3, r4} \n\t" \
    "ldmia r0!, {r2, r3, r4} \n\t" \
    "adcs  r2, r7 \n\t" \
    "adcs  r3, r7 \n\t" \
    "adcs  r4, r7 \n\t" \
    "stmia r1!, {r2, r3, r4} \n\t" \
    "mov   r2, r8 \n\t" \
    "mov   r3, r9 \n\t" \
    "adcs  r2, r7 \n\t" \
    "adcs  r3, r7 \n\t" \
    "stmia r1!, {r2, r3} \n\t" \
    "movs  r5, #0 \n\t" \
    "adcs  r5, r5 \n\t" \
    "muls  r5, r6, r5 \n\t" \
    "subs  r1, #32 \n\t" \
    "ldr   r2, [r1, #0] \n\t" \
    "adds  r2, r2, r5 \n\t" \
    "str   r2, [r1, #0] \n\t"

#define uECC_T1_FE25519_SUB_BODY \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "subs  r3, r5 \n\t" \
    "sbcs  r4, r6 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "sbcs  r3, r5 \n\t" \
    "sbcs  r4, r6 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "sbcs  r3, r5 \n\t" \
    "sbcs  r4, r6 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r3, r4} \n\t" \
    "ldmia r2!, {r5, r6} \n\t" \
    "sbcs  r3, r5 \n\t" \
    "sbcs  r4, r6 \n\t" \
    "mov   r8, r3 \n\t" \
    "mov   r9, r4 \n\t" \
    "sbcs  r5, r5 \n\t" \
    "movs  r6, #38 \n\t" \
    "ands  r5, r6 \n\t" \
    "subs  r0, #24 \n\t" \
    "movs  r1, r0 \n\t" \
    "movs  r7, #0 \n\t" \
    "ldmia r0!, {r2, r3, r4} \n\t" \
    "subs  r2, r2, r5 \n\t" \
    "sbcs  r3, r7 \n\t" \
    "sbcs  r4, r7 \n\t" \
    "stmia r1!, {r2, r3, r4} \n\t" \
    "ldmia r0!, {r2, r3, r4} \n\t" \
    "sbcs  r2, r7 \n\t" \
    "sbcs  r3, r7 \n\t" \
    "sbcs  r4, r7 \n\t" \
    "stmia r1!, {r2, r3, r4} \n\t" \
    "mov   r2, r8 \n\t" \
    "mov   r3, r9 \n\t" \
    "sbcs  r2, r7 \n\t" \
    "sbcs  r3, r7 \n\t" \
    "stmia r1!, {r2, r3} \n\t" \
    "sbcs  r5, r5 \n\t" \
    "ands  r5, r6 \n\t" \
    "subs  r1, #32 \n\t" \
    "ldr   r2, [r1, #0] \n\t" \
    "subs  r2, r2, r5 \n\t" \
    "str   r2, [r1, #0] \n\t"

#if uECC_X25519_ASM_HELPERS

uECC_NOINLINE static void fe25519_add(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    register const uint32_t *r2 __asm__("r2") = b;
    __asm__ volatile (
        ".syntax unified \n\t"
        uECC_T1_FE25519_ADD_BODY
        RESUME_SYNTAX
        : "+l" (r0), "+l" (r1), "+l" (r2)
        :
        : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "cc", "memory"
    );
}
#define asm_fe25519_add 1

uECC_NOINLINE static void fe25519_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    register const uint32_t *r2 __asm__("r2") = b;
    __asm__ volatile (
        ".syntax unified \n\t"
        uECC_T1_FE25519_SUB_BODY
        RESUME_SYNTAX
        : "+l" (r0), "+l" (r1), "+l" (r2)
        :
        : "r3", "r4", "r5", "r6", "r7", "r8", "r9", "cc", "memory"
    );
}
#define asm_fe25519_sub 1

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || uECC_X25519_COMB || uECC_SUPPORTS_ed25519
#define uECC_T1_CSWAP_PAIR \
    "ldmia r0!, {r3, r4} \n\t" \
    "ldmia r1!, {r5, r6} \n\t" \
    "movs  r7, r3 \n\t" \
    "eors  r7, r5 \n\t" \
    "ands  r7, r2 \n\t" \
    "eors  r3, r7 \n\t" \
    "eors  r5, r7 \n\t" \
    "movs  r7, r4 \n\t" \
    "eors  r7, r6 \n\t" \
    "ands  r7, r2 \n\t" \
    "eors  r4, r7 \n\t" \
    "eors  r6, r7 \n\t" \
    "subs  r0, #8 \n\t" \
    "stmia r0!, {r3, r4} \n\t" \
    "subs  r1, #8 \n\t" \
    "stmia r1!, {r5, r6} \n\t"

uECC_NOINLINE static void fe25519_cswap(uint32_t *a, uint32_t *b, uint32_t swap) {
    register uint32_t *r0 __asm__("r0") = a;
    register uint32_t *r1 __asm__("r1") = b;
    register uint32_t r2 __asm__("r2") = swap;
    __asm__ volatile (
        ".syntax unified \n\t"
        "rsbs  r2, r2, #0 \n\t"
        uECC_T1_CSWAP_PAIR
        uECC_T1_CSWAP_PAIR
        uECC_T1_CSWAP_PAIR
        uECC_T1_CSWAP_PAIR
        RESUME_SYNTAX
        : "+l" (r0), "+l" (r1), "+l" (r2)
        :
        : "r3", "r4", "r5", "r6", "r7", "cc", "memory"
    );
}
#define asm_fe25519_cswap 1
#undef uECC_T1_CSWAP_PAIR
#endif /* (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || uECC_X25519_COMB || uECC_SUPPORTS_ed25519 */

/* Thumb-1 fe25519_mul121665: 121665 = 0x1DB41 = 2^16 + 0xDB41, zero __aeabi_lmul. */
#define uECC_T1_M121_WORD \
    "ldmia r1!, {r5} \n\t" \
    "uxth  r6, r5 \n\t" \
    "lsrs  r5, r5, #16 \n\t" \
    "movs  r7, r5 \n\t" \
    "muls  r5, r3, r5 \n\t" \
    "adds  r5, r5, r6 \n\t" \
    "muls  r6, r3, r6 \n\t" \
    "adds  r6, r6, r2 \n\t" \
    "adcs  r7, r4 \n\t" \
    "lsls  r2, r5, #16 \n\t" \
    "lsrs  r5, r5, #16 \n\t" \
    "adds  r6, r6, r2 \n\t" \
    "adcs  r7, r5 \n\t" \
    "stmia r0!, {r6} \n\t" \
    "movs  r2, r7 \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_mul121665(uint32_t *r, const uint32_t *a) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    __asm__ volatile (
        ".syntax unified \n\t"
        /* r3 = 0xDB41, r4 = 0. */
        "movs  r3, #0xDB \n\t"
        "lsls  r3, r3, #8 \n\t"
        "adds  r3, #0x41 \n\t"
        "movs  r4, #0 \n\t"
        /* Word 0 (carry_in = 0). */
        "ldmia r1!, {r5} \n\t"
        "uxth  r6, r5 \n\t"
        "lsrs  r5, r5, #16 \n\t"
        "movs  r7, r5 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r5, r5, r6 \n\t"
        "muls  r6, r3, r6 \n\t"
        "lsls  r2, r5, #16 \n\t"
        "lsrs  r5, r5, #16 \n\t"
        "adds  r6, r6, r2 \n\t"
        "adcs  r7, r5 \n\t"
        "stmia r0!, {r6} \n\t"
        "movs  r2, r7 \n\t"
        /* Words 1..6. */
        uECC_T1_M121_WORD
        uECC_T1_M121_WORD
        uECC_T1_M121_WORD
        uECC_T1_M121_WORD
        uECC_T1_M121_WORD
        uECC_T1_M121_WORD
        /* Word 7: keep r[7] in r8, carry (<= 121664) in r7. */
        "ldmia r1!, {r5} \n\t"
        "uxth  r6, r5 \n\t"
        "lsrs  r5, r5, #16 \n\t"
        "movs  r7, r5 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r5, r5, r6 \n\t"
        "muls  r6, r3, r6 \n\t"
        "adds  r6, r6, r2 \n\t"
        "adcs  r7, r4 \n\t"
        "lsls  r2, r5, #16 \n\t"
        "lsrs  r5, r5, #16 \n\t"
        "adds  r6, r6, r2 \n\t"
        "adcs  r7, r5 \n\t"
        "mov   r8, r6 \n\t"
        /* Fold carry * 38 (<= 4,623,232 < 2^23) into r[0..7]. */
        "movs  r3, #38 \n\t"
        "muls  r7, r3, r7 \n\t"
        "subs  r0, #28 \n\t"
        "movs  r1, r0 \n\t"
        "ldmia r0!, {r2, r5, r6} \n\t"
        "adds  r2, r2, r7 \n\t"
        "adcs  r5, r4 \n\t"
        "adcs  r6, r4 \n\t"
        "stmia r1!, {r2, r5, r6} \n\t"
        "ldmia r0!, {r2, r5, r6} \n\t"
        "adcs  r2, r4 \n\t"
        "adcs  r5, r4 \n\t"
        "adcs  r6, r4 \n\t"
        "stmia r1!, {r2, r5, r6} \n\t"
        "ldr   r2, [r0, #0] \n\t"
        "mov   r5, r8 \n\t"
        "adcs  r2, r4 \n\t"
        "adcs  r5, r4 \n\t"
        "stmia r1!, {r2, r5} \n\t"
        "movs  r2, #0 \n\t"
        "adcs  r2, r4 \n\t"
        "muls  r2, r3, r2 \n\t"
        "subs  r1, #32 \n\t"
        "ldr   r5, [r1, #0] \n\t"
        "adds  r5, r5, r2 \n\t"
        "str   r5, [r1, #0] \n\t"
        RESUME_SYNTAX
        : "+l" (r0), "+l" (r1)
        :
        : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "cc", "memory"
    );
}
#define asm_fe25519_mul121665 1
#undef uECC_T1_M121_WORD

#if !uECC_X25519_COMB
/* Thumb-1 fe25519_mul9: shift-add a[i] + (a[i] << 3) in pairs + carry * 38 fold. */
#define uECC_T1_M9_PAIR \
    "ldmia r1!, {r4, r7} \n\t" \
    "lsls  r5, r4, #3 \n\t" \
    "lsrs  r6, r4, #29 \n\t" \
    "adds  r4, r4, r5 \n\t" \
    "adcs  r6, r3 \n\t" \
    "adds  r4, r4, r2 \n\t" \
    "adcs  r6, r3 \n\t" \
    "lsls  r5, r7, #3 \n\t" \
    "lsrs  r2, r7, #29 \n\t" \
    "adds  r7, r7, r5 \n\t" \
    "adcs  r2, r3 \n\t" \
    "adds  r7, r7, r6 \n\t" \
    "adcs  r2, r3 \n\t" \
    "stmia r0!, {r4, r7} \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_mul9(uint32_t *r, const uint32_t *a) {
    register uint32_t *r0 __asm__("r0") = r;
    register const uint32_t *r1 __asm__("r1") = a;
    __asm__ volatile (
        ".syntax unified \n\t"
        "movs  r3, #0 \n\t"
        /* Pair 0..1 (word 0 carry_in = 0). */
        "ldmia r1!, {r4, r7} \n\t"
        "lsls  r5, r4, #3 \n\t"
        "lsrs  r6, r4, #29 \n\t"
        "adds  r4, r4, r5 \n\t"
        "adcs  r6, r3 \n\t"
        "lsls  r5, r7, #3 \n\t"
        "lsrs  r2, r7, #29 \n\t"
        "adds  r7, r7, r5 \n\t"
        "adcs  r2, r3 \n\t"
        "adds  r7, r7, r6 \n\t"
        "adcs  r2, r3 \n\t"
        "stmia r0!, {r4, r7} \n\t"
        /* Pairs 2..3 and 4..5. */
        uECC_T1_M9_PAIR
        uECC_T1_M9_PAIR
        /* Pair 6..7: keep r[6..7] in r8, r9; carry (<= 8) in r2. */
        "ldmia r1!, {r4, r7} \n\t"
        "lsls  r5, r4, #3 \n\t"
        "lsrs  r6, r4, #29 \n\t"
        "adds  r4, r4, r5 \n\t"
        "adcs  r6, r3 \n\t"
        "adds  r4, r4, r2 \n\t"
        "adcs  r6, r3 \n\t"
        "lsls  r5, r7, #3 \n\t"
        "lsrs  r2, r7, #29 \n\t"
        "adds  r7, r7, r5 \n\t"
        "adcs  r2, r3 \n\t"
        "adds  r7, r7, r6 \n\t"
        "adcs  r2, r3 \n\t"
        "mov   r8, r4 \n\t"
        "mov   r9, r7 \n\t"
        /* Fold carry * 38 (<= 304) into r[0..7]. */
        "movs  r6, #38 \n\t"
        "muls  r2, r6, r2 \n\t"
        "subs  r0, #24 \n\t"
        "movs  r1, r0 \n\t"
        "ldmia r0!, {r4, r5, r7} \n\t"
        "adds  r4, r4, r2 \n\t"
        "adcs  r5, r3 \n\t"
        "adcs  r7, r3 \n\t"
        "stmia r1!, {r4, r5, r7} \n\t"
        "ldmia r0!, {r4, r5, r7} \n\t"
        "adcs  r4, r3 \n\t"
        "adcs  r5, r3 \n\t"
        "adcs  r7, r3 \n\t"
        "stmia r1!, {r4, r5, r7} \n\t"
        "mov   r4, r8 \n\t"
        "mov   r5, r9 \n\t"
        "adcs  r4, r3 \n\t"
        "adcs  r5, r3 \n\t"
        "stmia r1!, {r4, r5} \n\t"
        "movs  r2, #0 \n\t"
        "adcs  r2, r3 \n\t"
        "muls  r2, r6, r2 \n\t"
        "subs  r1, #32 \n\t"
        "ldr   r4, [r1, #0] \n\t"
        "adds  r4, r4, r2 \n\t"
        "str   r4, [r1, #0] \n\t"
        RESUME_SYNTAX
        : "+l" (r0), "+l" (r1)
        :
        : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "cc", "memory"
    );
}
#define asm_fe25519_mul9 1
#undef uECC_T1_M9_PAIR
#endif /* !uECC_X25519_COMB */

#if uECC_X25519_COMB
/* Thumb-1 constant-time Niels comb table selection (2-word chunks, ldm + ands/orrs). */
#define uECC_T1_X25519_SC_ENT(off) \
    "ldr   %[mk], [%[mp], #" #off "] \n\t" \
    "ldm   %[p]!, {r4, r5} \n\t" \
    "add   %[p], %[st] \n\t" \
    "ands  r4, %[mk] \n\t" \
    "ands  r5, %[mk] \n\t" \
    "orrs  %[a0], r4 \n\t" \
    "orrs  %[a1], r5 \n\t"

#if (uECC_X25519_COMB_PTS == 16)
#define uECC_T1_X25519_SC_ALL \
    uECC_T1_X25519_SC_ENT(0)  uECC_T1_X25519_SC_ENT(4)  uECC_T1_X25519_SC_ENT(8)  uECC_T1_X25519_SC_ENT(12) \
    uECC_T1_X25519_SC_ENT(16) uECC_T1_X25519_SC_ENT(20) uECC_T1_X25519_SC_ENT(24) uECC_T1_X25519_SC_ENT(28) \
    uECC_T1_X25519_SC_ENT(32) uECC_T1_X25519_SC_ENT(36) uECC_T1_X25519_SC_ENT(40) uECC_T1_X25519_SC_ENT(44) \
    uECC_T1_X25519_SC_ENT(48) uECC_T1_X25519_SC_ENT(52) uECC_T1_X25519_SC_ENT(56) uECC_T1_X25519_SC_ENT(60)
#else
#define uECC_T1_X25519_SC_ALL \
    uECC_T1_X25519_SC_ENT(0)  uECC_T1_X25519_SC_ENT(4)  uECC_T1_X25519_SC_ENT(8)  uECC_T1_X25519_SC_ENT(12) \
    uECC_T1_X25519_SC_ENT(16) uECC_T1_X25519_SC_ENT(20) uECC_T1_X25519_SC_ENT(24) uECC_T1_X25519_SC_ENT(28)
#endif

uECC_NOINLINE static void fe25519_comb_select(uint32_t *niels_out,
                                              uint32_t *tmp,
                                              const uint32_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    uint32_t masks[uECC_X25519_COMB_PTS];
    uint32_t nmask = (uint32_t)0 - (uint32_t)neg;
    uint32_t st = 88u; /* 96 - 8 */
    unsigned j;
    uint8_t m;

    for (m = 0; m < (uint8_t)uECC_X25519_COMB_PTS; ++m) {
        uint32_t d = (uint32_t)(m ^ idx);
        uint32_t mk = (uint32_t)0 - ((uint32_t)(d - 1u) >> 31);
        uECC_BARRIER_G(mk);
        masks[m] = mk;
    }

    for (j = 0; j < (unsigned)(8u * 3); j += 2u) {
        const uint32_t *p = tbl + j;
        uint32_t a0 = 0, a1 = 0, mk;
        __asm__ volatile (
            ".syntax unified \n\t"
            uECC_T1_X25519_SC_ALL
            RESUME_SYNTAX
            : [a0] "+&l" (a0), [a1] "+&l" (a1), [mk] "=&l" (mk), [p] "+&l" (p)
            : [st] "r" (st), [mp] "l" (masks)
            : "r4", "r5", "cc", "memory"
        );
        niels_out[j] = a0;
        niels_out[j + 1u] = a1;
    }

    fe25519_cswap(niels_out, niels_out + 8, (uint32_t)neg);
    uECC_vli_clear(tmp, 8);
    fe25519_sub(tmp, tmp, niels_out + 16);
    uECC_BARRIER_G(nmask);
    for (j = 0; j < 8u; ++j) {
        uint32_t *d = niels_out + 16u + j;
        *d ^= (*d ^ tmp[j]) & nmask;
    }
}
#define asm_fe25519_comb_select 1
#undef uECC_T1_X25519_SC_ENT
#undef uECC_T1_X25519_SC_ALL
#endif /* uECC_X25519_COMB */

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_ASM_ADDSUB && uECC_USE_EMBEDDED_INV_OPT
/* Thumb-1 fused fe25519_addsub(sum, diff, a, b) sharing a single stack frame
   with diff/a/b stashed in r10..r12 (zero stack spills, strictly 16-bit Thumb-1).
   Contract: sum != diff, and neither aliases a or b. */
uECC_MAYBE_UNUSED __attribute__((naked, noinline))
static void fe25519_addsub(uint32_t *sum uECC_MAYBE_UNUSED,
                           uint32_t *diff uECC_MAYBE_UNUSED,
                           const uint32_t *a uECC_MAYBE_UNUSED,
                           const uint32_t *b uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r7, lr} \n\t"
        "mov   r4, r8 \n\t"
        "mov   r5, r9 \n\t"
        "mov   r6, r10 \n\t"
        "mov   r7, r11 \n\t"
        "push  {r4-r7} \n\t"
        "mov   r10, r1 \n\t"          /* r10 = diff */
        "mov   r11, r2 \n\t"          /* r11 = a */
        "mov   r12, r3 \n\t"          /* r12 = b */
        "movs  r1, r2 \n\t"           /* r1 = a */
        "movs  r2, r3 \n\t"           /* r2 = b */
        uECC_T1_FE25519_ADD_BODY
        "mov   r0, r10 \n\t"          /* r0 = diff */
        "mov   r1, r11 \n\t"          /* r1 = a */
        "mov   r2, r12 \n\t"          /* r2 = b */
        uECC_T1_FE25519_SUB_BODY
        "pop   {r4-r7} \n\t"
        "mov   r8, r4 \n\t"
        "mov   r9, r5 \n\t"
        "mov   r10, r6 \n\t"
        "mov   r11, r7 \n\t"
        "pop   {r4-r7, pc} \n\t"
        RESUME_SYNTAX
    );
}
#define asm_fe25519_addsub 1
#endif /* uECC_X25519_ASM_ADDSUB && uECC_USE_EMBEDDED_INV_OPT */

#undef uECC_T1_FE25519_ADD_BODY
#undef uECC_T1_FE25519_SUB_BODY

#if uECC_X25519_FUSED_MUL
/* Fully unrolled single-pass bit-255 Thumb-1 reduction helpers.
   Folds word 7 + 38 * hi[7] first so acc[7] <= 2^31 - 1, multiplies
   (2*c7 + bit31) by 19 (<= 1463), then sweeps words 0..6 in a single pass. */
#define uECC_T1_RED_WORD(off_lo, off_hi, cin, cout) \
    "ldr   " #cout ", [r1, #" #off_hi "] \n\t" \
    "uxth  r5, " #cout " \n\t" \
    "lsrs  " #cout ", " #cout ", #16 \n\t" \
    "muls  r5, r3, r5 \n\t" \
    "muls  " #cout ", r3, " #cout " \n\t" \
    "adds  r5, r5, " #cin " \n\t" \
    "lsls  r7, " #cout ", #16 \n\t" \
    "lsrs  " #cout ", " #cout ", #16 \n\t" \
    "adds  r5, r5, r7 \n\t" \
    "adcs  " #cout ", r4 \n\t" \
    "ldr   r7, [r1, #" #off_lo "] \n\t" \
    "adds  r5, r5, r7 \n\t" \
    "adcs  " #cout ", r4 \n\t" \
    "stmia r0!, {r5} \n\t"

#if uECC_USE_EMBEDDED_INV_OPT && uECC_THUMB1_DO_MULT_UNROLL && uECC_ARM_NEED_8
/* Fused Thumb-1 fe25519_mul / fe25519_sq sharing a single 116-byte stack frame
   and a shared bit-255 reduction tail that keeps prod[12..14] in r9..r11 and
   prod[15] in r4 directly from Karatsuba combine (zero stack spills/reloads for
   prod[12..15], zero separate vli_mult/reduce512 call frames). Alias-safe. */
#define uECC_T1_RED_WORD_REG(off_lo, hireg, cin, cout) \
    "mov   " #cout ", " #hireg " \n\t" \
    "uxth  r5, " #cout " \n\t" \
    "lsrs  " #cout ", " #cout ", #16 \n\t" \
    "muls  r5, r3, r5 \n\t" \
    "muls  " #cout ", r3, " #cout " \n\t" \
    "adds  r5, r5, " #cin " \n\t" \
    "lsls  r7, " #cout ", #16 \n\t" \
    "lsrs  " #cout ", " #cout ", #16 \n\t" \
    "adds  r5, r5, r7 \n\t" \
    "adcs  " #cout ", r4 \n\t" \
    "ldr   r7, [r1, #" #off_lo "] \n\t" \
    "adds  r5, r5, r7 \n\t" \
    "adcs  " #cout ", r4 \n\t" \
    "stmia r0!, {r5} \n\t"

__attribute__((naked, noinline, used, visibility("hidden")))
void uECC_fe25519_reduce_tail_thumb1(void) __asm__("uECC_fe25519_reduce_tail_thumb1");
__attribute__((naked, noinline, used, visibility("hidden")))
void uECC_fe25519_reduce_tail_thumb1(void) {
    __asm__ volatile (
        ".syntax unified \n\t"
        /* Entry: {r1, r2, r3, r4} = prod[12..15]; sp+48 = prod[0..11]; [sp,#36] = dst. */
        "mov   r9, r1 \n\t"
        "mov   r10, r2 \n\t"
        "mov   r11, r3 \n\t"
        "movs  r2, r4 \n\t"
        "ldr   r0, [sp, #36] \n\t"
        "add   r1, sp, #48 \n\t"
        "movs  r3, #38 \n\t"
        "movs  r4, #0 \n\t"
        /* Word 7 first: (r2 : r5) = lo[7] + 38 * hi[7] (r2 already holds hi[7]). */
        "uxth  r5, r2 \n\t"
        "lsrs  r2, r2, #16 \n\t"
        "muls  r5, r3, r5 \n\t"
        "muls  r2, r3, r2 \n\t"
        "lsls  r7, r2, #16 \n\t"
        "lsrs  r2, r2, #16 \n\t"
        "adds  r5, r5, r7 \n\t"
        "adcs  r2, r4 \n\t"
        "ldr   r7, [r1, #28] \n\t"
        "adds  r5, r5, r7 \n\t"
        "adcs  r2, r4 \n\t"
        "adds  r5, r5, r5 \n\t"
        "adcs  r2, r2 \n\t"
        "lsrs  r5, r5, #1 \n\t"
        "mov   r8, r5 \n\t"
        "movs  r5, #19 \n\t"
        "muls  r2, r5, r2 \n\t"
        /* Words 0..3 from stack prod[8..11], words 4..6 directly from r9..r11. */
        uECC_T1_RED_WORD(0,  32, r2, r6)
        uECC_T1_RED_WORD(4,  36, r6, r2)
        uECC_T1_RED_WORD(8,  40, r2, r6)
        uECC_T1_RED_WORD(12, 44, r6, r2)
        uECC_T1_RED_WORD_REG(16, r9,  r2, r6)
        uECC_T1_RED_WORD_REG(20, r10, r6, r2)
        uECC_T1_RED_WORD_REG(24, r11, r2, r6)
        "mov   r5, r8 \n\t"
        "adds  r5, r5, r6 \n\t"
        "stmia r0!, {r5} \n\t"
        "add   sp, #116 \n\t"
        "pop   {r4-r7} \n\t"
        "mov   r8, r4 \n\t"
        "mov   r9, r5 \n\t"
        "mov   r10, r6 \n\t"
        "mov   r11, r7 \n\t"
        "pop   {r4-r7, pc} \n\t"
        RESUME_SYNTAX
    );
}
#undef uECC_T1_RED_WORD_REG

uECC_MAYBE_UNUSED __attribute__((naked, noinline))
static void fe25519_mul(uint32_t *result uECC_MAYBE_UNUSED,
                        const uint32_t *a uECC_MAYBE_UNUSED,
                        const uint32_t *b uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r7, lr} \n\t"
        "mov   r4, r8 \n\t"
        "mov   r5, r9 \n\t"
        "mov   r6, r10 \n\t"
        "mov   r7, r11 \n\t"
        "push  {r4-r7} \n\t"
        "sub   sp, #116 \n\t"
        "str   r0, [sp, #36] \n\t"
        "str   r1, [sp, #40] \n\t"
        "str   r2, [sp, #44] \n\t"
        "mov   r9, r2 \n\t"
        /* sp[0..15] = |a_lo - a_hi|; r10 = sign mask. */
        "ldmia r1!, {r4, r5, r6, r7} \n\t"
        "ldm   r1, {r0, r1, r2, r3} \n\t"
        "subs  r4, r4, r0 \n\t"
        "sbcs  r5, r5, r1 \n\t"
        "sbcs  r6, r6, r2 \n\t"
        "sbcs  r7, r7, r3 \n\t"
        "sbcs  r0, r0, r0 \n\t"
        "eors  r4, r0 \n\t"
        "eors  r5, r0 \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "subs  r4, r4, r0 \n\t"
        "sbcs  r5, r5, r0 \n\t"
        "sbcs  r6, r6, r0 \n\t"
        "sbcs  r7, r7, r0 \n\t"
        "mov   r1, sp \n\t"
        "stmia r1!, {r4, r5, r6, r7} \n\t"
        "mov   r10, r0 \n\t"
        /* sp[16..31] = |b_lo - b_hi|; sp[32] = xor of sign masks. */
        "mov   r2, r9 \n\t"
        "ldmia r2!, {r4, r5, r6, r7} \n\t"
        "ldm   r2, {r0, r1, r2, r3} \n\t"
        "subs  r4, r4, r0 \n\t"
        "sbcs  r5, r5, r1 \n\t"
        "sbcs  r6, r6, r2 \n\t"
        "sbcs  r7, r7, r3 \n\t"
        "sbcs  r0, r0, r0 \n\t"
        "eors  r4, r0 \n\t"
        "eors  r5, r0 \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "subs  r4, r4, r0 \n\t"
        "sbcs  r5, r5, r0 \n\t"
        "sbcs  r6, r6, r0 \n\t"
        "sbcs  r7, r7, r0 \n\t"
        "add   r1, sp, #16 \n\t"
        "stmia r1!, {r4, r5, r6, r7} \n\t"
        "mov   r1, r10 \n\t"
        "eors  r0, r1 \n\t"
        "str   r0, [sp, #32] \n\t"
        /* M = sp[0..31], L = sp[48..79], H = sp[80..111]. */
        "mov   r0, sp \n\t"
        "mov   r1, sp \n\t"
        "add   r2, sp, #16 \n\t"
        "bl    uECC_vli_mul4_thumb1 \n\t"
        "add   r0, sp, #48 \n\t"
        "ldr   r1, [sp, #40] \n\t"
        "ldr   r2, [sp, #44] \n\t"
        "bl    uECC_vli_mul4_thumb1 \n\t"
        "add   r0, sp, #80 \n\t"
        "ldr   r1, [sp, #40] \n\t"
        "adds  r1, #16 \n\t"
        "ldr   r2, [sp, #44] \n\t"
        "adds  r2, #16 \n\t"
        "bl    uECC_vli_mul4_thumb1 \n\t"
        /* Karatsuba combine on prod = sp + 48. */
        "add   r0, sp, #48 \n\t"
        "movs  r5, r0 \n\t"
        "adds  r5, #16 \n\t"
        "ldmia r5!, {r1, r2, r3, r4} \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "adds  r1, r1, r6 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "adcs  r3, r3, r6 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "movs  r6, #0 \n\t"
        "adcs  r6, r6, r6 \n\t"
        "mov   r9, r6 \n\t"
        "movs  r6, #0 \n\t"
        "movs  r7, r0 \n\t"
        "adds  r7, #32 \n\t"
        "stmia r7!, {r1, r2, r3, r4} \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adds  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adcs  r3, r3, r5 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "stmia r0!, {r1, r2, r3, r4} \n\t"
        "ldmia r0!, {r1, r2, r3, r4} \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adcs  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adcs  r3, r3, r5 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "adcs  r6, r6, r6 \n\t"
        "mov   r5, r9 \n\t"
        "adds  r6, r6, r5 \n\t"
        "movs  r7, #0 \n\t"
        "adds  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "adcs  r3, r3, r7 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "adcs  r6, r6, r7 \n\t"
        "mov   r9, r6 \n\t"
        "subs  r0, #32 \n\t"
        "stmia r0!, {r1, r2, r3, r4} \n\t"
        "subs  r0, #32 \n\t"
        "mov   r8, r0 \n\t"
        "mov   r5, sp \n\t"
        "ldr   r7, [sp, #32] \n\t"
        "mvns  r7, r7 \n\t"
        "mov   r10, r7 \n\t"
        "lsrs  r6, r7, #1 \n\t"
        "ldmia r0!, {r1, r2, r3, r4} \n\t"
        "mov   r0, r10 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "adcs  r1, r1, r6 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "adcs  r3, r3, r6 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "mov   r6, r8 \n\t"
        "stmia r6!, {r1, r2, r3, r4} \n\t"
        "mov   r8, r6 \n\t"
        "ldmia r6!, {r1, r2, r3, r4} \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "adcs  r1, r1, r6 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "adcs  r3, r3, r6 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "mov   r6, r8 \n\t"
        "stmia r6!, {r1, r2, r3, r4} \n\t"
        /* prod[12..15] stay live in {r1, r2, r3, r4} into shared reduction tail. */
        "mov   r5, r9 \n\t"
        "adcs  r5, r5, r0 \n\t"
        "mov   r0, r6 \n\t"
        "ldmia r0!, {r1, r2, r3, r4} \n\t"
        "movs  r7, #0 \n\t"
        "adds  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "adcs  r3, r3, r7 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "bl    uECC_fe25519_reduce_tail_thumb1 \n\t"
        RESUME_SYNTAX
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
uECC_MAYBE_UNUSED __attribute__((naked, noinline))
static void fe25519_sq(uint32_t *result uECC_MAYBE_UNUSED,
                       const uint32_t *a uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r7, lr} \n\t"
        "mov   r4, r8 \n\t"
        "mov   r5, r9 \n\t"
        "mov   r6, r10 \n\t"
        "mov   r7, r11 \n\t"
        "push  {r4-r7} \n\t"
        "sub   sp, #116 \n\t"
        "str   r0, [sp, #36] \n\t"
        "str   r1, [sp, #40] \n\t"
        "ldmia r1!, {r4, r5, r6, r7} \n\t"
        "ldm   r1, {r0, r1, r2, r3} \n\t"
        "subs  r4, r4, r0 \n\t"
        "sbcs  r5, r5, r1 \n\t"
        "sbcs  r6, r6, r2 \n\t"
        "sbcs  r7, r7, r3 \n\t"
        "sbcs  r0, r0, r0 \n\t"
        "eors  r4, r0 \n\t"
        "eors  r5, r0 \n\t"
        "eors  r6, r0 \n\t"
        "eors  r7, r0 \n\t"
        "subs  r4, r4, r0 \n\t"
        "sbcs  r5, r5, r0 \n\t"
        "sbcs  r6, r6, r0 \n\t"
        "sbcs  r7, r7, r0 \n\t"
        "mov   r1, sp \n\t"
        "stmia r1!, {r4, r5, r6, r7} \n\t"
        "mov   r0, sp \n\t"
        "mov   r1, sp \n\t"
        "bl    uECC_vli_sqr4_thumb1 \n\t"
        "add   r0, sp, #48 \n\t"
        "ldr   r1, [sp, #40] \n\t"
        "bl    uECC_vli_sqr4_thumb1 \n\t"
        "add   r0, sp, #80 \n\t"
        "ldr   r1, [sp, #40] \n\t"
        "adds  r1, #16 \n\t"
        "bl    uECC_vli_sqr4_thumb1 \n\t"
        "add   r0, sp, #48 \n\t"
        "movs  r5, r0 \n\t"
        "adds  r5, #16 \n\t"
        "ldmia r5!, {r1, r2, r3, r4} \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "adds  r1, r1, r6 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "adcs  r3, r3, r6 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "movs  r6, #0 \n\t"
        "adcs  r6, r6, r6 \n\t"
        "mov   r9, r6 \n\t"
        "movs  r6, #0 \n\t"
        "movs  r7, r0 \n\t"
        "adds  r7, #32 \n\t"
        "stmia r7!, {r1, r2, r3, r4} \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adds  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adcs  r3, r3, r5 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "stmia r0!, {r1, r2, r3, r4} \n\t"
        "ldmia r0!, {r1, r2, r3, r4} \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adcs  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "ldmia r0!, {r5, r7} \n\t"
        "adcs  r3, r3, r5 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "adcs  r6, r6, r6 \n\t"
        "subs  r0, #32 \n\t"
        "mov   r5, r9 \n\t"
        "adds  r6, r6, r5 \n\t"
        "movs  r7, #0 \n\t"
        "adds  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "adcs  r3, r3, r7 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "adcs  r6, r6, r7 \n\t"
        "mov   r9, r6 \n\t"
        "stmia r0!, {r1, r2, r3, r4} \n\t"
        "subs  r0, #32 \n\t"
        "mov   r8, r0 \n\t"
        "mov   r5, sp \n\t"
        "ldmia r0!, {r1, r2, r3, r4} \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "subs  r1, r1, r6 \n\t"
        "sbcs  r2, r2, r7 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "sbcs  r3, r3, r6 \n\t"
        "sbcs  r4, r4, r7 \n\t"
        "mov   r6, r8 \n\t"
        "stmia r6!, {r1, r2, r3, r4} \n\t"
        "mov   r8, r6 \n\t"
        "ldmia r6!, {r1, r2, r3, r4} \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "sbcs  r1, r1, r6 \n\t"
        "sbcs  r2, r2, r7 \n\t"
        "ldmia r5!, {r6, r7} \n\t"
        "sbcs  r3, r3, r6 \n\t"
        "sbcs  r4, r4, r7 \n\t"
        "mov   r6, r8 \n\t"
        "stmia r6!, {r1, r2, r3, r4} \n\t"
        "movs  r7, #0 \n\t"
        "mov   r5, r9 \n\t"
        "sbcs  r5, r5, r7 \n\t"
        "sbcs  r7, r7, r7 \n\t"
        "mov   r0, r6 \n\t"
        "ldmia r0!, {r1, r2, r3, r4} \n\t"
        "adds  r1, r1, r5 \n\t"
        "adcs  r2, r2, r7 \n\t"
        "adcs  r3, r3, r7 \n\t"
        "adcs  r4, r4, r7 \n\t"
        "bl    uECC_fe25519_reduce_tail_thumb1 \n\t"
        RESUME_SYNTAX
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#else /* !uECC_USE_EMBEDDED_INV_OPT || !uECC_THUMB1_DO_MULT_UNROLL || !uECC_ARM_NEED_8 */

uECC_NOINLINE static void fe25519_reduce512(uint32_t *result, uint32_t *product) {
    register uint32_t *r0 __asm__("r0") = result;
    register uint32_t *r1 __asm__("r1") = product;
    __asm__ volatile (
        ".syntax unified \n\t"
        "movs  r3, #38 \n\t"
        "movs  r4, #0 \n\t"
        /* Word 7 first: (r2 : r5) = lo[7] + 38 * hi[7]. */
        "ldr   r2, [r1, #60] \n\t"
        "uxth  r5, r2 \n\t"
        "lsrs  r2, r2, #16 \n\t"
        "muls  r5, r3, r5 \n\t"
        "muls  r2, r3, r2 \n\t"
        "lsls  r7, r2, #16 \n\t"
        "lsrs  r2, r2, #16 \n\t"
        "adds  r5, r5, r7 \n\t"
        "adcs  r2, r4 \n\t"
        "ldr   r7, [r1, #28] \n\t"
        "adds  r5, r5, r7 \n\t"
        "adcs  r2, r4 \n\t"
        /* Extract bit 31 -> r2 = 19 * (2*c7 + bit31) <= 1463; r8 = acc[7] <= 2^31 - 1. */
        "adds  r5, r5, r5 \n\t"
        "adcs  r2, r2 \n\t"
        "lsrs  r5, r5, #1 \n\t"
        "mov   r8, r5 \n\t"
        "movs  r5, #19 \n\t"
        "muls  r2, r5, r2 \n\t"
        /* Words 0..6: 38 * hi_L + cin <= 38 * 65535 + 1463 < 2^22 (never carries). */
        uECC_T1_RED_WORD(0,  32, r2, r6)
        uECC_T1_RED_WORD(4,  36, r6, r2)
        uECC_T1_RED_WORD(8,  40, r2, r6)
        uECC_T1_RED_WORD(12, 44, r6, r2)
        uECC_T1_RED_WORD(16, 48, r2, r6)
        uECC_T1_RED_WORD(20, 52, r6, r2)
        uECC_T1_RED_WORD(24, 56, r2, r6)
        /* Add final carry (r6 <= 38) into acc[7] (r8 <= 2^31 - 1): never overflows. */
        "mov   r5, r8 \n\t"
        "adds  r5, r5, r6 \n\t"
        "stmia r0!, {r5} \n\t"
        RESUME_SYNTAX
        : "+l" (r0), "+l" (r1)
        :
        : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "cc", "memory"
    );
}
#define asm_fe25519_reduce512 1
#endif /* fused mul/sq vs standalone reduce512 */
#undef uECC_T1_RED_WORD
#endif /* uECC_X25519_FUSED_MUL */

#endif /* uECC_IS_ARM32_OR_THUMB2 vs uECC_IS_ARM_THUMB */
#endif /* uECC_X25519_ASM_FE */

#endif /* _UECC_ASM_X25519_ARM_H_ */
