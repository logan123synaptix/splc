/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Desktop-tier AArch64 0-doubling w=6 fixed-base Ed25519 / X25519 scalar multiplication:
   - Reuses the 43-window signed radix-2^6 Niels table x64_ed25519_dtbl (127.5 KB,
     64-byte aligned) directly from x64_desktop_tables.inc (zero table duplication).
   - 128-bit NEON/ASIMD constant-time linear Niels scanner (ldp q + cmeq + bit, with
     pure-GPR ldp+csel fallback under -march=armv8-a+nosimd) and fused conditional
     Niels negation.
   - 43 mixed Niels additions, ZERO point doublings.
   - 100% constant-time, cache-safe (unconditional linear loads, register-only blends),
     freestanding C99 & C++ clean (no <arm_neon.h>). */

#ifndef _UECC_ASM_X25519_ARM64_DESKTOP_H_
#define _UECC_ASM_X25519_ARM64_DESKTOP_H_

#if uECC_ARM64_DESKTOP_TABLES && uECC_X25519_COMB && uECC_SUPPORTS_CURVE25519 && \
    (uECC_PLATFORM == uECC_arm64) && (uECC_WORD_SIZE == 8) && uECC_HAVE_GNU_ASM

#ifndef ARM64_WIPE
#if uECC_CONSTANT_TIME
uECC_MAYBE_UNUSED
static void arm64_wipe_bytes(void *buf, size_t len) {
    uint8_t *p = (uint8_t *)buf;
    size_t n = len;
    __asm__ volatile (
        "cbz    %[n], 2f\n\t"
        "1:\n\t"
        "strb   wzr, [%[p]], #1\n\t"
        "subs   %[n], %[n], #1\n\t"
        "b.ne   1b\n\t"
        "2:\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        :
        : "cc", "memory"
    );
}
#define ARM64_WIPE(obj) arm64_wipe_bytes(&(obj), sizeof(obj))
#else
#define ARM64_WIPE(obj) ((void)0)
#endif
#endif /* ARM64_WIPE */

/* Branchless signed radix-2^6 recoding of arbitrary 256-bit scalar s[32] into 43 digits:
   d[0..41] in [-32, +31], d[42] in [0, 16], satisfying sum_{j=0}^{42} d[j] * 2^(6*j) == s. */
static void arm64_ed25519_recode_w6(int8_t d[43], const uint8_t s[32]) {
    unsigned j;
    int carry = 0;
    for (j = 0u; j < 42u; ++j) {
        unsigned bit = j * 6u;
        unsigned byte = bit >> 3;
        unsigned sh = bit & 7u;
        unsigned v = (unsigned)s[byte] >> sh;
        int val;
        if (sh > 2u && (byte + 1u) < 32u) {
            v |= (unsigned)s[byte + 1u] << (8u - sh);
        }
        val = (int)(v & 63u) + carry;
        carry = (val + 32) >> 6;
        d[j] = (int8_t)(val - (carry << 6));
    }
    d[42] = (int8_t)((int)(s[31] >> 4) + carry);
}

/* Branchless magnitude & sign extraction from signed digit d in [-32, +31]:
   returns |d| in 0..32 and sets *neg_out = (d < 0 ? 1 : 0). */
uECC_INLINE uint32_t arm64_ed25519_digit_abs(int8_t d, uint32_t *neg_out) {
    uint32_t du = (uint32_t)(int32_t)d;
    uint32_t sign = du >> 31;
    uint32_t smask;
    uECC_BARRIER_R(sign);
    smask = 0u - sign;
    *neg_out = sign;
    return (du ^ smask) - smask;
}

#if defined(__ARM_NEON)

#if uECC_CONSTANT_TIME
    #define ARM64_NIELS_WIPE \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v5.2d, #0\n\t" \
        "movi   v6.2d, #0\n\t" \
        "movi   v16.2d, #0\n\t" \
        "movi   v17.2d, #0\n\t" \
        "movi   v23.2d, #0\n\t"
#else
    #define ARM64_NIELS_WIPE ""
#endif

/* Constant-time NEON linear scan of `count` (32 or 16) 96-byte Niels entries with fused
   conditional negation when neg == 1: abs_d == 0 keeps identity (yp=1, ym=1, d2xy=0);
   abs_d in 1..count selects tbl[abs_d - 1], then swaps (yp, ym) and negates d2xy if neg. */
