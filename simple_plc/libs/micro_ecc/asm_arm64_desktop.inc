/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Desktop-tier AArch64 constant-time table scanners (128-bit NEON/ASIMD with
   pure-GPR ldp+csel fallback for -march=armv8-a+nosimd) and 0-doubling w=7
   regular odd signed-digit fixed-base Weierstrass scalar multiplication
   (arm64_ecc_mult_G_desktop).

   - Reuses x64_desktop_tables.inc directly (zero table duplication).
   - Zero point doublings (36 madds for 256-bit curves, 54 madds for 384-bit curves).
   - 100% constant-time and cache-safe: every entry in each window is unconditionally
     loaded in linear order and selected in registers (no secret-dependent branches,
     addresses, or tbl/tbx gathers).
   - Zero external headers (<arm_neon.h> not required); freestanding C99 & C++ clean. */

#ifndef _UECC_ASM_ARM64_DESKTOP_H_
#define _UECC_ASM_ARM64_DESKTOP_H_

#if uECC_ARM64_DESKTOP_TABLES && (uECC_PLATFORM == uECC_arm64) && \
    (uECC_WORD_SIZE == 8) && uECC_HAVE_GNU_ASM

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

/* ============================================================================
   Constant-time linear table scanners (unconditional loads, register-only blend)
   ============================================================================ */

#if uECC_WEIER_DESKTOP_ACTIVE

#if defined(__ARM_NEON)

#if uECC_CONSTANT_TIME
    #define ARM64_DTBL_WIPE_64B \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v7.2d, #0\n\t"
    #define ARM64_DTBL_WIPE_96B \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v5.2d, #0\n\t" \
        "movi   v6.2d, #0\n\t" \
        "movi   v23.2d, #0\n\t"
    #define ARM64_DTBL_WIPE_48B \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v7.2d, #0\n\t" \
        "movi   v16.2d, #0\n\t" \
        "movi   v17.2d, #0\n\t"
#else
    #define ARM64_DTBL_WIPE_64B ""
    #define ARM64_DTBL_WIPE_96B ""
    #define ARM64_DTBL_WIPE_48B ""
#endif

/* ---- 64-byte affine points (4-word curves: secp224r1, secp256r1, secp256k1, bp256) ---- */

uECC_MAYBE_UNUSED
static void arm64_dtbl_sel_64b(uint64_t *ox,
                               uint64_t *oy,
                               const uint64_t *tbl,
                               uint32_t count,
                               uint32_t idx) {
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "movi   v0.2d, #0\n\t"
        "movi   v1.2d, #0\n\t"
        "movi   v2.2d, #0\n\t"
        "movi   v3.2d, #0\n\t"
        "dup    v4.4s, %w[idx]\n\t"
        "movi   v5.4s, #0\n\t"
        "movi   v6.4s, #1\n\t"
        "1:\n\t"
        "cmeq   v7.4s, v5.4s, v4.4s\n\t"
        "ldp    q16, q17, [%[p]], #32\n\t"
        "ldp    q18, q19, [%[p]], #32\n\t"
        "add    v5.4s, v5.4s, v6.4s\n\t"
        "bit    v0.16b, v16.16b, v7.16b\n\t"
        "bit    v1.16b, v17.16b, v7.16b\n\t"
        "bit    v2.16b, v18.16b, v7.16b\n\t"
        "bit    v3.16b, v19.16b, v7.16b\n\t"
        "subs   %w[n], %w[n], #1\n\t"
        "b.ne   1b\n\t"
        "stp    q0, q1, [%[ox], #0]\n\t"
        "stp    q2, q3, [%[oy], #0]\n\t"
        ARM64_DTBL_WIPE_64B
        : [p] "+&r"(p), [n] "+&r"(n)
        : [idx] "r"(idx), [ox] "r"(ox), [oy] "r"(oy)
        : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
          "v16", "v17", "v18", "v19", "cc", "memory"
    );
}

/* ---- 96-byte affine points (6-word curves: secp384r1, brainpoolP384r1) ---- */

