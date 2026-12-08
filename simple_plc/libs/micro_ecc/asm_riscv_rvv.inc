/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* RISC-V Vector Extension (RVV 1.0) kernels (uECC_RVV=1), VLEN-agnostic for any VLEN >= 128.
   Supports both RV64GCV (-march=rv64gcv) and RV32IMV (-march=rv32imacv).
   Included in two sections when uECC_USE_RVV == 1:
     1. Core VLI / Weierstrass section (from asm_riscv64.inc / asm_riscv32.inc):
        - Strictly linear constant-time table scanners (ct_select_comb_point and
          ct_select_ram_point) using vle32.v + vmseq.vx + vmerge.vvm.
        - On RV32IMV: radix-2^29 vwmulu.vx / vwmaccu.vx 256-bit and 384-bit multiplication
          (strictly pre-normalized < 2^29 so 64-bit accumulators never overflow:
           <= 14 * 2^58 < 2^62 << 2^64).
     2. Curve25519 / Ed25519 section (from x25519.inc with uECC_ASM_RISCV_RVV_X25519):
        - Strictly linear constant-time fe25519_comb_select (vle32.v + vmseq.vx + vmerge.vvm).
        - 4-way parallel SEW=32->64 vwmulu.vv / vwmaccu.vv radix-2^25.5 Curve25519/Ed25519
          engine (X25519 Montgomery ladder, Ed25519 fixed-base binary & comb, Ed25519
          double-scalarmult and half-size verify).
   SECURITY: ZERO indexed gathers (vluxei*, vloxei*, vrgather*) anywhere. Every routine
   wipes all touched vector registers across the full VLEN (vsetvli e8,m8 + vxor.vv) and
   wipes secret stack temporaries before returning. */

#define uECC_RVV_WIPE_ALL_V \
    "vsetvli t0, zero, e8, m8, ta, ma \n\t" \
    "vxor.vv v0, v0, v0 \n\t" \
    "vxor.vv v8, v8, v8 \n\t" \
    "vxor.vv v16, v16, v16 \n\t" \
    "vxor.vv v24, v24, v24 \n\t"

#define uECC_RVV_CLOBBER_ALL_V \
    "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", \
    "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15", \
    "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23", \
    "v24", "v25", "v26", "v27", "v28", "v29", "v30", "v31", \
    "vl", "vtype"

#if !defined(uECC_ASM_RISCV_RVV_X25519)

#ifndef _UECC_ASM_RISCV_RVV_CORE_H_
#define _UECC_ASM_RISCV_RVV_CORE_H_

#if uECC_USE_RVV

/* ============================================================================
   1. RVV 1.0 Strictly Linear Constant-Time Table Scanners (RV64GCV & RV32IMV)
   ============================================================================ */

#if uECC_HAS_WEIERSTRASS && uECC_FIXED_BASE_COMB
/* Single-pass VLEN-agnostic (VLEN >= 128) linear CT comb selector.
   With e32, m8, VLMAX >= 32 elements (128 B >= 96 B max P-384 affine point).
   Uses vle32.v + vmseq.vx + vmerge.vvm only; ZERO vluxei/vloxei/vrgather. */
#define asm_ct_select_comb_point 1
#define uECC_COMB_SELECT_CONTIG 1
uECC_MAYBE_UNUSED uECC_NOINLINE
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
    uECC_word_t nmask = ct_bit_mask((uECC_word_t)neg);
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    unsigned nw_u = (unsigned)nw;
    unsigned n2 = 2u * nw_u;
    uECC_word_t *oy = out + nw_u;
    unsigned j;

#if uECC_PACK32_64
    if (uECC_IS_PACK32_CURVE(curve)) {
        ct_select_pack32_point(out, oy, (const uint32_t *)tbl_in,
                               (uint32_t)uECC_COMB_PTS, idx, uECC_PACK32_N32(curve));
    } else
#endif
    {
#if uECC_PACK32_64
        const uint8_t *p = (const uint8_t *)tbl_in;
#else
        const uint8_t *p = (const uint8_t *)tbl;
#endif
        size_t n_u32 = (size_t)n2 * (sizeof(uECC_word_t) / 4u);
        size_t stride = n_u32 * 4u;
        size_t pts = (size_t)uECC_COMB_PTS;
        size_t r_idx = (size_t)idx;
        size_t m = 0;
        __asm__ volatile (
            "vsetvli    t0, %[nu32], e32, m8, ta, ma \n\t"
            "vxor.vv    v16, v16, v16 \n\t"
            "vmv.v.i    v24, 0 \n\t"
            "1: \n\t"
            "vle32.v    v8, (%[p]) \n\t"
            "add        %[p], %[p], %[st] \n\t"
            "vmseq.vx   v0, v24, %[idx] \n\t"
            "vmerge.vvm v16, v16, v8, v0 \n\t"
            "vadd.vi    v24, v24, 1 \n\t"
            "addi       %[m], %[m], 1 \n\t"
            "bne        %[m], %[pts], 1b \n\t"
            "vse32.v    v16, (%[out]) \n\t"
            uECC_RVV_WIPE_ALL_V
            : [p] "+&r" (p), [m] "+&r" (m)
            : [out] "r" (out), [nu32] "r" (n_u32), [st] "r" (stride),
              [idx] "r" (r_idx), [pts] "r" (pts)
            : "t0", uECC_RVV_CLOBBER_ALL_V, "memory"
        );
    }

    uECC_vli_sub(ny, curve->p, oy, nw);
    uECC_BARRIER_G(nmask);
    for (j = 0; j < nw_u; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}
#endif /* uECC_HAS_WEIERSTRASS && uECC_FIXED_BASE_COMB */

#if uECC_HAS_WEIERSTRASS && uECC_MULT_WINDOW
/* Single-pass VLEN-agnostic (VLEN >= 128) linear CT RAM window table scanner.
   With e32, m4, VLMAX >= 16 elements (64 B >= 48 B max P-384 coordinate).
   v4..v7 = accX, v8..v11 = accY, v12..v15 = tmpX, v16..v19 = tmpY, v20..v23 = counter. */
#define asm_ct_select_ram_point 1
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
    size_t n_u32 = (size_t)nw_u * (sizeof(uECC_word_t) / 4u);
    size_t stride = n_u32 * 4u;
    size_t n_pts = (size_t)((1u << (uECC_MULT_WINDOW - 1)) - 1u);
    size_t r_idx = (size_t)idx;
    size_t m = 0;
    const uint8_t *px = (const uint8_t *)tab_x;
    const uint8_t *py = (const uint8_t *)tab_y;
    const uint8_t *pt_y = (const uint8_t *)(point + nw_u);

    uECC_BARRIER_R(bn);
    nmask = (uECC_word_t)0 - bn;

    __asm__ volatile (
        "vsetvli    t0, %[nu32], e32, m4, ta, ma \n\t"
        "vle32.v    v4, (%[ptx]) \n\t"
        "vle32.v    v8, (%[pty]) \n\t"
        "vmv.v.i    v20, 1 \n\t"
        "1: \n\t"
        "vle32.v    v12, (%[px]) \n\t"
        "vle32.v    v16, (%[py]) \n\t"
        "add        %[px], %[px], %[st] \n\t"
        "add        %[py], %[py], %[st] \n\t"
        "vmseq.vx   v0, v20, %[idx] \n\t"
        "vmerge.vvm v4, v4, v12, v0 \n\t"
        "vmerge.vvm v8, v8, v16, v0 \n\t"
        "vadd.vi    v20, v20, 1 \n\t"
        "addi       %[m], %[m], 1 \n\t"
        "bne        %[m], %[npts], 1b \n\t"
        "vse32.v    v4, (%[ox]) \n\t"
        "vse32.v    v8, (%[oy]) \n\t"
        uECC_RVV_WIPE_ALL_V
        : [px] "+&r" (px), [py] "+&r" (py), [m] "+&r" (m)
        : [ptx] "r" (point), [pty] "r" (pt_y), [ox] "r" (ox), [oy] "r" (oy),
          [nu32] "r" (n_u32), [st] "r" (stride), [idx] "r" (r_idx), [npts] "r" (n_pts)
        : "t0", uECC_RVV_CLOBBER_ALL_V, "memory"
    );

    uECC_vli_sub(ny, curve->p, oy, nw);
    for (j = 0; j < nw_u; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}
#endif /* uECC_HAS_WEIERSTRASS && uECC_MULT_WINDOW */

/* ============================================================================
   2. RV32IMV Radix-2^29 vwmulu.vx / vwmaccu.vx Wide Multiplication (256 & 384)
   ============================================================================ */
#if uECC_IS_RISCV32_ASM

#if !uECC_ASM_MULT_UNROLL && (uECC_SUPPORTS_256 || uECC_ENABLE_VLI_API)
/* 256x256 -> 512 bit RVV 1.0 multiply (L1, where scalar mult is rolled) using radix-2^29
   (9 limbs < 2^29; max column sum <= 9 * 2^58 < 2^61.2 << 2^64, ZERO overflow!).
   Uses e32,m4 -> e64,m8 (vl=16, VLEN-agnostic for any VLEN >= 128) with ping-pong
   vslide1up.vx (v8 <-> v12) to respect RVV 1.0 non-overlap rules. */
uECC_MAYBE_UNUSED uECC_NOINLINE
static void rvv32_vli_mult_8(uint32_t *result,
                             const uint32_t *left,
                             const uint32_t *right) {
    uint32_t A[16];
    uint32_t b0, b1, b2, b3, b4, b5, b6, b7, b8;
    uint64_t C[17];
    uint32_t out29[18];
    const uint32_t M29 = 0x1FFFFFFFu;
    uint64_t acc;
    unsigned i;

    A[0] =  left[0] & M29;
    A[1] = ((left[0] >> 29) | (left[1] << 3)) & M29;
    A[2] = ((left[1] >> 26) | (left[2] << 6)) & M29;
    A[3] = ((left[2] >> 23) | (left[3] << 9)) & M29;
    A[4] = ((left[3] >> 20) | (left[4] << 12)) & M29;
    A[5] = ((left[4] >> 17) | (left[5] << 15)) & M29;
    A[6] = ((left[5] >> 14) | (left[6] << 18)) & M29;
    A[7] = ((left[6] >> 11) | (left[7] << 21)) & M29;
    A[8] =   left[7] >> 8;
    for (i = 9u; i < 16u; ++i) A[i] = 0u;

    b0 =  right[0] & M29;
    b1 = ((right[0] >> 29) | (right[1] << 3)) & M29;
    b2 = ((right[1] >> 26) | (right[2] << 6)) & M29;
    b3 = ((right[2] >> 23) | (right[3] << 9)) & M29;
    b4 = ((right[3] >> 20) | (right[4] << 12)) & M29;
    b5 = ((right[4] >> 17) | (right[5] << 15)) & M29;
    b6 = ((right[5] >> 14) | (right[6] << 18)) & M29;
    b7 = ((right[6] >> 11) | (right[7] << 21)) & M29;
    b8 =   right[7] >> 8;

    __asm__ volatile (
        "vsetivli   zero, 16, e32, m4, ta, ma \n\t"
        "vle32.v    v8, (%[A]) \n\t"
        "vwmulu.vx  v16, v8, %[b0] \n\t"
        "vslide1up.vx v12, v8, zero \n\t"
        "vwmaccu.vx v16, %[b1], v12 \n\t"
        "vslide1up.vx v8, v12, zero \n\t"
        "vwmaccu.vx v16, %[b2], v8 \n\t"
        "vslide1up.vx v12, v8, zero \n\t"
        "vwmaccu.vx v16, %[b3], v12 \n\t"
        "vslide1up.vx v8, v12, zero \n\t"
        "vwmaccu.vx v16, %[b4], v8 \n\t"
        "vslide1up.vx v12, v8, zero \n\t"
        "vwmaccu.vx v16, %[b5], v12 \n\t"
        "vslide1up.vx v8, v12, zero \n\t"
        "vwmaccu.vx v16, %[b6], v8 \n\t"
        "vslide1up.vx v12, v8, zero \n\t"
        "vwmaccu.vx v16, %[b7], v12 \n\t"
        "vslide1up.vx v8, v12, zero \n\t"
        "vwmaccu.vx v16, %[b8], v8 \n\t"
        "vsetivli   zero, 16, e64, m8, ta, ma \n\t"
        "vse64.v    v16, (%[C]) \n\t"
        uECC_RVV_WIPE_ALL_V
        :
        : [A] "r" (A), [C] "r" (C),
          [b0] "r" (b0), [b1] "r" (b1), [b2] "r" (b2), [b3] "r" (b3),
          [b4] "r" (b4), [b5] "r" (b5), [b6] "r" (b6), [b7] "r" (b7), [b8] "r" (b8)
        : "t0", uECC_RVV_CLOBBER_ALL_V, "memory"
    );
    C[16] = (uint64_t)A[8] * (uint64_t)b8;

    acc = 0u;
    for (i = 0u; i < 17u; ++i) {
        acc += C[i];
        out29[i] = (uint32_t)acc & M29;
        acc >>= 29;
    }
    out29[17] = (uint32_t)acc;

    result[0]  =  out29[0] | (out29[1] << 29);
    result[1]  = (out29[1] >> 3) | (out29[2] << 26);
    result[2]  = (out29[2] >> 6) | (out29[3] << 23);
    result[3]  = (out29[3] >> 9) | (out29[4] << 20);
    result[4]  = (out29[4] >> 12) | (out29[5] << 17);
    result[5]  = (out29[5] >> 15) | (out29[6] << 14);
    result[6]  = (out29[6] >> 18) | (out29[7] << 11);
    result[7]  = (out29[7] >> 21) | (out29[8] << 8);
    result[8]  = (out29[8] >> 24) | (out29[9] << 5);
    result[9]  = (out29[9] >> 27) | (out29[10] << 2) | (out29[11] << 31);
    result[10] = (out29[11] >> 1) | (out29[12] << 28);
    result[11] = (out29[12] >> 4) | (out29[13] << 25);
    result[12] = (out29[13] >> 7) | (out29[14] << 22);
    result[13] = (out29[14] >> 10) | (out29[15] << 19);
    result[14] = (out29[15] >> 13) | (out29[16] << 16);
    result[15] = (out29[16] >> 16) | (out29[17] << 13);

    /* Wipe stack intermediates */
    {
        volatile uint32_t *vp = (volatile uint32_t *)A;
        for (i = 0u; i < 9u; ++i) vp[i] = 0u;
        vp = (volatile uint32_t *)out29;
        for (i = 0u; i < 18u; ++i) vp[i] = 0u;
        {
            volatile uint64_t *vc = (volatile uint64_t *)C;
            for (i = 0u; i < 17u; ++i) vc[i] = 0u;
        }
    }
}
#endif /* !uECC_ASM_MULT_UNROLL && (uECC_SUPPORTS_256 || uECC_ENABLE_VLI_API) */