uECC_MAYBE_UNUSED
static void arm64_ed25519_sel_niels(uint64_t out[12],
                                    const uint64_t *tbl,
                                    uint32_t count,
                                    uint32_t abs_d,
                                    uint32_t neg) {
    const uint64_t *p = tbl;
    uint32_t n = count;
    uint64_t one64 = 1ull;
    uint64_t w0, w1, w2, w3, n0, n1, n2, n3, k, c;

    __asm__ volatile (
        "movi   v0.2d, #0\n\t"
        "mov    v0.d[0], %[one64]\n\t"
        "movi   v1.2d, #0\n\t"
        "mov    v2.16b, v0.16b\n\t"
        "movi   v3.2d, #0\n\t"
        "movi   v4.2d, #0\n\t"
        "movi   v5.2d, #0\n\t"
        "dup    v6.4s, %w[abs_d]\n\t"
        "movi   v7.4s, #1\n\t"
        "movi   v22.4s, #1\n\t"
        "1:\n\t"
        "cmeq   v23.4s, v7.4s, v6.4s\n\t"
        "ldp    q16, q17, [%[p]], #32\n\t"
        "ldp    q18, q19, [%[p]], #32\n\t"
        "ldp    q20, q21, [%[p]], #32\n\t"
        "add    v7.4s, v7.4s, v22.4s\n\t"
        "bit    v0.16b, v16.16b, v23.16b\n\t"
        "bit    v1.16b, v17.16b, v23.16b\n\t"
        "bit    v2.16b, v18.16b, v23.16b\n\t"
        "bit    v3.16b, v19.16b, v23.16b\n\t"
        "bit    v4.16b, v20.16b, v23.16b\n\t"
        "bit    v5.16b, v21.16b, v23.16b\n\t"
        "subs   %w[n], %w[n], #1\n\t"
        "b.ne   1b\n\t"
        /* Conditional swap of (yp, ym) = (v0..v1, v2..v3) when neg == 1 */
        "dup    v23.4s, %w[neg]\n\t"
        "cmeq   v23.4s, v23.4s, v22.4s\n\t"
        "mov    v16.16b, v0.16b\n\t"
        "mov    v17.16b, v1.16b\n\t"
        "bit    v0.16b, v2.16b, v23.16b\n\t"
        "bit    v1.16b, v3.16b, v23.16b\n\t"
        "bit    v2.16b, v16.16b, v23.16b\n\t"
        "bit    v3.16b, v17.16b, v23.16b\n\t"
        "stp    q0, q1, [%[out], #0]\n\t"
        "stp    q2, q3, [%[out], #32]\n\t"
        "stp    q4, q5, [%[out], #64]\n\t"
        ARM64_NIELS_WIPE
        : [p] "+&r"(p), [n] "+&r"(n)
        : [abs_d] "r"(abs_d), [neg] "r"(neg), [one64] "r"(one64), [out] "r"(out)
        : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
          "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23",
          "cc", "memory"
    );

    /* Constant-time conditional negation of d2xy = out[8..11] mod (2^256 - 38). */
    __asm__ volatile (
        "ldp    %[w0], %[w1], [%[d2], #0]\n\t"
        "ldp    %[w2], %[w3], [%[d2], #16]\n\t"
        "mov    %[k], #38\n\t"
        "subs   %[n0], xzr, %[w0]\n\t"
        "sbcs   %[n1], xzr, %[w1]\n\t"
        "sbcs   %[n2], xzr, %[w2]\n\t"
        "sbcs   %[n3], xzr, %[w3]\n\t"
        "csel   %[c], %[k], xzr, cc\n\t"
        "subs   %[n0], %[n0], %[c]\n\t"
        "sbcs   %[n1], %[n1], xzr\n\t"
        "sbcs   %[n2], %[n2], xzr\n\t"
        "sbcs   %[n3], %[n3], xzr\n\t"
        "csel   %[c], %[k], xzr, cc\n\t"
        "sub    %[n0], %[n0], %[c]\n\t"
        "cmp    %w[neg], #0\n\t"
        "csel   %[w0], %[n0], %[w0], ne\n\t"
        "csel   %[w1], %[n1], %[w1], ne\n\t"
        "csel   %[w2], %[n2], %[w2], ne\n\t"
        "csel   %[w3], %[n3], %[w3], ne\n\t"
        "stp    %[w0], %[w1], [%[d2], #0]\n\t"
        "stp    %[w2], %[w3], [%[d2], #16]\n\t"
        : [w0] "=&r"(w0), [w1] "=&r"(w1), [w2] "=&r"(w2), [w3] "=&r"(w3),
          [n0] "=&r"(n0), [n1] "=&r"(n1), [n2] "=&r"(n2), [n3] "=&r"(n3),
          [k] "=&r"(k), [c] "=&r"(c)
        : [d2] "r"(out + 8), [neg] "r"(neg)
        : "cc", "memory"
    );
}


