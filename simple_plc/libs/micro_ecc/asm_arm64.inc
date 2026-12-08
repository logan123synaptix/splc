/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* AArch64 (ARM64, 64-bit word) inline assembly optimizations for micro-ecc.
   Uses baseline ARMv8-A instructions only (ldp/stp, adds/adcs, subs/sbcs,
   mul/umulh, csel, extr, sbfx — no NEON or optional extensions required) and
   pure 64-bit word-aligned memory accesses (100% endian- and alignment-safe).
   All secret-handling primitives are strictly constant-time (zero secret-
   dependent branches or memory addresses).

   Provides:
   - uECC_vli_add / uECC_vli_sub / uECC_vli_modAdd / uECC_vli_modSub (3, 4, 6 words)
   - vli_modHalf (3, 4, 6 words via sbfx + extr)
   - uECC_vli_mult / uECC_vli_square (3, 4, 6 words, zero stack spills)
   - uECC_vli_mont_redc / uECC_vli_mont_mult (4-word and zero-stack 6-word CIOS)
   - Fused field mult/square and fast reduction for secp256r1 (zero-multiply
     Montgomery CIOS), secp256k1 (Crandall), plus native 64-bit fast reduction
     for secp160r1, secp192r1, secp224r1, and secp384r1
   - Constant-time ct_cswap, ct_select_comb_point, and ct_select_ram_point. */

#ifndef _UECC_ASM_ARM64_H_
#define _UECC_ASM_ARM64_H_

#define uECC_ARM64_NEED_3 (uECC_SUPPORTS_160 || uECC_SUPPORTS_192 || uECC_ENABLE_VLI_API)
#define uECC_ARM64_NEED_4 (uECC_SUPPORTS_224 || uECC_SUPPORTS_256 || uECC_ENABLE_VLI_API || uECC_X25519_USE_SAFEGCD)
#define uECC_ARM64_NEED_6 (uECC_SUPPORTS_384 || uECC_ENABLE_VLI_API)

#if uECC_MULTI_CURVE || uECC_ENABLE_VLI_API
    #define uECC_ARM64_MULTI_NOINLINE uECC_CT_NOINLINE
#else
    #define uECC_ARM64_MULTI_NOINLINE
#endif

/* ============================================================================
   Addition and subtraction: uECC_vli_add / uECC_vli_sub (constant-time)
   ============================================================================ */

uECC_ARM64_MULTI_NOINLINE uECC_VLI_MAYBE_UNUSED uECC_VLI_API
uECC_word_t uECC_vli_add(uECC_word_t *result,
                         const uECC_word_t *left,
                         const uECC_word_t *right,
                         wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) {
        uint64_t a0, a1, a2, a3, b0, b1, b2, b3, c;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[l], #0]\n\t"
            "ldp  %[b0], %[b1], [%[r], #0]\n\t"
            "ldp  %[a2], %[a3], [%[l], #16]\n\t"
            "ldp  %[b2], %[b3], [%[r], #16]\n\t"
            "adds %[a0], %[a0], %[b0]\n\t"
            "adcs %[a1], %[a1], %[b1]\n\t"
            "adcs %[a2], %[a2], %[b2]\n\t"
            "adcs %[a3], %[a3], %[b3]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "stp  %[a0], %[a1], [%[res], #0]\n\t"
            "stp  %[a2], %[a3], [%[res], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
              [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2), [b3] "=&r"(b3),
              [c] "=&r"(c)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right)
            : "cc", "memory"
        );
        return c;
    }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) {
        uint64_t a0, a1, a2, a3, a4, a5, b0, b1, b2, b3, b4, b5, c;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[l], #0]\n\t"
            "ldp  %[b0], %[b1], [%[r], #0]\n\t"
            "ldp  %[a2], %[a3], [%[l], #16]\n\t"
            "ldp  %[b2], %[b3], [%[r], #16]\n\t"
            "ldp  %[a4], %[a5], [%[l], #32]\n\t"
            "ldp  %[b4], %[b5], [%[r], #32]\n\t"
            "adds %[a0], %[a0], %[b0]\n\t"
            "adcs %[a1], %[a1], %[b1]\n\t"
            "adcs %[a2], %[a2], %[b2]\n\t"
            "adcs %[a3], %[a3], %[b3]\n\t"
            "adcs %[a4], %[a4], %[b4]\n\t"
            "adcs %[a5], %[a5], %[b5]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "stp  %[a0], %[a1], [%[res], #0]\n\t"
            "stp  %[a2], %[a3], [%[res], #16]\n\t"
            "stp  %[a4], %[a5], [%[res], #32]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [a3] "=&r"(a3), [a4] "=&r"(a4), [a5] "=&r"(a5),
              [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2),
              [b3] "=&r"(b3), [b4] "=&r"(b4), [b5] "=&r"(b5),
              [c] "=&r"(c)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right)
            : "cc", "memory"
        );
        return c;
    }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) {
        uint64_t a0, a1, a2, b0, b1, b2, c;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[l], #0]\n\t"
            "ldr  %[a2], [%[l], #16]\n\t"
            "ldp  %[b0], %[b1], [%[r], #0]\n\t"
            "ldr  %[b2], [%[r], #16]\n\t"
            "adds %[a0], %[a0], %[b0]\n\t"
            "adcs %[a1], %[a1], %[b1]\n\t"
            "adcs %[a2], %[a2], %[b2]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "stp  %[a0], %[a1], [%[res], #0]\n\t"
            "str  %[a2], [%[res], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2),
              [c] "=&r"(c)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right)
            : "cc", "memory"
        );
        return c;
    }
#endif
    {
        uECC_word_t carry = 0;
        wordcount_t i;
        for (i = 0; i < num_words; ++i) {
#if SUPPORTS_INT128
            uECC_dword_t sum = (uECC_dword_t)left[i] + right[i] + carry;
            result[i] = (uECC_word_t)sum;
            carry = (uECC_word_t)(sum >> 64);
#else
            uECC_word_t a = left[i], b = right[i];
            uECC_word_t s1 = a + b;
            uECC_word_t s2 = s1 + carry;
            carry = (uECC_word_t)(s1 < a) + (uECC_word_t)(s2 < s1);
            result[i] = s2;
#endif
        }
        return carry;
    }
}
#define asm_add 1

uECC_ARM64_MULTI_NOINLINE uECC_VLI_MAYBE_UNUSED uECC_VLI_API
uECC_word_t uECC_vli_sub(uECC_word_t *result,
                         const uECC_word_t *left,
                         const uECC_word_t *right,
                         wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) {
        uint64_t a0, a1, a2, a3, b0, b1, b2, b3, bw;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[l], #0]\n\t"
            "ldp  %[b0], %[b1], [%[r], #0]\n\t"
            "ldp  %[a2], %[a3], [%[l], #16]\n\t"
            "ldp  %[b2], %[b3], [%[r], #16]\n\t"
            "subs %[a0], %[a0], %[b0]\n\t"
            "sbcs %[a1], %[a1], %[b1]\n\t"
            "sbcs %[a2], %[a2], %[b2]\n\t"
            "sbcs %[a3], %[a3], %[b3]\n\t"
            "cset %[bw], cc\n\t"
            "stp  %[a0], %[a1], [%[res], #0]\n\t"
            "stp  %[a2], %[a3], [%[res], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
              [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2), [b3] "=&r"(b3),
              [bw] "=&r"(bw)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right)
            : "cc", "memory"
        );
        return bw;
    }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) {
        uint64_t a0, a1, a2, a3, a4, a5, b0, b1, b2, b3, b4, b5, bw;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[l], #0]\n\t"
            "ldp  %[b0], %[b1], [%[r], #0]\n\t"
            "ldp  %[a2], %[a3], [%[l], #16]\n\t"
            "ldp  %[b2], %[b3], [%[r], #16]\n\t"
            "ldp  %[a4], %[a5], [%[l], #32]\n\t"
            "ldp  %[b4], %[b5], [%[r], #32]\n\t"
            "subs %[a0], %[a0], %[b0]\n\t"
            "sbcs %[a1], %[a1], %[b1]\n\t"
            "sbcs %[a2], %[a2], %[b2]\n\t"
            "sbcs %[a3], %[a3], %[b3]\n\t"
            "sbcs %[a4], %[a4], %[b4]\n\t"
            "sbcs %[a5], %[a5], %[b5]\n\t"
            "cset %[bw], cc\n\t"
            "stp  %[a0], %[a1], [%[res], #0]\n\t"
            "stp  %[a2], %[a3], [%[res], #16]\n\t"
            "stp  %[a4], %[a5], [%[res], #32]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [a3] "=&r"(a3), [a4] "=&r"(a4), [a5] "=&r"(a5),
              [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2),
              [b3] "=&r"(b3), [b4] "=&r"(b4), [b5] "=&r"(b5),
              [bw] "=&r"(bw)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right)
            : "cc", "memory"
        );
        return bw;
    }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) {
        uint64_t a0, a1, a2, b0, b1, b2, bw;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[l], #0]\n\t"
            "ldr  %[a2], [%[l], #16]\n\t"
            "ldp  %[b0], %[b1], [%[r], #0]\n\t"
            "ldr  %[b2], [%[r], #16]\n\t"
            "subs %[a0], %[a0], %[b0]\n\t"
            "sbcs %[a1], %[a1], %[b1]\n\t"
            "sbcs %[a2], %[a2], %[b2]\n\t"
            "cset %[bw], cc\n\t"
            "stp  %[a0], %[a1], [%[res], #0]\n\t"
            "str  %[a2], [%[res], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [b0] "=&r"(b0), [b1] "=&r"(b1), [b2] "=&r"(b2),
              [bw] "=&r"(bw)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right)
            : "cc", "memory"
        );
        return bw;
    }
#endif
    {
        uECC_word_t borrow = 0;
        wordcount_t i;
        for (i = 0; i < num_words; ++i) {
#if SUPPORTS_INT128
            uECC_dword_t diff = (uECC_dword_t)left[i] - right[i] - borrow;
            result[i] = (uECC_word_t)diff;
            borrow = (uECC_word_t)(diff >> 64) & 1u;
#else
            uECC_word_t a = left[i], b = right[i];
            uECC_word_t d1 = a - b;
            uECC_word_t d2 = d1 - borrow;
            borrow = (uECC_word_t)(a < b) + (uECC_word_t)(d1 < d2);
            result[i] = d2;
#endif
        }
        return borrow;
    }
}
#define asm_sub 1

/* ============================================================================
   Modular addition, subtraction, and halving (100% branchless constant-time)
   ============================================================================ */

#if uECC_HAS_WEIERSTRASS || uECC_ENABLE_VLI_API

#if uECC_ENABLE_VLI_API
uECC_NOINLINE
#endif
uECC_ARM64_MULTI_NOINLINE uECC_VLI_MAYBE_UNUSED uECC_VLI_API
void uECC_vli_modAdd(uECC_word_t *result,
                     const uECC_word_t *left,
                     const uECC_word_t *right,
                     const uECC_word_t *mod,
                     wordcount_t num_words) {
#if uECC_ENABLE_VLI_API
    if (num_words <= 0 || num_words > uECC_MAX_WORDS) {
        return;
    }
#endif
#if uECC_ARM64_NEED_4
    if (num_words == 4) {
        uint64_t s0, s1, s2, s3, d0, d1, d2, d3, c;
        __asm__ volatile (
            "ldp  %[s0], %[s1], [%[l], #0]\n\t"
            "ldp  %[d0], %[d1], [%[r], #0]\n\t"
            "ldp  %[s2], %[s3], [%[l], #16]\n\t"
            "ldp  %[d2], %[d3], [%[r], #16]\n\t"
            "adds %[s0], %[s0], %[d0]\n\t"
            "adcs %[s1], %[s1], %[d1]\n\t"
            "adcs %[s2], %[s2], %[d2]\n\t"
            "adcs %[s3], %[s3], %[d3]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "ldp  %[d0], %[d1], [%[m], #0]\n\t"
            "ldp  %[d2], %[d3], [%[m], #16]\n\t"
            "subs %[d0], %[s0], %[d0]\n\t"
            "sbcs %[d1], %[s1], %[d1]\n\t"
            "sbcs %[d2], %[s2], %[d2]\n\t"
            "sbcs %[d3], %[s3], %[d3]\n\t"
            "sbcs xzr, %[c], xzr\n\t"
            "csel %[s0], %[d0], %[s0], cs\n\t"
            "csel %[s1], %[d1], %[s1], cs\n\t"
            "csel %[s2], %[d2], %[s2], cs\n\t"
            "csel %[s3], %[d3], %[s3], cs\n\t"
            "stp  %[s0], %[s1], [%[res], #0]\n\t"
            "stp  %[s2], %[s3], [%[res], #16]\n\t"
            : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2), [s3] "=&r"(s3),
              [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2), [d3] "=&r"(d3),
              [c] "=&r"(c)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right), [m] "r"(mod)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) {
        uint64_t s0, s1, s2, s3, s4, s5, d0, d1, d2, d3, d4, d5, c;
        __asm__ volatile (
            "ldp  %[s0], %[s1], [%[l], #0]\n\t"
            "ldp  %[d0], %[d1], [%[r], #0]\n\t"
            "ldp  %[s2], %[s3], [%[l], #16]\n\t"
            "ldp  %[d2], %[d3], [%[r], #16]\n\t"
            "ldp  %[s4], %[s5], [%[l], #32]\n\t"
            "ldp  %[d4], %[d5], [%[r], #32]\n\t"
            "adds %[s0], %[s0], %[d0]\n\t"
            "adcs %[s1], %[s1], %[d1]\n\t"
            "adcs %[s2], %[s2], %[d2]\n\t"
            "adcs %[s3], %[s3], %[d3]\n\t"
            "adcs %[s4], %[s4], %[d4]\n\t"
            "adcs %[s5], %[s5], %[d5]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "ldp  %[d0], %[d1], [%[m], #0]\n\t"
            "ldp  %[d2], %[d3], [%[m], #16]\n\t"
            "ldp  %[d4], %[d5], [%[m], #32]\n\t"
            "subs %[d0], %[s0], %[d0]\n\t"
            "sbcs %[d1], %[s1], %[d1]\n\t"
            "sbcs %[d2], %[s2], %[d2]\n\t"
            "sbcs %[d3], %[s3], %[d3]\n\t"
            "sbcs %[d4], %[s4], %[d4]\n\t"
            "sbcs %[d5], %[s5], %[d5]\n\t"
            "sbcs xzr, %[c], xzr\n\t"
            "csel %[s0], %[d0], %[s0], cs\n\t"
            "csel %[s1], %[d1], %[s1], cs\n\t"
            "csel %[s2], %[d2], %[s2], cs\n\t"
            "csel %[s3], %[d3], %[s3], cs\n\t"
            "csel %[s4], %[d4], %[s4], cs\n\t"
            "csel %[s5], %[d5], %[s5], cs\n\t"
            "stp  %[s0], %[s1], [%[res], #0]\n\t"
            "stp  %[s2], %[s3], [%[res], #16]\n\t"
            "stp  %[s4], %[s5], [%[res], #32]\n\t"
            : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2),
              [s3] "=&r"(s3), [s4] "=&r"(s4), [s5] "=&r"(s5),
              [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2),
              [d3] "=&r"(d3), [d4] "=&r"(d4), [d5] "=&r"(d5),
              [c] "=&r"(c)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right), [m] "r"(mod)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) {
        uint64_t s0, s1, s2, d0, d1, d2, c;
        __asm__ volatile (
            "ldp  %[s0], %[s1], [%[l], #0]\n\t"
            "ldr  %[s2], [%[l], #16]\n\t"
            "ldp  %[d0], %[d1], [%[r], #0]\n\t"
            "ldr  %[d2], [%[r], #16]\n\t"
            "adds %[s0], %[s0], %[d0]\n\t"
            "adcs %[s1], %[s1], %[d1]\n\t"
            "adcs %[s2], %[s2], %[d2]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "ldp  %[d0], %[d1], [%[m], #0]\n\t"
            "ldr  %[d2], [%[m], #16]\n\t"
            "subs %[d0], %[s0], %[d0]\n\t"
            "sbcs %[d1], %[s1], %[d1]\n\t"
            "sbcs %[d2], %[s2], %[d2]\n\t"
            "sbcs xzr, %[c], xzr\n\t"
            "csel %[s0], %[d0], %[s0], cs\n\t"
            "csel %[s1], %[d1], %[s1], cs\n\t"
            "csel %[s2], %[d2], %[s2], cs\n\t"
            "stp  %[s0], %[s1], [%[res], #0]\n\t"
            "str  %[s2], [%[res], #16]\n\t"
            : [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2),
              [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2),
              [c] "=&r"(c)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right), [m] "r"(mod)
            : "cc", "memory"
        );
        return;
    }
#endif
    {
        uECC_word_t tmp[uECC_MAX_WORDS];
        uECC_word_t carry = uECC_vli_add(result, left, right, num_words);
        uECC_word_t borrow = uECC_vli_sub(tmp, result, mod, num_words);
        uECC_word_t mask = (uECC_word_t)0 - (uECC_word_t)(carry | (borrow ^ 1));
        wordcount_t i;
        uECC_BARRIER_R(mask);
        for (i = 0; i < num_words; ++i) {
            result[i] ^= (result[i] ^ tmp[i]) & mask;
        }
    }
}
#define asm_modAdd 1