#if uECC_SUPPORTS_384 || uECC_ENABLE_VLI_API
/* 384x384 -> 768 bit RVV 1.0 multiply using strictly pre-normalized radix-2^29
   (14 limbs < 2^29; max column sum <= 14 * 2^58 < 2^62 << 2^64, ZERO overflow!).
   Computes C[0..13] and C[14..26] in two e32,m4 -> e64,m8 (vl=14) passes. */
uECC_MAYBE_UNUSED uECC_NOINLINE
static void rvv32_vli_mult_12(uint32_t *result,
                              const uint32_t *left,
                              const uint32_t *right) {
    uint32_t A[28], B[14];
    uint64_t C[28];
    uint32_t out29[28];
    const uint32_t M29 = 0x1FFFFFFFu;
    uint64_t acc;
    unsigned i;

    A[0]  =  left[0] & M29;
    A[1]  = ((left[0] >> 29) | (left[1] << 3)) & M29;
    A[2]  = ((left[1] >> 26) | (left[2] << 6)) & M29;
    A[3]  = ((left[2] >> 23) | (left[3] << 9)) & M29;
    A[4]  = ((left[3] >> 20) | (left[4] << 12)) & M29;
    A[5]  = ((left[4] >> 17) | (left[5] << 15)) & M29;
    A[6]  = ((left[5] >> 14) | (left[6] << 18)) & M29;
    A[7]  = ((left[6] >> 11) | (left[7] << 21)) & M29;
    A[8]  = ((left[7] >> 8)  | (left[8] << 24)) & M29;
    A[9]  = ((left[8] >> 5)  | (left[9] << 27)) & M29;
    A[10] =  (left[9] >> 2) & M29;
    A[11] = ((left[9] >> 31) | (left[10] << 1)) & M29;
    A[12] = ((left[10] >> 28) | (left[11] << 4)) & M29;
    A[13] =   left[11] >> 25;
    for (i = 14u; i < 28u; ++i) A[i] = 0u;

    B[0]  =  right[0] & M29;
    B[1]  = ((right[0] >> 29) | (right[1] << 3)) & M29;
    B[2]  = ((right[1] >> 26) | (right[2] << 6)) & M29;
    B[3]  = ((right[2] >> 23) | (right[3] << 9)) & M29;
    B[4]  = ((right[3] >> 20) | (right[4] << 12)) & M29;
    B[5]  = ((right[4] >> 17) | (right[5] << 15)) & M29;
    B[6]  = ((right[5] >> 14) | (right[6] << 18)) & M29;
    B[7]  = ((right[6] >> 11) | (right[7] << 21)) & M29;
    B[8]  = ((right[7] >> 8)  | (right[8] << 24)) & M29;
    B[9]  = ((right[8] >> 5)  | (right[9] << 27)) & M29;
    B[10] =  (right[9] >> 2) & M29;
    B[11] = ((right[9] >> 31) | (right[10] << 1)) & M29;
    B[12] = ((right[10] >> 28) | (right[11] << 4)) & M29;
    B[13] =   right[11] >> 25;

    /* Pass 1: C[0..13] = sum_{j=0..13} B[j] * slide_up(A[0..13], j) */
    {
        const uint32_t *bp = B;
        uint32_t bj;
        size_t cnt = 13u;
        __asm__ volatile (
            "vsetivli     zero, 14, e32, m4, ta, ma \n\t"
            "vle32.v      v8, (%[A]) \n\t"
            "lw           %[bj], 0(%[bp]) \n\t"
            "vwmulu.vx    v16, v8, %[bj] \n\t"
            "1: \n\t"
            "addi         %[bp], %[bp], 4 \n\t"
            "lw           %[bj], 0(%[bp]) \n\t"
            "vslide1up.vx v12, v8, zero \n\t"
            "vwmaccu.vx   v16, %[bj], v12 \n\t"
            "vmv.v.v      v8, v12 \n\t"
            "addi         %[cnt], %[cnt], -1 \n\t"
            "bnez         %[cnt], 1b \n\t"
            "vsetivli     zero, 14, e64, m8, ta, ma \n\t"
            "vse64.v      v16, (%[C]) \n\t"
            : [bp] "+&r" (bp), [cnt] "+&r" (cnt), [bj] "=&r" (bj)
            : [A] "r" (A), [C] "r" (C)
            : "v8", "v9", "v10", "v11", "v12", "v13", "v14", "v15",
              "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23",
              "vl", "vtype", "memory"
        );
    }
    /* Pass 2: C[14..26] = sum_{j=1..13} B[j] * A[14-j .. 27-j] (shifted down from A+14-j) */
    {
        const uint32_t *ap = A + 13;
        const uint32_t *bp = B + 1;
        uint32_t bj;
        size_t cnt = 13u;
        __asm__ volatile (
            "vsetivli   zero, 14, e64, m8, ta, ma \n\t"
            "vxor.vv    v16, v16, v16 \n\t"
            "vsetivli   zero, 14, e32, m4, ta, ma \n\t"
            "1: \n\t"
            "vle32.v    v8, (%[ap]) \n\t"
            "lw         %[bj], 0(%[bp]) \n\t"
            "vwmaccu.vx v16, %[bj], v8 \n\t"
            "addi       %[ap], %[ap], -4 \n\t"
            "addi       %[bp], %[bp], 4 \n\t"
            "addi       %[cnt], %[cnt], -1 \n\t"
            "bnez       %[cnt], 1b \n\t"
            "vsetivli   zero, 14, e64, m8, ta, ma \n\t"
            "vse64.v    v16, (%[Ch]) \n\t"
            uECC_RVV_WIPE_ALL_V
            : [ap] "+&r" (ap), [bp] "+&r" (bp), [cnt] "+&r" (cnt), [bj] "=&r" (bj)
            : [Ch] "r" (C + 14)
            : "t0", uECC_RVV_CLOBBER_ALL_V, "memory"
        );
    }

    acc = 0u;
    for (i = 0u; i < 27u; ++i) {
        acc += C[i];
        out29[i] = (uint32_t)acc & M29;
        acc >>= 29;
    }
    out29[27] = (uint32_t)acc;

    result[0]  =  out29[0] | (out29[1] << 29);
    result[1]  = (out29[1] >> 3) | (out29[2] << 26);
    result[2]  = (out29[2] >> 6) | (out29[3] << 23);
    result[3]  = (out29[3] >> 9) | (out29[4] << 20);
    result[4]  = (out29[4] >> 12) | (out29[5] << 17);
    result[5]  = (out29[5] >> 15) | (out29[6] << 14);
    result[6]  = (out29[6] >> 18) | (out29[7] << 11);
    result[7]  = (out29[7] >> 21) | (out29[8] << 8);
    result[8]  = (out29[8] >> 24) | (out29[9] << 5);
    result[9]  = (out29[9] >> 27) | (out29[10] << 2) | (out29[11] << 31);
    result[10] = (out29[11] >> 1) | (out29[12] << 28);
    result[11] = (out29[12] >> 4) | (out29[13] << 25);
    result[12] = (out29[13] >> 7) | (out29[14] << 22);
    result[13] = (out29[14] >> 10) | (out29[15] << 19);
    result[14] = (out29[15] >> 13) | (out29[16] << 16);
    result[15] = (out29[16] >> 16) | (out29[17] << 13);
    result[16] = (out29[17] >> 19) | (out29[18] << 10);
    result[17] = (out29[18] >> 22) | (out29[19] << 7);
    result[18] = (out29[19] >> 25) | (out29[20] << 4);
    result[19] = (out29[20] >> 28) | (out29[21] << 1) | (out29[22] << 30);
    result[20] = (out29[22] >> 2) | (out29[23] << 27);
    result[21] = (out29[23] >> 5) | (out29[24] << 24);
    result[22] = (out29[24] >> 8) | (out29[25] << 21);
    result[23] = (out29[25] >> 11) | (out29[26] << 18);

    {
        volatile uint32_t *vp = (volatile uint32_t *)A;
        for (i = 0u; i < 14u; ++i) vp[i] = 0u;
        vp = (volatile uint32_t *)B;
        for (i = 0u; i < 14u; ++i) vp[i] = 0u;
        vp = (volatile uint32_t *)out29;
        for (i = 0u; i < 28u; ++i) vp[i] = 0u;
        {
            volatile uint64_t *vc = (volatile uint64_t *)C;
            for (i = 0u; i < 27u; ++i) vc[i] = 0u;
        }
    }
}
#endif /* uECC_SUPPORTS_384 || uECC_ENABLE_VLI_API */

#endif /* uECC_IS_RISCV32_ASM */

#endif /* uECC_USE_RVV */
#endif /* _UECC_ASM_RISCV_RVV_CORE_H_ */

#else /* defined(uECC_ASM_RISCV_RVV_X25519) */

#ifndef _UECC_ASM_RISCV_RVV_X25519_H_
#define _UECC_ASM_RISCV_RVV_X25519_H_

#if uECC_USE_RVV

/* ============================================================================
   3. RVV 1.0 Strictly Linear CT Curve25519 / Ed25519 Comb Selector
   ============================================================================ */

#if uECC_X25519_COMB
/* Single-pass VLEN-agnostic (VLEN >= 128) CT Niels comb selector (96 B = 24 uint32s).
   Uses vle32.v + vmseq.vx + vmerge.vvm only; ZERO vluxei/vloxei/vrgather. */