#if uECC_SUPPORTS_384
uECC_MAYBE_UNUSED
static void arm64_dtbl_sel_96b(uint64_t *ox,
                               uint64_t *oy,
                               const uint64_t *tbl,
                               uint32_t count,
                               uint32_t idx) {
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "movi   v0.2d, #0\n\t"
        "movi   v1.2d, #0\n\t"
        "movi   v2.2d, #0\n\t"
        "movi   v3.2d, #0\n\t"
        "movi   v4.2d, #0\n\t"
        "movi   v5.2d, #0\n\t"
        "dup    v6.4s, %w[idx]\n\t"
        "movi   v7.4s, #0\n\t"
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
        "stp    q0, q1, [%[ox], #0]\n\t"
        "str    q2, [%[ox], #32]\n\t"
        "stp    q3, q4, [%[oy], #0]\n\t"
        "str    q5, [%[oy], #32]\n\t"
        ARM64_DTBL_WIPE_96B
        : [p] "+&r"(p), [n] "+&r"(n)
        : [idx] "r"(idx), [ox] "r"(ox), [oy] "r"(oy)
        : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
          "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23",
          "cc", "memory"
    );
}
#endif /* uECC_SUPPORTS_384 */

/* ---- 48-byte affine points (3-word curves: secp160r1, secp192r1) ---- */

#if uECC_SUPPORTS_secp160r1 || uECC_SUPPORTS_secp192r1
uECC_MAYBE_UNUSED
static void arm64_dtbl_sel_48b(uint64_t *ox,
                               uint64_t *oy,
                               const uint64_t *tbl,
                               uint32_t count,
                               uint32_t idx) {
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "movi   v0.2d, #0\n\t"
        "movi   v1.2d, #0\n\t"
        "movi   v2.2d, #0\n\t"
        "dup    v4.4s, %w[idx]\n\t"
        "movi   v5.4s, #0\n\t"
        "movi   v6.4s, #1\n\t"
        "1:\n\t"
        "cmeq   v7.4s, v5.4s, v4.4s\n\t"
        "ldp    q16, q17, [%[p]], #32\n\t"
        "ldr    q18, [%[p]], #16\n\t"
        "add    v5.4s, v5.4s, v6.4s\n\t"
        "bit    v0.16b, v16.16b, v7.16b\n\t"
        "bit    v1.16b, v17.16b, v7.16b\n\t"
        "bit    v2.16b, v18.16b, v7.16b\n\t"
        "subs   %w[n], %w[n], #1\n\t"
        "b.ne   1b\n\t"
        "str    q0, [%[ox], #0]\n\t"
        "str    d1, [%[ox], #16]\n\t"
        "ext    v16.16b, v1.16b, v2.16b, #8\n\t"
        "str    q16, [%[oy], #0]\n\t"
        "ext    v17.16b, v2.16b, v2.16b, #8\n\t"
        "str    d17, [%[oy], #16]\n\t"
        ARM64_DTBL_WIPE_48B
        : [p] "+&r"(p), [n] "+&r"(n)
        : [idx] "r"(idx), [ox] "r"(ox), [oy] "r"(oy)
        : "v0", "v1", "v2", "v4", "v5", "v6", "v7",
          "v16", "v17", "v18", "cc", "memory"
    );
}
#endif /* uECC_SUPPORTS_secp160r1 || uECC_SUPPORTS_secp192r1 */

#undef ARM64_DTBL_WIPE_64B
#undef ARM64_DTBL_WIPE_96B
#undef ARM64_DTBL_WIPE_48B

#else /* !defined(__ARM_NEON): pure-GPR ldp+csel fallback (-march=armv8-a+nosimd) */