#if uECC_ENABLE_VLI_API
uECC_NOINLINE
#endif
uECC_ARM64_MULTI_NOINLINE uECC_VLI_MAYBE_UNUSED uECC_VLI_API
void uECC_vli_modSub(uECC_word_t *result,
                     const uECC_word_t *left,
                     const uECC_word_t *right,
                     const uECC_word_t *mod,
                     wordcount_t num_words) {
#if uECC_ENABLE_VLI_API
    if (num_words <= 0 || num_words > uECC_MAX_WORDS) {
        return;
    }
#endif
#if uECC_ARM64_NEED_4
    if (num_words == 4) {
        uint64_t d0, d1, d2, d3, t0, t1, t2, t3, mask;
        __asm__ volatile (
            "ldp  %[d0], %[d1], [%[l], #0]\n\t"
            "ldp  %[t0], %[t1], [%[r], #0]\n\t"
            "ldp  %[d2], %[d3], [%[l], #16]\n\t"
            "ldp  %[t2], %[t3], [%[r], #16]\n\t"
            "subs %[d0], %[d0], %[t0]\n\t"
            "sbcs %[d1], %[d1], %[t1]\n\t"
            "sbcs %[d2], %[d2], %[t2]\n\t"
            "sbcs %[d3], %[d3], %[t3]\n\t"
            "sbc  %[mask], xzr, xzr\n\t"
            "ldp  %[t0], %[t1], [%[m], #0]\n\t"
            "ldp  %[t2], %[t3], [%[m], #16]\n\t"
            "and  %[t0], %[t0], %[mask]\n\t"
            "and  %[t1], %[t1], %[mask]\n\t"
            "and  %[t2], %[t2], %[mask]\n\t"
            "and  %[t3], %[t3], %[mask]\n\t"
            "adds %[d0], %[d0], %[t0]\n\t"
            "adcs %[d1], %[d1], %[t1]\n\t"
            "adcs %[d2], %[d2], %[t2]\n\t"
            "adc  %[d3], %[d3], %[t3]\n\t"
            "stp  %[d0], %[d1], [%[res], #0]\n\t"
            "stp  %[d2], %[d3], [%[res], #16]\n\t"
            : [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2), [d3] "=&r"(d3),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
              [mask] "=&r"(mask)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right), [m] "r"(mod)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) {
        uint64_t d0, d1, d2, d3, d4, d5, t0, t1, t2, t3, t4, t5, mask;
        __asm__ volatile (
            "ldp  %[d0], %[d1], [%[l], #0]\n\t"
            "ldp  %[t0], %[t1], [%[r], #0]\n\t"
            "ldp  %[d2], %[d3], [%[l], #16]\n\t"
            "ldp  %[t2], %[t3], [%[r], #16]\n\t"
            "ldp  %[d4], %[d5], [%[l], #32]\n\t"
            "ldp  %[t4], %[t5], [%[r], #32]\n\t"
            "subs %[d0], %[d0], %[t0]\n\t"
            "sbcs %[d1], %[d1], %[t1]\n\t"
            "sbcs %[d2], %[d2], %[t2]\n\t"
            "sbcs %[d3], %[d3], %[t3]\n\t"
            "sbcs %[d4], %[d4], %[t4]\n\t"
            "sbcs %[d5], %[d5], %[t5]\n\t"
            "sbc  %[mask], xzr, xzr\n\t"
            "ldp  %[t0], %[t1], [%[m], #0]\n\t"
            "ldp  %[t2], %[t3], [%[m], #16]\n\t"
            "ldp  %[t4], %[t5], [%[m], #32]\n\t"
            "and  %[t0], %[t0], %[mask]\n\t"
            "and  %[t1], %[t1], %[mask]\n\t"
            "and  %[t2], %[t2], %[mask]\n\t"
            "and  %[t3], %[t3], %[mask]\n\t"
            "and  %[t4], %[t4], %[mask]\n\t"
            "and  %[t5], %[t5], %[mask]\n\t"
            "adds %[d0], %[d0], %[t0]\n\t"
            "adcs %[d1], %[d1], %[t1]\n\t"
            "adcs %[d2], %[d2], %[t2]\n\t"
            "adcs %[d3], %[d3], %[t3]\n\t"
            "adcs %[d4], %[d4], %[t4]\n\t"
            "adc  %[d5], %[d5], %[t5]\n\t"
            "stp  %[d0], %[d1], [%[res], #0]\n\t"
            "stp  %[d2], %[d3], [%[res], #16]\n\t"
            "stp  %[d4], %[d5], [%[res], #32]\n\t"
            : [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2),
              [d3] "=&r"(d3), [d4] "=&r"(d4), [d5] "=&r"(d5),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
              [t3] "=&r"(t3), [t4] "=&r"(t4), [t5] "=&r"(t5),
              [mask] "=&r"(mask)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right), [m] "r"(mod)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) {
        uint64_t d0, d1, d2, t0, t1, t2, mask;
        __asm__ volatile (
            "ldp  %[d0], %[d1], [%[l], #0]\n\t"
            "ldr  %[d2], [%[l], #16]\n\t"
            "ldp  %[t0], %[t1], [%[r], #0]\n\t"
            "ldr  %[t2], [%[r], #16]\n\t"
            "subs %[d0], %[d0], %[t0]\n\t"
            "sbcs %[d1], %[d1], %[t1]\n\t"
            "sbcs %[d2], %[d2], %[t2]\n\t"
            "sbc  %[mask], xzr, xzr\n\t"
            "ldp  %[t0], %[t1], [%[m], #0]\n\t"
            "ldr  %[t2], [%[m], #16]\n\t"
            "and  %[t0], %[t0], %[mask]\n\t"
            "and  %[t1], %[t1], %[mask]\n\t"
            "and  %[t2], %[t2], %[mask]\n\t"
            "adds %[d0], %[d0], %[t0]\n\t"
            "adcs %[d1], %[d1], %[t1]\n\t"
            "adc  %[d2], %[d2], %[t2]\n\t"
            "stp  %[d0], %[d1], [%[res], #0]\n\t"
            "str  %[d2], [%[res], #16]\n\t"
            : [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
              [mask] "=&r"(mask)
            : [res] "r"(result), [l] "r"(left), [r] "r"(right), [m] "r"(mod)
            : "cc", "memory"
        );
        return;
    }
#endif
    {
        uECC_word_t tmp[uECC_MAX_WORDS];
        uECC_word_t borrow = uECC_vli_sub(result, left, right, num_words);
        uECC_word_t mask = (uECC_word_t)0 - borrow;
        wordcount_t i;
        uECC_vli_add(tmp, result, mod, num_words);
        uECC_BARRIER_R(mask);
        for (i = 0; i < num_words; ++i) {
            result[i] ^= (result[i] ^ tmp[i]) & mask;
        }
    }
}
#define asm_modSub 1

/* Constant-time modular halving: a = a / 2 mod p (a < p, p odd). */
uECC_ARM64_MULTI_NOINLINE uECC_MAYBE_UNUSED
static void vli_modHalf(uECC_word_t *a,
                        uECC_word_t *scratch,
                        const uECC_word_t *p,
                        wordcount_t num_words) {
    (void)scratch;
#if uECC_ARM64_NEED_4
    if (num_words == 4) {
        uint64_t a0, a1, a2, a3, p0, p1, p2, p3, mask, c;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[pa], #0]\n\t"
            "ldp  %[a2], %[a3], [%[pa], #16]\n\t"
            "ldp  %[p0], %[p1], [%[pp], #0]\n\t"
            "ldp  %[p2], %[p3], [%[pp], #16]\n\t"
            "sbfx %[mask], %[a0], #0, #1\n\t"
            "and  %[p0], %[p0], %[mask]\n\t"
            "and  %[p1], %[p1], %[mask]\n\t"
            "and  %[p2], %[p2], %[mask]\n\t"
            "and  %[p3], %[p3], %[mask]\n\t"
            "adds %[a0], %[a0], %[p0]\n\t"
            "adcs %[a1], %[a1], %[p1]\n\t"
            "adcs %[a2], %[a2], %[p2]\n\t"
            "adcs %[a3], %[a3], %[p3]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "extr %[a0], %[a1], %[a0], #1\n\t"
            "extr %[a1], %[a2], %[a1], #1\n\t"
            "extr %[a2], %[a3], %[a2], #1\n\t"
            "extr %[a3], %[c],  %[a3], #1\n\t"
            "stp  %[a0], %[a1], [%[pa], #0]\n\t"
            "stp  %[a2], %[a3], [%[pa], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
              [p0] "=&r"(p0), [p1] "=&r"(p1), [p2] "=&r"(p2), [p3] "=&r"(p3),
              [mask] "=&r"(mask), [c] "=&r"(c)
            : [pa] "r"(a), [pp] "r"(p)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) {
        uint64_t a0, a1, a2, a3, a4, a5, p0, p1, p2, p3, p4, p5, mask, c;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[pa], #0]\n\t"
            "ldp  %[a2], %[a3], [%[pa], #16]\n\t"
            "ldp  %[a4], %[a5], [%[pa], #32]\n\t"
            "ldp  %[p0], %[p1], [%[pp], #0]\n\t"
            "ldp  %[p2], %[p3], [%[pp], #16]\n\t"
            "ldp  %[p4], %[p5], [%[pp], #32]\n\t"
            "sbfx %[mask], %[a0], #0, #1\n\t"
            "and  %[p0], %[p0], %[mask]\n\t"
            "and  %[p1], %[p1], %[mask]\n\t"
            "and  %[p2], %[p2], %[mask]\n\t"
            "and  %[p3], %[p3], %[mask]\n\t"
            "and  %[p4], %[p4], %[mask]\n\t"
            "and  %[p5], %[p5], %[mask]\n\t"
            "adds %[a0], %[a0], %[p0]\n\t"
            "adcs %[a1], %[a1], %[p1]\n\t"
            "adcs %[a2], %[a2], %[p2]\n\t"
            "adcs %[a3], %[a3], %[p3]\n\t"
            "adcs %[a4], %[a4], %[p4]\n\t"
            "adcs %[a5], %[a5], %[p5]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "extr %[a0], %[a1], %[a0], #1\n\t"
            "extr %[a1], %[a2], %[a1], #1\n\t"
            "extr %[a2], %[a3], %[a2], #1\n\t"
            "extr %[a3], %[a4], %[a3], #1\n\t"
            "extr %[a4], %[a5], %[a4], #1\n\t"
            "extr %[a5], %[c],  %[a5], #1\n\t"
            "stp  %[a0], %[a1], [%[pa], #0]\n\t"
            "stp  %[a2], %[a3], [%[pa], #16]\n\t"
            "stp  %[a4], %[a5], [%[pa], #32]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [a3] "=&r"(a3), [a4] "=&r"(a4), [a5] "=&r"(a5),
              [p0] "=&r"(p0), [p1] "=&r"(p1), [p2] "=&r"(p2),
              [p3] "=&r"(p3), [p4] "=&r"(p4), [p5] "=&r"(p5),
              [mask] "=&r"(mask), [c] "=&r"(c)
            : [pa] "r"(a), [pp] "r"(p)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) {
        uint64_t a0, a1, a2, p0, p1, p2, mask, c;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[pa], #0]\n\t"
            "ldr  %[a2], [%[pa], #16]\n\t"
            "ldp  %[p0], %[p1], [%[pp], #0]\n\t"
            "ldr  %[p2], [%[pp], #16]\n\t"
            "sbfx %[mask], %[a0], #0, #1\n\t"
            "and  %[p0], %[p0], %[mask]\n\t"
            "and  %[p1], %[p1], %[mask]\n\t"
            "and  %[p2], %[p2], %[mask]\n\t"
            "adds %[a0], %[a0], %[p0]\n\t"
            "adcs %[a1], %[a1], %[p1]\n\t"
            "adcs %[a2], %[a2], %[p2]\n\t"
            "adc  %[c], xzr, xzr\n\t"
            "extr %[a0], %[a1], %[a0], #1\n\t"
            "extr %[a1], %[a2], %[a1], #1\n\t"
            "extr %[a2], %[c],  %[a2], #1\n\t"
            "stp  %[a0], %[a1], [%[pa], #0]\n\t"
            "str  %[a2], [%[pa], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [p0] "=&r"(p0), [p1] "=&r"(p1), [p2] "=&r"(p2),
              [mask] "=&r"(mask), [c] "=&r"(c)
            : [pa] "r"(a), [pp] "r"(p)
            : "cc", "memory"
        );
        return;
    }
#endif
    {
        uECC_word_t bit = a[0] & 1u;
        uECC_word_t mask, lo, carry, pm;
        wordcount_t i;
        uECC_BARRIER_R(bit);
        mask = (uECC_word_t)0 - bit;
        pm = p[0] & mask;
        lo = a[0] + pm;
        carry = (uECC_word_t)(lo < a[0]);
        for (i = 1; i < num_words; ++i) {
            uECC_word_t s1 = a[i] + carry;
            uECC_word_t c1 = (uECC_word_t)(s1 < a[i]);
            uECC_word_t w = s1 + (p[i] & mask);
            carry = c1 + (uECC_word_t)(w < s1);
            a[i - 1] = (lo >> 1) | (w << 63);
            lo = w;
        }
        a[num_words - 1] = (lo >> 1) | (carry << 63);
    }
}
#define asm_modHalf 1

#endif /* uECC_HAS_WEIERSTRASS || uECC_ENABLE_VLI_API */

/* ============================================================================
   Shared 4x4 multiply & 4-word square asm building blocks (t0..t7 in regs)
   ============================================================================ */

/* Expects b0..b3 preloaded, a pointer in %[a], writes 8-word product to t0..t7.
   Uses temps ai, u0..u3. Total: 18 registers. */
#define ARM64_MUL4_ROW(OFF, W0, W1, W2, W3, W4) \
        "ldr   %[ai], [%[a], #" #OFF "]\n\t" \
        "mul   %[u0], %[ai], %[b0]\n\t" \
        "mul   %[u1], %[ai], %[b1]\n\t" \
        "mul   %[u2], %[ai], %[b2]\n\t" \
        "mul   %[u3], %[ai], %[b3]\n\t" \
        "adds  %[" #W0 "], %[" #W0 "], %[u0]\n\t" \
        "adcs  %[" #W1 "], %[" #W1 "], %[u1]\n\t" \
        "adcs  %[" #W2 "], %[" #W2 "], %[u2]\n\t" \
        "adcs  %[" #W3 "], %[" #W3 "], %[u3]\n\t" \
        "adc   %[" #W4 "], xzr, xzr\n\t" \
        "umulh %[u0], %[ai], %[b0]\n\t" \
        "umulh %[u1], %[ai], %[b1]\n\t" \
        "umulh %[u2], %[ai], %[b2]\n\t" \
        "umulh %[u3], %[ai], %[b3]\n\t" \
        "adds  %[" #W1 "], %[" #W1 "], %[u0]\n\t" \
        "adcs  %[" #W2 "], %[" #W2 "], %[u1]\n\t" \
        "adcs  %[" #W3 "], %[" #W3 "], %[u2]\n\t" \
        "adc   %[" #W4 "], %[" #W4 "], %[u3]\n\t"

#define ARM64_MUL4_TO_REGS \
        "ldr   %[ai], [%[a], #0]\n\t" \
        "mul   %[t0], %[ai], %[b0]\n\t" \
        "umulh %[t1], %[ai], %[b0]\n\t" \
        "mul   %[u0], %[ai], %[b1]\n\t" \
        "umulh %[t2], %[ai], %[b1]\n\t" \
        "adds  %[t1], %[t1], %[u0]\n\t" \
        "mul   %[u0], %[ai], %[b2]\n\t" \
        "umulh %[t3], %[ai], %[b2]\n\t" \
        "adcs  %[t2], %[t2], %[u0]\n\t" \
        "mul   %[u0], %[ai], %[b3]\n\t" \
        "umulh %[t4], %[ai], %[b3]\n\t" \
        "adcs  %[t3], %[t3], %[u0]\n\t" \
        "adc   %[t4], %[t4], xzr\n\t" \
        ARM64_MUL4_ROW(8,  t1, t2, t3, t4, t5) \
        ARM64_MUL4_ROW(16, t2, t3, t4, t5, t6) \
        ARM64_MUL4_ROW(24, t3, t4, t5, t6, t7)

/* Expects a0..a3 preloaded, writes 8-word square to t0..t7.
   Uses temps u0..u3. Total: 16 registers. */
#define ARM64_SQR4_TO_REGS \
        "mul   %[t1], %[a0], %[a1]\n\t" \
        "umulh %[t2], %[a0], %[a1]\n\t" \
        "mul   %[u0], %[a0], %[a2]\n\t" \
        "umulh %[t3], %[a0], %[a2]\n\t" \
        "adds  %[t2], %[t2], %[u0]\n\t" \
        "mul   %[u0], %[a0], %[a3]\n\t" \
        "umulh %[t4], %[a0], %[a3]\n\t" \
        "adcs  %[t3], %[t3], %[u0]\n\t" \
        "adc   %[t4], %[t4], xzr\n\t" \
        "mul   %[u0], %[a1], %[a2]\n\t" \
        "mul   %[u1], %[a1], %[a3]\n\t" \
        "adds  %[t3], %[t3], %[u0]\n\t" \
        "adcs  %[t4], %[t4], %[u1]\n\t" \
        "adc   %[t5], xzr, xzr\n\t" \
        "umulh %[u0], %[a1], %[a2]\n\t" \
        "umulh %[u1], %[a1], %[a3]\n\t" \
        "adds  %[t4], %[t4], %[u0]\n\t" \
        "adc   %[t5], %[t5], %[u1]\n\t" \
        "mul   %[u0], %[a2], %[a3]\n\t" \
        "umulh %[u1], %[a2], %[a3]\n\t" \
        "adds  %[t5], %[t5], %[u0]\n\t" \
        "adc   %[t6], %[u1], xzr\n\t" \
        "adds  %[t1], %[t1], %[t1]\n\t" \
        "adcs  %[t2], %[t2], %[t2]\n\t" \
        "adcs  %[t3], %[t3], %[t3]\n\t" \
        "adcs  %[t4], %[t4], %[t4]\n\t" \
        "adcs  %[t5], %[t5], %[t5]\n\t" \
        "adcs  %[t6], %[t6], %[t6]\n\t" \
        "adc   %[t7], xzr, xzr\n\t" \
        "mul   %[t0], %[a0], %[a0]\n\t" \
        "umulh %[u0], %[a0], %[a0]\n\t" \
        "mul   %[u1], %[a1], %[a1]\n\t" \
        "umulh %[u2], %[a1], %[a1]\n\t" \
        "adds  %[t1], %[t1], %[u0]\n\t" \
        "adcs  %[t2], %[t2], %[u1]\n\t" \
        "adcs  %[t3], %[t3], %[u2]\n\t" \
        "mul   %[u0], %[a2], %[a2]\n\t" \
        "umulh %[u1], %[a2], %[a2]\n\t" \
        "mul   %[u2], %[a3], %[a3]\n\t" \
        "umulh %[u3], %[a3], %[a3]\n\t" \
        "adcs  %[t4], %[t4], %[u0]\n\t" \
        "adcs  %[t5], %[t5], %[u1]\n\t" \
        "adcs  %[t6], %[t6], %[u2]\n\t" \
        "adc   %[t7], %[t7], %[u3]\n\t"