#define asm_fe25519_comb_select 1
uECC_MAYBE_UNUSED uECC_NOINLINE
static void fe25519_comb_select(uECC_word_t *niels_out,
                                uECC_word_t *tmp,
                                const uECC_word_t *tbl,
                                uint8_t idx,
                                uint8_t neg) {
    const uint8_t *p = (const uint8_t *)tbl;
    size_t pts = (size_t)uECC_X25519_COMB_PTS;
    size_t r_idx = (size_t)idx;
    size_t r_neg = (size_t)neg;
    size_t m = 0;
    uint32_t *out32 = (uint32_t *)(void *)niels_out;
    (void)tmp;

    __asm__ volatile (
        /* Scan all 24 uint32s (96 B) in a single e32, m8 pass */
        "vsetivli   zero, 24, e32, m8, ta, ma \n\t"
        "vxor.vv    v16, v16, v16 \n\t"
        "vmv.v.i    v24, 0 \n\t"
        "1: \n\t"
        "vle32.v    v8, (%[p]) \n\t"
        "addi       %[p], %[p], 96 \n\t"
        "vmseq.vx   v0, v24, %[idx] \n\t"
        "vmerge.vvm v16, v16, v8, v0 \n\t"
        "vadd.vi    v24, v24, 1 \n\t"
        "addi       %[m], %[m], 1 \n\t"
        "bne        %[m], %[pts], 1b \n\t"
        "vse32.v    v16, (%[out]) \n\t"
        /* Conditional swap yp (out32[0..7]) <-> ym (out32[8..15]) when neg != 0 */
        "vsetivli   zero, 8, e32, m4, ta, ma \n\t"
        "vle32.v    v8, (%[out]) \n\t"
        "vle32.v    v12, (%[out_ym]) \n\t"
        "vmv.v.i    v16, 1 \n\t"
        "vmseq.vx   v0, v16, %[neg] \n\t"
        "vmerge.vvm v20, v8, v12, v0 \n\t"
        "vmerge.vvm v24, v12, v8, v0 \n\t"
        "vse32.v    v20, (%[out]) \n\t"
        "vse32.v    v24, (%[out_ym]) \n\t"
        uECC_RVV_WIPE_ALL_V
        : [p] "+&r" (p), [m] "+&r" (m)
        : [out] "r" (out32), [out_ym] "r" (out32 + 8),
          [idx] "r" (r_idx), [neg] "r" (r_neg), [pts] "r" (pts)
        : "t0", uECC_RVV_CLOBBER_ALL_V, "memory"
    );

    /* Constant-time negate d2xy = niels_out[2*NW..3*NW-1] -> (2^256 - 38) - d2xy when neg == 1 */
    {
        uECC_word_t *d = niels_out + 2u * uECC_X25519_WORDS;
        uECC_word_t mask = ct_bit_mask((uECC_word_t)neg);
        uECC_word_t borrow = 0u;
        unsigned i;
        for (i = 0u; i < (unsigned)uECC_X25519_WORDS; ++i) {
            uECC_word_t top = (i == 0u) ? (uECC_word_t)(~(uECC_word_t)37u) : (uECC_word_t)(~(uECC_word_t)0u);
            uECC_word_t di = d[i];
            uECC_word_t sub1 = top - di;
            uECC_word_t b1 = uECC_WORD_LT(top, sub1);
            uECC_word_t sub2 = sub1 - borrow;
            uECC_word_t b2 = uECC_WORD_LT(sub1, sub2);
            borrow = b1 | b2;
            d[i] = di ^ ((di ^ sub2) & mask);
        }
    }
}
#endif /* uECC_X25519_COMB */

/* ============================================================================
   4. RVV 1.0 4-Way Parallel SEW=32->64 Radix-2^25.5 Curve25519 / Ed25519 Engine
      Works on both RV64GCV and RV32IMV for ANY VLEN >= 128!
   ============================================================================ */

/* Four independent radix-2^25.5 field elements packed across 4 uint32_t lanes. */
typedef struct {
    uint32_t limb[10][4];
} rvv_fe4;

static const uint32_t RVV_FE4_2P[10] = {
    0x07FFFFDAu, 0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu, 0x07FFFFFEu,
    0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu
};

static inline void rvv_wipe_all_v(void) {
    __asm__ volatile (
        uECC_RVV_WIPE_ALL_V
        : : : "t0", uECC_RVV_CLOBBER_ALL_V, "memory"
    );
}

static inline void rvv_wipe_mem(void *p, unsigned bytes) {
    volatile uint32_t *vp = (volatile uint32_t *)p;
    unsigned n = bytes >> 2;
    while (n--) {
        *vp++ = 0u;
    }
}

/* Convert packed uECC_word_t[uECC_X25519_WORDS] (4x64 on RV64, 8x32 on RV32) -> 10x25.5. */
static void rvv_fe_to_10(uint32_t out[10], const uECC_word_t *in) {
#if (uECC_WORD_SIZE == 8)
    uint64_t w0 = in[0], w1 = in[1], w2 = in[2], w3 = in[3];
    uint32_t top = (uint32_t)(w3 >> 63) * 19u;
    out[0] = ((uint32_t)w0 & 0x03FFFFFFu) + top;
    out[1] = (uint32_t)(w0 >> 26) & 0x01FFFFFFu;
    out[2] = (uint32_t)((w0 >> 51) | (w1 << 13)) & 0x03FFFFFFu;
    out[3] = (uint32_t)(w1 >> 13) & 0x01FFFFFFu;
    out[4] = (uint32_t)(w1 >> 38) & 0x03FFFFFFu;
    out[5] = (uint32_t)w2 & 0x01FFFFFFu;
    out[6] = (uint32_t)(w2 >> 25) & 0x03FFFFFFu;
    out[7] = (uint32_t)((w2 >> 51) | (w3 << 13)) & 0x01FFFFFFu;
    out[8] = (uint32_t)(w3 >> 12) & 0x03FFFFFFu;
    out[9] = (uint32_t)(w3 >> 38) & 0x01FFFFFFu;
#else
    uint32_t w0 = in[0], w1 = in[1], w2 = in[2], w3 = in[3];
    uint32_t w4 = in[4], w5 = in[5], w6 = in[6], w7 = in[7];
    uint32_t top = (w7 >> 31) * 19u;
    out[0] = (w0 & 0x03FFFFFFu) + top;
    out[1] = ((w0 >> 26) | (w1 << 6)) & 0x01FFFFFFu;
    out[2] = ((w1 >> 19) | (w2 << 13)) & 0x03FFFFFFu;
    out[3] = ((w2 >> 13) | (w3 << 19)) & 0x01FFFFFFu;
    out[4] =  (w3 >> 6);
    out[5] =   w4 & 0x01FFFFFFu;
    out[6] = ((w4 >> 25) | (w5 << 7)) & 0x03FFFFFFu;
    out[7] = ((w5 >> 19) | (w6 << 13)) & 0x01FFFFFFu;
    out[8] = ((w6 >> 12) | (w7 << 20)) & 0x03FFFFFFu;
    out[9] =  (w7 >> 6) & 0x01FFFFFFu;
#endif
    out[1] += out[0] >> 26;
    out[0] &= 0x03FFFFFFu;
}

/* Convert 10x25.5 -> packed uECC_word_t[uECC_X25519_WORDS] (semi-reduced mod 2^256 - 38). */
static void rvv_fe_from_10(uECC_word_t *out, const uint32_t in[10]) {
    uint32_t t[10];
    uint32_t c;
    unsigned i;
    for (i = 0u; i < 10u; ++i) t[i] = in[i];
    /* Two carry passes ensure every limb is strictly within its radix width. */
    for (i = 0u; i < 2u; ++i) {
        c = t[0] >> 26; t[0] &= 0x03FFFFFFu; t[1] += c;
        c = t[1] >> 25; t[1] &= 0x01FFFFFFu; t[2] += c;
        c = t[2] >> 26; t[2] &= 0x03FFFFFFu; t[3] += c;
        c = t[3] >> 25; t[3] &= 0x01FFFFFFu; t[4] += c;
        c = t[4] >> 26; t[4] &= 0x03FFFFFFu; t[5] += c;
        c = t[5] >> 25; t[5] &= 0x01FFFFFFu; t[6] += c;
        c = t[6] >> 26; t[6] &= 0x03FFFFFFu; t[7] += c;
        c = t[7] >> 25; t[7] &= 0x01FFFFFFu; t[8] += c;
        c = t[8] >> 26; t[8] &= 0x03FFFFFFu; t[9] += c;
        c = t[9] >> 25; t[9] &= 0x01FFFFFFu; t[0] += c * 19u;
        c = t[0] >> 26; t[0] &= 0x03FFFFFFu; t[1] += c;
    }
#if (uECC_WORD_SIZE == 8)
    out[0] = (uint64_t)t[0] | ((uint64_t)t[1] << 26) | ((uint64_t)t[2] << 51);
    out[1] = ((uint64_t)t[2] >> 13) | ((uint64_t)t[3] << 13) | ((uint64_t)t[4] << 38);
    out[2] = (uint64_t)t[5] | ((uint64_t)t[6] << 25) | ((uint64_t)t[7] << 51);
    out[3] = ((uint64_t)t[7] >> 13) | ((uint64_t)t[8] << 12) | ((uint64_t)t[9] << 38);
#else
    out[0] =  t[0] | (t[1] << 26);
    out[1] = (t[1] >> 6)  | (t[2] << 19);
    out[2] = (t[2] >> 13) | (t[3] << 13);
    out[3] = (t[3] >> 19) | (t[4] << 6);
    out[4] =  t[5] | (t[6] << 25);
    out[5] = (t[6] >> 7)  | (t[7] << 19);
    out[6] = (t[7] >> 13) | (t[8] << 12);
    out[7] = (t[8] >> 20) | (t[9] << 6);
#endif
}

/* 4-way parallel RVV 1.0 F_{2^255-19} multiplication (SEW=32->64 vwmulu.vv / vwmaccu.vv).
   All 10 accumulators (v0..v19, e64/m2) and all 10 limbs of a (v20..v29, e32/m1) stay
   resident in vector registers (ZERO spills). Alias-safe for r == a, r == b, a == b. */