uECC_MAYBE_UNUSED
static void arm64_dtbl_sel_64b(uint64_t *ox,
                               uint64_t *oy,
                               const uint64_t *tbl,
                               uint32_t count,
                               uint32_t idx) {
    const uint64_t *p = tbl;
    uint64_t a0, a1, a2, a3, a4, a5, a6, a7, t0, t1, k;
    __asm__ volatile (
        "mov    %[a0], xzr\n\t"
        "mov    %[a1], xzr\n\t"
        "mov    %[a2], xzr\n\t"
        "mov    %[a3], xzr\n\t"
        "mov    %[a4], xzr\n\t"
        "mov    %[a5], xzr\n\t"
        "mov    %[a6], xzr\n\t"
        "mov    %[a7], xzr\n\t"
        "mov    %[k], xzr\n\t"
        "1:\n\t"
        "cmp    %[k], %[idx]\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a0], %[t0], %[a0], eq\n\t"
        "csel   %[a1], %[t1], %[a1], eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a2], %[t0], %[a2], eq\n\t"
        "csel   %[a3], %[t1], %[a3], eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a4], %[t0], %[a4], eq\n\t"
        "csel   %[a5], %[t1], %[a5], eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a6], %[t0], %[a6], eq\n\t"
        "csel   %[a7], %[t1], %[a7], eq\n\t"
        "add    %[k], %[k], #1\n\t"
        "cmp    %[k], %[cnt]\n\t"
        "b.lo   1b\n\t"
        "stp    %[a0], %[a1], [%[ox], #0]\n\t"
        "stp    %[a2], %[a3], [%[ox], #16]\n\t"
        "stp    %[a4], %[a5], [%[oy], #0]\n\t"
        "stp    %[a6], %[a7], [%[oy], #16]\n\t"
        : [p] "+&r"(p),
          [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
          [a4] "=&r"(a4), [a5] "=&r"(a5), [a6] "=&r"(a6), [a7] "=&r"(a7),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [k] "=&r"(k)
        : [ox] "r"(ox), [oy] "r"(oy), [idx] "r"((uint64_t)idx), [cnt] "r"((uint64_t)count)
        : "cc", "memory"
    );
}

#if uECC_SUPPORTS_384
uECC_MAYBE_UNUSED
static void arm64_dtbl_sel_96b(uint64_t *ox,
                               uint64_t *oy,
                               const uint64_t *tbl,
                               uint32_t count,
                               uint32_t idx) {
    const uint64_t *p = tbl;
    uint64_t a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, t0, t1, k;
    __asm__ volatile (
        "mov    %[a0],  xzr\n\t"
        "mov    %[a1],  xzr\n\t"
        "mov    %[a2],  xzr\n\t"
        "mov    %[a3],  xzr\n\t"
        "mov    %[a4],  xzr\n\t"
        "mov    %[a5],  xzr\n\t"
        "mov    %[a6],  xzr\n\t"
        "mov    %[a7],  xzr\n\t"
        "mov    %[a8],  xzr\n\t"
        "mov    %[a9],  xzr\n\t"
        "mov    %[a10], xzr\n\t"
        "mov    %[a11], xzr\n\t"
        "mov    %[k],   xzr\n\t"
        "1:\n\t"
        "cmp    %[k], %[idx]\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a0],  %[t0], %[a0],  eq\n\t"
        "csel   %[a1],  %[t1], %[a1],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a2],  %[t0], %[a2],  eq\n\t"
        "csel   %[a3],  %[t1], %[a3],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a4],  %[t0], %[a4],  eq\n\t"
        "csel   %[a5],  %[t1], %[a5],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a6],  %[t0], %[a6],  eq\n\t"
        "csel   %[a7],  %[t1], %[a7],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a8],  %[t0], %[a8],  eq\n\t"
        "csel   %[a9],  %[t1], %[a9],  eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a10], %[t0], %[a10], eq\n\t"
        "csel   %[a11], %[t1], %[a11], eq\n\t"
        "add    %[k], %[k], #1\n\t"
        "cmp    %[k], %[cnt]\n\t"
        "b.lo   1b\n\t"
        "stp    %[a0],  %[a1],  [%[ox], #0]\n\t"
        "stp    %[a2],  %[a3],  [%[ox], #16]\n\t"
        "stp    %[a4],  %[a5],  [%[ox], #32]\n\t"
        "stp    %[a6],  %[a7],  [%[oy], #0]\n\t"
        "stp    %[a8],  %[a9],  [%[oy], #16]\n\t"
        "stp    %[a10], %[a11], [%[oy], #32]\n\t"
        : [p] "+&r"(p),
          [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2), [a3] "=&r"(a3),
          [a4] "=&r"(a4), [a5] "=&r"(a5), [a6] "=&r"(a6), [a7] "=&r"(a7),
          [a8] "=&r"(a8), [a9] "=&r"(a9), [a10] "=&r"(a10), [a11] "=&r"(a11),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [k] "=&r"(k)
        : [ox] "r"(ox), [oy] "r"(oy), [idx] "r"((uint64_t)idx), [cnt] "r"((uint64_t)count)
        : "cc", "memory"
    );
}
#endif /* uECC_SUPPORTS_384 */

#if uECC_SUPPORTS_secp160r1 || uECC_SUPPORTS_secp192r1
uECC_MAYBE_UNUSED
static void arm64_dtbl_sel_48b(uint64_t *ox,
                               uint64_t *oy,
                               const uint64_t *tbl,
                               uint32_t count,
                               uint32_t idx) {
    const uint64_t *p = tbl;
    uint64_t a0, a1, a2, a3, a4, a5, t0, t1, k;
    __asm__ volatile (
        "mov    %[a0], xzr\n\t"
        "mov    %[a1], xzr\n\t"
        "mov    %[a2], xzr\n\t"
        "mov    %[a3], xzr\n\t"
        "mov    %[a4], xzr\n\t"
        "mov    %[a5], xzr\n\t"
        "mov    %[k],  xzr\n\t"
        "1:\n\t"
        "cmp    %[k], %[idx]\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a0], %[t0], %[a0], eq\n\t"
        "csel   %[a1], %[t1], %[a1], eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a2], %[t0], %[a2], eq\n\t"
        "csel   %[a3], %[t1], %[a3], eq\n\t"
        "ldp    %[t0], %[t1], [%[p]], #16\n\t"
        "csel   %[a4], %[t0], %[a4], eq\n\t"
        "csel   %[a5], %[t1], %[a5], eq\n\t"
        "add    %[k], %[k], #1\n\t"
        "cmp    %[k], %[cnt]\n\t"
        "b.lo   1b\n\t"
        "stp    %[a0], %[a1], [%[ox], #0]\n\t"
        "str    %[a2], [%[ox], #16]\n\t"
        "stp    %[a3], %[a4], [%[oy], #0]\n\t"
        "str    %[a5], [%[oy], #16]\n\t"
        : [p] "+&r"(p),
          [a0] "=&r"(a0), [a1] "=&r"(a1), [a2] "=&r"(a2),
          [a3] "=&r"(a3), [a4] "=&r"(a4), [a5] "=&r"(a5),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [k] "=&r"(k)
        : [ox] "r"(ox), [oy] "r"(oy), [idx] "r"((uint64_t)idx), [cnt] "r"((uint64_t)count)
        : "cc", "memory"
    );
}
#endif /* uECC_SUPPORTS_secp160r1 || uECC_SUPPORTS_secp192r1 */

#endif /* defined(__ARM_NEON) */

static void arm64_dtbl_select_point(uECC_word_t *ox,
                                    uECC_word_t *oy,
#if uECC_PACK32_64
                                    const void *tbl_in,
#else
                                    const uint64_t *tbl,
#endif
                                    uint32_t count,
                                    uint8_t idx,
                                    uint8_t neg,
                                    uECC_Curve curve) {
    uECC_word_t ny[uECC_MAX_WORDS];
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    uECC_word_t bn = (uECC_word_t)neg;
    uECC_word_t nmask;
    unsigned j;
#if uECC_PACK32_64
    const uint64_t *tbl = (const uint64_t *)tbl_in;
#endif

#if uECC_PACK32_64
    if (uECC_IS_PACK32_CURVE(curve)) {
        ct_select_pack32_point(ox, oy, (const uint32_t *)tbl_in,
                               count, idx, uECC_PACK32_N32(curve));
    } else
#endif
    if (nw == 4) {
        arm64_dtbl_sel_64b(ox, oy, tbl, count, (uint32_t)idx);
    }
#if uECC_SUPPORTS_384
    else if (nw == 6) {
        arm64_dtbl_sel_96b(ox, oy, tbl, count, (uint32_t)idx);
    }
#endif
#if uECC_SUPPORTS_secp160r1 || uECC_SUPPORTS_secp192r1
    else {
        arm64_dtbl_sel_48b(ox, oy, tbl, count, (uint32_t)idx);
    }
#endif

    uECC_vli_sub(ny, curve->p, oy, nw);
    uECC_BARRIER_R(bn);
    nmask = (uECC_word_t)0 - bn;
    for (j = 0; j < (unsigned)nw; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}

#if uECC_PACK32_64
static const void *arm64_dtbl_lookup(uECC_Curve curve,
                                     uint32_t *num_win_out,
                                     uint32_t *top_cnt_out) {
#else
static const uint64_t *arm64_dtbl_lookup(uECC_Curve curve,
                                         uint32_t *num_win_out,
                                         uint32_t *top_cnt_out) {
#endif
#if uECC_SUPPORTS_secp256r1 && uECC_USE_P256_MONT
    if (curve == &curve_secp256r1) {
        *num_win_out = uECC_X64_DTBL_W_secp256r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_secp256r1;
        return x64_dtbl_secp256r1;
    }
#endif
#if uECC_SUPPORTS_secp256k1
    if (curve == &curve_secp256k1) {
        *num_win_out = uECC_X64_DTBL_W_secp256k1;
        *top_cnt_out = uECC_X64_DTBL_TOP_secp256k1;
        return x64_dtbl_secp256k1;
    }
#endif
#if uECC_SUPPORTS_secp384r1
    if (curve == &curve_secp384r1) {
        *num_win_out = uECC_X64_DTBL_W_secp384r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_secp384r1;
        return x64_dtbl_secp384r1;
    }
#endif
#if uECC_SUPPORTS_brainpoolP256r1 && uECC_USE_BRAINPOOL_MONT
    if (curve == &curve_brainpoolP256r1) {
        *num_win_out = uECC_X64_DTBL_W_brainpoolP256r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_brainpoolP256r1;
        return x64_dtbl_brainpoolP256r1;
    }
#endif
#if uECC_SUPPORTS_brainpoolP384r1 && uECC_USE_BRAINPOOL_MONT
    if (curve == &curve_brainpoolP384r1) {
        *num_win_out = uECC_X64_DTBL_W_brainpoolP384r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_brainpoolP384r1;
        return x64_dtbl_brainpoolP384r1;
    }
#endif
#if uECC_SUPPORTS_secp224r1
    if (curve == &curve_secp224r1) {
        *num_win_out = uECC_X64_DTBL_W_secp224r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_secp224r1;
        return x64_dtbl_secp224r1;
    }
#endif
#if uECC_SUPPORTS_secp192r1
    if (curve == &curve_secp192r1) {
        *num_win_out = uECC_X64_DTBL_W_secp192r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_secp192r1;
        return x64_dtbl_secp192r1;
    }
#endif
#if uECC_SUPPORTS_secp160r1
    if (curve == &curve_secp160r1) {
        *num_win_out = uECC_X64_DTBL_W_secp160r1;
        *top_cnt_out = uECC_X64_DTBL_TOP_secp160r1;
        return x64_dtbl_secp160r1;
    }
#endif
    (void)curve;
    *num_win_out = 0u;
    *top_cnt_out = 0u;
    return 0;
}

/* Constant-time 0-doubling w=7 fixed-base scalar multiplication result = scalar * G.
   Returns 1 if handled via desktop table, or 0 if caller should fall back (e.g. P-256
   with uECC_P256_MONTGOMERY=0). */
uECC_MAYBE_UNUSED
static int arm64_ecc_mult_G_desktop(uECC_word_t *result,
                                    const uECC_word_t *scalar,
                                    const uECC_word_t *initial_Z,
                                    uECC_Curve curve) {
    uint32_t num_win = 0u, top_cnt = 0u;
#if uECC_PACK32_64
    const void *dtbl = arm64_dtbl_lookup(curve, &num_win, &top_cnt);
#else
    const uint64_t *dtbl = arm64_dtbl_lookup(curve, &num_win, &top_cnt);
#endif
    uECC_word_t k_red[uECC_MAX_WORDS], k_odd[uECC_MAX_WORDS];
    uECC_word_t rx[uECC_MAX_WORDS], ry[uECC_MAX_WORDS], rz[uECC_MAX_WORDS];
    uECC_word_t tx[uECC_MAX_WORDS], ty[uECC_MAX_WORDS];
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    wordcount_t nnw = (wordcount_t)BITS_TO_WORDS(uECC_CURVE_NUM_N_BITS(curve));
    unsigned nw_u = (unsigned)nw;
    unsigned nnw_u = (unsigned)nnw;
    uECC_word_t borrow, bmask, even, emask, zero_y;
    uint32_t j;
    unsigned w;

    if (!dtbl) {
        return 0;
    }

    /* Reduce scalar mod n in constant time (handles 1 <= scalar < 2n). */
    k_odd[0] = 0;
    borrow = uECC_vli_sub(k_odd, scalar, curve->n, nnw);
    bmask = (uECC_word_t)0 - borrow;
    uECC_BARRIER_G(bmask);
    for (w = 0; w < nnw_u; ++w) {
        k_red[w] = (k_odd[w] & (uECC_word_t)~bmask) | (scalar[w] & bmask);
    }

    /* Convert scalar to odd k_odd in [1, n-1]: if even, use n - k_red and negate final Y. */
    even = (uECC_word_t)((k_red[0] & 1u) ^ 1u);
    emask = (uECC_word_t)0 - even;
    uECC_vli_sub(k_odd, curve->n, k_red, nnw);
    uECC_BARRIER_G(emask);
    for (w = 0; w < nnw_u; ++w) {
        k_odd[w] = (k_red[w] & (uECC_word_t)~emask) | (k_odd[w] & emask);
    }

    /* Accumulate W windows ascending j = 0 .. W - 1 (ZERO doublings!). */
    for (j = 0u; j < num_win; ++j) {
        unsigned b0 = j * 7u + 1u;
        unsigned wi = b0 >> 6;
        unsigned sh = b0 & 63u;
        uint64_t wv = (wi < nnw_u) ? (k_odd[wi] >> sh) : 0ull;
        uint8_t raw, c_next, neg, idx;
        uint32_t cnt = (j == num_win - 1u) ? top_cnt : 64u;
#if uECC_PACK32_64
        const void *win_ptr = uECC_IS_PACK32_CURVE(curve)
            ? (const void *)((const uint32_t *)dtbl + (size_t)j * 64u * (size_t)(2u * uECC_PACK32_N32(curve)))
            : (const void *)((const uint64_t *)dtbl + (size_t)j * 64u * 2u * (size_t)nw_u);
#else
        const uint64_t *win_ptr = dtbl + (size_t)j * 64u * 2u * (size_t)nw_u;
#endif

        if (sh > 58u && (wi + 1u) < nnw_u) {
            wv |= k_odd[wi + 1u] << (64u - sh);
        }
        raw = (uint8_t)(wv & 63u);
        if (j == num_win - 1u) {
            c_next = 1u;
        } else {
            unsigned bc = (j + 1u) * 7u;
            c_next = (uint8_t)((k_odd[bc >> 6] >> (bc & 63u)) & 1u);
        }
        neg = (uint8_t)(c_next ^ 1u);
        uECC_BARRIER_R(neg);
        idx = (uint8_t)(raw ^ ((uint8_t)(0u - neg) & 63u));

        if (j == 0u) {
            arm64_dtbl_select_point(rx, ry, win_ptr, cnt, idx, neg, curve);
            if (initial_Z) {
                uECC_vli_set(rz, initial_Z, nw);
                apply_z(rx, ry, rz, curve);
            } else {
                vli_field_set_one(rz, curve);
            }
        } else {
            uECC_word_t dbl_mask;
            arm64_dtbl_select_point(tx, ty, win_ptr, cnt, idx, neg, curve);
            dbl_mask = jacobian_madd_fast(rx, ry, rz, tx, ty, curve);
            if (j == num_win - 1u) {
                ct_select_doubled_affine(rx, ry, rz, tx, ty, dbl_mask, 0, curve);
            }
        }
    }

    /* Convert from Jacobian to affine, apply conditional negation for even scalar, exit Mont. */
    vli_field_inv(rz, curve);
    apply_z(rx, ry, rz, curve);
    zero_y = ct_vli_is_zero_mask(ry, nw);
    uECC_vli_sub(k_odd, curve->p, ry, nw);
    emask &= (uECC_word_t)~zero_y;
    uECC_BARRIER_G(emask);
    for (w = 0; w < nw_u; ++w) {
        ry[w] ^= (ry[w] ^ k_odd[w]) & emask;
    }
    uECC_vli_set(result, rx, nw);
    uECC_vli_set(result + nw, ry, nw);
    vli_field_point_from_mont(result, curve);
    ARM64_WIPE(k_red);
    ARM64_WIPE(k_odd);
    return 1;
}

#define asm_ecc_mult_G_desktop 1

#endif /* uECC_WEIER_DESKTOP_ACTIVE */

#endif /* uECC_ARM64_DESKTOP_TABLES && AArch64 GNU asm */
#endif /* _UECC_ASM_ARM64_DESKTOP_H_ */