/* ============================================================================
   Multiplication: uECC_vli_mult (3x3, 4x4, 6x6 + general fallback)
   ============================================================================ */

#if uECC_ARM64_NEED_4
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void arm64_mult_4(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, ai, u0, u1, u2, u3;
    __asm__ volatile (
        ARM64_MUL4_TO_REGS
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [ai] "=&r"(ai), [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a] "r"(a), [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2), [b3] "r"(b3)
        : "cc", "memory"
    );
    r[0] = t0; r[1] = t1; r[2] = t2; r[3] = t3;
    r[4] = t4; r[5] = t5; r[6] = t6; r[7] = t7;
}
#endif

#if uECC_ARM64_NEED_6
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void arm64_mult_6(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3], b4 = b[4], b5 = b[5];
    uint64_t w0, w1, w2, w3, w4, w5, ai, u0, u1, u2, u3, u4, u5;
#define ARM64_M6_ROW(OFF, W0, W1, W2, W3, W4, W5) \
        "ldr   %[ai], [%[a], #" #OFF "]\n\t" \
        "mul   %[u0], %[ai], %[b0]\n\t" \
        "mul   %[u1], %[ai], %[b1]\n\t" \
        "mul   %[u2], %[ai], %[b2]\n\t" \
        "mul   %[u3], %[ai], %[b3]\n\t" \
        "mul   %[u4], %[ai], %[b4]\n\t" \
        "mul   %[u5], %[ai], %[b5]\n\t" \
        "adds  %[" #W0 "], %[" #W0 "], %[u0]\n\t" \
        "str   %[" #W0 "], [%[r], #" #OFF "]\n\t" \
        "adcs  %[" #W1 "], %[" #W1 "], %[u1]\n\t" \
        "adcs  %[" #W2 "], %[" #W2 "], %[u2]\n\t" \
        "adcs  %[" #W3 "], %[" #W3 "], %[u3]\n\t" \
        "adcs  %[" #W4 "], %[" #W4 "], %[u4]\n\t" \
        "adcs  %[" #W5 "], %[" #W5 "], %[u5]\n\t" \
        "adc   %[" #W0 "], xzr, xzr\n\t" \
        "umulh %[u0], %[ai], %[b0]\n\t" \
        "umulh %[u1], %[ai], %[b1]\n\t" \
        "umulh %[u2], %[ai], %[b2]\n\t" \
        "umulh %[u3], %[ai], %[b3]\n\t" \
        "umulh %[u4], %[ai], %[b4]\n\t" \
        "umulh %[u5], %[ai], %[b5]\n\t" \
        "adds  %[" #W1 "], %[" #W1 "], %[u0]\n\t" \
        "adcs  %[" #W2 "], %[" #W2 "], %[u1]\n\t" \
        "adcs  %[" #W3 "], %[" #W3 "], %[u2]\n\t" \
        "adcs  %[" #W4 "], %[" #W4 "], %[u3]\n\t" \
        "adcs  %[" #W5 "], %[" #W5 "], %[u4]\n\t" \
        "adc   %[" #W0 "], %[" #W0 "], %[u5]\n\t"
    __asm__ volatile (
        "ldr   %[ai], [%[a], #0]\n\t"
        "mul   %[u0], %[ai], %[b0]\n\t"
        "str   %[u0], [%[r], #0]\n\t"
        "umulh %[w0], %[ai], %[b0]\n\t"
        "mul   %[u0], %[ai], %[b1]\n\t"
        "umulh %[w1], %[ai], %[b1]\n\t"
        "adds  %[w0], %[w0], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b2]\n\t"
        "umulh %[w2], %[ai], %[b2]\n\t"
        "adcs  %[w1], %[w1], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b3]\n\t"
        "umulh %[w3], %[ai], %[b3]\n\t"
        "adcs  %[w2], %[w2], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b4]\n\t"
        "umulh %[w4], %[ai], %[b4]\n\t"
        "adcs  %[w3], %[w3], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b5]\n\t"
        "umulh %[w5], %[ai], %[b5]\n\t"
        "adcs  %[w4], %[w4], %[u0]\n\t"
        "adc   %[w5], %[w5], xzr\n\t"
        ARM64_M6_ROW(8,  w0, w1, w2, w3, w4, w5)
        ARM64_M6_ROW(16, w1, w2, w3, w4, w5, w0)
        ARM64_M6_ROW(24, w2, w3, w4, w5, w0, w1)
        ARM64_M6_ROW(32, w3, w4, w5, w0, w1, w2)
        ARM64_M6_ROW(40, w4, w5, w0, w1, w2, w3)
        "stp   %[w5], %[w0], [%[r], #48]\n\t"
        "stp   %[w1], %[w2], [%[r], #64]\n\t"
        "stp   %[w3], %[w4], [%[r], #80]\n\t"
        : [w0] "=&r"(w0), [w1] "=&r"(w1), [w2] "=&r"(w2),
          [w3] "=&r"(w3), [w4] "=&r"(w4), [w5] "=&r"(w5),
          [ai] "=&r"(ai),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2),
          [u3] "=&r"(u3), [u4] "=&r"(u4), [u5] "=&r"(u5)
        : [r] "r"(r), [a] "r"(a),
          [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2),
          [b3] "r"(b3), [b4] "r"(b4), [b5] "r"(b5)
        : "cc", "memory"
    );
#undef ARM64_M6_ROW
}
#endif

#if uECC_ARM64_NEED_3
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void arm64_mult_3(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t b0 = b[0], b1 = b[1], b2 = b[2];
    uint64_t t0, t1, t2, t3, t4, t5, ai, u0, u1, u2;
    __asm__ volatile (
        "ldr   %[ai], [%[a], #0]\n\t"
        "mul   %[t0], %[ai], %[b0]\n\t"
        "umulh %[t1], %[ai], %[b0]\n\t"
        "mul   %[u0], %[ai], %[b1]\n\t"
        "umulh %[t2], %[ai], %[b1]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b2]\n\t"
        "umulh %[t3], %[ai], %[b2]\n\t"
        "adcs  %[t2], %[t2], %[u0]\n\t"
        "adc   %[t3], %[t3], xzr\n\t"

        "ldr   %[ai], [%[a], #8]\n\t"
        "mul   %[u0], %[ai], %[b0]\n\t"
        "mul   %[u1], %[ai], %[b1]\n\t"
        "mul   %[u2], %[ai], %[b2]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "adcs  %[t2], %[t2], %[u1]\n\t"
        "adcs  %[t3], %[t3], %[u2]\n\t"
        "adc   %[t4], xzr, xzr\n\t"
        "umulh %[u0], %[ai], %[b0]\n\t"
        "umulh %[u1], %[ai], %[b1]\n\t"
        "umulh %[u2], %[ai], %[b2]\n\t"
        "adds  %[t2], %[t2], %[u0]\n\t"
        "adcs  %[t3], %[t3], %[u1]\n\t"
        "adc   %[t4], %[t4], %[u2]\n\t"

        "ldr   %[ai], [%[a], #16]\n\t"
        "mul   %[u0], %[ai], %[b0]\n\t"
        "mul   %[u1], %[ai], %[b1]\n\t"
        "mul   %[u2], %[ai], %[b2]\n\t"
        "adds  %[t2], %[t2], %[u0]\n\t"
        "adcs  %[t3], %[t3], %[u1]\n\t"
        "adcs  %[t4], %[t4], %[u2]\n\t"
        "adc   %[t5], xzr, xzr\n\t"
        "umulh %[u0], %[ai], %[b0]\n\t"
        "umulh %[u1], %[ai], %[b1]\n\t"
        "umulh %[u2], %[ai], %[b2]\n\t"
        "adds  %[t3], %[t3], %[u0]\n\t"
        "adcs  %[t4], %[t4], %[u1]\n\t"
        "adc   %[t5], %[t5], %[u2]\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
          [t3] "=&r"(t3), [t4] "=&r"(t4), [t5] "=&r"(t5),
          [ai] "=&r"(ai), [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2)
        : [a] "r"(a), [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2)
        : "cc", "memory"
    );
    r[0] = t0; r[1] = t1; r[2] = t2; r[3] = t3; r[4] = t4; r[5] = t5;
}
#endif

uECC_VLI_MAYBE_UNUSED uECC_VLI_API
void uECC_vli_mult(uECC_word_t *result,
                   const uECC_word_t *left,
                   const uECC_word_t *right,
                   wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) { arm64_mult_4(result, left, right); return; }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) { arm64_mult_6(result, left, right); return; }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) { arm64_mult_3(result, left, right); return; }
#endif
    {
        int i, j;
#if uECC_ENABLE_VLI_API
        if (num_words <= 0) { return; }
#endif
        for (i = 0; i < num_words * 2; ++i) { result[i] = 0; }
        for (i = 0; i < num_words; ++i) {
            uint64_t carry = 0;
            uint64_t ai = left[i];
            for (j = 0; j < num_words; ++j) {
                uint64_t lo, hi, bj = right[j];
                __asm__ (
                    "mul   %[lo], %[ai], %[bj]\n\t"
                    "umulh %[hi], %[ai], %[bj]\n\t"
                    : [lo] "=&r"(lo), [hi] "=&r"(hi)
                    : [ai] "r"(ai), [bj] "r"(bj)
                );
                {
                    uint64_t s1 = result[i + j] + lo;
                    uint64_t c1 = (s1 < lo);
                    uint64_t s2 = s1 + carry;
                    uint64_t c2 = (s2 < carry);
                    result[i + j] = s2;
                    carry = hi + c1 + c2;
                }
            }
            result[i + num_words] = carry;
        }
    }
}
#define asm_mult 1

/* ============================================================================
   Squaring: uECC_vli_square (3, 4, 6-word + general fallback)
   ============================================================================ */

#if uECC_SQUARE_FUNC

#if uECC_ARM64_NEED_4
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void arm64_square_4(uint64_t *r, const uint64_t *a) {
    uint64_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, u0, u1, u2, u3;
    __asm__ volatile (
        ARM64_SQR4_TO_REGS
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a0] "r"(a0), [a1] "r"(a1), [a2] "r"(a2), [a3] "r"(a3)
        : "cc"
    );
    r[0] = t0; r[1] = t1; r[2] = t2; r[3] = t3;
    r[4] = t4; r[5] = t5; r[6] = t6; r[7] = t7;
}
#endif

#if uECC_ARM64_NEED_6
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void arm64_square_6(uint64_t *r, const uint64_t *a) {
    uint64_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3], a4 = a[4], a5 = a[5];
    uint64_t t1, t2, t3, t4, t5, t6, t7, t8, t9, t10;
    uint64_t u0, u1, u2, u3;
    __asm__ volatile (
        /* Off-diagonal row 0: a0 * a[1..5] -> t1..t6 */
        "mul   %[t1], %[a0], %[a1]\n\t"
        "umulh %[t2], %[a0], %[a1]\n\t"
        "mul   %[u0], %[a0], %[a2]\n\t"
        "umulh %[t3], %[a0], %[a2]\n\t"
        "adds  %[t2], %[t2], %[u0]\n\t"
        "mul   %[u0], %[a0], %[a3]\n\t"
        "umulh %[t4], %[a0], %[a3]\n\t"
        "adcs  %[t3], %[t3], %[u0]\n\t"
        "mul   %[u0], %[a0], %[a4]\n\t"
        "umulh %[t5], %[a0], %[a4]\n\t"
        "adcs  %[t4], %[t4], %[u0]\n\t"
        "mul   %[u0], %[a0], %[a5]\n\t"
        "umulh %[t6], %[a0], %[a5]\n\t"
        "adcs  %[t5], %[t5], %[u0]\n\t"
        "adc   %[t6], %[t6], xzr\n\t"

        /* Row 1: a1 * a[2..5] -> t3..t7 */
        "mul   %[u0], %[a1], %[a2]\n\t"
        "mul   %[u1], %[a1], %[a3]\n\t"
        "mul   %[u2], %[a1], %[a4]\n\t"
        "mul   %[u3], %[a1], %[a5]\n\t"
        "adds  %[t3], %[t3], %[u0]\n\t"
        "adcs  %[t4], %[t4], %[u1]\n\t"
        "adcs  %[t5], %[t5], %[u2]\n\t"
        "adcs  %[t6], %[t6], %[u3]\n\t"
        "adc   %[t7], xzr, xzr\n\t"
        "umulh %[u0], %[a1], %[a2]\n\t"
        "umulh %[u1], %[a1], %[a3]\n\t"
        "umulh %[u2], %[a1], %[a4]\n\t"
        "umulh %[u3], %[a1], %[a5]\n\t"
        "adds  %[t4], %[t4], %[u0]\n\t"
        "adcs  %[t5], %[t5], %[u1]\n\t"
        "adcs  %[t6], %[t6], %[u2]\n\t"
        "adc   %[t7], %[t7], %[u3]\n\t"

        /* Row 2: a2 * a[3..5] -> t5..t8 */
        "mul   %[u0], %[a2], %[a3]\n\t"
        "mul   %[u1], %[a2], %[a4]\n\t"
        "mul   %[u2], %[a2], %[a5]\n\t"
        "adds  %[t5], %[t5], %[u0]\n\t"
        "adcs  %[t6], %[t6], %[u1]\n\t"
        "adcs  %[t7], %[t7], %[u2]\n\t"
        "adc   %[t8], xzr, xzr\n\t"
        "umulh %[u0], %[a2], %[a3]\n\t"
        "umulh %[u1], %[a2], %[a4]\n\t"
        "umulh %[u2], %[a2], %[a5]\n\t"
        "adds  %[t6], %[t6], %[u0]\n\t"
        "adcs  %[t7], %[t7], %[u1]\n\t"
        "adc   %[t8], %[t8], %[u2]\n\t"

        /* Row 3: a3 * a[4..5] -> t7..t9 */
        "mul   %[u0], %[a3], %[a4]\n\t"
        "mul   %[u1], %[a3], %[a5]\n\t"
        "adds  %[t7], %[t7], %[u0]\n\t"
        "adcs  %[t8], %[t8], %[u1]\n\t"
        "adc   %[t9], xzr, xzr\n\t"
        "umulh %[u0], %[a3], %[a4]\n\t"
        "umulh %[u1], %[a3], %[a5]\n\t"
        "adds  %[t8], %[t8], %[u0]\n\t"
        "adc   %[t9], %[t9], %[u1]\n\t"

        /* Row 4: a4 * a5 -> t9..t10 */
        "mul   %[u0], %[a4], %[a5]\n\t"
        "umulh %[u1], %[a4], %[a5]\n\t"
        "adds  %[t9], %[t9], %[u0]\n\t"
        "adc   %[t10], %[u1], xzr\n\t"

        /* Double off-diagonal terms into (t1..t10, u3=t11) */
        "adds  %[t1],  %[t1],  %[t1]\n\t"
        "adcs  %[t2],  %[t2],  %[t2]\n\t"
        "adcs  %[t3],  %[t3],  %[t3]\n\t"
        "adcs  %[t4],  %[t4],  %[t4]\n\t"
        "adcs  %[t5],  %[t5],  %[t5]\n\t"
        "adcs  %[t6],  %[t6],  %[t6]\n\t"
        "adcs  %[t7],  %[t7],  %[t7]\n\t"
        "adcs  %[t8],  %[t8],  %[t8]\n\t"
        "adcs  %[t9],  %[t9],  %[t9]\n\t"
        "adcs  %[t10], %[t10], %[t10]\n\t"
        "adc   %[u3],  xzr,    xzr\n\t"

        /* Add diagonal squares a0^2..a5^2 (u2=t0, u3=t11) */
        "mul   %[u2], %[a0], %[a0]\n\t"
        "umulh %[u0], %[a0], %[a0]\n\t"
        "mul   %[u1], %[a1], %[a1]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "adcs  %[t2], %[t2], %[u1]\n\t"
        "umulh %[u0], %[a1], %[a1]\n\t"
        "mul   %[u1], %[a2], %[a2]\n\t"
        "adcs  %[t3], %[t3], %[u0]\n\t"
        "adcs  %[t4], %[t4], %[u1]\n\t"
        "umulh %[u0], %[a2], %[a2]\n\t"
        "mul   %[u1], %[a3], %[a3]\n\t"
        "adcs  %[t5], %[t5], %[u0]\n\t"
        "adcs  %[t6], %[t6], %[u1]\n\t"
        "umulh %[u0], %[a3], %[a3]\n\t"
        "mul   %[u1], %[a4], %[a4]\n\t"
        "adcs  %[t7], %[t7], %[u0]\n\t"
        "adcs  %[t8], %[t8], %[u1]\n\t"
        "umulh %[u0], %[a4], %[a4]\n\t"
        "mul   %[u1], %[a5], %[a5]\n\t"
        "adcs  %[t9], %[t9], %[u0]\n\t"
        "adcs  %[t10], %[t10], %[u1]\n\t"
        "umulh %[u0], %[a5], %[a5]\n\t"
        "adc   %[u3], %[u3], %[u0]\n\t"

        "stp   %[u2], %[t1],  [%[r], #0]\n\t"
        "stp   %[t2], %[t3],  [%[r], #16]\n\t"
        "stp   %[t4], %[t5],  [%[r], #32]\n\t"
        "stp   %[t6], %[t7],  [%[r], #48]\n\t"
        "stp   %[t8], %[t9],  [%[r], #64]\n\t"
        "stp   %[t10], %[u3], [%[r], #80]\n\t"
        : [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3), [t4] "=&r"(t4),
          [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7), [t8] "=&r"(t8),
          [t9] "=&r"(t9), [t10] "=&r"(t10),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [r] "r"(r),
          [a0] "r"(a0), [a1] "r"(a1), [a2] "r"(a2),
          [a3] "r"(a3), [a4] "r"(a4), [a5] "r"(a5)
        : "cc", "memory"
    );
}
#endif