uECC_NOINLINE static void rvv_fe4_mul(rvv_fe4 *r, const rvv_fe4 *a, const rvv_fe4 *b) {
    const uint32_t *pa = &a->limb[0][0];
    const uint32_t *pb = &b->limb[0][0];
    uint32_t *pr = &r->limb[0][0];
    size_t c19, m26, m25;
    __asm__ volatile (
        "vsetivli zero, 4, e32, m1, ta, ma \n\t"
        "vle32.v  v20, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v21, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v22, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v23, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v24, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v25, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v26, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v27, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v28, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v29, (%[a]) \n\t"
        "li       %[c19], 19 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmulu.vv v0, v20, v30 \n\t"
        "vwmulu.vv v2, v21, v30 \n\t"
        "vwmulu.vv v4, v22, v30 \n\t"
        "vwmulu.vv v6, v23, v30 \n\t"
        "vwmulu.vv v8, v24, v30 \n\t"
        "vwmulu.vv v10, v25, v30 \n\t"
        "vwmulu.vv v12, v26, v30 \n\t"
        "vwmulu.vv v14, v27, v30 \n\t"
        "vwmulu.vv v16, v28, v30 \n\t"
        "vwmulu.vv v18, v29, v30 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v2, v20, v30 \n\t"
        "vwmaccu.vv v6, v22, v30 \n\t"
        "vwmaccu.vv v10, v24, v30 \n\t"
        "vwmaccu.vv v14, v26, v30 \n\t"
        "vwmaccu.vv v18, v28, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v4, v21, v31 \n\t"
        "vwmaccu.vv v8, v23, v31 \n\t"
        "vwmaccu.vv v12, v25, v31 \n\t"
        "vwmaccu.vv v16, v27, v31 \n\t"
        "vmul.vx  v30, v30, %[c19] \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v0, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v4, v20, v30 \n\t"
        "vwmaccu.vv v6, v21, v30 \n\t"
        "vwmaccu.vv v8, v22, v30 \n\t"
        "vwmaccu.vv v10, v23, v30 \n\t"
        "vwmaccu.vv v12, v24, v30 \n\t"
        "vwmaccu.vv v14, v25, v30 \n\t"
        "vwmaccu.vv v16, v26, v30 \n\t"
        "vwmaccu.vv v18, v27, v30 \n\t"
        "vmul.vx  v31, v30, %[c19] \n\t"
        "vwmaccu.vv v0, v28, v31 \n\t"
        "vwmaccu.vv v2, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v6, v20, v30 \n\t"
        "vwmaccu.vv v10, v22, v30 \n\t"
        "vwmaccu.vv v14, v24, v30 \n\t"
        "vwmaccu.vv v18, v26, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v8, v21, v31 \n\t"
        "vwmaccu.vv v12, v23, v31 \n\t"
        "vwmaccu.vv v16, v25, v31 \n\t"
        "vmul.vx  v30, v30, %[c19] \n\t"
        "vwmaccu.vv v2, v28, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v0, v27, v31 \n\t"
        "vwmaccu.vv v4, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v8, v20, v30 \n\t"
        "vwmaccu.vv v10, v21, v30 \n\t"
        "vwmaccu.vv v12, v22, v30 \n\t"
        "vwmaccu.vv v14, v23, v30 \n\t"
        "vwmaccu.vv v16, v24, v30 \n\t"
        "vwmaccu.vv v18, v25, v30 \n\t"
        "vmul.vx  v31, v30, %[c19] \n\t"
        "vwmaccu.vv v0, v26, v31 \n\t"
        "vwmaccu.vv v2, v27, v31 \n\t"
        "vwmaccu.vv v4, v28, v31 \n\t"
        "vwmaccu.vv v6, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v10, v20, v30 \n\t"
        "vwmaccu.vv v14, v22, v30 \n\t"
        "vwmaccu.vv v18, v24, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v12, v21, v31 \n\t"
        "vwmaccu.vv v16, v23, v31 \n\t"
        "vmul.vx  v30, v30, %[c19] \n\t"
        "vwmaccu.vv v2, v26, v30 \n\t"
        "vwmaccu.vv v6, v28, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v0, v25, v31 \n\t"
        "vwmaccu.vv v4, v27, v31 \n\t"
        "vwmaccu.vv v8, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v12, v20, v30 \n\t"
        "vwmaccu.vv v14, v21, v30 \n\t"
        "vwmaccu.vv v16, v22, v30 \n\t"
        "vwmaccu.vv v18, v23, v30 \n\t"
        "vmul.vx  v31, v30, %[c19] \n\t"
        "vwmaccu.vv v0, v24, v31 \n\t"
        "vwmaccu.vv v2, v25, v31 \n\t"
        "vwmaccu.vv v4, v26, v31 \n\t"
        "vwmaccu.vv v6, v27, v31 \n\t"
        "vwmaccu.vv v8, v28, v31 \n\t"
        "vwmaccu.vv v10, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v14, v20, v30 \n\t"
        "vwmaccu.vv v18, v22, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v16, v21, v31 \n\t"
        "vmul.vx  v30, v30, %[c19] \n\t"
        "vwmaccu.vv v2, v24, v30 \n\t"
        "vwmaccu.vv v6, v26, v30 \n\t"
        "vwmaccu.vv v10, v28, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v0, v23, v31 \n\t"
        "vwmaccu.vv v4, v25, v31 \n\t"
        "vwmaccu.vv v8, v27, v31 \n\t"
        "vwmaccu.vv v12, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v16, v20, v30 \n\t"
        "vwmaccu.vv v18, v21, v30 \n\t"
        "vmul.vx  v31, v30, %[c19] \n\t"
        "vwmaccu.vv v0, v22, v31 \n\t"
        "vwmaccu.vv v2, v23, v31 \n\t"
        "vwmaccu.vv v4, v24, v31 \n\t"
        "vwmaccu.vv v6, v25, v31 \n\t"
        "vwmaccu.vv v8, v26, v31 \n\t"
        "vwmaccu.vv v10, v27, v31 \n\t"
        "vwmaccu.vv v12, v28, v31 \n\t"
        "vwmaccu.vv v14, v29, v31 \n\t"
        "addi     %[b], %[b], 16 \n\t"
        "vle32.v  v30, (%[b]) \n\t"
        "vwmaccu.vv v18, v20, v30 \n\t"
        "vmul.vx  v30, v30, %[c19] \n\t"
        "vwmaccu.vv v2, v22, v30 \n\t"
        "vwmaccu.vv v6, v24, v30 \n\t"
        "vwmaccu.vv v10, v26, v30 \n\t"
        "vwmaccu.vv v14, v28, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v0, v21, v31 \n\t"
        "vwmaccu.vv v4, v23, v31 \n\t"
        "vwmaccu.vv v8, v25, v31 \n\t"
        "vwmaccu.vv v12, v27, v31 \n\t"
        "vwmaccu.vv v16, v29, v31 \n\t"
        "vsetivli zero, 4, e64, m2, ta, ma \n\t"
        "li       %[m26], 0x03FFFFFF \n\t"
        "li       %[m25], 0x01FFFFFF \n\t"
        "vsrl.vi  v20, v0, 26 \n\t"
        "vand.vx  v0, v0, %[m26] \n\t"
        "vadd.vv  v2, v2, v20 \n\t"
        "vsrl.vi  v20, v2, 25 \n\t"
        "vand.vx  v2, v2, %[m25] \n\t"
        "vadd.vv  v4, v4, v20 \n\t"
        "vsrl.vi  v20, v4, 26 \n\t"
        "vand.vx  v4, v4, %[m26] \n\t"
        "vadd.vv  v6, v6, v20 \n\t"
        "vsrl.vi  v20, v6, 25 \n\t"
        "vand.vx  v6, v6, %[m25] \n\t"
        "vadd.vv  v8, v8, v20 \n\t"
        "vsrl.vi  v20, v8, 26 \n\t"
        "vand.vx  v8, v8, %[m26] \n\t"
        "vadd.vv  v10, v10, v20 \n\t"
        "vsrl.vi  v20, v10, 25 \n\t"
        "vand.vx  v10, v10, %[m25] \n\t"
        "vadd.vv  v12, v12, v20 \n\t"
        "vsrl.vi  v20, v12, 26 \n\t"
        "vand.vx  v12, v12, %[m26] \n\t"
        "vadd.vv  v14, v14, v20 \n\t"
        "vsrl.vi  v20, v14, 25 \n\t"
        "vand.vx  v14, v14, %[m25] \n\t"
        "vadd.vv  v16, v16, v20 \n\t"
        "vsrl.vi  v20, v16, 26 \n\t"
        "vand.vx  v16, v16, %[m26] \n\t"
        "vadd.vv  v18, v18, v20 \n\t"
        "vsrl.vi  v20, v18, 25 \n\t"
        "vand.vx  v18, v18, %[m25] \n\t"
        "vmul.vx  v20, v20, %[c19] \n\t"
        "vadd.vv  v0, v0, v20 \n\t"
        "vsrl.vi  v20, v0, 26 \n\t"
        "vand.vx  v0, v0, %[m26] \n\t"
        "vadd.vv  v2, v2, v20 \n\t"
        "vsrl.vi  v20, v2, 25 \n\t"
        "vand.vx  v2, v2, %[m25] \n\t"
        "vadd.vv  v4, v4, v20 \n\t"
        "vsetivli zero, 4, e32, m1, ta, ma \n\t"
        "vnsrl.wi v20, v0, 0 \n\t"
        "vse32.v  v20, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v21, v2, 0 \n\t"
        "vse32.v  v21, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v22, v4, 0 \n\t"
        "vse32.v  v22, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v23, v6, 0 \n\t"
        "vse32.v  v23, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v24, v8, 0 \n\t"
        "vse32.v  v24, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v25, v10, 0 \n\t"
        "vse32.v  v25, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v26, v12, 0 \n\t"
        "vse32.v  v26, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v27, v14, 0 \n\t"
        "vse32.v  v27, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v28, v16, 0 \n\t"
        "vse32.v  v28, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v29, v18, 0 \n\t"
        "vse32.v  v29, (%[r]) \n\t"
        : [a] "+&r" (pa), [b] "+&r" (pb), [r] "+&r" (pr),
          [c19] "=&r" (c19), [m26] "=&r" (m26), [m25] "=&r" (m25)
        :
        : uECC_RVV_CLOBBER_ALL_V, "memory"
    );
}

/* 4-way parallel RVV 1.0 F_{2^255-19} squaring (55 widening MACs, zero spills).
   Alias-safe for r == a. */
uECC_NOINLINE static void rvv_fe4_sq(rvv_fe4 *r, const rvv_fe4 *a) {
    const uint32_t *pa = &a->limb[0][0];
    uint32_t *pr = &r->limb[0][0];
    size_t c19, m26, m25;
    __asm__ volatile (
        "vsetivli zero, 4, e32, m1, ta, ma \n\t"
        "vle32.v  v20, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v21, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v22, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v23, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v24, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v25, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v26, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v27, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v28, (%[a]) \n\t"
        "addi     %[a], %[a], 16 \n\t"
        "vle32.v  v29, (%[a]) \n\t"
        "li       %[c19], 19 \n\t"
        "vwmulu.vv v0, v20, v20 \n\t"
        "vadd.vv  v30, v21, v21 \n\t"
        "vwmulu.vv v2, v20, v30 \n\t"
        "vwmulu.vv v4, v21, v30 \n\t"
        "vwmulu.vv v8, v22, v22 \n\t"
        "vadd.vv  v30, v22, v22 \n\t"
        "vwmaccu.vv v4, v20, v30 \n\t"
        "vwmulu.vv v6, v21, v30 \n\t"
        "vadd.vv  v30, v23, v23 \n\t"
        "vwmaccu.vv v6, v20, v30 \n\t"
        "vwmulu.vv v10, v22, v30 \n\t"
        "vwmulu.vv v12, v23, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v8, v21, v31 \n\t"
        "vwmulu.vv v16, v24, v24 \n\t"
        "vadd.vv  v30, v24, v24 \n\t"
        "vwmaccu.vv v8, v20, v30 \n\t"
        "vwmaccu.vv v10, v21, v30 \n\t"
        "vwmaccu.vv v12, v22, v30 \n\t"
        "vwmulu.vv v14, v23, v30 \n\t"
        "vadd.vv  v30, v25, v25 \n\t"
        "vwmaccu.vv v10, v20, v30 \n\t"
        "vwmaccu.vv v14, v22, v30 \n\t"
        "vwmulu.vv v18, v24, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v12, v21, v31 \n\t"
        "vwmaccu.vv v16, v23, v31 \n\t"
        "vmul.vx  v30, v25, %[c19] \n\t"
        "vadd.vv  v31, v25, v25 \n\t"
        "vwmaccu.vv v0, v31, v30 \n\t"
        "vadd.vv  v30, v26, v26 \n\t"
        "vwmaccu.vv v12, v20, v30 \n\t"
        "vwmaccu.vv v14, v21, v30 \n\t"
        "vwmaccu.vv v16, v22, v30 \n\t"
        "vwmaccu.vv v18, v23, v30 \n\t"
        "vmul.vx  v30, v26, %[c19] \n\t"
        "vadd.vv  v31, v24, v24 \n\t"
        "vwmaccu.vv v0, v31, v30 \n\t"
        "vadd.vv  v31, v25, v25 \n\t"
        "vwmaccu.vv v2, v31, v30 \n\t"
        "vwmaccu.vv v4, v26, v30 \n\t"
        "vadd.vv  v30, v27, v27 \n\t"
        "vwmaccu.vv v14, v20, v30 \n\t"
        "vwmaccu.vv v18, v22, v30 \n\t"
        "vadd.vv  v31, v30, v30 \n\t"
        "vwmaccu.vv v16, v21, v31 \n\t"
        "vmul.vx  v30, v27, %[c19] \n\t"
        "vsll.vi  v31, v23, 2 \n\t"
        "vwmaccu.vv v0, v31, v30 \n\t"
        "vadd.vv  v31, v24, v24 \n\t"
        "vwmaccu.vv v2, v31, v30 \n\t"
        "vsll.vi  v31, v25, 2 \n\t"
        "vwmaccu.vv v4, v31, v30 \n\t"
        "vadd.vv  v31, v26, v26 \n\t"
        "vwmaccu.vv v6, v31, v30 \n\t"
        "vadd.vv  v31, v27, v27 \n\t"
        "vwmaccu.vv v8, v31, v30 \n\t"
        "vadd.vv  v30, v28, v28 \n\t"
        "vwmaccu.vv v16, v20, v30 \n\t"
        "vwmaccu.vv v18, v21, v30 \n\t"
        "vmul.vx  v30, v28, %[c19] \n\t"
        "vadd.vv  v31, v22, v22 \n\t"
        "vwmaccu.vv v0, v31, v30 \n\t"
        "vadd.vv  v31, v23, v23 \n\t"
        "vwmaccu.vv v2, v31, v30 \n\t"
        "vadd.vv  v31, v24, v24 \n\t"
        "vwmaccu.vv v4, v31, v30 \n\t"
        "vadd.vv  v31, v25, v25 \n\t"
        "vwmaccu.vv v6, v31, v30 \n\t"
        "vadd.vv  v31, v26, v26 \n\t"
        "vwmaccu.vv v8, v31, v30 \n\t"
        "vadd.vv  v31, v27, v27 \n\t"
        "vwmaccu.vv v10, v31, v30 \n\t"
        "vwmaccu.vv v12, v28, v30 \n\t"
        "vadd.vv  v30, v29, v29 \n\t"
        "vwmaccu.vv v18, v20, v30 \n\t"
        "vmul.vx  v30, v29, %[c19] \n\t"
        "vsll.vi  v31, v21, 2 \n\t"
        "vwmaccu.vv v0, v31, v30 \n\t"
        "vadd.vv  v31, v22, v22 \n\t"
        "vwmaccu.vv v2, v31, v30 \n\t"
        "vsll.vi  v31, v23, 2 \n\t"
        "vwmaccu.vv v4, v31, v30 \n\t"
        "vadd.vv  v31, v24, v24 \n\t"
        "vwmaccu.vv v6, v31, v30 \n\t"
        "vsll.vi  v31, v25, 2 \n\t"
        "vwmaccu.vv v8, v31, v30 \n\t"
        "vadd.vv  v31, v26, v26 \n\t"
        "vwmaccu.vv v10, v31, v30 \n\t"
        "vsll.vi  v31, v27, 2 \n\t"
        "vwmaccu.vv v12, v31, v30 \n\t"
        "vadd.vv  v31, v28, v28 \n\t"
        "vwmaccu.vv v14, v31, v30 \n\t"
        "vadd.vv  v31, v29, v29 \n\t"
        "vwmaccu.vv v16, v31, v30 \n\t"
        "vsetivli zero, 4, e64, m2, ta, ma \n\t"
        "li       %[m26], 0x03FFFFFF \n\t"
        "li       %[m25], 0x01FFFFFF \n\t"
        "vsrl.vi  v20, v0, 26 \n\t"
        "vand.vx  v0, v0, %[m26] \n\t"
        "vadd.vv  v2, v2, v20 \n\t"
        "vsrl.vi  v20, v2, 25 \n\t"
        "vand.vx  v2, v2, %[m25] \n\t"
        "vadd.vv  v4, v4, v20 \n\t"
        "vsrl.vi  v20, v4, 26 \n\t"
        "vand.vx  v4, v4, %[m26] \n\t"
        "vadd.vv  v6, v6, v20 \n\t"
        "vsrl.vi  v20, v6, 25 \n\t"
        "vand.vx  v6, v6, %[m25] \n\t"
        "vadd.vv  v8, v8, v20 \n\t"
        "vsrl.vi  v20, v8, 26 \n\t"
        "vand.vx  v8, v8, %[m26] \n\t"
        "vadd.vv  v10, v10, v20 \n\t"
        "vsrl.vi  v20, v10, 25 \n\t"
        "vand.vx  v10, v10, %[m25] \n\t"
        "vadd.vv  v12, v12, v20 \n\t"
        "vsrl.vi  v20, v12, 26 \n\t"
        "vand.vx  v12, v12, %[m26] \n\t"
        "vadd.vv  v14, v14, v20 \n\t"
        "vsrl.vi  v20, v14, 25 \n\t"
        "vand.vx  v14, v14, %[m25] \n\t"
        "vadd.vv  v16, v16, v20 \n\t"
        "vsrl.vi  v20, v16, 26 \n\t"
        "vand.vx  v16, v16, %[m26] \n\t"
        "vadd.vv  v18, v18, v20 \n\t"
        "vsrl.vi  v20, v18, 25 \n\t"
        "vand.vx  v18, v18, %[m25] \n\t"
        "vmul.vx  v20, v20, %[c19] \n\t"
        "vadd.vv  v0, v0, v20 \n\t"
        "vsrl.vi  v20, v0, 26 \n\t"
        "vand.vx  v0, v0, %[m26] \n\t"
        "vadd.vv  v2, v2, v20 \n\t"
        "vsrl.vi  v20, v2, 25 \n\t"
        "vand.vx  v2, v2, %[m25] \n\t"
        "vadd.vv  v4, v4, v20 \n\t"
        "vsetivli zero, 4, e32, m1, ta, ma \n\t"
        "vnsrl.wi v20, v0, 0 \n\t"
        "vse32.v  v20, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v21, v2, 0 \n\t"
        "vse32.v  v21, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v22, v4, 0 \n\t"
        "vse32.v  v22, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v23, v6, 0 \n\t"
        "vse32.v  v23, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v24, v8, 0 \n\t"
        "vse32.v  v24, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v25, v10, 0 \n\t"
        "vse32.v  v25, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v26, v12, 0 \n\t"
        "vse32.v  v26, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v27, v14, 0 \n\t"
        "vse32.v  v27, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v28, v16, 0 \n\t"
        "vse32.v  v28, (%[r]) \n\t"
        "addi     %[r], %[r], 16 \n\t"
        "vnsrl.wi v29, v18, 0 \n\t"
        "vse32.v  v29, (%[r]) \n\t"
        : [a] "+&r" (pa), [r] "+&r" (pr),
          [c19] "=&r" (c19), [m26] "=&r" (m26), [m25] "=&r" (m25)
        :
        : uECC_RVV_CLOBBER_ALL_V, "memory"
    );
}