#undef ARM64_NIELS_WIPE

#else /* !defined(__ARM_NEON): pure-GPR ldp+csel fallback (-march=armv8-a+nosimd) */

uECC_MAYBE_UNUSED
static void arm64_ed25519_sel_niels(uint64_t out[12],
                                    const uint64_t *tbl,
                                    uint32_t count,
                                    uint32_t abs_d,
                                    uint32_t neg) {
    const uint64_t *p = tbl;
    uint64_t w0, w1, w2, w3, w4, w5, w6, w7, w8, w9, w10, w11;
    uint64_t t0, t1, k;
    uint64_t abs64 = (uint64_t)abs_d;
    uint64_t neg64 = (uint64_t)neg;
    uint64_t end64 = (uint64_t)count;
    __asm__ volatile (
        "mov    %[w0],  #1\n\t"
        "mov    %[w1],  xzr\n\t"
        "mov    %[w2],  xzr\n\t"
        "mov    %[w3],  xzr\n\t"
        "mov    %[w4],  #1\n\t"
        "mov    %[w5],  xzr\n\t"
        "mov    %[w6],  xzr\n\t"
        "mov    %[w7],  xzr\n\t"
        "mov    %[w8],  xzr\n\t"
        "mov    %[w9],  xzr\n\t"
        "mov    %[w10], xzr\n\t"
        "mov    %[w11], xzr\n\t"
        "mov    %[k],   #1\n\t"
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
        "cmp    %[k], %[end]\n\t"
        "b.ls   1b\n\t"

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
        : [out] "r"(out), [idx] "r"(abs64), [neg] "r"(neg64), [end] "r"(end64)
        : "cc", "memory"
    );
}


#endif /* defined(__ARM_NEON) */

uECC_MAYBE_UNUSED
static void arm64_ed25519_scalarmult_base_desktop(uECC_word_t *X,
                                                  uECC_word_t *Y,
                                                  uECC_word_t *Z,
                                                  const uint8_t scalar[32],
                                                  int need_X) {
    int8_t d[43];
    uECC_word_t T[uECC_X25519_WORDS];
    uECC_word_t niels[3 * uECC_X25519_WORDS];
    uECC_word_t t0[uECC_X25519_WORDS], t1[uECC_X25519_WORDS], t2[uECC_X25519_WORDS];
    unsigned j;

    arm64_ed25519_recode_w6(d, scalar);

    /* Z-blinded identity (0 : z : z : 0) */
    uECC_vli_clear(X, uECC_X25519_WORDS);
    (void)fe25519_random_z(Z);
    uECC_vli_set(Y, Z, uECC_X25519_WORDS);
    uECC_vli_clear(T, uECC_X25519_WORDS);

    for (j = 0u; j < 43u; ++j) {
        uint32_t neg = 0u;
        uint32_t abs_d = arm64_ed25519_digit_abs(d[j], &neg);
        uint32_t cnt = (j == 42u) ? 16u : 32u;
        const uint64_t *win = x64_ed25519_dtbl + (size_t)j * 32u * (size_t)12;

        arm64_ed25519_sel_niels(niels, win, cnt, abs_d, neg);
        ed25519_ge_add_niels(X, Y, Z, T, niels, t0, t1, t2,
                             (j < 42u) ? 1 : 0, (j < 42u) ? 1 : need_X);
    }
    ARM64_WIPE(d);
    ARM64_WIPE(niels);
}

#define asm_ed25519_scalarmult_base_desktop 1

#endif /* uECC_ARM64_DESKTOP_TABLES && uECC_X25519_COMB && AArch64 GNU asm */
#endif /* _UECC_ASM_X25519_ARM64_DESKTOP_H_ */