#if uECC_ARM64_NEED_3
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void arm64_square_3(uint64_t *r, const uint64_t *a) {
    uint64_t a0 = a[0], a1 = a[1], a2 = a[2];
    uint64_t t0, t1, t2, t3, t4, t5, u0, u1;
    __asm__ volatile (
        "mul   %[t1], %[a0], %[a1]\n\t"
        "umulh %[t2], %[a0], %[a1]\n\t"
        "mul   %[u0], %[a0], %[a2]\n\t"
        "umulh %[t3], %[a0], %[a2]\n\t"
        "adds  %[t2], %[t2], %[u0]\n\t"
        "adc   %[t3], %[t3], xzr\n\t"
        "mul   %[u0], %[a1], %[a2]\n\t"
        "umulh %[u1], %[a1], %[a2]\n\t"
        "adds  %[t3], %[t3], %[u0]\n\t"
        "adc   %[t4], %[u1], xzr\n\t"
        "adds  %[t1], %[t1], %[t1]\n\t"
        "adcs  %[t2], %[t2], %[t2]\n\t"
        "adcs  %[t3], %[t3], %[t3]\n\t"
        "adcs  %[t4], %[t4], %[t4]\n\t"
        "adc   %[t5], xzr, xzr\n\t"
        "mul   %[t0], %[a0], %[a0]\n\t"
        "umulh %[u0], %[a0], %[a0]\n\t"
        "mul   %[u1], %[a1], %[a1]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "adcs  %[t2], %[t2], %[u1]\n\t"
        "umulh %[u0], %[a1], %[a1]\n\t"
        "mul   %[u1], %[a2], %[a2]\n\t"
        "adcs  %[t3], %[t3], %[u0]\n\t"
        "adcs  %[t4], %[t4], %[u1]\n\t"
        "umulh %[u0], %[a2], %[a2]\n\t"
        "adc   %[t5], %[t5], %[u0]\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
          [t3] "=&r"(t3), [t4] "=&r"(t4), [t5] "=&r"(t5),
          [u0] "=&r"(u0), [u1] "=&r"(u1)
        : [a0] "r"(a0), [a1] "r"(a1), [a2] "r"(a2)
        : "cc"
    );
    r[0] = t0; r[1] = t1; r[2] = t2; r[3] = t3; r[4] = t4; r[5] = t5;
}
#endif

uECC_VLI_MAYBE_UNUSED uECC_VLI_API
void uECC_vli_square(uECC_word_t *result,
                     const uECC_word_t *left,
                     wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) { arm64_square_4(result, left); return; }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) { arm64_square_6(result, left); return; }
#endif
#if uECC_ARM64_NEED_3
    if (num_words == 3) { arm64_square_3(result, left); return; }
#endif
    uECC_vli_mult(result, left, left, num_words);
}
#define asm_square 1

#endif /* uECC_SQUARE_FUNC */

/* ============================================================================
   Montgomery multiplication & reduction: Brainpool P256r1 (4w) & P384r1 (6w CIOS)
   ============================================================================ */

#if uECC_USE_MONT_REDC

#if uECC_ARM64_NEED_4
#if !(uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL)
uECC_MAYBE_UNUSED
uECC_CT_NOINLINE static void arm64_mont_redc_4(uint64_t *result,
                              const uint64_t *product,
                              const uint64_t *mod,
                              uint64_t m0inv) {
    uECC_BARRIER_R(mod);
    uint64_t m0 = mod[0], m1 = mod[1], m2 = mod[2], m3 = mod[3];
    uint64_t t0, t1, t2, t3, top, c, q, u0, u1, u2, u3;
#define ARM64_MR4_STEP(OFF, U0, U1, U2, U3) \
        "mul   %[q], %[" #U0 "], %[m0inv]\n\t" \
        "mul   %[u0], %[q], %[m0]\n\t" \
        "mul   %[u1], %[q], %[m1]\n\t" \
        "mul   %[u2], %[q], %[m2]\n\t" \
        "mul   %[u3], %[q], %[m3]\n\t" \
        "cmn   %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adc   %[c], xzr, xzr\n\t" \
        "add   %[c], %[c], %[top]\n\t" \
        "umulh %[u0], %[q], %[m0]\n\t" \
        "umulh %[u1], %[q], %[m1]\n\t" \
        "umulh %[u2], %[q], %[m2]\n\t" \
        "umulh %[u3], %[q], %[m3]\n\t" \
        "ldr   %[" #U0 "], [%[p], #" #OFF "]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U0 "], %[" #U0 "], %[u3]\n\t" \
        "adc   %[top], xzr, xzr\n\t" \
        "adds  %[" #U0 "], %[" #U0 "], %[c]\n\t" \
        "adc   %[top], %[top], xzr\n\t"
    __asm__ volatile (
        "ldp   %[t0], %[t1], [%[p], #0]\n\t"
        "ldp   %[t2], %[t3], [%[p], #16]\n\t"
        "mov   %[top], xzr\n\t"
        ARM64_MR4_STEP(32, t0, t1, t2, t3)
        ARM64_MR4_STEP(40, t1, t2, t3, t0)
        ARM64_MR4_STEP(48, t2, t3, t0, t1)
        ARM64_MR4_STEP(56, t3, t0, t1, t2)
        "subs  %[u0], %[t0], %[m0]\n\t"
        "sbcs  %[u1], %[t1], %[m1]\n\t"
        "sbcs  %[u2], %[t2], %[m2]\n\t"
        "sbcs  %[u3], %[t3], %[m3]\n\t"
        "sbcs  xzr, %[top], xzr\n\t"
        "csel  %[t0], %[u0], %[t0], cs\n\t"
        "csel  %[t1], %[u1], %[t1], cs\n\t"
        "csel  %[t2], %[u2], %[t2], cs\n\t"
        "csel  %[t3], %[u3], %[t3], cs\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [top] "=&r"(top), [c] "=&r"(c), [q] "=&r"(q),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [p] "r"(product), [m0inv] "r"(m0inv),
          [m0] "r"(m0), [m1] "r"(m1), [m2] "r"(m2), [m3] "r"(m3)
        : "cc", "memory"
    );
#undef ARM64_MR4_STEP
    result[0] = t0; result[1] = t1; result[2] = t2; result[3] = t3;
}
#endif /* !(uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL) */

uECC_MAYBE_UNUSED
uECC_CT_NOINLINE static void arm64_mont_mult_4(uint64_t *result,
                              const uint64_t *a,
                              const uint64_t *b,
                              const uint64_t *mod,
                              uint64_t m0inv) {
    uint64_t b0 = b[0], b1 = b[1], b2 = b[2], b3 = b[3];
    uECC_BARRIER_R(mod);
    uint64_t m0 = mod[0], m1 = mod[1], m2 = mod[2], m3 = mod[3];
    uint64_t t0, t1, t2, t3, t4, top, q, u0, u1, u2, u3;
#define ARM64_MM4_RED(U0, U1, U2, U3, U4, TOP) \
        "mul   %[q], %[" #U0 "], %[m0inv]\n\t" \
        "mul   %[u0], %[q], %[m0]\n\t" \
        "mul   %[u1], %[q], %[m1]\n\t" \
        "mul   %[u2], %[q], %[m2]\n\t" \
        "mul   %[u3], %[q], %[m3]\n\t" \
        "cmn   %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], xzr\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t" \
        "umulh %[u0], %[q], %[m0]\n\t" \
        "umulh %[u1], %[q], %[m1]\n\t" \
        "umulh %[u2], %[q], %[m2]\n\t" \
        "umulh %[u3], %[q], %[m3]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t"
#define ARM64_MM4_STEP(OFF, U0, U1, U2, U3, U4, TOP) \
        "ldr   %[q], [%[a], #" #OFF "]\n\t" \
        "mul   %[u0], %[q], %[b0]\n\t" \
        "mul   %[u1], %[q], %[b1]\n\t" \
        "mul   %[u2], %[q], %[b2]\n\t" \
        "mul   %[u3], %[q], %[b3]\n\t" \
        "adds  %[" #U0 "], %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], xzr\n\t" \
        "adc   %[" #TOP "], xzr, xzr\n\t" \
        "umulh %[u0], %[q], %[b0]\n\t" \
        "umulh %[u1], %[q], %[b1]\n\t" \
        "umulh %[u2], %[q], %[b2]\n\t" \
        "umulh %[u3], %[q], %[b3]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t" \
        ARM64_MM4_RED(U0, U1, U2, U3, U4, TOP)
    __asm__ volatile (
        "ldr   %[q], [%[a], #0]\n\t"
        "mul   %[t0], %[q], %[b0]\n\t"
        "umulh %[t1], %[q], %[b0]\n\t"
        "mul   %[u0], %[q], %[b1]\n\t"
        "umulh %[t2], %[q], %[b1]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "mul   %[u0], %[q], %[b2]\n\t"
        "umulh %[t3], %[q], %[b2]\n\t"
        "adcs  %[t2], %[t2], %[u0]\n\t"
        "mul   %[u0], %[q], %[b3]\n\t"
        "umulh %[t4], %[q], %[b3]\n\t"
        "adcs  %[t3], %[t3], %[u0]\n\t"
        "adc   %[t4], %[t4], xzr\n\t"
        "mov   %[top], xzr\n\t"
        ARM64_MM4_RED(t0, t1, t2, t3, t4, top)
        ARM64_MM4_STEP(8,  t1, t2, t3, t4, top, t0)
        ARM64_MM4_STEP(16, t2, t3, t4, top, t0, t1)
        ARM64_MM4_STEP(24, t3, t4, top, t0, t1, t2)
        "subs  %[u0], %[t4],  %[m0]\n\t"
        "sbcs  %[u1], %[top], %[m1]\n\t"
        "sbcs  %[u2], %[t0],  %[m2]\n\t"
        "sbcs  %[u3], %[t1],  %[m3]\n\t"
        "sbcs  xzr, %[t2], xzr\n\t"
        "csel  %[t4],  %[u0], %[t4],  cs\n\t"
        "csel  %[top], %[u1], %[top], cs\n\t"
        "csel  %[t0],  %[u2], %[t0],  cs\n\t"
        "csel  %[t1],  %[u3], %[t1],  cs\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
          [t3] "=&r"(t3), [t4] "=&r"(t4), [top] "=&r"(top), [q] "=&r"(q),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a] "r"(a), [m0inv] "r"(m0inv),
          [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2), [b3] "r"(b3),
          [m0] "r"(m0), [m1] "r"(m1), [m2] "r"(m2), [m3] "r"(m3)
        : "cc", "memory"
    );
#undef ARM64_MM4_RED
#undef ARM64_MM4_STEP
    result[0] = t4; result[1] = top; result[2] = t0; result[3] = t1;
}
#if uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL
#define asm_arm64_mont_mult_4_only 1
#endif
#endif /* uECC_ARM64_NEED_4 */

#if uECC_ARM64_NEED_6
#if !(uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL)
uECC_MAYBE_UNUSED
uECC_CT_NOINLINE static void arm64_mont_redc_6(uint64_t *result,
                              const uint64_t *product,
                              const uint64_t *mod,
                              uint64_t m0inv) {
    uint64_t t0, t1, t2, t3, t4, t5, top, c, q;
    uint64_t u0, u1, u2, u3, u4, u5;
#define ARM64_MR6_STEP(OFF, U0, U1, U2, U3, U4, U5) \
        "mul   %[q], %[" #U0 "], %[m0inv]\n\t" \
        "ldp   %[u0], %[u1], [%[m], #0]\n\t" \
        "ldp   %[u2], %[u3], [%[m], #16]\n\t" \
        "ldp   %[u4], %[u5], [%[m], #32]\n\t" \
        "mul   %[u0], %[q], %[u0]\n\t" \
        "mul   %[u1], %[q], %[u1]\n\t" \
        "mul   %[u2], %[q], %[u2]\n\t" \
        "mul   %[u3], %[q], %[u3]\n\t" \
        "mul   %[u4], %[q], %[u4]\n\t" \
        "mul   %[u5], %[q], %[u5]\n\t" \
        "cmn   %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u4]\n\t" \
        "adcs  %[" #U5 "], %[" #U5 "], %[u5]\n\t" \
        "adc   %[c], xzr, xzr\n\t" \
        "add   %[c], %[c], %[top]\n\t" \
        "ldp   %[u0], %[u1], [%[m], #0]\n\t" \
        "ldp   %[u2], %[u3], [%[m], #16]\n\t" \
        "ldp   %[u4], %[u5], [%[m], #32]\n\t" \
        "umulh %[u0], %[q], %[u0]\n\t" \
        "umulh %[u1], %[q], %[u1]\n\t" \
        "umulh %[u2], %[q], %[u2]\n\t" \
        "umulh %[u3], %[q], %[u3]\n\t" \
        "umulh %[u4], %[q], %[u4]\n\t" \
        "umulh %[u5], %[q], %[u5]\n\t" \
        "ldr   %[" #U0 "], [%[p], #" #OFF "]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adcs  %[" #U5 "], %[" #U5 "], %[u4]\n\t" \
        "adcs  %[" #U0 "], %[" #U0 "], %[u5]\n\t" \
        "adc   %[top], xzr, xzr\n\t" \
        "adds  %[" #U0 "], %[" #U0 "], %[c]\n\t" \
        "adc   %[top], %[top], xzr\n\t"
    __asm__ volatile (
        "ldp   %[t0], %[t1], [%[p], #0]\n\t"
        "ldp   %[t2], %[t3], [%[p], #16]\n\t"
        "ldp   %[t4], %[t5], [%[p], #32]\n\t"
        "mov   %[top], xzr\n\t"
        ARM64_MR6_STEP(48, t0, t1, t2, t3, t4, t5)
        ARM64_MR6_STEP(56, t1, t2, t3, t4, t5, t0)
        ARM64_MR6_STEP(64, t2, t3, t4, t5, t0, t1)
        ARM64_MR6_STEP(72, t3, t4, t5, t0, t1, t2)
        ARM64_MR6_STEP(80, t4, t5, t0, t1, t2, t3)
        ARM64_MR6_STEP(88, t5, t0, t1, t2, t3, t4)
        "ldp   %[u0], %[u1], [%[m], #0]\n\t"
        "ldp   %[u2], %[u3], [%[m], #16]\n\t"
        "ldp   %[u4], %[u5], [%[m], #32]\n\t"
        "subs  %[u0], %[t0], %[u0]\n\t"
        "sbcs  %[u1], %[t1], %[u1]\n\t"
        "sbcs  %[u2], %[t2], %[u2]\n\t"
        "sbcs  %[u3], %[t3], %[u3]\n\t"
        "sbcs  %[u4], %[t4], %[u4]\n\t"
        "sbcs  %[u5], %[t5], %[u5]\n\t"
        "sbcs  xzr, %[top], xzr\n\t"
        "csel  %[t0], %[u0], %[t0], cs\n\t"
        "csel  %[t1], %[u1], %[t1], cs\n\t"
        "csel  %[t2], %[u2], %[t2], cs\n\t"
        "csel  %[t3], %[u3], %[t3], cs\n\t"
        "csel  %[t4], %[u4], %[t4], cs\n\t"
        "csel  %[t5], %[u5], %[t5], cs\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
          [t3] "=&r"(t3), [t4] "=&r"(t4), [t5] "=&r"(t5),
          [top] "=&r"(top), [c] "=&r"(c), [q] "=&r"(q),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2),
          [u3] "=&r"(u3), [u4] "=&r"(u4), [u5] "=&r"(u5)
        : [p] "r"(product), [m] "r"(mod), [m0inv] "r"(m0inv)
        : "cc", "memory"
    );
#undef ARM64_MR6_STEP
    result[0] = t0; result[1] = t1; result[2] = t2;
    result[3] = t3; result[4] = t4; result[5] = t5;
}
#endif /* !(uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL) */