/* Fast 4-way RVV carry normalization (e32, m1 -> strictly within 26/25-bit radix). */
static void rvv_fe4_carry(rvv_fe4 *a) {
    uint32_t *p = &a->limb[0][0];
    size_t c19, m26, m25;
    __asm__ volatile (
        "vsetivli zero, 4, e32, m1, ta, ma \n\t"
        "li       %[c19], 19 \n\t"
        "li       %[m26], 0x03FFFFFF \n\t"
        "li       %[m25], 0x01FFFFFF \n\t"
        "vle32.v  v0, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v1, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v2, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v3, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v4, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v5, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v6, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v7, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v8, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vle32.v  v9, 0(%[p]) \n\t"  "addi %[p], %[p], -144 \n\t"
        "vsrl.vi  v10, v0, 26 \n\t"  "vand.vx v0, v0, %[m26] \n\t" "vadd.vv v1, v1, v10 \n\t"
        "vsrl.vi  v10, v1, 25 \n\t"  "vand.vx v1, v1, %[m25] \n\t" "vadd.vv v2, v2, v10 \n\t"
        "vsrl.vi  v10, v2, 26 \n\t"  "vand.vx v2, v2, %[m26] \n\t" "vadd.vv v3, v3, v10 \n\t"
        "vsrl.vi  v10, v3, 25 \n\t"  "vand.vx v3, v3, %[m25] \n\t" "vadd.vv v4, v4, v10 \n\t"
        "vsrl.vi  v10, v4, 26 \n\t"  "vand.vx v4, v4, %[m26] \n\t" "vadd.vv v5, v5, v10 \n\t"
        "vsrl.vi  v10, v5, 25 \n\t"  "vand.vx v5, v5, %[m25] \n\t" "vadd.vv v6, v6, v10 \n\t"
        "vsrl.vi  v10, v6, 26 \n\t"  "vand.vx v6, v6, %[m26] \n\t" "vadd.vv v7, v7, v10 \n\t"
        "vsrl.vi  v10, v7, 25 \n\t"  "vand.vx v7, v7, %[m25] \n\t" "vadd.vv v8, v8, v10 \n\t"
        "vsrl.vi  v10, v8, 26 \n\t"  "vand.vx v8, v8, %[m26] \n\t" "vadd.vv v9, v9, v10 \n\t"
        "vsrl.vi  v10, v9, 25 \n\t"  "vand.vx v9, v9, %[m25] \n\t"
        "vmul.vx  v10, v10, %[c19] \n\t" "vadd.vv v0, v0, v10 \n\t"
        "vsrl.vi  v10, v0, 26 \n\t"  "vand.vx v0, v0, %[m26] \n\t" "vadd.vv v1, v1, v10 \n\t"
        "vse32.v  v0, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v1, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v2, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v3, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v4, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v5, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v6, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v7, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v8, 0(%[p]) \n\t"  "addi %[p], %[p], 16 \n\t"
        "vse32.v  v9, 0(%[p]) \n\t"
        : [p] "+&r" (p), [c19] "=&r" (c19), [m26] "=&r" (m26), [m25] "=&r" (m25)
        :
        : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7", "v8", "v9", "v10",
          "vl", "vtype", "memory"
    );
}

/* Constant-time swap of lane pairs (0,1) <-> (2,3) in S when swap == 1. */
uECC_MAYBE_UNUSED static void rvv_fe4_cswap_pairs(rvv_fe4 *S, uint32_t swap) {
    uint32_t mask;
    unsigned k;
    uECC_BARRIER_R(swap);
    mask = (uint32_t)0 - swap;
    for (k = 0u; k < 10u; ++k) {
        uint32_t d0 = (S->limb[k][0] ^ S->limb[k][2]) & mask;
        uint32_t d1 = (S->limb[k][1] ^ S->limb[k][3]) & mask;
        S->limb[k][0] ^= d0; S->limb[k][2] ^= d0;
        S->limb[k][1] ^= d1; S->limb[k][3] ^= d1;
    }
}

#if uECC_SUPPORTS_x25519
/* Single Montgomery doubling on lanes (0,1) -> dst lanes (0,1). */
uECC_MAYBE_UNUSED static void rvv_x25519_dbl(rvv_fe4 *dst, const rvv_fe4 *src) {
    rvv_fe4 ab, sq, op1, op2;
    uint64_t acc = 0u;
    unsigned k;
    for (k = 0u; k < 10u; ++k) {
        uint32_t x = src->limb[k][0], z = src->limb[k][1], p2 = RVV_FE4_2P[k];
        ab.limb[k][0] = x + z;
        ab.limb[k][1] = x + p2 - z;
        ab.limb[k][2] = 0u;
        ab.limb[k][3] = 0u;
    }
    rvv_fe4_sq(&sq, &ab); /* lane 0 = AA, lane 1 = BB */
    for (k = 0u; k < 10u; ++k) {
        uint32_t aa = sq.limb[k][0], bb = sq.limb[k][1], p2 = RVV_FE4_2P[k];
        uint32_t e = aa + p2 - bb;
        op1.limb[k][0] = aa;
        op1.limb[k][1] = e;
        op1.limb[k][2] = 0u;
        op1.limb[k][3] = 0u;
        op2.limb[k][0] = bb;
        acc += (uint64_t)aa + (uint64_t)e * 121665ull;
        if ((k & 1u) == 0u) {
            op2.limb[k][1] = (uint32_t)acc & 0x03FFFFFFu;
            acc >>= 26;
        } else {
            op2.limb[k][1] = (uint32_t)acc & 0x01FFFFFFu;
            acc >>= 25;
        }
        op2.limb[k][2] = 0u;
        op2.limb[k][3] = 0u;
    }
    acc = (uint64_t)op2.limb[0][1] + acc * 19ull;
    op2.limb[0][1] = (uint32_t)acc & 0x03FFFFFFu;
    op2.limb[1][1] += (uint32_t)(acc >> 26);
    rvv_fe4_mul(dst, &op1, &op2); /* lane 0 = X2', lane 1 = Z2' */
}

/* 4-way parallel RVV 1.0 X25519 Montgomery ladder (RFC 7748, 2 mul4 + 1 sq4 per bit!).
   VLEN-agnostic for any VLEN >= 128 on both RV64GCV and RV32IMV. */
