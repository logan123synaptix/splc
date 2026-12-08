/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* AArch64 (ARMv8-A) X25519 / Ed25519 (F_{2^255-19}) assembly overrides:
   - Constant-time fe25519_add, fe25519_sub, fe25519_addsub (mod 2^256 - 38)
   - Fused zero-spill 4x64 fe25519_mul and fe25519_sq with inline *38 reduction
   - Single-chain fe25519_mul121665 and fe25519_mul9
   - Branchless csel fe25519_cswap and single-pass 96-byte fe25519_comb_select.
   Uses pure baseline ARMv8-A GPR instructions (zero NEON/FP state touched). */

#ifndef _UECC_ASM_X25519_ARM64_H_
#define _UECC_ASM_X25519_ARM64_H_

/* ============================================================================
   fe25519_add / fe25519_sub / fe25519_addsub (constant-time mod 2^256 - 38)
   ============================================================================ */

uECC_MAYBE_UNUSED uECC_NOINLINE
static void fe25519_add(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t s0, s1, s2, s3, t0, t1, c;
    __asm__ volatile (
        "ldp    %[s0], %[s1], [%[a]]\n\t"
        "ldp    %[s2], %[s3], [%[a], #16]\n\t"
        "ldp    %[t0], %[t1], [%[b]]\n\t"
        "adds   %[s0], %[s0], %[t0]\n\t"
        "adcs   %[s1], %[s1], %[t1]\n\t"
        "ldp    %[t0], %[t1], [%[b], #16]\n\t"
        "adcs   %[s2], %[s2], %[t0]\n\t"
        "adcs   %[s3], %[s3], %[t1]\n\t"
        "mov    %[t0], #38\n\t"
        "csel   %[c], %[t0], xzr, cs\n\t"
        "adds   %[s0], %[s0], %[c]\n\t"
        "adcs   %[s1], %[s1], xzr\n\t"
        "adcs   %[s2], %[s2], xzr\n\t"
        "adcs   %[s3], %[s3], xzr\n\t"
        "csel   %[c], %[t0], xzr, cs\n\t"
        "add    %[s0], %[s0], %[c]\n\t"
        "stp    %[s0], %[s1], [%[r]]\n\t"
        "stp    %[s2], %[s3], [%[r], #16]\n\t"
        : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2), [s3] "=&r"(s3),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [c] "=&r"(c)
        : [r] "r"(r), [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
}
#define asm_fe25519_add 1

uECC_MAYBE_UNUSED uECC_NOINLINE
static void fe25519_sub(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t s0, s1, s2, s3, t0, t1, c;
    __asm__ volatile (
        "ldp    %[s0], %[s1], [%[a]]\n\t"
        "ldp    %[s2], %[s3], [%[a], #16]\n\t"
        "ldp    %[t0], %[t1], [%[b]]\n\t"
        "subs   %[s0], %[s0], %[t0]\n\t"
        "sbcs   %[s1], %[s1], %[t1]\n\t"
        "ldp    %[t0], %[t1], [%[b], #16]\n\t"
        "sbcs   %[s2], %[s2], %[t0]\n\t"
        "sbcs   %[s3], %[s3], %[t1]\n\t"
        "mov    %[t0], #38\n\t"
        "csel   %[c], %[t0], xzr, cc\n\t"
        "subs   %[s0], %[s0], %[c]\n\t"
        "sbcs   %[s1], %[s1], xzr\n\t"
        "sbcs   %[s2], %[s2], xzr\n\t"
        "sbcs   %[s3], %[s3], xzr\n\t"
        "csel   %[c], %[t0], xzr, cc\n\t"
        "sub    %[s0], %[s0], %[c]\n\t"
        "stp    %[s0], %[s1], [%[r]]\n\t"
        "stp    %[s2], %[s3], [%[r], #16]\n\t"
        : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2), [s3] "=&r"(s3),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [c] "=&r"(c)
        : [r] "r"(r), [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
}
#define asm_fe25519_sub 1

#if uECC_X25519_ASM_ADDSUB
uECC_MAYBE_UNUSED uECC_NOINLINE
static void fe25519_addsub(uint64_t *sum, uint64_t *diff,
                           const uint64_t *a, const uint64_t *b) {
    uint64_t a0, a1, a2, a3, b0, b1, b2, b3;
    uint64_t s0, s1, s2, s3, c, k;
    __asm__ volatile (
        "ldp    %[a0], %[a1], [%[a]]\n\t"
        "ldp    %[a2], %[a3], [%[a], #16]\n\t"
        "ldp    %[b0], %[b1], [%[b]]\n\t"
        "ldp    %[b2], %[b3], [%[b], #16]\n\t"
        "mov    %[k], #38\n\t"
        /* sum = a + b mod (2^256 - 38) */
        "adds   %[s0], %[a0], %[b0]\n\t"
        "adcs   %[s1], %[a1], %[b1]\n\t"
        "adcs   %[s2], %[a2], %[b2]\n\t"
        "adcs   %[s3], %[a3], %[b3]\n\t"
        "csel   %[c], %[k], xzr, cs\n\t"
        "adds   %[s0], %[s0], %[c]\n\t"
        "adcs   %[s1], %[s1], xzr\n\t"
        "adcs   %[s2], %[s2], xzr\n\t"
        "adcs   %[s3], %[s3], xzr\n\t"
        "csel   %[c], %[k], xzr, cs\n\t"
        "add    %[s0], %[s0], %[c]\n\t"
        "stp    %[s0], %[s1], [%[sum]]\n\t"
        "stp    %[s2], %[s3], [%[sum], #16]\n\t"
        /* diff = a - b mod (2^256 - 38) */
        "subs   %[a0], %[a0], %[b0]\n\t"
        "sbcs   %[a1], %[a1], %[b1]\n\t"
        "sbcs   %[a2], %[a2], %[b2]\n\t"
        "sbcs   %[a3], %[a3], %[b3]\n\t"
        "csel   %[c], %[k], xzr, cc\n\t"
        "subs   %[a0], %[a0], %[c]\n\t"
        "sbcs   %[a1], %[a1], xzr\n\t"
        "sbcs   %[a2], %[a2], xzr\n\t"
        "sbcs   %[a3], %[a3], xzr\n\t"
        "csel   %[c], %[k], xzr, cc\n\t"
        "sub    %[a0], %[a0], %[c]\n\t"
        "stp    %[a0], %[a1], [%[diff]]\n\t"
        "stp    %[a2], %[a3], [%[diff], #16]\n\t"
        : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
          [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2), [b3] "=&r"(b3),
          [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2), [s3] "=&r"(s3),
          [c] "=&r"(c), [k] "=&r"(k)
        : [sum] "r"(sum), [diff] "r"(diff), [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
}
#define asm_fe25519_addsub 1
#endif /* uECC_X25519_ASM_ADDSUB */

/* ============================================================================
   Fused 4x64 fe25519_mul / fe25519_sq with inline *38 reduction (zero spills)
   ============================================================================ */

uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void fe25519_mul(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7;
    uint64_t u0, u1, u2, u3, ai;
    __asm__ volatile (
        /* Row 0: (t4..t0) = a[0] * b */
        "ldr    %[ai], [%[a], #0]\n\t"
        "mul    %[t0], %[ai], %[b0]\n\t"
        "mul    %[t1], %[ai], %[b1]\n\t"
        "mul    %[t2], %[ai], %[b2]\n\t"
        "mul    %[t3], %[ai], %[b3]\n\t"
        "umulh  %[u0], %[ai], %[b0]\n\t"
        "umulh  %[u1], %[ai], %[b1]\n\t"
        "umulh  %[u2], %[ai], %[b2]\n\t"
        "umulh  %[t4], %[ai], %[b3]\n\t"
        "adds   %[t1], %[t1], %[u0]\n\t"
        "adcs   %[t2], %[t2], %[u1]\n\t"
        "adcs   %[t3], %[t3], %[u2]\n\t"
        "adc    %[t4], %[t4], xzr\n\t"

        /* Row 1: += a[1] * b * 2^64 */
        "ldr    %[ai], [%[a], #8]\n\t"
        "mul    %[u0], %[ai], %[b0]\n\t"
        "mul    %[u1], %[ai], %[b1]\n\t"
        "mul    %[u2], %[ai], %[b2]\n\t"
        "mul    %[u3], %[ai], %[b3]\n\t"
        "adds   %[t1], %[t1], %[u0]\n\t"
        "adcs   %[t2], %[t2], %[u1]\n\t"
        "adcs   %[t3], %[t3], %[u2]\n\t"
        "adcs   %[t4], %[t4], %[u3]\n\t"
        "adc    %[t5], xzr, xzr\n\t"
        "umulh  %[u0], %[ai], %[b0]\n\t"
        "umulh  %[u1], %[ai], %[b1]\n\t"
        "umulh  %[u2], %[ai], %[b2]\n\t"
        "umulh  %[u3], %[ai], %[b3]\n\t"
        "adds   %[t2], %[t2], %[u0]\n\t"
        "adcs   %[t3], %[t3], %[u1]\n\t"
        "adcs   %[t4], %[t4], %[u2]\n\t"
        "adc    %[t5], %[t5], %[u3]\n\t"

        /* Row 2: += a[2] * b * 2^128 */
        "ldr    %[ai], [%[a], #16]\n\t"
        "mul    %[u0], %[ai], %[b0]\n\t"
        "mul    %[u1], %[ai], %[b1]\n\t"
        "mul    %[u2], %[ai], %[b2]\n\t"
        "mul    %[u3], %[ai], %[b3]\n\t"
        "adds   %[t2], %[t2], %[u0]\n\t"
        "adcs   %[t3], %[t3], %[u1]\n\t"
        "adcs   %[t4], %[t4], %[u2]\n\t"
        "adcs   %[t5], %[t5], %[u3]\n\t"
        "adc    %[t6], xzr, xzr\n\t"
        "umulh  %[u0], %[ai], %[b0]\n\t"
        "umulh  %[u1], %[ai], %[b1]\n\t"
        "umulh  %[u2], %[ai], %[b2]\n\t"
        "umulh  %[u3], %[ai], %[b3]\n\t"
        "adds   %[t3], %[t3], %[u0]\n\t"
        "adcs   %[t4], %[t4], %[u1]\n\t"
        "adcs   %[t5], %[t5], %[u2]\n\t"
        "adc    %[t6], %[t6], %[u3]\n\t"

        /* Row 3: += a[3] * b * 2^192 */
        "ldr    %[ai], [%[a], #24]\n\t"
        "mul    %[u0], %[ai], %[b0]\n\t"
        "mul    %[u1], %[ai], %[b1]\n\t"
        "mul    %[u2], %[ai], %[b2]\n\t"
        "mul    %[u3], %[ai], %[b3]\n\t"
        "adds   %[t3], %[t3], %[u0]\n\t"
        "adcs   %[t4], %[t4], %[u1]\n\t"
        "adcs   %[t5], %[t5], %[u2]\n\t"
        "adcs   %[t6], %[t6], %[u3]\n\t"
        "adc    %[t7], xzr, xzr\n\t"
        "umulh  %[u0], %[ai], %[b0]\n\t"
        "umulh  %[u1], %[ai], %[b1]\n\t"
        "umulh  %[u2], %[ai], %[b2]\n\t"
        "umulh  %[u3], %[ai], %[b3]\n\t"
        "adds   %[t4], %[t4], %[u0]\n\t"
        "adcs   %[t5], %[t5], %[u1]\n\t"
        "adcs   %[t6], %[t6], %[u2]\n\t"
        "adc    %[t7], %[t7], %[u3]\n\t"

        /* Reduce mod 2^256 - 38: (t3..t0) += 38 * (t7..t4) */
        "mov    %[ai], #38\n\t"
        "mul    %[u0], %[t4], %[ai]\n\t"
        "mul    %[u1], %[t5], %[ai]\n\t"
        "mul    %[u2], %[t6], %[ai]\n\t"
        "mul    %[u3], %[t7], %[ai]\n\t"
        "umulh  %[t4], %[t4], %[ai]\n\t"
        "umulh  %[t5], %[t5], %[ai]\n\t"
        "umulh  %[t6], %[t6], %[ai]\n\t"
        "umulh  %[t7], %[t7], %[ai]\n\t"
        "adds   %[t0], %[t0], %[u0]\n\t"
        "adcs   %[t1], %[t1], %[u1]\n\t"
        "adcs   %[t2], %[t2], %[u2]\n\t"
        "adcs   %[t3], %[t3], %[u3]\n\t"
        "adc    %[t7], %[t7], xzr\n\t"
        "adds   %[t1], %[t1], %[t4]\n\t"
        "adcs   %[t2], %[t2], %[t5]\n\t"
        "adcs   %[t3], %[t3], %[t6]\n\t"
        "adc    %[t7], %[t7], xzr\n\t"
        "mul    %[t7], %[t7], %[ai]\n\t"
        "adds   %[t0], %[t0], %[t7]\n\t"
        "adcs   %[t1], %[t1], xzr\n\t"
        "adcs   %[t2], %[t2], xzr\n\t"
        "adcs   %[t3], %[t3], xzr\n\t"
        "csel   %[t4], %[ai], xzr, cs\n\t"
        "add    %[t0], %[t0], %[t4]\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3),
          [ai] "=&r"(ai)
        : [a] "r"(a), [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2), [b3] "r"(b3)
        : "cc", "memory"
    );
    r[0] = t0; r[1] = t1; r[2] = t2; r[3] = t3;
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void fe25519_sq(uint64_t *r, const uint64_t *a) {
    uint64_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7;
    uint64_t u0, u1, u2, u3, k;
    __asm__ volatile (
        /* Cross products: a0 * (a1, a2, a3) */
        "mul    %[t1], %[a0], %[a1]\n\t"
        "mul    %[t2], %[a0], %[a2]\n\t"
        "mul    %[t3], %[a0], %[a3]\n\t"
        "umulh  %[u0], %[a0], %[a1]\n\t"
        "umulh  %[u1], %[a0], %[a2]\n\t"
        "umulh  %[t4], %[a0], %[a3]\n\t"
        "adds   %[t2], %[t2], %[u0]\n\t"
        "adcs   %[t3], %[t3], %[u1]\n\t"
        "adc    %[t4], %[t4], xzr\n\t"

        /* += a1 * (a2, a3) * 2^128 */
        "mul    %[u0], %[a1], %[a2]\n\t"
        "mul    %[u1], %[a1], %[a3]\n\t"
        "umulh  %[u2], %[a1], %[a2]\n\t"
        "umulh  %[u3], %[a1], %[a3]\n\t"
        "adds   %[t3], %[t3], %[u0]\n\t"
        "adcs   %[t4], %[t4], %[u1]\n\t"
        "adc    %[t5], xzr, xzr\n\t"
        "adds   %[t4], %[t4], %[u2]\n\t"
        "adc    %[t5], %[t5], %[u3]\n\t"

        /* += a2 * a3 * 2^256 */
        "mul    %[u0], %[a2], %[a3]\n\t"
        "umulh  %[t6], %[a2], %[a3]\n\t"
        "adds   %[t5], %[t5], %[u0]\n\t"
        "adc    %[t6], %[t6], xzr\n\t"

        /* Double cross products -> (t7..t1) */
        "adds   %[t1], %[t1], %[t1]\n\t"
        "adcs   %[t2], %[t2], %[t2]\n\t"
        "adcs   %[t3], %[t3], %[t3]\n\t"
        "adcs   %[t4], %[t4], %[t4]\n\t"
        "adcs   %[t5], %[t5], %[t5]\n\t"
        "adcs   %[t6], %[t6], %[t6]\n\t"
        "adc    %[t7], xzr, xzr\n\t"

        /* Add diagonal squares a0^2..a3^2 in one carry chain */
        "mul    %[t0], %[a0], %[a0]\n\t"
        "umulh  %[u0], %[a0], %[a0]\n\t"
        "mul    %[u1], %[a1], %[a1]\n\t"
        "umulh  %[u2], %[a1], %[a1]\n\t"
        "adds   %[t1], %[t1], %[u0]\n\t"
        "adcs   %[t2], %[t2], %[u1]\n\t"
        "adcs   %[t3], %[t3], %[u2]\n\t"
        "mul    %[u0], %[a2], %[a2]\n\t"
        "umulh  %[u1], %[a2], %[a2]\n\t"
        "mul    %[u2], %[a3], %[a3]\n\t"
        "umulh  %[u3], %[a3], %[a3]\n\t"
        "adcs   %[t4], %[t4], %[u0]\n\t"
        "adcs   %[t5], %[t5], %[u1]\n\t"
        "adcs   %[t6], %[t6], %[u2]\n\t"
        "adc    %[t7], %[t7], %[u3]\n\t"

        /* Reduce mod 2^256 - 38: (t3..t0) += 38 * (t7..t4) */
        "mov    %[k], #38\n\t"
        "mul    %[u0], %[t4], %[k]\n\t"
        "mul    %[u1], %[t5], %[k]\n\t"
        "mul    %[u2], %[t6], %[k]\n\t"
        "mul    %[u3], %[t7], %[k]\n\t"
        "umulh  %[t4], %[t4], %[k]\n\t"
        "umulh  %[t5], %[t5], %[k]\n\t"
        "umulh  %[t6], %[t6], %[k]\n\t"
        "umulh  %[t7], %[t7], %[k]\n\t"
        "adds   %[t0], %[t0], %[u0]\n\t"
        "adcs   %[t1], %[t1], %[u1]\n\t"
        "adcs   %[t2], %[t2], %[u2]\n\t"
        "adcs   %[t3], %[t3], %[u3]\n\t"
        "adc    %[t7], %[t7], xzr\n\t"
        "adds   %[t1], %[t1], %[t4]\n\t"
        "adcs   %[t2], %[t2], %[t5]\n\t"
        "adcs   %[t3], %[t3], %[t6]\n\t"
        "adc    %[t7], %[t7], xzr\n\t"
        "mul    %[t7], %[t7], %[k]\n\t"
        "adds   %[t0], %[t0], %[t7]\n\t"
        "adcs   %[t1], %[t1], xzr\n\t"
        "adcs   %[t2], %[t2], xzr\n\t"
        "adcs   %[t3], %[t3], xzr\n\t"
        "csel   %[t4], %[k], xzr, cs\n\t"
        "add    %[t0], %[t0], %[t4]\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3),
          [k] "=&r"(k)
        : [a0] "r"(a0), [a1] "r"(a1), [a2] "r"(a2), [a3] "r"(a3)
        : "cc"
    );
    r[0] = t0; r[1] = t1; r[2] = t2; r[3] = t3;
}
#define asm_fe25519_sq 1
#else
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void fe25519_sq(uint64_t *r, const uint64_t *a) {
    fe25519_mul(r, a, a);
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

/* ============================================================================
   fe25519_mul121665 / fe25519_mul9 (single mul/umulh chain + *38 fold)
   ============================================================================ */

#if uECC_SUPPORTS_x25519
uECC_MAYBE_UNUSED uECC_NOINLINE
static void arm64_fe25519_mul_small(uint64_t *r, const uint64_t *a, uint64_t k) {
    uint64_t r0, r1, r2, r3, c0, c1, c2, c3;
    __asm__ volatile (
        "ldp    %[r0], %[r1], [%[a]]\n\t"
        "ldp    %[r2], %[r3], [%[a], #16]\n\t"
        "umulh  %[c0], %[r0], %[k]\n\t"
        "mul    %[r0], %[r0], %[k]\n\t"
        "umulh  %[c1], %[r1], %[k]\n\t"
        "mul    %[r1], %[r1], %[k]\n\t"
        "umulh  %[c2], %[r2], %[k]\n\t"
        "mul    %[r2], %[r2], %[k]\n\t"
        "umulh  %[c3], %[r3], %[k]\n\t"
        "mul    %[r3], %[r3], %[k]\n\t"
        "adds   %[r1], %[r1], %[c0]\n\t"
        "adcs   %[r2], %[r2], %[c1]\n\t"
        "adcs   %[r3], %[r3], %[c2]\n\t"
        "adc    %[c3], %[c3], xzr\n\t"
        "mov    %[c0], #38\n\t"
        "mul    %[c3], %[c3], %[c0]\n\t"
        "adds   %[r0], %[r0], %[c3]\n\t"
        "adcs   %[r1], %[r1], xzr\n\t"
        "adcs   %[r2], %[r2], xzr\n\t"
        "adcs   %[r3], %[r3], xzr\n\t"
        "csel   %[c1], %[c0], xzr, cs\n\t"
        "add    %[r0], %[r0], %[c1]\n\t"
        "stp    %[r0], %[r1], [%[r]]\n\t"
        "stp    %[r2], %[r3], [%[r], #16]\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2), [r3] "=&r"(r3),
          [c0] "=&r"(c0), [c1] "=&r"(c1), [c2] "=&r"(c2), [c3] "=&r"(c3)
        : [r] "r"(r), [a] "r"(a), [k] "r"(k)
        : "cc", "memory"
    );
}

uECC_MAYBE_UNUSED
static void fe25519_mul121665(uint64_t *r, const uint64_t *a) {
    arm64_fe25519_mul_small(r, a, 121665ull);
}
#define asm_fe25519_mul121665 1

#if !uECC_X25519_COMB
uECC_MAYBE_UNUSED
static void fe25519_mul9(uint64_t *r, const uint64_t *a) {
    arm64_fe25519_mul_small(r, a, 9ull);
}
#define asm_fe25519_mul9 1
#endif
#endif /* uECC_SUPPORTS_x25519 */

/* ============================================================================
   Branchless AArch64 fe25519_cswap & single-pass fe25519_comb_select
   ============================================================================ */

uECC_MAYBE_UNUSED uECC_NOINLINE
static void fe25519_cswap(uint64_t *a, uint64_t *b, uint64_t swap) {
    uint64_t a0, a1, b0, b1, t0, t1;
    __asm__ volatile (
        "cmp    %[sw], #0\n\t"
        "ldp    %[a0], %[a1], [%[pa]]\n\t"
        "ldp    %[b0], %[b1], [%[pb]]\n\t"
        "csel   %[t0], %[b0], %[a0], ne\n\t"
        "csel   %[t1], %[b1], %[a1], ne\n\t"
        "csel   %[b0], %[a0], %[b0], ne\n\t"
        "csel   %[b1], %[a1], %[b1], ne\n\t"
        "stp    %[t0], %[t1], [%[pa]]\n\t"
        "stp    %[b0], %[b1], [%[pb]]\n\t"
        "ldp    %[a0], %[a1], [%[pa], #16]\n\t"
        "ldp    %[b0], %[b1], [%[pb], #16]\n\t"
        "csel   %[t0], %[b0], %[a0], ne\n\t"
        "csel   %[t1], %[b1], %[a1], ne\n\t"
        "csel   %[b0], %[a0], %[b0], ne\n\t"
        "csel   %[b1], %[a1], %[b1], ne\n\t"
        "stp    %[t0], %[t1], [%[pa], #16]\n\t"
        "stp    %[b0], %[b1], [%[pb], #16]\n\t"
        : [a0] "=&r"(a0), [a1] "=&r"(a1),
          [b0] "=&r"(b0), [b1] "=&r"(b1),
          [t0] "=&r"(t0), [t1] "=&r"(t1)
        : [pa] "r"(a), [pb] "r"(b), [sw] "r"(swap)
        : "cc", "memory"
    );
}
#define asm_fe25519_cswap 1

#if uECC_X25519_COMB && !uECC_ARM64_DESKTOP_TABLES
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void fe25519_comb_select(uint64_t *niels_out,
                                uint64_t *tmp,
                                const uint64_t *tbl,
                                uint8_t idx,
                                uint8_t neg) {
    uint64_t w0, w1, w2, w3, w4, w5, w6, w7, w8, w9, w10, w11;
    uint64_t t0, t1, k;
    const uint64_t *p = tbl;
    uint64_t idx64 = (uint64_t)idx;
    uint64_t neg64 = (uint64_t)neg;
    (void)tmp;
    __asm__ volatile (
        "ldp    %[w0],  %[w1],  [%[p]], #16\n\t"
        "ldp    %[w2],  %[w3],  [%[p]], #16\n\t"
        "ldp    %[w4],  %[w5],  [%[p]], #16\n\t"
        "ldp    %[w6],  %[w7],  [%[p]], #16\n\t"
        "ldp    %[w8],  %[w9],  [%[p]], #16\n\t"
        "ldp    %[w10], %[w11], [%[p]], #16\n\t"
        "mov    %[k], #1\n\t"
        "1:\n\t"
        "cmp    %[k], %[idx]\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[w0],  %[t0], %[w0],  eq\n\t"
        "csel   %[w1],  %[t1], %[w1],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[w2],  %[t0], %[w2],  eq\n\t"
        "csel   %[w3],  %[t1], %[w3],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[w4],  %[t0], %[w4],  eq\n\t"
        "csel   %[w5],  %[t1], %[w5],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[w6],  %[t0], %[w6],  eq\n\t"
        "csel   %[w7],  %[t1], %[w7],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[w8],  %[t0], %[w8],  eq\n\t"
        "csel   %[w9],  %[t1], %[w9],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[w10], %[t0], %[w10], eq\n\t"
        "csel   %[w11], %[t1], %[w11], eq\n\t"
        "add    %[k], %[k], #1\n\t"
        "cmp    %[k], %[pts]\n\t"
        "b.lo   1b\n\t"

        /* Conditionally swap (yp, ym) = (w0..w3, w4..w7) and store */
        "cmp    %[neg], #0\n\t"
        "csel   %[t0], %[w4], %[w0], ne\n\t"
        "csel   %[t1], %[w5], %[w1], ne\n\t"
        "stp    %[t0], %[t1], [%[out], #0]\n\t"
        "csel   %[t0], %[w6], %[w2], ne\n\t"
        "csel   %[t1], %[w7], %[w3], ne\n\t"
        "stp    %[t0], %[t1], [%[out], #16]\n\t"
        "csel   %[t0], %[w0], %[w4], ne\n\t"
        "csel   %[t1], %[w1], %[w5], ne\n\t"
        "stp    %[t0], %[t1], [%[out], #32]\n\t"
        "csel   %[t0], %[w2], %[w6], ne\n\t"
        "csel   %[t1], %[w3], %[w7], ne\n\t"
        "stp    %[t0], %[t1], [%[out], #48]\n\t"

        /* Conditionally negate d2xy = (w8..w11) mod (2^256 - 38) and store */
        "mov    %[w4], #38\n\t"
        "subs   %[w0], xzr, %[w8]\n\t"
        "sbcs   %[w1], xzr, %[w9]\n\t"
        "sbcs   %[w2], xzr, %[w10]\n\t"
        "sbcs   %[w3], xzr, %[w11]\n\t"
        "csel   %[t0], %[w4], xzr, cc\n\t"
        "subs   %[w0], %[w0], %[t0]\n\t"
        "sbcs   %[w1], %[w1], xzr\n\t"
        "sbcs   %[w2], %[w2], xzr\n\t"
        "sbcs   %[w3], %[w3], xzr\n\t"
        "csel   %[t0], %[w4], xzr, cc\n\t"
        "sub    %[w0], %[w0], %[t0]\n\t"
        "cmp    %[neg], #0\n\t"
        "csel   %[w8],  %[w0], %[w8],  ne\n\t"
        "csel   %[w9],  %[w1], %[w9],  ne\n\t"
        "csel   %[w10], %[w2], %[w10], ne\n\t"
        "csel   %[w11], %[w3], %[w11], ne\n\t"
        "stp    %[w8],  %[w9],  [%[out], #64]\n\t"
        "stp    %[w10], %[w11], [%[out], #80]\n\t"
        : [w0] "=&r"(w0), [w1] "=&r"(w1), [w2] "=&r"(w2), [w3] "=&r"(w3),
          [w4] "=&r"(w4), [w5] "=&r"(w5), [w6] "=&r"(w6), [w7] "=&r"(w7),
          [w8] "=&r"(w8), [w9] "=&r"(w9), [w10] "=&r"(w10), [w11] "=&r"(w11),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [k] "=&r"(k), [p] "+&r"(p)
        : [out] "r"(niels_out), [idx] "r"(idx64), [neg] "r"(neg64),
          [pts] "i"(uECC_X25519_COMB_PTS)
        : "cc", "memory"
    );
}
#define asm_fe25519_comb_select 1
#endif /* uECC_X25519_COMB */

#endif /* _UECC_ASM_X25519_ARM64_H_ */