/* Zero-stack fused 6-word CIOS Montgomery multiply (19 GPRs). */
uECC_MAYBE_UNUSED
uECC_CT_NOINLINE static void arm64_mont_mult_6(uint64_t *result,
                              const uint64_t *a,
                              const uint64_t *b,
                              const uint64_t *mod,
                              uint64_t m0inv) {
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, q;
    uint64_t u0, u1, u2, u3, u4, u5;
#define ARM64_MM6_RED(U0, U1, U2, U3, U4, U5, U6, TOP) \
        "mul   %[q], %[" #U0 "], %[m0inv]\n\t" \
        "ldp   %[u0], %[u1], [%[m], #0]\n\t" \
        "ldp   %[u2], %[u3], [%[m], #16]\n\t" \
        "ldp   %[u4], %[u5], [%[m], #32]\n\t" \
        "mul   %[u0], %[q], %[u0]\n\t" \
        "mul   %[u1], %[q], %[u1]\n\t" \
        "mul   %[u2], %[q], %[u2]\n\t" \
        "mul   %[u3], %[q], %[u3]\n\t" \
        "mul   %[u4], %[q], %[u4]\n\t" \
        "mul   %[u5], %[q], %[u5]\n\t" \
        "cmn   %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u4]\n\t" \
        "adcs  %[" #U5 "], %[" #U5 "], %[u5]\n\t" \
        "adcs  %[" #U6 "], %[" #U6 "], xzr\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t" \
        "ldp   %[u0], %[u1], [%[m], #0]\n\t" \
        "ldp   %[u2], %[u3], [%[m], #16]\n\t" \
        "ldp   %[u4], %[u5], [%[m], #32]\n\t" \
        "umulh %[u0], %[q], %[u0]\n\t" \
        "umulh %[u1], %[q], %[u1]\n\t" \
        "umulh %[u2], %[q], %[u2]\n\t" \
        "umulh %[u3], %[q], %[u3]\n\t" \
        "umulh %[u4], %[q], %[u4]\n\t" \
        "umulh %[u5], %[q], %[u5]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adcs  %[" #U5 "], %[" #U5 "], %[u4]\n\t" \
        "adcs  %[" #U6 "], %[" #U6 "], %[u5]\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t"
#define ARM64_MM6_STEP(OFF, U0, U1, U2, U3, U4, U5, U6, TOP) \
        "ldr   %[q], [%[a], #" #OFF "]\n\t" \
        "ldp   %[u0], %[u1], [%[b], #0]\n\t" \
        "ldp   %[u2], %[u3], [%[b], #16]\n\t" \
        "ldp   %[u4], %[u5], [%[b], #32]\n\t" \
        "mul   %[u0], %[q], %[u0]\n\t" \
        "mul   %[u1], %[q], %[u1]\n\t" \
        "mul   %[u2], %[q], %[u2]\n\t" \
        "mul   %[u3], %[q], %[u3]\n\t" \
        "mul   %[u4], %[q], %[u4]\n\t" \
        "mul   %[u5], %[q], %[u5]\n\t" \
        "adds  %[" #U0 "], %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u4]\n\t" \
        "adcs  %[" #U5 "], %[" #U5 "], %[u5]\n\t" \
        "adcs  %[" #U6 "], %[" #U6 "], xzr\n\t" \
        "adc   %[" #TOP "], xzr, xzr\n\t" \
        "ldp   %[u0], %[u1], [%[b], #0]\n\t" \
        "ldp   %[u2], %[u3], [%[b], #16]\n\t" \
        "ldp   %[u4], %[u5], [%[b], #32]\n\t" \
        "umulh %[u0], %[q], %[u0]\n\t" \
        "umulh %[u1], %[q], %[u1]\n\t" \
        "umulh %[u2], %[q], %[u2]\n\t" \
        "umulh %[u3], %[q], %[u3]\n\t" \
        "umulh %[u4], %[q], %[u4]\n\t" \
        "umulh %[u5], %[q], %[u5]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adcs  %[" #U5 "], %[" #U5 "], %[u4]\n\t" \
        "adcs  %[" #U6 "], %[" #U6 "], %[u5]\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t" \
        ARM64_MM6_RED(U0, U1, U2, U3, U4, U5, U6, TOP)
    __asm__ volatile (
        "ldr   %[q], [%[a], #0]\n\t"
        "ldp   %[u0], %[u1], [%[b], #0]\n\t"
        "ldp   %[u2], %[u3], [%[b], #16]\n\t"
        "ldp   %[u4], %[u5], [%[b], #32]\n\t"
        "mul   %[t0], %[q], %[u0]\n\t"
        "umulh %[t1], %[q], %[u0]\n\t"
        "mul   %[u0], %[q], %[u1]\n\t"
        "umulh %[t2], %[q], %[u1]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "mul   %[u0], %[q], %[u2]\n\t"
        "umulh %[t3], %[q], %[u2]\n\t"
        "adcs  %[t2], %[t2], %[u0]\n\t"
        "mul   %[u0], %[q], %[u3]\n\t"
        "umulh %[t4], %[q], %[u3]\n\t"
        "adcs  %[t3], %[t3], %[u0]\n\t"
        "mul   %[u0], %[q], %[u4]\n\t"
        "umulh %[t5], %[q], %[u4]\n\t"
        "adcs  %[t4], %[t4], %[u0]\n\t"
        "mul   %[u0], %[q], %[u5]\n\t"
        "umulh %[t6], %[q], %[u5]\n\t"
        "adcs  %[t5], %[t5], %[u0]\n\t"
        "adc   %[t6], %[t6], xzr\n\t"
        "mov   %[t7], xzr\n\t"
        ARM64_MM6_RED(t0, t1, t2, t3, t4, t5, t6, t7)
        ARM64_MM6_STEP(8,  t1, t2, t3, t4, t5, t6, t7, t0)
        ARM64_MM6_STEP(16, t2, t3, t4, t5, t6, t7, t0, t1)
        ARM64_MM6_STEP(24, t3, t4, t5, t6, t7, t0, t1, t2)
        ARM64_MM6_STEP(32, t4, t5, t6, t7, t0, t1, t2, t3)
        ARM64_MM6_STEP(40, t5, t6, t7, t0, t1, t2, t3, t4)
        "ldp   %[u0], %[u1], [%[m], #0]\n\t"
        "ldp   %[u2], %[u3], [%[m], #16]\n\t"
        "ldp   %[u4], %[u5], [%[m], #32]\n\t"
        "subs  %[u0], %[t6], %[u0]\n\t"
        "sbcs  %[u1], %[t7], %[u1]\n\t"
        "sbcs  %[u2], %[t0], %[u2]\n\t"
        "sbcs  %[u3], %[t1], %[u3]\n\t"
        "sbcs  %[u4], %[t2], %[u4]\n\t"
        "sbcs  %[u5], %[t3], %[u5]\n\t"
        "sbcs  xzr, %[t4], xzr\n\t"
        "csel  %[t6], %[u0], %[t6], cs\n\t"
        "csel  %[t7], %[u1], %[t7], cs\n\t"
        "csel  %[t0], %[u2], %[t0], cs\n\t"
        "csel  %[t1], %[u3], %[t1], cs\n\t"
        "csel  %[t2], %[u4], %[t2], cs\n\t"
        "csel  %[t3], %[u5], %[t3], cs\n\t"
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [q] "=&r"(q),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2),
          [u3] "=&r"(u3), [u4] "=&r"(u4), [u5] "=&r"(u5)
        : [a] "r"(a), [b] "r"(b), [m] "r"(mod), [m0inv] "r"(m0inv)
        : "cc", "memory"
    );
#undef ARM64_MM6_RED
#undef ARM64_MM6_STEP
    result[0] = t6; result[1] = t7; result[2] = t0;
    result[3] = t1; result[4] = t2; result[5] = t3;
}
#if uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL
#define asm_arm64_mont_mult_6_only 1
#endif
#endif /* uECC_ARM64_NEED_6 */

#if !(uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL)

uECC_MAYBE_UNUSED
static void uECC_vli_mont_redc(uECC_word_t *result,
                               uECC_word_t *product,
                               const uECC_word_t *mod,
                               uECC_mont_inv_t m0inv,
                               wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) { arm64_mont_redc_4(result, product, mod, (uint64_t)m0inv); return; }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) { arm64_mont_redc_6(result, product, mod, (uint64_t)m0inv); return; }
#endif
    {
        uECC_word_t tmp[uECC_MAX_WORDS];
        uECC_word_t top_carry = 0;
        uECC_word_t inv = (uECC_word_t)m0inv;
        uECC_word_t borrow, mask;
        wordcount_t i, j;
        for (i = 0; i < num_words; ++i) {
            uECC_word_t m = product[i] * inv;
            uECC_word_t carry = 0;
            for (j = 0; j < num_words; ++j) {
                uint64_t lo, hi, mj = mod[j];
                __asm__ (
                    "mul   %[lo], %[m], %[mj]\n\t"
                    "umulh %[hi], %[m], %[mj]\n\t"
                    : [lo] "=&r"(lo), [hi] "=&r"(hi)
                    : [m] "r"(m), [mj] "r"(mj)
                );
                {
                    uint64_t s1 = product[i + j] + lo;
                    uint64_t c1 = (s1 < lo);
                    uint64_t s2 = s1 + carry;
                    uint64_t c2 = (s2 < carry);
                    product[i + j] = s2;
                    carry = hi + c1 + c2;
                }
            }
            {
                uint64_t s1 = product[i + num_words] + carry;
                uint64_t c1 = (s1 < carry);
                uint64_t s2 = s1 + top_carry;
                uint64_t c2 = (s2 < top_carry);
                product[i + num_words] = s2;
                top_carry = c1 + c2;
            }
        }
        borrow = uECC_vli_sub(tmp, product + num_words, mod, num_words);
        mask = (uECC_word_t)0 - (uECC_word_t)(borrow & (top_carry ^ 1));
        uECC_BARRIER_R(mask);
        for (i = 0; i < num_words; ++i) {
            result[i] = (product[num_words + i] & mask) | (tmp[i] & ~mask);
        }
    }
}
#define asm_mont_redc 1

uECC_MAYBE_UNUSED
static void uECC_vli_mont_mult(uECC_word_t *result,
                               const uECC_word_t *left,
                               const uECC_word_t *right,
                               const uECC_word_t *mod,
                               uECC_mont_inv_t m0inv,
                               wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) { arm64_mont_mult_4(result, left, right, mod, (uint64_t)m0inv); return; }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) { arm64_mont_mult_6(result, left, right, mod, (uint64_t)m0inv); return; }
#endif
    {
        uECC_word_t prod[2 * uECC_MAX_WORDS];
        uECC_vli_mult(prod, left, right, num_words);
        uECC_vli_mont_redc(result, prod, mod, m0inv, num_words);
    }
}
#define asm_mont_mult 1

#endif /* !(uECC_USE_UNIFIED_MONT && !uECC_ASM_MULT_UNROLL) */

#endif /* uECC_USE_MONT_REDC */

/* ============================================================================
   secp256r1 Montgomery fast reduction & fused field mult/square
   (zero-multiply 9-instruction P-256 Montgomery step + CIOS)
   ============================================================================ */

#if !uECC_USE_UNIFIED_MONT

#if uECC_USE_P256_MONT

/* Reduces 8-word (t0..t7) in Montgomery domain into (t4..t7) mod p256.
   Uses temps u0, u1, u2, u3 (all clobbered; t0..t3 also clobbered). */
#define ARM64_P256_MONT_STEP0(Q, R1, R2, R3, R4, C) \
        "lsl  %[u0], %[" #Q "], #32\n\t" \
        "lsr  %[u1], %[" #Q "], #32\n\t" \
        "subs %[u2], %[" #Q "], %[u0]\n\t" \
        "sbc  %[u3], %[" #Q "], %[u1]\n\t" \
        "adds %[" #R1 "], %[" #R1 "], %[u0]\n\t" \
        "adcs %[" #R2 "], %[" #R2 "], %[u1]\n\t" \
        "adcs %[" #R3 "], %[" #R3 "], %[u2]\n\t" \
        "adcs %[" #R4 "], %[" #R4 "], %[u3]\n\t" \
        "adc  %[" #C "], xzr, xzr\n\t"

#define ARM64_P256_MONT_STEP(Q, PC, R1, R2, R3, R4, C) \
        "lsl  %[u0], %[" #Q "], #32\n\t" \
        "lsr  %[u1], %[" #Q "], #32\n\t" \
        "subs %[u2], %[" #Q "], %[u0]\n\t" \
        "sbc  %[u3], %[" #Q "], %[u1]\n\t" \
        "add  %[u3], %[u3], %[" #PC "]\n\t" \
        "adds %[" #R1 "], %[" #R1 "], %[u0]\n\t" \
        "adcs %[" #R2 "], %[" #R2 "], %[u1]\n\t" \
        "adcs %[" #R3 "], %[" #R3 "], %[u2]\n\t" \
        "adcs %[" #R4 "], %[" #R4 "], %[u3]\n\t" \
        "adc  %[" #C "], xzr, xzr\n\t"

#define ARM64_P256_FINAL_SUB(R0, R1, R2, R3, C) \
        "mov  %[u0], #-1\n\t" \
        "mov  %[u1], #0xFFFFFFFF\n\t" \
        "mov  %[u2], #0xFFFFFFFF00000001\n\t" \
        "subs %[u0], %[" #R0 "], %[u0]\n\t" \
        "sbcs %[u1], %[" #R1 "], %[u1]\n\t" \
        "sbcs %[u3], %[" #R2 "], xzr\n\t" \
        "sbcs %[u2], %[" #R3 "], %[u2]\n\t" \
        "sbcs xzr, %[" #C "], xzr\n\t" \
        "csel %[" #R0 "], %[u0], %[" #R0 "], cs\n\t" \
        "csel %[" #R1 "], %[u1], %[" #R1 "], cs\n\t" \
        "csel %[" #R2 "], %[u3], %[" #R2 "], cs\n\t" \
        "csel %[" #R3 "], %[u2], %[" #R3 "], cs\n\t"

#define ARM64_P256_MONT_REDUCE_T0_T7 \
        ARM64_P256_MONT_STEP0(t0,     t1, t2, t3, t4, t0) \
        ARM64_P256_MONT_STEP(t1, t0,  t2, t3, t4, t5, t1) \
        ARM64_P256_MONT_STEP(t2, t1,  t3, t4, t5, t6, t2) \
        ARM64_P256_MONT_STEP(t3, t2,  t4, t5, t6, t7, t3) \
        ARM64_P256_FINAL_SUB(t4, t5, t6, t7, t3)

uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_mmod_fast_secp256r1(uECC_word_t *result, uECC_word_t *product) {
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, u0, u1, u2, u3;
    __asm__ volatile (
        "ldp  %[t0], %[t1], [%[p], #0]\n\t"
        "ldp  %[t2], %[t3], [%[p], #16]\n\t"
        "ldp  %[t4], %[t5], [%[p], #32]\n\t"
        "ldp  %[t6], %[t7], [%[p], #48]\n\t"
        ARM64_P256_MONT_REDUCE_T0_T7
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [p] "r"(product)
        : "cc", "memory"
    );
    result[0] = t4; result[1] = t5; result[2] = t6; result[3] = t7;
}
#define asm_mmod_fast_secp256r1 1

uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_field_mult_secp256r1(uECC_word_t *result,
                                     const uECC_word_t *left,
                                     const uECC_word_t *right) {
    uint64_t b0 = right[0], b1 = right[1], b2 = right[2], b3 = right[3];
    uint64_t t0, t1, t2, t3, t4, t5, ai, u0, u1, u2, u3;
#define ARM64_P256_CIOS_RED(U0, U1, U2, U3, U4, TOP) \
        "lsl  %[u0], %[" #U0 "], #32\n\t" \
        "lsr  %[u1], %[" #U0 "], #32\n\t" \
        "subs %[u2], %[" #U0 "], %[u0]\n\t" \
        "sbc  %[u3], %[" #U0 "], %[u1]\n\t" \
        "adds %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adc  %[" #TOP "], %[" #TOP "], xzr\n\t"
#define ARM64_P256_CIOS_STEP(OFF, U0, U1, U2, U3, U4, TOP) \
        "ldr   %[ai], [%[a], #" #OFF "]\n\t" \
        "mul   %[u0], %[ai], %[b0]\n\t" \
        "mul   %[u1], %[ai], %[b1]\n\t" \
        "mul   %[u2], %[ai], %[b2]\n\t" \
        "mul   %[u3], %[ai], %[b3]\n\t" \
        "adds  %[" #U0 "], %[" #U0 "], %[u0]\n\t" \
        "adcs  %[" #U1 "], %[" #U1 "], %[u1]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u2]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u3]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], xzr\n\t" \
        "adc   %[" #TOP "], xzr, xzr\n\t" \
        "umulh %[u0], %[ai], %[b0]\n\t" \
        "umulh %[u1], %[ai], %[b1]\n\t" \
        "umulh %[u2], %[ai], %[b2]\n\t" \
        "umulh %[u3], %[ai], %[b3]\n\t" \
        "adds  %[" #U1 "], %[" #U1 "], %[u0]\n\t" \
        "adcs  %[" #U2 "], %[" #U2 "], %[u1]\n\t" \
        "adcs  %[" #U3 "], %[" #U3 "], %[u2]\n\t" \
        "adcs  %[" #U4 "], %[" #U4 "], %[u3]\n\t" \
        "adc   %[" #TOP "], %[" #TOP "], xzr\n\t" \
        ARM64_P256_CIOS_RED(U0, U1, U2, U3, U4, TOP)
    __asm__ volatile (
        "ldr   %[ai], [%[a], #0]\n\t"
        "mul   %[t0], %[ai], %[b0]\n\t"
        "umulh %[t1], %[ai], %[b0]\n\t"
        "mul   %[u0], %[ai], %[b1]\n\t"
        "umulh %[t2], %[ai], %[b1]\n\t"
        "adds  %[t1], %[t1], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b2]\n\t"
        "umulh %[t3], %[ai], %[b2]\n\t"
        "adcs  %[t2], %[t2], %[u0]\n\t"
        "mul   %[u0], %[ai], %[b3]\n\t"
        "umulh %[t4], %[ai], %[b3]\n\t"
        "adcs  %[t3], %[t3], %[u0]\n\t"
        "adc   %[t4], %[t4], xzr\n\t"
        "mov   %[t5], xzr\n\t"
        ARM64_P256_CIOS_RED(t0, t1, t2, t3, t4, t5)
        ARM64_P256_CIOS_STEP(8,  t1, t2, t3, t4, t5, t0)
        ARM64_P256_CIOS_STEP(16, t2, t3, t4, t5, t0, t1)
        ARM64_P256_CIOS_STEP(24, t3, t4, t5, t0, t1, t2)
        ARM64_P256_FINAL_SUB(t4, t5, t0, t1, t2)
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
          [t3] "=&r"(t3), [t4] "=&r"(t4), [t5] "=&r"(t5),
          [ai] "=&r"(ai),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a] "r"(left), [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2), [b3] "r"(b3)
        : "cc", "memory"
    );
#undef ARM64_P256_CIOS_RED
#undef ARM64_P256_CIOS_STEP
    result[0] = t4; result[1] = t5; result[2] = t0; result[3] = t1;
}
#define asm_field_mult_secp256r1 1

#if uECC_SQUARE_FUNC
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_field_square_secp256r1(uECC_word_t *result, const uECC_word_t *left) {
    uint64_t a0 = left[0], a1 = left[1], a2 = left[2], a3 = left[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, u0, u1, u2, u3;
    __asm__ volatile (
        ARM64_SQR4_TO_REGS
        ARM64_P256_MONT_REDUCE_T0_T7
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a0] "r"(a0), [a1] "r"(a1), [a2] "r"(a2), [a3] "r"(a3)
        : "cc"
    );
    result[0] = t4; result[1] = t5; result[2] = t6; result[3] = t7;
}
#define asm_field_square_secp256r1 1
#endif