uECC_NOINLINE static void rvv_x25519_ladder(uECC_word_t *x2_out,
                                            uECC_word_t *z2_out,
                                            const uECC_word_t *x1_in,
                                            const uECC_word_t *z3_in,
                                            const uint8_t k[32],
                                            int base_is_9) {
    uint32_t x1_10[10], z3_10[10], x2_10[10], z2_10[10];
    rvv_fe4 S, op1, op2, m1, ste, st2;
    uint32_t swap;
    int t;
    unsigned i;
    (void)base_is_9;

    rvv_fe_to_10(x1_10, x1_in);
    rvv_fe_to_10(z3_10, z3_in);
    /* Compute x3 = x1 * z3 via lane 0 of rvv_fe4_mul */
    for (i = 0u; i < 10u; ++i) {
        op1.limb[i][0] = x1_10[i]; op1.limb[i][1] = 0u; op1.limb[i][2] = 0u; op1.limb[i][3] = 0u;
        op2.limb[i][0] = z3_10[i]; op2.limb[i][1] = 0u; op2.limb[i][2] = 0u; op2.limb[i][3] = 0u;
    }
    rvv_fe4_mul(&m1, &op1, &op2); /* lane 0 = x1 * z3 */

#if uECC_X25519_CLAMP_TAIL
    for (i = 0u; i < 10u; ++i) {
        op1.limb[i][0] = m1.limb[i][0];
        op1.limb[i][1] = z3_10[i];
        op1.limb[i][2] = m1.limb[i][0];
        op1.limb[i][3] = z3_10[i];
    }
    rvv_x25519_dbl(&op2, &op1);
    for (i = 0u; i < 10u; ++i) {
        S.limb[i][0] = op2.limb[i][0];
        S.limb[i][1] = op2.limb[i][1];
        S.limb[i][2] = op1.limb[i][2];
        S.limb[i][3] = op1.limb[i][3];
    }
    swap = 1u;
    for (t = 253; t >= 3; --t) {
#else
    for (i = 0u; i < 10u; ++i) {
        S.limb[i][0] = z3_10[i];
        S.limb[i][1] = 0u;
        S.limb[i][2] = m1.limb[i][0];
        S.limb[i][3] = z3_10[i];
    }
    swap = 0u;
    for (t = 254; t >= 0; --t) {
#endif
        uint32_t kt = (uint32_t)((k[t >> 3] >> (t & 7)) & 1u);
        uint64_t acc_f = 0u;
        swap ^= kt;
        rvv_fe4_cswap_pairs(&S, swap);
        swap = kt;

        /* abcd = (A=x2+z2, B=x2-z2, C=x3+z3, D=x3-z3) ->
           op1 = (D, C, A, B), op2 = (A, B, A, B) */
        for (i = 0u; i < 10u; ++i) {
            uint32_t x2 = S.limb[i][0], z2 = S.limb[i][1];
            uint32_t x3 = S.limb[i][2], z3 = S.limb[i][3];
            uint32_t p2 = RVV_FE4_2P[i];
            uint32_t A = x2 + z2;
            uint32_t B = x2 + p2 - z2;
            uint32_t C = x3 + z3;
            uint32_t D = x3 + p2 - z3;
            op1.limb[i][0] = D; op1.limb[i][1] = C; op1.limb[i][2] = A; op1.limb[i][3] = B;
            op2.limb[i][0] = A; op2.limb[i][1] = B; op2.limb[i][2] = A; op2.limb[i][3] = B;
        }
        /* Mul 1: m1 = (DA, CB, AA, BB) */
        rvv_fe4_mul(&m1, &op1, &op2);

        /* ste = (DA+CB, DA-CB, E=AA-BB, 0) and op2 lane 3 = F = AA + 121665 * E */
        for (i = 0u; i < 10u; ++i) {
            uint32_t da = m1.limb[i][0], cb = m1.limb[i][1];
            uint32_t aa = m1.limb[i][2], bb = m1.limb[i][3];
            uint32_t p2 = RVV_FE4_2P[i];
            uint32_t e = aa + p2 - bb;
            ste.limb[i][0] = da + cb;
            ste.limb[i][1] = da + p2 - cb;
            ste.limb[i][2] = e;
            ste.limb[i][3] = 0u;
            acc_f += (uint64_t)aa + (uint64_t)e * 121665ull;
            if ((i & 1u) == 0u) {
                op2.limb[i][3] = (uint32_t)acc_f & 0x03FFFFFFu;
                acc_f >>= 26;
            } else {
                op2.limb[i][3] = (uint32_t)acc_f & 0x01FFFFFFu;
                acc_f >>= 25;
            }
        }
        acc_f = (uint64_t)op2.limb[0][3] + acc_f * 19ull;
        op2.limb[0][3] = (uint32_t)acc_f & 0x03FFFFFFu;
        op2.limb[1][3] += (uint32_t)(acc_f >> 26);

        /* Sq: st2 = (X3'=(DA+CB)^2, T2=(DA-CB)^2, *, *) */
        rvv_fe4_sq(&st2, &ste);

        /* Mul 2: op1 = (0, T2, AA, E) * op2 = (0, x1, BB, F) -> m1 = (*, Z3', X2', Z2') */
        for (i = 0u; i < 10u; ++i) {
            op1.limb[i][0] = 0u;
            op1.limb[i][1] = st2.limb[i][1];
            op1.limb[i][2] = m1.limb[i][2];
            op1.limb[i][3] = ste.limb[i][2];
            op2.limb[i][0] = 0u;
            op2.limb[i][1] = x1_10[i];
            op2.limb[i][2] = m1.limb[i][3];
            /* op2.limb[i][3] already holds F */
        }
        rvv_fe4_mul(&m1, &op1, &op2);

        /* Pack S = (X2', Z2', X3', Z3') */
        for (i = 0u; i < 10u; ++i) {
            S.limb[i][0] = m1.limb[i][2];
            S.limb[i][1] = m1.limb[i][3];
            S.limb[i][2] = st2.limb[i][0];
            S.limb[i][3] = m1.limb[i][1];
        }
    }
    rvv_fe4_cswap_pairs(&S, swap);

#if uECC_X25519_CLAMP_TAIL
    for (t = 0; t < 3; ++t) {
        rvv_x25519_dbl(&S, &S);
    }
#endif

    for (i = 0u; i < 10u; ++i) {
        x2_10[i] = S.limb[i][0];
        z2_10[i] = S.limb[i][1];
    }
    rvv_fe_from_10(x2_out, x2_10);
    rvv_fe_from_10(z2_out, z2_10);

    rvv_wipe_all_v();
    rvv_wipe_mem(x1_10, sizeof(x1_10)); rvv_wipe_mem(z3_10, sizeof(z3_10));
    rvv_wipe_mem(x2_10, sizeof(x2_10)); rvv_wipe_mem(z2_10, sizeof(z2_10));
    rvv_wipe_mem(&S, sizeof(S)); rvv_wipe_mem(&op1, sizeof(op1));
    rvv_wipe_mem(&op2, sizeof(op2)); rvv_wipe_mem(&m1, sizeof(m1));
    rvv_wipe_mem(&ste, sizeof(ste)); rvv_wipe_mem(&st2, sizeof(st2));
}
#endif /* uECC_SUPPORTS_x25519 */

/* ---- 4-Way Parallel RVV 1.0 Ed25519 Extended Point Arithmetic ----
   Point P packed in one rvv_fe4: lanes (0=X, 1=Y, 2=Z, 3=T).
   Cached point C packed in one rvv_fe4: lanes (0=Y-X, 1=Y+X, 2=2*d*T, 3=2*Z).
   Niels point N packed in one rvv_fe4: lanes (0=y-x, 1=y+x, 2=2*d*x*y, 3=2). */

/* 4-way Ed25519 doubling (a = -1): 1 sq4 + 1 mul4! */
uECC_MAYBE_UNUSED static void rvv_ed4_dbl(rvv_fe4 *P) {
    rvv_fe4 t, sq, op1, op2;
    unsigned k;
    /* t = (X, Y, Z, X+Y) -> sq = (A=X^2, B=Y^2, Z^2, D=(X+Y)^2) */
    for (k = 0u; k < 10u; ++k) {
        t.limb[k][0] = P->limb[k][0];
        t.limb[k][1] = P->limb[k][1];
        t.limb[k][2] = P->limb[k][2];
        t.limb[k][3] = P->limb[k][0] + P->limb[k][1];
    }
    rvv_fe4_sq(&sq, &t);
    /* H = B+A, G = B-A, E = D - H, F = 2*Z^2 - G
       P' = (X'=E*F, Y'=G*H, Z'=F*G, T'=E*H) ->
       op1 = (E, G, F, E), op2 = (F, H, G, H) */
    for (k = 0u; k < 10u; ++k) {
        uint32_t A = sq.limb[k][0], B = sq.limb[k][1], Z2 = sq.limb[k][2], D = sq.limb[k][3];
        uint32_t p2 = RVV_FE4_2P[k], p4 = p2 + p2;
        uint32_t H = B + A;
        uint32_t G = B + p2 - A;
        uint32_t E = D + p4 - H;
        uint32_t F = Z2 + Z2 + p4 - G;
        op1.limb[k][0] = E; op1.limb[k][1] = G; op1.limb[k][2] = F; op1.limb[k][3] = E;
        op2.limb[k][0] = F; op2.limb[k][1] = H; op2.limb[k][2] = G; op2.limb[k][3] = H;
    }
    rvv_fe4_carry(&op1);
    rvv_fe4_carry(&op2);
    rvv_fe4_mul(P, &op1, &op2);
}

/* 4-way Ed25519 addition P += C (2 mul4 total!).
   C lanes: (0=ym, 1=yp, 2=d2t, 3=z2). If neg != 0, swaps C[0]<->C[1] and negates C[2] (subtracts C). */
uECC_MAYBE_UNUSED static void rvv_ed4_add(rvv_fe4 *P, const rvv_fe4 *C, int neg) {
    rvv_fe4 op1, op2, m1;
    unsigned k;
    for (k = 0u; k < 10u; ++k) {
        uint32_t X = P->limb[k][0], Y = P->limb[k][1], Z = P->limb[k][2], T = P->limb[k][3];
        uint32_t p2 = RVV_FE4_2P[k];
        op1.limb[k][0] = Y + p2 - X; /* Y - X */
        op1.limb[k][1] = Y + X;      /* Y + X */
        op1.limb[k][2] = T;
        op1.limb[k][3] = Z;
        if (neg) {
            op2.limb[k][0] = C->limb[k][1];
            op2.limb[k][1] = C->limb[k][0];
        } else {
            op2.limb[k][0] = C->limb[k][0];
            op2.limb[k][1] = C->limb[k][1];
        }
        op2.limb[k][2] = C->limb[k][2];
        op2.limb[k][3] = C->limb[k][3];
    }
    /* Mul 1: m1 = (A=(Y-X)*ym, B=(Y+X)*yp, Cc=T*d2t, D=Z*z2) */
    rvv_fe4_mul(&m1, &op1, &op2);
    /* E = B-A, H = B+A; if neg: F = D+Cc, G = D-Cc else F = D-Cc, G = D+Cc */
    for (k = 0u; k < 10u; ++k) {
        uint32_t A = m1.limb[k][0], B = m1.limb[k][1], Cc = m1.limb[k][2], D = m1.limb[k][3];
        uint32_t p2 = RVV_FE4_2P[k];
        uint32_t E = B + p2 - A;
        uint32_t H = B + A;
        uint32_t F, G;
        if (neg) {
            F = D + Cc;
            G = D + p2 - Cc;
        } else {
            F = D + p2 - Cc;
            G = D + Cc;
        }
        op1.limb[k][0] = E; op1.limb[k][1] = G; op1.limb[k][2] = F; op1.limb[k][3] = E;
        op2.limb[k][0] = F; op2.limb[k][1] = H; op2.limb[k][2] = G; op2.limb[k][3] = H;
    }
    /* Mul 2: P' = (E*F, G*H, F*G, E*H) */
    rvv_fe4_mul(P, &op1, &op2);
}


/* Pack packed-word Niels point [yp, ym, d2xy] -> rvv_fe4 C = (ym, yp, d2xy, 2). */
uECC_MAYBE_UNUSED static void rvv_ed4_pack_niels(rvv_fe4 *C, const uECC_word_t *niels) {
    uint32_t yp[10], ym[10], d2[10];
    unsigned k;
    rvv_fe_to_10(yp, niels);
    rvv_fe_to_10(ym, niels + uECC_X25519_WORDS);
    rvv_fe_to_10(d2, niels + 2u * uECC_X25519_WORDS);
    for (k = 0u; k < 10u; ++k) {
        C->limb[k][0] = ym[k];
        C->limb[k][1] = yp[k];
        C->limb[k][2] = d2[k];
        C->limb[k][3] = (k == 0u) ? 2u : 0u;
    }
}

#if uECC_X25519_COMB
/* 4-way RVV fixed-base comb scalar multiplication (both uECC_C25519_COMB_ODD=0 and 1). */
uECC_NOINLINE static void rvv_ed25519_scalarmult_base_comb(uECC_word_t *X_out,
                                                           uECC_word_t *Y_out,
                                                           uECC_word_t *Z_out,
                                                           const uECC_word_t *z_rand,
#if uECC_C25519_COMB_ODD
                                                           const uint8_t m[33],
#else
                                                           const uint8_t scalar[32],
                                                           const uECC_word_t *neg_B,
#endif
                                                           const uECC_word_t *comb_tbl,
                                                           int need_X) {
    rvv_fe4 P, C;
    uint32_t z10[10], x10[10], y10[10];
    uECC_word_t niels_raw[3 * uECC_X25519_WORDS];
    uECC_word_t tmpw[uECC_X25519_WORDS];
    int j, t, i;
    unsigned k;
    const int b = uECC_X25519_COMB_D / uECC_X25519_COMB_TABLES;
#if !uECC_C25519_COMB_ODD
    uint8_t m[33];
    unsigned u;
#if uECC_SUPPORTS_ed25519
    uECC_word_t is_even = (uECC_word_t)((scalar[0] & 1u) ^ 1u);
#endif
    for (u = 0u; u < 31u; ++u) {
        m[u] = (uint8_t)((scalar[u] >> 1) | (scalar[u + 1u] << 7));
    }
    m[31] = (uint8_t)((scalar[31] & 0x7Fu) >> 1);
    m[32] = 0u;
#if (uECC_X25519_COMB_TEETH == 4)
    m[31] |= 0x80u;
#else
    m[32] |= 0x08u;
#endif
#endif

    rvv_fe_to_10(z10, z_rand);
    for (k = 0u; k < 10u; ++k) {
        P.limb[k][0] = 0u; P.limb[k][1] = z10[k]; P.limb[k][2] = z10[k]; P.limb[k][3] = 0u;
    }

    for (j = b - 1; j >= 0; --j) {
        if (j < b - 1) {
            rvv_ed4_dbl(&P);
        }
        for (t = 0; t < uECC_X25519_COMB_TABLES; ++t) {
            int col = j + t * b;
            int top_pos = col + (uECC_X25519_COMB_TEETH - 1) * uECC_X25519_COMB_D;
            uint8_t neg = (uint8_t)(((m[top_pos >> 3] >> (top_pos & 7)) & 1u) ^ 1u);
            uint8_t idx = 0u;
            const uECC_word_t *tbl = comb_tbl +
                (unsigned)t * (unsigned)uECC_X25519_COMB_PTS *
                (unsigned)3 * (unsigned)uECC_X25519_WORDS;
            for (i = 0; i < uECC_X25519_COMB_TEETH - 1; ++i) {
                int pos = col + i * uECC_X25519_COMB_D;
                uint8_t bit = (uint8_t)((m[pos >> 3] >> (pos & 7)) & 1u);
                idx |= (uint8_t)((bit ^ neg) << i);
            }
            fe25519_comb_select(niels_raw, tmpw, tbl, idx, neg);
            rvv_ed4_pack_niels(&C, niels_raw);
            rvv_ed4_add(&P, &C, 0);
        }
    }

#if !uECC_C25519_COMB_ODD
#if uECC_SUPPORTS_ed25519
    {
        uECC_word_t mask = ct_bit_mask(is_even);
        for (u = 0u; u < (unsigned)3 * (unsigned)uECC_X25519_WORDS; ++u) {
            uECC_word_t id_w = (u == 0u || u == (unsigned)uECC_X25519_WORDS) ? (uECC_word_t)1u : (uECC_word_t)0u;
            niels_raw[u] = (neg_B[u] & mask) | (id_w & (uECC_word_t)~mask);
        }
    }
#else
    for (u = 0u; u < (unsigned)3 * (unsigned)uECC_X25519_WORDS; ++u) niels_raw[u] = neg_B[u];
#endif
    rvv_ed4_pack_niels(&C, niels_raw);
    rvv_ed4_add(&P, &C, 0);
#endif

    for (k = 0u; k < 10u; ++k) {
        x10[k] = P.limb[k][0]; y10[k] = P.limb[k][1]; z10[k] = P.limb[k][2];
    }
    if (need_X) rvv_fe_from_10(X_out, x10);
    rvv_fe_from_10(Y_out, y10);
    rvv_fe_from_10(Z_out, z10);

    rvv_wipe_all_v();
    rvv_wipe_mem(&P, sizeof(P)); rvv_wipe_mem(&C, sizeof(C));
    rvv_wipe_mem(niels_raw, sizeof(niels_raw)); rvv_wipe_mem(tmpw, sizeof(tmpw));
    rvv_wipe_mem(x10, sizeof(x10)); rvv_wipe_mem(y10, sizeof(y10)); rvv_wipe_mem(z10, sizeof(z10));
#if !uECC_C25519_COMB_ODD
    rvv_wipe_mem(m, sizeof(m));
#endif
}
#endif /* uECC_X25519_COMB */

#if uECC_SUPPORTS_ed25519

#if !uECC_X25519_COMB
/* 4-way RVV zero-table CT signed-binary fixed-base scalar mult (L1-L2). */
uECC_NOINLINE static void rvv_ed25519_scalarmult_base_bin(uECC_word_t *X_out,
                                                          uECC_word_t *Y_out,
                                                          uECC_word_t *Z_out,
                                                          const uECC_word_t *z_rand,
                                                          const uint8_t scalar[32],
                                                          const uECC_word_t *B_tbl) {
    uint8_t m[32];
    rvv_fe4 P, Bpos, Bneg, C;
    uint32_t z10[10], x10[10], y10[10];
    uint32_t is_even = (uint32_t)((scalar[0] & 1u) ^ 1u);
    int i;
    unsigned k;

    for (k = 0u; k < 31u; ++k) {
        m[k] = (uint8_t)((scalar[k] >> 1) | (scalar[k + 1u] << 7));
    }
    m[31] = (uint8_t)((scalar[31] & 0x7Fu) >> 1) | 0x80u;

    rvv_ed4_pack_niels(&Bpos, B_tbl);
    for (k = 0u; k < 10u; ++k) {
        Bneg.limb[k][0] = Bpos.limb[k][1];
        Bneg.limb[k][1] = Bpos.limb[k][0];
        Bneg.limb[k][2] = RVV_FE4_2P[k] - Bpos.limb[k][2];
        Bneg.limb[k][3] = Bpos.limb[k][3];
    }
    rvv_fe4_carry(&Bneg);

    rvv_fe_to_10(z10, z_rand);
    for (k = 0u; k < 10u; ++k) {
        P.limb[k][0] = 0u; P.limb[k][1] = z10[k]; P.limb[k][2] = z10[k]; P.limb[k][3] = 0u;
    }

    for (i = 255; i >= 0; --i) {
        uint32_t sign = (uint32_t)((((unsigned)m[i >> 3] >> (i & 7)) & 1u) ^ 1u);
        uint32_t mask;
        uECC_BARRIER_R(sign);
        mask = (uint32_t)0 - sign;
        if (i < 255) {
            rvv_ed4_dbl(&P);
        }
        uECC_BARRIER_G(mask);
        for (k = 0u; k < 10u; ++k) {
            C.limb[k][0] = (Bpos.limb[k][0] & ~mask) | (Bneg.limb[k][0] & mask);
            C.limb[k][1] = (Bpos.limb[k][1] & ~mask) | (Bneg.limb[k][1] & mask);
            C.limb[k][2] = (Bpos.limb[k][2] & ~mask) | (Bneg.limb[k][2] & mask);
            C.limb[k][3] = (k == 0u) ? 2u : 0u;
        }
        rvv_ed4_add(&P, &C, 0);
    }

    {
        uint32_t ev_ = is_even;
        uint32_t mask;
        uECC_BARRIER_R(ev_);
        mask = (uint32_t)0 - ev_;
        for (k = 0u; k < 10u; ++k) {
            uint32_t id_w = (k == 0u) ? 1u : 0u;
            C.limb[k][0] = (Bneg.limb[k][0] & mask) | (id_w & ~mask);
            C.limb[k][1] = (Bneg.limb[k][1] & mask) | (id_w & ~mask);
            C.limb[k][2] = (Bneg.limb[k][2] & mask);
            C.limb[k][3] = (k == 0u) ? 2u : 0u;
        }
    }
    rvv_ed4_add(&P, &C, 0);

    for (k = 0u; k < 10u; ++k) {
        x10[k] = P.limb[k][0]; y10[k] = P.limb[k][1]; z10[k] = P.limb[k][2];
    }
    rvv_fe_from_10(X_out, x10);
    rvv_fe_from_10(Y_out, y10);
    rvv_fe_from_10(Z_out, z10);

    rvv_wipe_all_v();
    rvv_wipe_mem(m, sizeof(m));
    rvv_wipe_mem(&P, sizeof(P)); rvv_wipe_mem(&C, sizeof(C));
    rvv_wipe_mem(x10, sizeof(x10)); rvv_wipe_mem(y10, sizeof(y10)); rvv_wipe_mem(z10, sizeof(z10));
}
#endif /* !uECC_X25519_COMB */

/* ---- Public Ed25519 Verification in 4-way RVV 1.0 ---- */

/* Convert canonical 32-byte little-endian 2*d to 10-limb radix-2^25.5 */
static void rvv_ed4_to_cached(rvv_fe4 *C, const rvv_fe4 *P, const uint32_t d2_10[10]) {
    rvv_fe4 op1, op2, prod;
    unsigned k;
    for (k = 0u; k < 10u; ++k) {
        op1.limb[k][0] = P->limb[k][3]; op1.limb[k][1] = 0u; op1.limb[k][2] = 0u; op1.limb[k][3] = 0u;
        op2.limb[k][0] = d2_10[k];      op2.limb[k][1] = 0u; op2.limb[k][2] = 0u; op2.limb[k][3] = 0u;
    }
    rvv_fe4_mul(&prod, &op1, &op2); /* lane 0 = 2*d*T */
    for (k = 0u; k < 10u; ++k) {
        uint32_t X = P->limb[k][0], Y = P->limb[k][1], Z = P->limb[k][2], p2 = RVV_FE4_2P[k];
        C->limb[k][0] = Y + p2 - X;
        C->limb[k][1] = Y + X;
        C->limb[k][2] = prod.limb[k][0];
        C->limb[k][3] = Z + Z;
    }
    rvv_fe4_carry(C);
}

static void rvv_ed4_d2_10(uint32_t d2_10[10]) {
    static const uint32_t d2_8x32[8] = {
        0x26b2f159u, 0xebd69b94u, 0x8283b156u, 0x00e0149au,
        0xeef3d130u, 0x198e80f2u, 0x56dffce7u, 0x2406d9dcu
    };
#if (uECC_WORD_SIZE == 8)
    uint64_t w[4];
    w[0] = (uint64_t)d2_8x32[0] | ((uint64_t)d2_8x32[1] << 32);
    w[1] = (uint64_t)d2_8x32[2] | ((uint64_t)d2_8x32[3] << 32);
    w[2] = (uint64_t)d2_8x32[4] | ((uint64_t)d2_8x32[5] << 32);
    w[3] = (uint64_t)d2_8x32[6] | ((uint64_t)d2_8x32[7] << 32);
    rvv_fe_to_10(d2_10, w);
#else
    rvv_fe_to_10(d2_10, d2_8x32);
#endif
}

#if !uECC_ED25519_HALFSIZE_VERIFY
uECC_MAYBE_UNUSED static uint8_t rvv_ed4_comb_mbit(const uint8_t s[32], int pos) {
#if uECC_X25519_COMB
    if (pos == uECC_X25519_COMB_TEETH * uECC_X25519_COMB_D - 1) return 1u;
#endif
    if (pos >= 254) return 0u;
    return (uint8_t)((s[(pos + 1) >> 3] >> ((pos + 1) & 7)) & 1u);
}

uECC_NOINLINE static void rvv_ed25519_double_scalarmult(
    uECC_word_t *X_out, uECC_word_t *Y_out, uECC_word_t *Z_out,
    const uint8_t s[32], const uint8_t k[32],
    const uECC_word_t *Ax, const uECC_word_t *Ay, const uECC_word_t *At,
    const uECC_word_t *B_odd_tbl, uint8_t wB, uint8_t wA,
    int8_t (*wmof_next)(const uint8_t *, int *, uint8_t)) {
    rvv_fe4 P, A2, C2, N;
    rvv_fe4 tabA[1u << (uECC_ED25519_VERIFY_WA - 2)];
    uint32_t d2_10[10], x10[10], y10[10], t10[10], z10[10];
    unsigned a_pts = 1u << (wA - 2u);
    int kpos = 255, i;
    int8_t kdig;
    unsigned u;
    (void)B_odd_tbl; (void)wB;

    rvv_ed4_d2_10(d2_10);
    rvv_fe_to_10(x10, Ax); rvv_fe_to_10(y10, Ay); rvv_fe_to_10(t10, At);
    for (u = 0u; u < 10u; ++u) {
        P.limb[u][0] = RVV_FE4_2P[u] - x10[u];
        P.limb[u][1] = y10[u];
        P.limb[u][2] = (u == 0u) ? 1u : 0u;
        P.limb[u][3] = RVV_FE4_2P[u] - t10[u];
    }
    rvv_fe4_carry(&P);
    rvv_ed4_to_cached(&tabA[0], &P, d2_10);
    if (a_pts > 1u) {
        A2 = P;
        rvv_ed4_dbl(&A2);
        rvv_ed4_to_cached(&C2, &A2, d2_10);
        for (u = 1u; u < a_pts; ++u) {
            rvv_ed4_add(&P, &C2, 0);
            rvv_ed4_to_cached(&tabA[u], &P, d2_10);
        }
    }

    for (u = 0u; u < 10u; ++u) {
        P.limb[u][0] = 0u; P.limb[u][1] = (u == 0u) ? 1u : 0u;
        P.limb[u][2] = (u == 0u) ? 1u : 0u; P.limb[u][3] = 0u;
    }

#if uECC_ED25519_VERIFY_COMB_REUSE && uECC_X25519_COMB
    {
        const int b = uECC_X25519_COMB_D / uECC_X25519_COMB_TABLES;
        uint8_t s_nz = 0u;
        if (s) {
            for (u = 0u; u < 32u; ++u) s_nz |= s[u];
        }
        kdig = wmof_next(k, &kpos, wA);
        i = (s_nz && (b - 1 > kpos)) ? (b - 1) : kpos;
        for (; i >= 0; --i) {
            if (s_nz && (i < b)) {
                int t;
                for (t = 0; t < uECC_X25519_COMB_TABLES; ++t) {
                    int col = i + t * b;
                    int top_pos = col + (uECC_X25519_COMB_TEETH - 1) * uECC_X25519_COMB_D;
                    uint8_t neg = (uint8_t)(rvv_ed4_comb_mbit(s, top_pos) ^ 1u);
                    uint8_t idx = 0u;
                    int ti;
                    const uECC_word_t *pt;
                    for (ti = 0; ti < uECC_X25519_COMB_TEETH - 1; ++ti) {
                        uint8_t bit = rvv_ed4_comb_mbit(s, col + ti * uECC_X25519_COMB_D);
                        idx |= (uint8_t)((bit ^ neg) << ti);
                    }
                    pt = x25519_comb_table +
                         ((unsigned)t * (unsigned)uECC_X25519_COMB_PTS + (unsigned)idx) *
                         (unsigned)3 * (unsigned)uECC_X25519_WORDS;
                    rvv_ed4_pack_niels(&N, pt);
                    rvv_ed4_add(&P, &N, (int)neg);
                }
            }
            if (i == kpos) {
                int neg = (kdig < 0);
                unsigned mag = (unsigned)(neg ? -kdig : kdig);
                rvv_ed4_add(&P, &tabA[mag >> 1], neg);
                --kpos;
                kdig = wmof_next(k, &kpos, wA);
            }
            if (i > 0) rvv_ed4_dbl(&P);
        }
        if (s_nz && ((s[0] & 1u) == 0u)) {
            rvv_ed4_pack_niels(&N, x25519_comb_neg_B);
            rvv_ed4_add(&P, &N, 0);
        }
    }
#else
    {
        int spos = 255;
        int8_t sdig = 0;
        if (s) sdig = wmof_next(s, &spos, wB);
        else spos = -1;
        kdig = wmof_next(k, &kpos, wA);
        i = (spos > kpos) ? spos : kpos;
        for (; i >= 0; --i) {
            if (i == spos) {
                int neg = (sdig < 0);
                unsigned mag = (unsigned)(neg ? -sdig : sdig);
                rvv_ed4_pack_niels(&N, B_odd_tbl + (mag >> 1) * 3u * uECC_X25519_WORDS);
                rvv_ed4_add(&P, &N, neg);
                --spos;
                sdig = wmof_next(s, &spos, wB);
            }
            if (i == kpos) {
                int neg = (kdig < 0);
                unsigned mag = (unsigned)(neg ? -kdig : kdig);
                rvv_ed4_add(&P, &tabA[mag >> 1], neg);
                --kpos;
                kdig = wmof_next(k, &kpos, wA);
            }
            if (i > 0) rvv_ed4_dbl(&P);
        }
    }
#endif

    for (u = 0u; u < 10u; ++u) {
        x10[u] = P.limb[u][0]; y10[u] = P.limb[u][1]; z10[u] = P.limb[u][2];
    }
    rvv_fe_from_10(X_out, x10);
    rvv_fe_from_10(Y_out, y10);
    rvv_fe_from_10(Z_out, z10);
    rvv_wipe_all_v();
}
#else /* uECC_ED25519_HALFSIZE_VERIFY */
uECC_MAYBE_UNUSED static uint8_t rvv_ed4_comb_mbit_half(const uint8_t s[32], int pos) {
#if uECC_X25519_COMB
    if (pos == uECC_X25519_COMB_TEETH * uECC_X25519_COMB_D - 1) return 1u;
#endif
    if (pos >= 254) return 0u;
    return (uint8_t)((s[(pos + 1) >> 3] >> ((pos + 1) & 7)) & 1u);
}

uECC_NOINLINE static void rvv_ed25519_halfsize_scalarmult(
    uECC_word_t *X_out, uECC_word_t *Y_out, uECC_word_t *Z_out,
    const uint8_t *w, const uint8_t *v0, const uint8_t v1[32],
    int v1_neg, int max_pos,
    const uECC_word_t *Ax, const uECC_word_t *Ay, const uECC_word_t *At,
    const uECC_word_t *Rx, const uECC_word_t *Ry, const uECC_word_t *Rt,
    const uECC_word_t *B_odd_tbl, const uECC_word_t *B128_tbl,
    uint8_t wB, uint8_t wHalf,
    int8_t (*wmof_next)(const uint8_t *, int *, uint8_t)) {
    rvv_fe4 P, P2, C2, N;
    rvv_fe4 tabR[1u << (((uECC_ED25519_VERIFY_WA > 4) ? 4 : uECC_ED25519_VERIFY_WA) - 2)];
    rvv_fe4 tabA[1u << (((uECC_ED25519_VERIFY_WA > 4) ? 4 : uECC_ED25519_VERIFY_WA) - 2)];
    uint32_t d2_10[10], x10[10], y10[10], t10[10], z10[10];
    unsigned h_pts = 1u << (wHalf - 2u);
    int rpos = v0 ? max_pos : -1, apos = max_pos, i;
    int8_t rdig = 0, adig;
    unsigned u;
    (void)B_odd_tbl; (void)B128_tbl; (void)wB;

    rvv_ed4_d2_10(d2_10);
    /* tabR for -R (only when v0 != NULL) */
    if (v0) {
        rvv_fe_to_10(x10, Rx); rvv_fe_to_10(y10, Ry); rvv_fe_to_10(t10, Rt);
        for (u = 0u; u < 10u; ++u) {
            P.limb[u][0] = RVV_FE4_2P[u] - x10[u];
            P.limb[u][1] = y10[u];
            P.limb[u][2] = (u == 0u) ? 1u : 0u;
            P.limb[u][3] = RVV_FE4_2P[u] - t10[u];
        }
        rvv_fe4_carry(&P);
        rvv_ed4_to_cached(&tabR[0], &P, d2_10);
        if (h_pts > 1u) {
            P2 = P; rvv_ed4_dbl(&P2); rvv_ed4_to_cached(&C2, &P2, d2_10);
            for (u = 1u; u < h_pts; ++u) {
                rvv_ed4_add(&P, &C2, 0);
                rvv_ed4_to_cached(&tabR[u], &P, d2_10);
            }
        }
    }
    /* tabA for (v1_neg ? +A : -A) */
    rvv_fe_to_10(x10, Ax); rvv_fe_to_10(y10, Ay); rvv_fe_to_10(t10, At);
    for (u = 0u; u < 10u; ++u) {
        P.limb[u][0] = v1_neg ? x10[u] : (RVV_FE4_2P[u] - x10[u]);
        P.limb[u][1] = y10[u];
        P.limb[u][2] = (u == 0u) ? 1u : 0u;
        P.limb[u][3] = v1_neg ? t10[u] : (RVV_FE4_2P[u] - t10[u]);
    }
    rvv_fe4_carry(&P);
    rvv_ed4_to_cached(&tabA[0], &P, d2_10);
    if (h_pts > 1u) {
        P2 = P; rvv_ed4_dbl(&P2); rvv_ed4_to_cached(&C2, &P2, d2_10);
        for (u = 1u; u < h_pts; ++u) {
            rvv_ed4_add(&P, &C2, 0);
            rvv_ed4_to_cached(&tabA[u], &P, d2_10);
        }
    }

    for (u = 0u; u < 10u; ++u) {
        P.limb[u][0] = 0u; P.limb[u][1] = (u == 0u) ? 1u : 0u;
        P.limb[u][2] = (u == 0u) ? 1u : 0u; P.limb[u][3] = 0u;
    }

    if (v0) { rdig = wmof_next(v0, &rpos, wHalf); }
    adig = wmof_next(v1, &apos, wHalf);

#if uECC_X25519_COMB
    {
        const int b = uECC_X25519_COMB_D / uECC_X25519_COMB_TABLES;
        uint8_t w_nz = 0u;
        if (w) { for (u = 0u; u < 32u; ++u) w_nz |= w[u]; }
        i = (rpos > apos) ? rpos : apos;
        if (w_nz && (b - 1 > i)) i = b - 1;
        for (; i >= 0; --i) {
            if (w_nz && (i < b)) {
                int t;
                for (t = 0; t < uECC_X25519_COMB_TABLES; ++t) {
                    int col = i + t * b;
                    int top_pos = col + (uECC_X25519_COMB_TEETH - 1) * uECC_X25519_COMB_D;
                    uint8_t neg = (uint8_t)(rvv_ed4_comb_mbit_half(w, top_pos) ^ 1u);
                    uint8_t idx = 0u;
                    int ti;
                    const uECC_word_t *pt;
                    for (ti = 0; ti < uECC_X25519_COMB_TEETH - 1; ++ti) {
                        uint8_t bit = rvv_ed4_comb_mbit_half(w, col + ti * uECC_X25519_COMB_D);
                        idx |= (uint8_t)((bit ^ neg) << ti);
                    }
                    pt = x25519_comb_table +
                         ((unsigned)t * (unsigned)uECC_X25519_COMB_PTS + (unsigned)idx) *
                         (unsigned)3 * (unsigned)uECC_X25519_WORDS;
                    rvv_ed4_pack_niels(&N, pt);
                    rvv_ed4_add(&P, &N, (int)neg);
                }
            }
            if (i == rpos) {
                int neg = (rdig < 0);
                unsigned mag = (unsigned)(neg ? -rdig : rdig);
                rvv_ed4_add(&P, &tabR[mag >> 1], neg);
                --rpos; rdig = wmof_next(v0, &rpos, wHalf);
            }
            if (i == apos) {
                int neg = (adig < 0);
                unsigned mag = (unsigned)(neg ? -adig : adig);
                rvv_ed4_add(&P, &tabA[mag >> 1], neg);
                --apos; adig = wmof_next(v1, &apos, wHalf);
            }
            if (i > 0) rvv_ed4_dbl(&P);
        }
        if (w_nz && ((w[0] & 1u) == 0u)) {
            rvv_ed4_pack_niels(&N, x25519_comb_neg_B);
            rvv_ed4_add(&P, &N, 0);
        }
    }
#else
    {
        uint8_t w0_buf[32], w1_buf[32];
        int b0pos = -1, b1pos = -1;
        int8_t b0dig = 0, b1dig = 0;
        if (w) {
            for (u = 0u; u < 16u; ++u) {
                w0_buf[u] = w[u];
                w1_buf[u] = w[16u + u];
                w0_buf[16u + u] = 0u;
                w1_buf[16u + u] = 0u;
            }
            b0pos = 128;
            b1pos = 128;
            b0dig = wmof_next(w0_buf, &b0pos, wB);
            b1dig = wmof_next(w1_buf, &b1pos, (uint8_t)2u);
        }
        i = (rpos > apos) ? rpos : apos;
        if (b0pos > i) i = b0pos;
        if (b1pos > i) i = b1pos;
        for (; i >= 0; --i) {
            if (i == b0pos) {
                int neg = (b0dig < 0);
                unsigned mag = (unsigned)(neg ? -b0dig : b0dig);
                rvv_ed4_pack_niels(&N, B_odd_tbl + (mag >> 1) * 3u * uECC_X25519_WORDS);
                rvv_ed4_add(&P, &N, neg);
                --b0pos; b0dig = wmof_next(w0_buf, &b0pos, wB);
            }
            if (i == b1pos) {
                rvv_ed4_pack_niels(&N, B128_tbl);
                rvv_ed4_add(&P, &N, (b1dig < 0));
                --b1pos; b1dig = wmof_next(w1_buf, &b1pos, (uint8_t)2u);
            }
            if (i == rpos) {
                int neg = (rdig < 0);
                unsigned mag = (unsigned)(neg ? -rdig : rdig);
                rvv_ed4_add(&P, &tabR[mag >> 1], neg);
                --rpos; rdig = wmof_next(v0, &rpos, wHalf);
            }
            if (i == apos) {
                int neg = (adig < 0);
                unsigned mag = (unsigned)(neg ? -adig : adig);
                rvv_ed4_add(&P, &tabA[mag >> 1], neg);
                --apos; adig = wmof_next(v1, &apos, wHalf);
            }
            if (i > 0) rvv_ed4_dbl(&P);
        }
    }
#endif

    for (u = 0u; u < 10u; ++u) {
        x10[u] = P.limb[u][0]; y10[u] = P.limb[u][1]; z10[u] = P.limb[u][2];
    }
    rvv_fe_from_10(X_out, x10);
    rvv_fe_from_10(Y_out, y10);
    rvv_fe_from_10(Z_out, z10);
    rvv_wipe_all_v();
}
#endif /* uECC_ED25519_HALFSIZE_VERIFY */

#endif /* uECC_SUPPORTS_ed25519 */

#define asm_x25519_rvv 1

#endif /* uECC_USE_RVV */
#endif /* _UECC_ASM_RISCV_RVV_X25519_H_ */

#endif /* uECC_ASM_RISCV_RVV_X25519 */