#undef ARM64_P256_MONT_STEP0
#undef ARM64_P256_MONT_STEP
#undef ARM64_P256_FINAL_SUB
#undef ARM64_P256_MONT_REDUCE_T0_T7
#endif /* uECC_USE_P256_MONT */

/* ============================================================================
   secp256k1 Crandall fast reduction & fused field mult/square
   (p = 2^256 - K, K = 2^32 + 977 = 0x1000003D1)
   ============================================================================ */

#if uECC_SUPPORTS_secp256k1

/* Reduces 8-word (t0..t7) into (t0..t3) mod p_k256. Clobbers t4..t7, u0..u3. */
#define ARM64_K256_REDUCE_T0_T7 \
        "movz  %[u0], #0x03D1\n\t" \
        "movk  %[u0], #0x0001, lsl #32\n\t" \
        "mul   %[u1], %[t4], %[u0]\n\t" \
        "mul   %[u2], %[t5], %[u0]\n\t" \
        "mul   %[u3], %[t6], %[u0]\n\t" \
        "adds  %[t0], %[t0], %[u1]\n\t" \
        "mul   %[u1], %[t7], %[u0]\n\t" \
        "adcs  %[t1], %[t1], %[u2]\n\t" \
        "adcs  %[t2], %[t2], %[u3]\n\t" \
        "adcs  %[t3], %[t3], %[u1]\n\t" \
        "adc   %[u1], xzr, xzr\n\t" \
        "umulh %[t4], %[t4], %[u0]\n\t" \
        "umulh %[t5], %[t5], %[u0]\n\t" \
        "umulh %[t6], %[t6], %[u0]\n\t" \
        "umulh %[t7], %[t7], %[u0]\n\t" \
        "adds  %[t1], %[t1], %[t4]\n\t" \
        "adcs  %[t2], %[t2], %[t5]\n\t" \
        "adcs  %[t3], %[t3], %[t6]\n\t" \
        "adc   %[u1], %[u1], %[t7]\n\t" \
        "mul   %[u2], %[u1], %[u0]\n\t" \
        "umulh %[u3], %[u1], %[u0]\n\t" \
        "adds  %[t0], %[t0], %[u2]\n\t" \
        "adcs  %[t1], %[t1], %[u3]\n\t" \
        "adcs  %[t2], %[t2], xzr\n\t" \
        "adcs  %[t3], %[t3], xzr\n\t" \
        "adc   %[u1], xzr, xzr\n\t" \
        "adds  %[t4], %[t0], %[u0]\n\t" \
        "adcs  %[t5], %[t1], xzr\n\t" \
        "adcs  %[t6], %[t2], xzr\n\t" \
        "adcs  %[t7], %[t3], xzr\n\t" \
        "adc   %[u1], %[u1], xzr\n\t" \
        "tst   %[u1], %[u1]\n\t" \
        "csel  %[t0], %[t4], %[t0], ne\n\t" \
        "csel  %[t1], %[t5], %[t1], ne\n\t" \
        "csel  %[t2], %[t6], %[t2], ne\n\t" \
        "csel  %[t3], %[t7], %[t3], ne\n\t"

uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_mmod_fast_secp256k1(uECC_word_t *result, uECC_word_t *product) {
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, u0, u1, u2, u3;
    __asm__ volatile (
        "ldp  %[t0], %[t1], [%[p], #0]\n\t"
        "ldp  %[t2], %[t3], [%[p], #16]\n\t"
        "ldp  %[t4], %[t5], [%[p], #32]\n\t"
        "ldp  %[t6], %[t7], [%[p], #48]\n\t"
        ARM64_K256_REDUCE_T0_T7
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [p] "r"(product)
        : "cc", "memory"
    );
    result[0] = t0; result[1] = t1; result[2] = t2; result[3] = t3;
}
#define asm_mmod_fast_secp256k1 1

uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_field_mult_secp256k1(uECC_word_t *result,
                                     const uECC_word_t *left,
                                     const uECC_word_t *right) {
    uint64_t b0 = right[0], b1 = right[1], b2 = right[2], b3 = right[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, ai, u0, u1, u2, u3;
    __asm__ volatile (
        ARM64_MUL4_TO_REGS
        ARM64_K256_REDUCE_T0_T7
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [ai] "=&r"(ai), [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a] "r"(left), [b0] "r"(b0), [b1] "r"(b1), [b2] "r"(b2), [b3] "r"(b3)
        : "cc", "memory"
    );
    result[0] = t0; result[1] = t1; result[2] = t2; result[3] = t3;
}
#define asm_field_mult_secp256k1 1

#if uECC_SQUARE_FUNC
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_field_square_secp256k1(uECC_word_t *result, const uECC_word_t *left) {
    uint64_t a0 = left[0], a1 = left[1], a2 = left[2], a3 = left[3];
    uint64_t t0, t1, t2, t3, t4, t5, t6, t7, u0, u1, u2, u3;
    __asm__ volatile (
        ARM64_SQR4_TO_REGS
        ARM64_K256_REDUCE_T0_T7
        : [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
          [t4] "=&r"(t4), [t5] "=&r"(t5), [t6] "=&r"(t6), [t7] "=&r"(t7),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [u3] "=&r"(u3)
        : [a0] "r"(a0), [a1] "r"(a1), [a2] "r"(a2), [a3] "r"(a3)
        : "cc"
    );
    result[0] = t0; result[1] = t1; result[2] = t2; result[3] = t3;
}
#define asm_field_square_secp256k1 1
#endif

#undef ARM64_K256_REDUCE_T0_T7
#endif /* uECC_SUPPORTS_secp256k1 */

/* ============================================================================
   secp160r1 native 64-bit constant-time fast reduction (p = 2^160 - 2^31 - 1)
   Pure 64-bit aligned word loads (endian- and alignment-safe).
   ============================================================================ */

#if uECC_SUPPORTS_secp160r1
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_mmod_fast_secp160r1(uECC_word_t *result, uECC_word_t *product) {
    uint64_t r0, r1, r2, p3, p4, h0, h1, h2, s0, s1, s2;
    __asm__ volatile (
        "ldp  %[r0], %[r1], [%[p], #0]\n\t"
        "ldp  %[r2], %[p3], [%[p], #16]\n\t"
        "ldr  %[p4], [%[p], #32]\n\t"
        /* H = bits 160..319, L = bits 0..159 */
        "extr %[h0], %[p3], %[r2], #32\n\t"
        "extr %[h1], %[p4], %[p3], #32\n\t"
        "lsr  %[h2], %[p4], #32\n\t"
        "and  %[r2], %[r2], #0xFFFFFFFF\n\t"
        /* L + H */
        "adds %[r0], %[r0], %[h0]\n\t"
        "adcs %[r1], %[r1], %[h1]\n\t"
        "adc  %[r2], %[r2], %[h2]\n\t"
        /* + (H << 31) */
        "extr %[s2], %[h2], %[h1], #33\n\t"
        "extr %[s1], %[h1], %[h0], #33\n\t"
        "lsl  %[s0], %[h0], #31\n\t"
        "adds %[r0], %[r0], %[s0]\n\t"
        "adcs %[r1], %[r1], %[s1]\n\t"
        "adc  %[r2], %[r2], %[s2]\n\t"
        /* Fold c1 = r2 >> 32 (c1 <= 2^31 + 1, so c1 * (2^31 + 1) < 2^63) */
        "lsr  %[h0], %[r2], #32\n\t"
        "and  %[r2], %[r2], #0xFFFFFFFF\n\t"
        "add  %[s0], %[h0], %[h0], lsl #31\n\t"
        "adds %[r0], %[r0], %[s0]\n\t"
        "adcs %[r1], %[r1], xzr\n\t"
        "adc  %[r2], %[r2], xzr\n\t"
        /* Fold c2 = r2 >> 32 (0 or 1) */
        "lsr  %[h0], %[r2], #32\n\t"
        "and  %[r2], %[r2], #0xFFFFFFFF\n\t"
        "add  %[s0], %[h0], %[h0], lsl #31\n\t"
        "adds %[r0], %[r0], %[s0]\n\t"
        "adcs %[r1], %[r1], xzr\n\t"
        "adc  %[r2], %[r2], xzr\n\t"
        /* Conditional subtract p160 = 2^160 - 0x80000001 */
        "movz %[h0], #0x0001\n\t"
        "movk %[h0], #0x8000, lsl #16\n\t"
        "adds %[s0], %[r0], %[h0]\n\t"
        "adcs %[s1], %[r1], xzr\n\t"
        "adc  %[s2], %[r2], xzr\n\t"
        "tst  %[s2], #0x100000000\n\t"
        "and  %[s2], %[s2], #0xFFFFFFFF\n\t"
        "csel %[r0], %[s0], %[r0], ne\n\t"
        "csel %[r1], %[s1], %[r1], ne\n\t"
        "csel %[r2], %[s2], %[r2], ne\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2),
          [p3] "=&r"(p3), [p4] "=&r"(p4),
          [h0] "=&r"(h0), [h1] "=&r"(h1), [h2] "=&r"(h2),
          [s0] "=&r"(s0), [s1] "=&r"(s1), [s2] "=&r"(s2)
        : [p] "r"(product)
        : "cc", "memory"
    );
    result[0] = r0; result[1] = r1; result[2] = r2;
}
#define asm_mmod_fast_secp160r1 1
#endif /* uECC_SUPPORTS_secp160r1 */

/* ============================================================================
   secp192r1 native 64-bit constant-time fast reduction (p = 2^192 - 2^64 - 1)
   ============================================================================ */

#if uECC_SUPPORTS_secp192r1
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_mmod_fast_secp192r1(uECC_word_t *result, uECC_word_t *product) {
    uint64_t r0, r1, r2, t0, t1, t2, c, d0, d1, d2;
    __asm__ volatile (
        "ldp  %[r0], %[r1], [%[p], #0]\n\t"
        "ldp  %[r2], %[t0], [%[p], #16]\n\t"
        "ldp  %[t1], %[t2], [%[p], #32]\n\t"
        "adds %[r0], %[r0], %[t0]\n\t"
        "adcs %[r1], %[r1], %[t1]\n\t"
        "adcs %[r2], %[r2], %[t2]\n\t"
        "adc  %[c], xzr, xzr\n\t"
        "adds %[r1], %[r1], %[t0]\n\t"
        "adcs %[r2], %[r2], %[t1]\n\t"
        "adc  %[c], %[c], xzr\n\t"
        "adds %[r0], %[r0], %[t2]\n\t"
        "adcs %[r1], %[r1], %[t2]\n\t"
        "adcs %[r2], %[r2], xzr\n\t"
        "adc  %[c], %[c], xzr\n\t"
        /* Fold c (0..3) * (2^64 + 1) */
        "adds %[r0], %[r0], %[c]\n\t"
        "adcs %[r1], %[r1], %[c]\n\t"
        "adcs %[r2], %[r2], xzr\n\t"
        "adc  %[t0], xzr, xzr\n\t"
        /* Conditional subtract p192 = 2^192 - 2^64 - 1 (add 2^64 + 1) */
        "mov  %[c], #1\n\t"
        "adds %[d0], %[r0], #1\n\t"
        "adcs %[d1], %[r1], %[c]\n\t"
        "adcs %[d2], %[r2], xzr\n\t"
        "adc  %[t0], %[t0], xzr\n\t"
        "tst  %[t0], %[t0]\n\t"
        "csel %[r0], %[d0], %[r0], ne\n\t"
        "csel %[r1], %[d1], %[r1], ne\n\t"
        "csel %[r2], %[d2], %[r2], ne\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2),
          [c] "=&r"(c), [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2)
        : [p] "r"(product)
        : "cc", "memory"
    );
    result[0] = r0; result[1] = r1; result[2] = r2;
}
#define asm_mmod_fast_secp192r1 1
#endif /* uECC_SUPPORTS_secp192r1 */

/* ============================================================================
   secp224r1 native 64-bit constant-time fast reduction (p = 2^224 - 2^96 + 1)
   Pure 64-bit aligned word loads (endian- and alignment-safe).
   ============================================================================ */

#if uECC_SUPPORTS_secp224r1
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_mmod_fast_secp224r1(uECC_word_t *result, uECC_word_t *product) {
    uint64_t r0, r1, r2, r3, r4, p4, p5, p6, h0, h1, h2, h3;
    __asm__ volatile (
        "ldp  %[r0], %[r1], [%[p], #0]\n\t"
        "ldp  %[r2], %[r3], [%[p], #16]\n\t"
        "ldp  %[p4], %[p5], [%[p], #32]\n\t"
        "ldr  %[p6], [%[p], #48]\n\t"
        /* H = bits 224..447; (H << 96) starts at word 1 as (r3 & ~0xFFFFFFFF, p4, p5, p6) */
        "extr %[h0], %[p4], %[r3], #32\n\t"
        "extr %[h1], %[p5], %[p4], #32\n\t"
        "extr %[h2], %[p6], %[p5], #32\n\t"
        "lsr  %[h3], %[p6], #32\n\t"
        "and  %[r4], %[r3], #0xFFFFFFFF00000000\n\t"
        "and  %[r3], %[r3], #0xFFFFFFFF\n\t"
        /* Step 1: R = (L + (H << 96) - H) mod 2^320, exact in [0, 2^320 - 1] */
        "adds %[r1], %[r1], %[r4]\n\t"
        "adcs %[r2], %[r2], %[p4]\n\t"
        "adcs %[r3], %[r3], %[p5]\n\t"
        "adc  %[r4], %[p6], xzr\n\t"
        "subs %[r0], %[r0], %[h0]\n\t"
        "sbcs %[r1], %[r1], %[h1]\n\t"
        "sbcs %[r2], %[r2], %[h2]\n\t"
        "sbcs %[r3], %[r3], %[h3]\n\t"
        "sbc  %[r4], %[r4], xzr\n\t"
        /* Step 2: c1 = R >> 224 (< 2^96) in (h1:h0); R2 = R_lo + (c1 << 96) - c1 */
        "extr %[h0], %[r4], %[r3], #32\n\t"
        "lsr  %[h1], %[r4], #32\n\t"
        "and  %[r3], %[r3], #0xFFFFFFFF\n\t"
        "lsl  %[h2], %[h0], #32\n\t"
        "extr %[h3], %[h1], %[h0], #32\n\t"
        "adds %[r1], %[r1], %[h2]\n\t"
        "adcs %[r2], %[r2], %[h3]\n\t"
        "adc  %[r3], %[r3], xzr\n\t"
        "subs %[r0], %[r0], %[h0]\n\t"
        "sbcs %[r1], %[r1], %[h1]\n\t"
        "sbcs %[r2], %[r2], xzr\n\t"
        "sbc  %[r3], %[r3], xzr\n\t"
        /* Step 3: c2 = R2 >> 224 (0 or 1); R3 = R2_lo + (c2 << 96) - c2 */
        "lsr  %[h0], %[r3], #32\n\t"
        "and  %[r3], %[r3], #0xFFFFFFFF\n\t"
        "lsl  %[h1], %[h0], #32\n\t"
        "adds %[r1], %[r1], %[h1]\n\t"
        "adcs %[r2], %[r2], xzr\n\t"
        "adc  %[r3], %[r3], xzr\n\t"
        "subs %[r0], %[r0], %[h0]\n\t"
        "sbcs %[r1], %[r1], xzr\n\t"
        "sbcs %[r2], %[r2], xzr\n\t"
        "sbc  %[r3], %[r3], xzr\n\t"
        /* Step 4: conditional subtract p224 = (1, 0xFFFFFFFF00000000, -1, 0xFFFFFFFF) */
        "mov  %[p4], #0xFFFFFFFF00000000\n\t"
        "mov  %[p5], #-1\n\t"
        "mov  %[p6], #0xFFFFFFFF\n\t"
        "subs %[h0], %[r0], #1\n\t"
        "sbcs %[h1], %[r1], %[p4]\n\t"
        "sbcs %[h2], %[r2], %[p5]\n\t"
        "sbcs %[h3], %[r3], %[p6]\n\t"
        "csel %[r0], %[h0], %[r0], cs\n\t"
        "csel %[r1], %[h1], %[r1], cs\n\t"
        "csel %[r2], %[h2], %[r2], cs\n\t"
        "csel %[r3], %[h3], %[r3], cs\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2), [r3] "=&r"(r3), [r4] "=&r"(r4),
          [p4] "=&r"(p4), [p5] "=&r"(p5), [p6] "=&r"(p6),
          [h0] "=&r"(h0), [h1] "=&r"(h1), [h2] "=&r"(h2), [h3] "=&r"(h3)
        : [p] "r"(product)
        : "cc", "memory"
    );
    result[0] = r0; result[1] = r1; result[2] = r2; result[3] = r3;
}
#define asm_mmod_fast_secp224r1 1
#endif /* uECC_SUPPORTS_secp224r1 */

/* ============================================================================
   secp384r1 native 64-bit constant-time fast reduction
   (p = 2^384 - 2^128 - 2^96 + 2^32 - 1; 2^384 == 2^128 + 2^96 - 2^32 + 1)
   Pure 64-bit aligned word loads (endian- and alignment-safe).
   ============================================================================ */

#if uECC_SUPPORTS_secp384r1
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void vli_mmod_fast_secp384r1(uECC_word_t *result, uECC_word_t *product) {
    uint64_t r0, r1, r2, r3, r4, r5;
    uint64_t h0, h1, h2, h3, h4, h5;
    uint64_t u0, u1, u2, s6;
    __asm__ volatile (
        /* Load L = product[0..5], H = product[6..11] */
        "ldp  %[r0], %[r1], [%[p], #0]\n\t"
        "ldp  %[r2], %[r3], [%[p], #16]\n\t"
        "ldp  %[r4], %[r5], [%[p], #32]\n\t"
        "ldp  %[h0], %[h1], [%[p], #48]\n\t"
        "ldp  %[h2], %[h3], [%[p], #64]\n\t"
        "ldp  %[h4], %[h5], [%[p], #80]\n\t"
        /* Stage 1: X = L + H + (H << 128) + (H << 96) - (H << 32) = R + U * 2^384.
           Preload upper 2 words of (H << 128) into (u0, u1) = (h4, h5), u2 = 0. */
        "mov  %[u0], %[h4]\n\t"
        "mov  %[u1], %[h5]\n\t"
        "mov  %[u2], xzr\n\t"
        /* + H */
        "adds %[r0], %[r0], %[h0]\n\t"
        "adcs %[r1], %[r1], %[h1]\n\t"
        "adcs %[r2], %[r2], %[h2]\n\t"
        "adcs %[r3], %[r3], %[h3]\n\t"
        "adcs %[r4], %[r4], %[h4]\n\t"
        "adcs %[r5], %[r5], %[h5]\n\t"
        "adcs %[u0], %[u0], xzr\n\t"
        "adcs %[u1], %[u1], xzr\n\t"
        "adc  %[u2], %[u2], xzr\n\t"
        /* + low 4 words of (H << 128) */
        "adds %[r2], %[r2], %[h0]\n\t"
        "adcs %[r3], %[r3], %[h1]\n\t"
        "adcs %[r4], %[r4], %[h2]\n\t"
        "adcs %[r5], %[r5], %[h3]\n\t"
        "adcs %[u0], %[u0], xzr\n\t"
        "adcs %[u1], %[u1], xzr\n\t"
        "adc  %[u2], %[u2], xzr\n\t"
        /* Form (h0..h5, s6) = (H << 32) in place */
        "lsr  %[s6], %[h5], #32\n\t"
        "extr %[h5], %[h5], %[h4], #32\n\t"
        "extr %[h4], %[h4], %[h3], #32\n\t"
        "extr %[h3], %[h3], %[h2], #32\n\t"
        "extr %[h2], %[h2], %[h1], #32\n\t"
        "extr %[h1], %[h1], %[h0], #32\n\t"
        "lsl  %[h0], %[h0], #32\n\t"
        /* + (H << 96) = ((H << 32) << 64) */
        "adds %[r1], %[r1], %[h0]\n\t"
        "adcs %[r2], %[r2], %[h1]\n\t"
        "adcs %[r3], %[r3], %[h2]\n\t"
        "adcs %[r4], %[r4], %[h3]\n\t"
        "adcs %[r5], %[r5], %[h4]\n\t"
        "adcs %[u0], %[u0], %[h5]\n\t"
        "adcs %[u1], %[u1], %[s6]\n\t"
        "adc  %[u2], %[u2], xzr\n\t"
        /* - (H << 32); X >= 0 so no borrow out of u2 */
        "subs %[r0], %[r0], %[h0]\n\t"
        "sbcs %[r1], %[r1], %[h1]\n\t"
        "sbcs %[r2], %[r2], %[h2]\n\t"
        "sbcs %[r3], %[r3], %[h3]\n\t"
        "sbcs %[r4], %[r4], %[h4]\n\t"
        "sbcs %[r5], %[r5], %[h5]\n\t"
        "sbcs %[u0], %[u0], %[s6]\n\t"
        "sbcs %[u1], %[u1], xzr\n\t"
        "sbc  %[u2], %[u2], xzr\n\t"
        /* Stage 2: Y = R + U + (U << 128) + (U << 96) - (U << 32), in [0, 2^384 + 2^258).
           Carry out of 384 bits stored in s6 (strictly 0 or 1). */
        "adds %[r0], %[r0], %[u0]\n\t"
        "adcs %[r1], %[r1], %[u1]\n\t"
        "adcs %[r2], %[r2], %[u2]\n\t"
        "adcs %[r3], %[r3], xzr\n\t"
        "adcs %[r4], %[r4], xzr\n\t"
        "adcs %[r5], %[r5], xzr\n\t"
        "adc  %[s6], xzr, xzr\n\t"
        "adds %[r2], %[r2], %[u0]\n\t"
        "adcs %[r3], %[r3], %[u1]\n\t"
        "adcs %[r4], %[r4], %[u2]\n\t"
        "adcs %[r5], %[r5], xzr\n\t"
        "adc  %[s6], %[s6], xzr\n\t"
        /* (u0, u1, u2) <<= 32 (exact: U < 2^128 + 2^96 + 2 so U << 32 < 2^161) */
        "extr %[u2], %[u2], %[u1], #32\n\t"
        "extr %[u1], %[u1], %[u0], #32\n\t"
        "lsl  %[u0], %[u0], #32\n\t"
        /* + (U << 96) */
        "adds %[r1], %[r1], %[u0]\n\t"
        "adcs %[r2], %[r2], %[u1]\n\t"
        "adcs %[r3], %[r3], %[u2]\n\t"
        "adcs %[r4], %[r4], xzr\n\t"
        "adcs %[r5], %[r5], xzr\n\t"
        "adc  %[s6], %[s6], xzr\n\t"
        /* - (U << 32) */
        "subs %[r0], %[r0], %[u0]\n\t"
        "sbcs %[r1], %[r1], %[u1]\n\t"
        "sbcs %[r2], %[r2], %[u2]\n\t"
        "sbcs %[r3], %[r3], xzr\n\t"
        "sbcs %[r4], %[r4], xzr\n\t"
        "sbcs %[r5], %[r5], xzr\n\t"
        "sbc  %[s6], %[s6], xzr\n\t"
        /* Final conditional subtract p384: add (2^384 - p384) = (0xFFFFFFFF00000001, 0xFFFFFFFF, 1, 0, 0, 0) */
        "mov  %[u0], #0xFFFFFFFF00000001\n\t"
        "mov  %[u1], #0xFFFFFFFF\n\t"
        "mov  %[u2], #1\n\t"
        "adds %[h0], %[r0], %[u0]\n\t"
        "adcs %[h1], %[r1], %[u1]\n\t"
        "adcs %[h2], %[r2], %[u2]\n\t"
        "adcs %[h3], %[r3], xzr\n\t"
        "adcs %[h4], %[r4], xzr\n\t"
        "adcs %[h5], %[r5], xzr\n\t"
        "adc  %[s6], %[s6], xzr\n\t"
        "tst  %[s6], %[s6]\n\t"
        "csel %[r0], %[h0], %[r0], ne\n\t"
        "csel %[r1], %[h1], %[r1], ne\n\t"
        "csel %[r2], %[h2], %[r2], ne\n\t"
        "csel %[r3], %[h3], %[r3], ne\n\t"
        "csel %[r4], %[h4], %[r4], ne\n\t"
        "csel %[r5], %[h5], %[r5], ne\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2),
          [r3] "=&r"(r3), [r4] "=&r"(r4), [r5] "=&r"(r5),
          [h0] "=&r"(h0), [h1] "=&r"(h1), [h2] "=&r"(h2),
          [h3] "=&r"(h3), [h4] "=&r"(h4), [h5] "=&r"(h5),
          [u0] "=&r"(u0), [u1] "=&r"(u1), [u2] "=&r"(u2), [s6] "=&r"(s6)
        : [p] "r"(product)
        : "cc", "memory"
    );
    result[0] = r0; result[1] = r1; result[2] = r2;
    result[3] = r3; result[4] = r4; result[5] = r5;
}
#define asm_mmod_fast_secp384r1 1
#endif /* uECC_SUPPORTS_secp384r1 */

#endif /* !uECC_USE_UNIFIED_MONT */

#undef ARM64_MUL4_ROW
#undef ARM64_MUL4_TO_REGS
#undef ARM64_SQR4_TO_REGS

/* ============================================================================
   Constant-time conditional swap and table scanners (ldp + cmp + csel)
   ============================================================================ */

#if uECC_HAS_WEIERSTRASS

#if !uECC_PTR_SWAP
uECC_MAYBE_UNUSED uECC_NOINLINE
static void ct_cswap(uECC_word_t *a,
                     uECC_word_t *b,
                     uECC_word_t swap,
                     wordcount_t num_words) {
#if uECC_ARM64_NEED_4
    if (num_words == 4) {
        uint64_t a0, a1, b0, b1, c0, c1;
        __asm__ volatile (
            "tst  %[sw], %[sw]\n\t"
            "ldp  %[a0], %[a1], [%[pa], #0]\n\t"
            "ldp  %[b0], %[b1], [%[pb], #0]\n\t"
            "csel %[c0], %[b0], %[a0], ne\n\t"
            "csel %[c1], %[b1], %[a1], ne\n\t"
            "csel %[b0], %[a0], %[b0], ne\n\t"
            "csel %[b1], %[a1], %[b1], ne\n\t"
            "stp  %[c0], %[c1], [%[pa], #0]\n\t"
            "stp  %[b0], %[b1], [%[pb], #0]\n\t"
            "ldp  %[a0], %[a1], [%[pa], #16]\n\t"
            "ldp  %[b0], %[b1], [%[pb], #16]\n\t"
            "csel %[c0], %[b0], %[a0], ne\n\t"
            "csel %[c1], %[b1], %[a1], ne\n\t"
            "csel %[b0], %[a0], %[b0], ne\n\t"
            "csel %[b1], %[a1], %[b1], ne\n\t"
            "stp  %[c0], %[c1], [%[pa], #16]\n\t"
            "stp  %[b0], %[b1], [%[pb], #16]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [b0] "=&r"(b0), [b1] "=&r"(b1),
              [c0] "=&r"(c0), [c1] "=&r"(c1)
            : [pa] "r"(a), [pb] "r"(b), [sw] "r"((uint64_t)swap)
            : "cc", "memory"
        );
        return;
    }
#endif
#if uECC_ARM64_NEED_6
    if (num_words == 6) {
        uint64_t a0, a1, b0, b1, c0, c1;
        __asm__ volatile (
            "tst  %[sw], %[sw]\n\t"
            "ldp  %[a0], %[a1], [%[pa], #0]\n\t"
            "ldp  %[b0], %[b1], [%[pb], #0]\n\t"
            "csel %[c0], %[b0], %[a0], ne\n\t"
            "csel %[c1], %[b1], %[a1], ne\n\t"
            "csel %[b0], %[a0], %[b0], ne\n\t"
            "csel %[b1], %[a1], %[b1], ne\n\t"
            "stp  %[c0], %[c1], [%[pa], #0]\n\t"
            "stp  %[b0], %[b1], [%[pb], #0]\n\t"
            "ldp  %[a0], %[a1], [%[pa], #16]\n\t"
            "ldp  %[b0], %[b1], [%[pb], #16]\n\t"
            "csel %[c0], %[b0], %[a0], ne\n\t"
            "csel %[c1], %[b1], %[a1], ne\n\t"
            "csel %[b0], %[a0], %[b0], ne\n\t"
            "csel %[b1], %[a1], %[b1], ne\n\t"
            "stp  %[c0], %[c1], [%[pa], #16]\n\t"
            "stp  %[b0], %[b1], [%[pb], #16]\n\t"
            "ldp  %[a0], %[a1], [%[pa], #32]\n\t"
            "ldp  %[b0], %[b1], [%[pb], #32]\n\t"
            "csel %[c0], %[b0], %[a0], ne\n\t"
            "csel %[c1], %[b1], %[a1], ne\n\t"
            "csel %[b0], %[a0], %[b0], ne\n\t"
            "csel %[b1], %[a1], %[b1], ne\n\t"
            "stp  %[c0], %[c1], [%[pa], #32]\n\t"
            "stp  %[b0], %[b1], [%[pb], #32]\n\t"
            : [a0] "=&r"(a0), [a1] "=&r"(a1), [b0] "=&r"(b0), [b1] "=&r"(b1),
              [c0] "=&r"(c0), [c1] "=&r"(c1)
            : [pa] "r"(a), [pb] "r"(b), [sw] "r"((uint64_t)swap)
            : "cc", "memory"
        );
        return;
    }
#endif
    {
        uint64_t mask = (uint64_t)0 - (uint64_t)swap;
        wordcount_t i;
        uECC_BARRIER_G(mask);
        for (i = 0; i < num_words; ++i) {
            uint64_t t = (a[i] ^ b[i]) & mask;
            a[i] ^= t;
            b[i] ^= t;
        }
    }
}
#define asm_ct_cswap 1
#endif /* !uECC_PTR_SWAP */

#if uECC_FIXED_BASE_COMB && (uECC_COMB_SELECT_FAST >= 2)
#define uECC_COMB_SELECT_CONTIG 1
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void ct_select_comb_point(uECC_word_t *out,
#if uECC_PACK32_64
                                 const void *tbl_in,
#else
                                 const uECC_word_t *tbl,
#endif
                                 uint8_t idx,
                                 uint8_t neg,
                                 uECC_Curve curve) {
    uECC_word_t ny[uECC_MAX_WORDS];
    uECC_word_t bn = (uECC_word_t)neg;
    uECC_word_t nmask;
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    unsigned nw_u = (unsigned)nw;
    uECC_word_t *oy = out + nw_u;
    unsigned j;
#if uECC_PACK32_64
    const uECC_word_t *tbl = (const uECC_word_t *)tbl_in;
#endif
    uECC_BARRIER_R(bn);
    nmask = (uECC_word_t)0 - bn;

#if uECC_PACK32_64
    if (uECC_IS_PACK32_CURVE(curve)) {
        ct_select_pack32_point(out, oy, (const uint32_t *)tbl_in,
                               (uint32_t)uECC_COMB_PTS, idx, uECC_PACK32_N32(curve));
    } else
#endif
#if uECC_ARM64_NEED_4
    if (nw == 4) {
        const uint64_t *p = tbl;
        uint64_t a0, a1, a2, a3, a4, a5, a6, a7;
        uint64_t t0, t1, t2, t3, k;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[p], #0]\n\t"
            "ldp  %[a2], %[a3], [%[p], #16]\n\t"
            "ldp  %[a4], %[a5], [%[p], #32]\n\t"
            "ldp  %[a6], %[a7], [%[p], #48]\n\t"
            "add  %[p], %[p], #64\n\t"
            "mov  %[k], #1\n\t"
            "1:\n\t"
            "ldp  %[t0], %[t1], [%[p], #0]\n\t"
            "ldp  %[t2], %[t3], [%[p], #16]\n\t"
            "cmp  %[k], %[idx]\n\t"
            "csel %[a0], %[t0], %[a0], eq\n\t"
            "csel %[a1], %[t1], %[a1], eq\n\t"
            "csel %[a2], %[t2], %[a2], eq\n\t"
            "csel %[a3], %[t3], %[a3], eq\n\t"
            "ldp  %[t0], %[t1], [%[p], #32]\n\t"
            "ldp  %[t2], %[t3], [%[p], #48]\n\t"
            "csel %[a4], %[t0], %[a4], eq\n\t"
            "csel %[a5], %[t1], %[a5], eq\n\t"
            "csel %[a6], %[t2], %[a6], eq\n\t"
            "csel %[a7], %[t3], %[a7], eq\n\t"
            "add  %[p], %[p], #64\n\t"
            "add  %[k], %[k], #1\n\t"
            "cmp  %[k], %[pts]\n\t"
            "b.ne 1b\n\t"
            "stp  %[a0], %[a1], [%[out], #0]\n\t"
            "stp  %[a2], %[a3], [%[out], #16]\n\t"
            "stp  %[a4], %[a5], [%[out], #32]\n\t"
            "stp  %[a6], %[a7], [%[out], #48]\n\t"
            : [p] "+&r"(p),
              [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
              [a4] "=&r"(a4), [a5] "=&r"(a5), [a6] "=&r"(a6), [a7] "=&r"(a7),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
              [k] "=&r"(k)
            : [out] "r"(out), [idx] "r"((uint64_t)idx), [pts] "r"((uint64_t)uECC_COMB_PTS)
            : "cc", "memory"
        );
    } else
#endif
#if uECC_ARM64_NEED_6
    if (nw == 6) {
        const uint64_t *p = tbl;
        uint64_t a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11;
        uint64_t t0, t1, t2, t3, k;
        __asm__ volatile (
            "ldp  %[a0],  %[a1],  [%[p], #0]\n\t"
            "ldp  %[a2],  %[a3],  [%[p], #16]\n\t"
            "ldp  %[a4],  %[a5],  [%[p], #32]\n\t"
            "ldp  %[a6],  %[a7],  [%[p], #48]\n\t"
            "ldp  %[a8],  %[a9],  [%[p], #64]\n\t"
            "ldp  %[a10], %[a11], [%[p], #80]\n\t"
            "add  %[p], %[p], #96\n\t"
            "mov  %[k], #1\n\t"
            "1:\n\t"
            "ldp  %[t0], %[t1], [%[p], #0]\n\t"
            "ldp  %[t2], %[t3], [%[p], #16]\n\t"
            "cmp  %[k], %[idx]\n\t"
            "csel %[a0], %[t0], %[a0], eq\n\t"
            "csel %[a1], %[t1], %[a1], eq\n\t"
            "csel %[a2], %[t2], %[a2], eq\n\t"
            "csel %[a3], %[t3], %[a3], eq\n\t"
            "ldp  %[t0], %[t1], [%[p], #32]\n\t"
            "ldp  %[t2], %[t3], [%[p], #48]\n\t"
            "csel %[a4], %[t0], %[a4], eq\n\t"
            "csel %[a5], %[t1], %[a5], eq\n\t"
            "csel %[a6], %[t2], %[a6], eq\n\t"
            "csel %[a7], %[t3], %[a7], eq\n\t"
            "ldp  %[t0], %[t1], [%[p], #64]\n\t"
            "ldp  %[t2], %[t3], [%[p], #80]\n\t"
            "csel %[a8],  %[t0], %[a8],  eq\n\t"
            "csel %[a9],  %[t1], %[a9],  eq\n\t"
            "csel %[a10], %[t2], %[a10], eq\n\t"
            "csel %[a11], %[t3], %[a11], eq\n\t"
            "add  %[p], %[p], #96\n\t"
            "add  %[k], %[k], #1\n\t"
            "cmp  %[k], %[pts]\n\t"
            "b.ne 1b\n\t"
            "stp  %[a0],  %[a1],  [%[out], #0]\n\t"
            "stp  %[a2],  %[a3],  [%[out], #16]\n\t"
            "stp  %[a4],  %[a5],  [%[out], #32]\n\t"
            "stp  %[a6],  %[a7],  [%[out], #48]\n\t"
            "stp  %[a8],  %[a9],  [%[out], #64]\n\t"
            "stp  %[a10], %[a11], [%[out], #80]\n\t"
            : [p] "+&r"(p),
              [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
              [a4] "=&r"(a4), [a5] "=&r"(a5), [a6] "=&r"(a6), [a7] "=&r"(a7),
              [a8] "=&r"(a8), [a9] "=&r"(a9), [a10] "=&r"(a10), [a11] "=&r"(a11),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
              [k] "=&r"(k)
            : [out] "r"(out), [idx] "r"((uint64_t)idx), [pts] "r"((uint64_t)uECC_COMB_PTS)
            : "cc", "memory"
        );
    } else
#endif
#if uECC_ARM64_NEED_3
    if (nw == 3) {
        const uint64_t *p = tbl;
        uint64_t a0, a1, a2, a3, a4, a5, t0, t1, t2, t3, k;
        __asm__ volatile (
            "ldp  %[a0], %[a1], [%[p], #0]\n\t"
            "ldp  %[a2], %[a3], [%[p], #16]\n\t"
            "ldp  %[a4], %[a5], [%[p], #32]\n\t"
            "add  %[p], %[p], #48\n\t"
            "mov  %[k], #1\n\t"
            "1:\n\t"
            "ldp  %[t0], %[t1], [%[p], #0]\n\t"
            "ldp  %[t2], %[t3], [%[p], #16]\n\t"
            "cmp  %[k], %[idx]\n\t"
            "csel %[a0], %[t0], %[a0], eq\n\t"
            "csel %[a1], %[t1], %[a1], eq\n\t"
            "csel %[a2], %[t2], %[a2], eq\n\t"
            "csel %[a3], %[t3], %[a3], eq\n\t"
            "ldp  %[t0], %[t1], [%[p], #32]\n\t"
            "csel %[a4], %[t0], %[a4], eq\n\t"
            "csel %[a5], %[t1], %[a5], eq\n\t"
            "add  %[p], %[p], #48\n\t"
            "add  %[k], %[k], #1\n\t"
            "cmp  %[k], %[pts]\n\t"
            "b.ne 1b\n\t"
            "stp  %[a0], %[a1], [%[out], #0]\n\t"
            "stp  %[a2], %[a3], [%[out], #16]\n\t"
            "stp  %[a4], %[a5], [%[out], #32]\n\t"
            : [p] "+&r"(p),
              [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
              [a3] "=&r"(a3), [a4] "=&r"(a4), [a5] "=&r"(a5),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
              [k] "=&r"(k)
            : [out] "r"(out), [idx] "r"((uint64_t)idx), [pts] "r"((uint64_t)uECC_COMB_PTS)
            : "cc", "memory"
        );
    } else
#endif
    {
        unsigned n2 = 2u * nw_u;
        uint8_t m;
        for (j = 0; j < n2; ++j) { out[j] = 0; }
        for (m = 0; m < (uint8_t)uECC_COMB_PTS; ++m) {
            uint64_t mk = ct_eq_mask(m, idx);
            for (j = 0; j < n2; ++j) {
                out[j] |= tbl[(unsigned)m * n2 + j] & mk;
            }
        }
    }
    uECC_vli_sub(ny, curve->p, oy, nw);
    uECC_BARRIER_G(nmask);
    for (j = 0; j < nw_u; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}
#define asm_ct_select_comb_point 1
#endif /* uECC_FIXED_BASE_COMB && (uECC_COMB_SELECT_FAST >= 2) */

#if uECC_MULT_WINDOW
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void ct_select_ram_point(uECC_word_t *ox,
                                uECC_word_t *oy,
                                const uECC_word_t *point,
                                const uECC_word_t *tab_x,
                                const uECC_word_t *tab_y,
                                uint8_t idx,
                                uint8_t neg,
                                uECC_Curve curve) {
    uECC_word_t ny[uECC_MAX_WORDS];
    uECC_word_t bn = (uECC_word_t)neg;
    uECC_word_t nmask;
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    unsigned nw_u = (unsigned)nw;
    unsigned j;
    uint64_t num_pts = (uint64_t)((1u << (uECC_MULT_WINDOW - 1)) - 1u);
    uECC_BARRIER_R(bn);
    nmask = (uECC_word_t)0 - bn;

#if uECC_ARM64_DESKTOP_TABLES && defined(__ARM_NEON)
#if uECC_CONSTANT_TIME
    #define ARM64_RAM_WIPE_64B \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v7.2d, #0\n\t"
    #define ARM64_RAM_WIPE_96B \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v5.2d, #0\n\t" \
        "movi   v6.2d, #0\n\t" \
        "movi   v23.2d, #0\n\t"
#else
    #define ARM64_RAM_WIPE_64B ""
    #define ARM64_RAM_WIPE_96B ""
#endif
#if uECC_ARM64_NEED_4
    if (nw == 4) {
        const uint64_t *px = tab_x;
        const uint64_t *py = tab_y;
        uint32_t n = (uint32_t)num_pts;
        __asm__ volatile (
            "ldp    q0, q1, [%[pt], #0]\n\t"
            "ldp    q2, q3, [%[pt], #32]\n\t"
            "dup    v4.4s, %w[idx]\n\t"
            "movi   v5.4s, #1\n\t"
            "movi   v6.4s, #1\n\t"
            "1:\n\t"
            "cmeq   v7.4s, v5.4s, v4.4s\n\t"
            "ldp    q16, q17, [%[px]], #32\n\t"
            "ldp    q18, q19, [%[py]], #32\n\t"
            "add    v5.4s, v5.4s, v6.4s\n\t"
            "bit    v0.16b, v16.16b, v7.16b\n\t"
            "bit    v1.16b, v17.16b, v7.16b\n\t"
            "bit    v2.16b, v18.16b, v7.16b\n\t"
            "bit    v3.16b, v19.16b, v7.16b\n\t"
            "subs   %w[n], %w[n], #1\n\t"
            "b.ne   1b\n\t"
            "stp    q0, q1, [%[ox], #0]\n\t"
            "stp    q2, q3, [%[oy], #0]\n\t"
            ARM64_RAM_WIPE_64B
            : [px] "+&r"(px), [py] "+&r"(py), [n] "+&r"(n)
            : [pt] "r"(point), [ox] "r"(ox), [oy] "r"(oy), [idx] "r"((uint32_t)idx)
            : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
              "v16", "v17", "v18", "v19", "cc", "memory"
        );
    } else
#endif
#if uECC_ARM64_NEED_6
    if (nw == 6) {
        const uint64_t *px = tab_x;
        const uint64_t *py = tab_y;
        uint32_t n = (uint32_t)num_pts;
        __asm__ volatile (
            "ldp    q0, q1, [%[pt], #0]\n\t"
            "ldr    q2, [%[pt], #32]\n\t"
            "ldp    q3, q4, [%[pt], #48]\n\t"
            "ldr    q5, [%[pt], #80]\n\t"
            "dup    v6.4s, %w[idx]\n\t"
            "movi   v7.4s, #1\n\t"
            "movi   v22.4s, #1\n\t"
            "1:\n\t"
            "cmeq   v23.4s, v7.4s, v6.4s\n\t"
            "ldp    q16, q17, [%[px]], #32\n\t"
            "ldr    q18, [%[px]], #16\n\t"
            "ldp    q19, q20, [%[py]], #32\n\t"
            "ldr    q21, [%[py]], #16\n\t"
            "add    v7.4s, v7.4s, v22.4s\n\t"
            "bit    v0.16b, v16.16b, v23.16b\n\t"
            "bit    v1.16b, v17.16b, v23.16b\n\t"
            "bit    v2.16b, v18.16b, v23.16b\n\t"
            "bit    v3.16b, v19.16b, v23.16b\n\t"
            "bit    v4.16b, v20.16b, v23.16b\n\t"
            "bit    v5.16b, v21.16b, v23.16b\n\t"
            "subs   %w[n], %w[n], #1\n\t"
            "b.ne   1b\n\t"
            "stp    q0, q1, [%[ox], #0]\n\t"
            "str    q2, [%[ox], #32]\n\t"
            "stp    q3, q4, [%[oy], #0]\n\t"
            "str    q5, [%[oy], #32]\n\t"
            ARM64_RAM_WIPE_96B
            : [px] "+&r"(px), [py] "+&r"(py), [n] "+&r"(n)
            : [pt] "r"(point), [ox] "r"(ox), [oy] "r"(oy), [idx] "r"((uint32_t)idx)
            : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
              "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23",
              "cc", "memory"
        );
    } else
#endif
#if uECC_ARM64_NEED_3
    if (nw == 3) {
        const uint64_t *px = tab_x;
        const uint64_t *py = tab_y;
        const uint64_t *pty = point + 3;
        uint32_t n = (uint32_t)num_pts;
        __asm__ volatile (
            "ldr    q0, [%[pt], #0]\n\t"
            "ldr    d1, [%[pt], #16]\n\t"
            "ldr    q2, [%[pty], #0]\n\t"
            "ldr    d3, [%[pty], #16]\n\t"
            "dup    v4.4s, %w[idx]\n\t"
            "movi   v5.4s, #1\n\t"
            "movi   v6.4s, #1\n\t"
            "1:\n\t"
            "cmeq   v7.4s, v5.4s, v4.4s\n\t"
            "ldr    q16, [%[px], #0]\n\t"
            "ldr    d17, [%[px], #16]\n\t"
            "add    %[px], %[px], #24\n\t"
            "ldr    q18, [%[py], #0]\n\t"
            "ldr    d19, [%[py], #16]\n\t"
            "add    %[py], %[py], #24\n\t"
            "add    v5.4s, v5.4s, v6.4s\n\t"
            "bit    v0.16b, v16.16b, v7.16b\n\t"
            "bit    v1.16b, v17.16b, v7.16b\n\t"
            "bit    v2.16b, v18.16b, v7.16b\n\t"
            "bit    v3.16b, v19.16b, v7.16b\n\t"
            "subs   %w[n], %w[n], #1\n\t"
            "b.ne   1b\n\t"
            "str    q0, [%[ox], #0]\n\t"
            "str    d1, [%[ox], #16]\n\t"
            "str    q2, [%[oy], #0]\n\t"
            "str    d3, [%[oy], #16]\n\t"
            ARM64_RAM_WIPE_64B
            : [px] "+&r"(px), [py] "+&r"(py), [n] "+&r"(n)
            : [pt] "r"(point), [pty] "r"(pty), [ox] "r"(ox), [oy] "r"(oy), [idx] "r"((uint32_t)idx)
            : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
              "v16", "v17", "v18", "v19", "cc", "memory"
        );
    } else
#endif
#undef ARM64_RAM_WIPE_64B
#undef ARM64_RAM_WIPE_96B
#else /* !(uECC_ARM64_DESKTOP_TABLES && defined(__ARM_NEON)) */
#if uECC_ARM64_NEED_4
    if (nw == 4) {
        const uint64_t *px = tab_x;
        const uint64_t *py = tab_y;
        uint64_t x0, x1, x2, x3, y0, y1, y2, y3;
        uint64_t t0, t1, t2, t3, k;
        __asm__ volatile (
            "ldp  %[x0], %[x1], [%[pt], #0]\n\t"
            "ldp  %[x2], %[x3], [%[pt], #16]\n\t"
            "ldp  %[y0], %[y1], [%[pt], #32]\n\t"
            "ldp  %[y2], %[y3], [%[pt], #48]\n\t"
            "mov  %[k], #1\n\t"
            "1:\n\t"
            "ldp  %[t0], %[t1], [%[px], #0]\n\t"
            "ldp  %[t2], %[t3], [%[px], #16]\n\t"
            "cmp  %[k], %[idx]\n\t"
            "csel %[x0], %[t0], %[x0], eq\n\t"
            "csel %[x1], %[t1], %[x1], eq\n\t"
            "csel %[x2], %[t2], %[x2], eq\n\t"
            "csel %[x3], %[t3], %[x3], eq\n\t"
            "ldp  %[t0], %[t1], [%[py], #0]\n\t"
            "ldp  %[t2], %[t3], [%[py], #16]\n\t"
            "csel %[y0], %[t0], %[y0], eq\n\t"
            "csel %[y1], %[t1], %[y1], eq\n\t"
            "csel %[y2], %[t2], %[y2], eq\n\t"
            "csel %[y3], %[t3], %[y3], eq\n\t"
            "add  %[px], %[px], #32\n\t"
            "add  %[py], %[py], #32\n\t"
            "add  %[k], %[k], #1\n\t"
            "cmp  %[k], %[end]\n\t"
            "b.ne 1b\n\t"
            "stp  %[x0], %[x1], [%[ox], #0]\n\t"
            "stp  %[x2], %[x3], [%[ox], #16]\n\t"
            "stp  %[y0], %[y1], [%[oy], #0]\n\t"
            "stp  %[y2], %[y3], [%[oy], #16]\n\t"
            : [px] "+&r"(px), [py] "+&r"(py),
              [x0] "=&r"(x0), [x1] "=&r"(x1), [x2] "=&r"(x2), [x3] "=&r"(x3),
              [y0] "=&r"(y0), [y1] "=&r"(y1), [y2] "=&r"(y2), [y3] "=&r"(y3),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
              [k] "=&r"(k)
            : [pt] "r"(point), [ox] "r"(ox), [oy] "r"(oy),
              [idx] "r"((uint64_t)idx), [end] "r"(num_pts + 1u)
            : "cc", "memory"
        );
    } else
#endif
#if uECC_ARM64_NEED_6
    if (nw == 6) {
        const uint64_t *px = tab_x;
        const uint64_t *py = tab_y;
        uint64_t x0, x1, x2, x3, x4, x5, y0, y1, y2, y3, y4, y5;
        uint64_t t0, t1, t2, t3, k;
        __asm__ volatile (
            "ldp  %[x0], %[x1], [%[pt], #0]\n\t"
            "ldp  %[x2], %[x3], [%[pt], #16]\n\t"
            "ldp  %[x4], %[x5], [%[pt], #32]\n\t"
            "ldp  %[y0], %[y1], [%[pt], #48]\n\t"
            "ldp  %[y2], %[y3], [%[pt], #64]\n\t"
            "ldp  %[y4], %[y5], [%[pt], #80]\n\t"
            "mov  %[k], #1\n\t"
            "1:\n\t"
            "ldp  %[t0], %[t1], [%[px], #0]\n\t"
            "ldp  %[t2], %[t3], [%[px], #16]\n\t"
            "cmp  %[k], %[idx]\n\t"
            "csel %[x0], %[t0], %[x0], eq\n\t"
            "csel %[x1], %[t1], %[x1], eq\n\t"
            "csel %[x2], %[t2], %[x2], eq\n\t"
            "csel %[x3], %[t3], %[x3], eq\n\t"
            "ldp  %[t0], %[t1], [%[px], #32]\n\t"
            "ldp  %[t2], %[t3], [%[py], #0]\n\t"
            "csel %[x4], %[t0], %[x4], eq\n\t"
            "csel %[x5], %[t1], %[x5], eq\n\t"
            "csel %[y0], %[t2], %[y0], eq\n\t"
            "csel %[y1], %[t3], %[y1], eq\n\t"
            "ldp  %[t0], %[t1], [%[py], #16]\n\t"
            "ldp  %[t2], %[t3], [%[py], #32]\n\t"
            "csel %[y2], %[t0], %[y2], eq\n\t"
            "csel %[y3], %[t1], %[y3], eq\n\t"
            "csel %[y4], %[t2], %[y4], eq\n\t"
            "csel %[y5], %[t3], %[y5], eq\n\t"
            "add  %[px], %[px], #48\n\t"
            "add  %[py], %[py], #48\n\t"
            "add  %[k], %[k], #1\n\t"
            "cmp  %[k], %[end]\n\t"
            "b.ne 1b\n\t"
            "stp  %[x0], %[x1], [%[ox], #0]\n\t"
            "stp  %[x2], %[x3], [%[ox], #16]\n\t"
            "stp  %[x4], %[x5], [%[ox], #32]\n\t"
            "stp  %[y0], %[y1], [%[oy], #0]\n\t"
            "stp  %[y2], %[y3], [%[oy], #16]\n\t"
            "stp  %[y4], %[y5], [%[oy], #32]\n\t"
            : [px] "+&r"(px), [py] "+&r"(py),
              [x0] "=&r"(x0), [x1] "=&r"(x1), [x2] "=&r"(x2),
              [x3] "=&r"(x3), [x4] "=&r"(x4), [x5] "=&r"(x5),
              [y0] "=&r"(y0), [y1] "=&r"(y1), [y2] "=&r"(y2),
              [y3] "=&r"(y3), [y4] "=&r"(y4), [y5] "=&r"(y5),
              [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3),
              [k] "=&r"(k)
            : [pt] "r"(point), [ox] "r"(ox), [oy] "r"(oy),
              [idx] "r"((uint64_t)idx), [end] "r"(num_pts + 1u)
            : "cc", "memory"
        );
    } else
#endif
#endif /* uECC_ARM64_DESKTOP_TABLES && defined(__ARM_NEON) */
    {
        uint8_t m;
        uint64_t mk0 = ct_eq_mask(0u, idx);
        for (j = 0; j < nw_u; ++j) {
            ox[j] = point[j] & mk0;
            oy[j] = point[nw_u + j] & mk0;
        }
        for (m = 0; m < (uint8_t)num_pts; ++m) {
            uint64_t mk = ct_eq_mask((uint8_t)(m + 1u), idx);
            for (j = 0; j < nw_u; ++j) {
                ox[j] |= tab_x[(unsigned)m * nw_u + j] & mk;
                oy[j] |= tab_y[(unsigned)m * nw_u + j] & mk;
            }
        }
    }
    uECC_vli_sub(ny, curve->p, oy, nw);
    uECC_BARRIER_G(nmask);
    for (j = 0; j < nw_u; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}
#define asm_ct_select_ram_point 1
#endif /* uECC_MULT_WINDOW */

#endif /* uECC_HAS_WEIERSTRASS */

#endif /* _UECC_ASM_ARM64_H_ */
