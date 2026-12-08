/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Desktop-tier x86-64 0-doubling w=6 fixed-base Ed25519 / X25519 scalar multiplication:
   - Uses 43-window signed radix-2^6 Niels table x64_ed25519_dtbl (127.5 KB, 64-byte aligned).
   - AVX-512 IFMA path (uECC_X64_HAS_IFMA()): 8-way 512-bit zmm dual-accumulator engine
     computing Acc_A (windows 0..20) and Acc_B (windows 21..41) simultaneously in 21 steps,
     plus window 42 and final merge (42 mul8 + 5 mul4 total, ZERO point doublings), with
     64-byte-aligned 512-bit zmm constant-time Niels scanning (3 loads per 2 entries).
   - Non-IFMA path (AVX2/SSE2 + ADX/base): identical w=6 recoding and constant-time linear
     Niels scan with 0 doublings.
   - 100% constant-time, cache-safe (unconditional linear loads, register-only blends),
     freestanding C99 & C++ clean (no <immintrin.h>). */

#ifndef _UECC_ASM_X25519_X64_DESKTOP_H_
#define _UECC_ASM_X25519_X64_DESKTOP_H_

#if uECC_X64_DESKTOP_TABLES && uECC_X25519_COMB && uECC_SUPPORTS_CURVE25519 && \
    (uECC_PLATFORM == uECC_x86_64) && (uECC_WORD_SIZE == 8) && uECC_HAVE_GNU_ASM

/* Branchless signed radix-2^6 recoding of arbitrary 256-bit scalar s[32] into 43 digits:
   d[0..41] in [-32, +31], d[42] in [0, 16], satisfying sum_{j=0}^{42} d[j] * 2^(6*j) == s. */
static void x64_ed25519_recode_w6(int8_t d[43], const uint8_t s[32]) {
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
uECC_INLINE uint32_t x64_ed25519_digit_abs(int8_t d, uint32_t *neg_out) {
    uint32_t du = (uint32_t)(int32_t)d;
    uint32_t sign = du >> 31;
    uint32_t smask;
    uECC_BARRIER_R(sign);
    smask = 0u - sign;
    *neg_out = sign;
    return (du ^ smask) - smask;
}

/* ============================================================================
   AVX-512 IFMA 8-way (512-bit zmm) dual-accumulator fixed-base engine
   ============================================================================ */

#if asm_x25519_x64_ifma

typedef uint64_t x64_u64x8 __attribute__((vector_size(64), aligned(64)));

#define X64_IFMA8_M51 0x0007FFFFFFFFFFFFull
#define X64_IFMA8_2P0 0x000FFFFFFFFFFFDAull /* 2^52 - 38 */
#define X64_IFMA8_2P1 0x000FFFFFFFFFFFFEull /* 2^52 - 2 */

/* 64-byte-aligned AVX-512 zmm CT scan of `count` (even: 32 or 16) 96-byte Niels entries.
   abs_d == 0 leaves identity (yp=1, ym=1, d2xy=0); abs_d in 1..count selects tbl[abs_d-1]. */
uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void x64_ed25519_sel_niels_zmm(uint64_t out[12],
                                      const uint64_t *tbl,
                                      uint32_t count,
                                      uint32_t abs_d) {
    uint64_t buf[12] __attribute__((aligned(32)));
    uint64_t target = (uint64_t)abs_d;
    uint64_t one = 1ull;
    const uint64_t *p = tbl;
    uint32_t pairs = count >> 1;
    /* Pre-init identity (yp=1, ym=1, d2xy=0) without aggregate memset@PLT at -O0 */
    buf[0] = 1ull; buf[1] = 0ull; buf[2] = 0ull; buf[3] = 0ull;
    buf[4] = 1ull; buf[5] = 0ull; buf[6] = 0ull; buf[7] = 0ull;
    buf[8] = 0ull; buf[9] = 0ull; buf[10] = 0ull; buf[11] = 0ull;

    __asm__ volatile (
        "vmovdqa       0(%[buf]), %%ymm0\n\t"
        "vmovdqa       32(%[buf]), %%ymm1\n\t"
        "vmovdqa       64(%[buf]), %%ymm2\n\t"
        "vpbroadcastq  %[tgt], %%ymm3\n\t"
        "vpbroadcastq  %[one], %%ymm5\n\t"
        "vmovdqa       %%ymm5, %%ymm4\n\t"   /* cur = 1 */
        "1:\n\t"
        "vmovdqa64     0(%[p]), %%zmm6\n\t"
        "vmovdqa64     64(%[p]), %%zmm7\n\t"
        "vmovdqa64     128(%[p]), %%zmm8\n\t"
        /* Entry 0 (cur): ymm6, hi(zmm6), ymm7 */
        "vextracti64x4 $1, %%zmm6, %%ymm9\n\t"
        "vpcmpeqq      %%ymm3, %%ymm4, %%k1\n\t"
        "vpaddq        %%ymm5, %%ymm4, %%ymm4\n\t"
        "vmovdqa64     %%ymm6, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64     %%ymm9, %%ymm1%{%%k1%}\n\t"
        "vmovdqa64     %%ymm7, %%ymm2%{%%k1%}\n\t"
        /* Entry 1 (cur+1): hi(zmm7), ymm8, hi(zmm8) */
        "vextracti64x4 $1, %%zmm7, %%ymm9\n\t"
        "vextracti64x4 $1, %%zmm8, %%ymm10\n\t"
        "vpcmpeqq      %%ymm3, %%ymm4, %%k1\n\t"
        "vpaddq        %%ymm5, %%ymm4, %%ymm4\n\t"
        "vmovdqa64     %%ymm9, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64     %%ymm8, %%ymm1%{%%k1%}\n\t"
        "vmovdqa64     %%ymm10, %%ymm2%{%%k1%}\n\t"
        "addq          $192, %[p]\n\t"
        "decl          %[pairs]\n\t"
        "jnz           1b\n\t"
        "vmovdqa       %%ymm0, 0(%[buf])\n\t"
        "vmovdqa       %%ymm1, 32(%[buf])\n\t"
        "vmovdqa       %%ymm2, 64(%[buf])\n\t"
        : [p] "+&r"(p), [pairs] "+&r"(pairs)
        : [tgt] "r"(target), [one] "r"(one), [buf] "r"(buf)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5",
          "zmm6", "zmm7", "zmm8", "zmm9", "zmm10", "k1", "cc", "memory"
    );
    out[0] = buf[0]; out[1] = buf[1]; out[2] = buf[2]; out[3] = buf[3];
    out[4] = buf[4]; out[5] = buf[5]; out[6] = buf[6]; out[7] = buf[7];
    out[8] = buf[8]; out[9] = buf[9]; out[10] = buf[10]; out[11] = buf[11];
}

uECC_X64_TARGET_IFMA
uECC_INLINE x64_u64x8 x64_ifma8_madd52lo(x64_u64x8 acc, x64_u64x8 a, x64_u64x8 b) {
    __asm__ ("vpmadd52luq %[b], %[a], %[acc]"
             : [acc] "+v"(acc) : [a] "v"(a), [b] "v"(b));
    return acc;
}

uECC_X64_TARGET_IFMA
uECC_INLINE x64_u64x8 x64_ifma8_madd52hi(x64_u64x8 acc, x64_u64x8 a, x64_u64x8 b) {
    __asm__ ("vpmadd52huq %[b], %[a], %[acc]"
             : [acc] "+v"(acc) : [a] "v"(a), [b] "v"(b));
    return acc;
}

uECC_X64_TARGET_IFMA
uECC_INLINE x64_u64x8 x64_ifma8_mul19(x64_u64x8 x) {
    return (x << 4) + (x << 1) + x;
}

uECC_X64_TARGET_IFMA
uECC_INLINE x64_u64x8 x64_ifma8_blend(uint32_t kmask, x64_u64x8 a, x64_u64x8 b) {
    x64_u64x8 out;
    __asm__ ("kmovw %[m], %%k1\n\t"
             "vpblendmq %[vb], %[va], %[vo]%{%%k1%}"
             : [vo] "=v"(out) : [va] "v"(a), [vb] "v"(b), [m] "r"(kmask) : "k1");
    return out;
}

#define X64_IFMA8_PERM(imm_, src_, dst_) do { \
    x64_u64x8 _p8_in = (src_); \
    __asm__ ("vpermq $" #imm_ ", %[ps], %[pd]" : [pd] "=v"(dst_) : [ps] "v"(_p8_in)); \
} while (0)

#define X64_IFMA8_STEP5(FN) do { FN(0); FN(1); FN(2); FN(3); FN(4); } while (0)

uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ifma8_carry_par(x64_u64x8 h[5]) {
    const x64_u64x8 m51 = {
        X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51,
        X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51
    };
    x64_u64x8 c0 = h[0] >> 51;
    x64_u64x8 c1 = h[1] >> 51;
    x64_u64x8 c2 = h[2] >> 51;
    x64_u64x8 c3 = h[3] >> 51;
    x64_u64x8 c4 = h[4] >> 51;
    h[0] = (h[0] & m51) + x64_ifma8_mul19(c4);
    h[1] = (h[1] & m51) + c0;
    h[2] = (h[2] & m51) + c1;
    h[3] = (h[3] & m51) + c2;
    h[4] = (h[4] & m51) + c3;
}

/* 8-way parallel F_{2^255-19} multiplication in 512-bit zmm (zero spills in 32 zmm regs). */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ifma_mul8(x64_u64x8 out[5], const x64_u64x8 a[5], const x64_u64x8 b[5]) {
    const x64_u64x8 z = { 0, 0, 0, 0, 0, 0, 0, 0 };
    x64_u64x8 lo, hi, ulo, uhi, phi, puhi;

    lo  = x64_ifma8_madd52lo(z, a[0], b[0]); hi  = x64_ifma8_madd52hi(z, a[0], b[0]);
    ulo = x64_ifma8_madd52lo(z, a[1], b[4]); uhi = x64_ifma8_madd52hi(z, a[1], b[4]);
    ulo = x64_ifma8_madd52lo(ulo, a[2], b[3]); uhi = x64_ifma8_madd52hi(uhi, a[2], b[3]);
    ulo = x64_ifma8_madd52lo(ulo, a[3], b[2]); uhi = x64_ifma8_madd52hi(uhi, a[3], b[2]);
    ulo = x64_ifma8_madd52lo(ulo, a[4], b[1]); uhi = x64_ifma8_madd52hi(uhi, a[4], b[1]);
    out[0] = lo + x64_ifma8_mul19(ulo);
    phi = hi; puhi = uhi;

    lo  = x64_ifma8_madd52lo(z, a[0], b[1]); hi  = x64_ifma8_madd52hi(z, a[0], b[1]);
    lo  = x64_ifma8_madd52lo(lo, a[1], b[0]); hi = x64_ifma8_madd52hi(hi, a[1], b[0]);
    ulo = x64_ifma8_madd52lo(z, a[2], b[4]); uhi = x64_ifma8_madd52hi(z, a[2], b[4]);
    ulo = x64_ifma8_madd52lo(ulo, a[3], b[3]); uhi = x64_ifma8_madd52hi(uhi, a[3], b[3]);
    ulo = x64_ifma8_madd52lo(ulo, a[4], b[2]); uhi = x64_ifma8_madd52hi(uhi, a[4], b[2]);
    out[1] = lo + (phi << 1) + x64_ifma8_mul19(ulo + (puhi << 1));
    phi = hi; puhi = uhi;

    lo  = x64_ifma8_madd52lo(z, a[0], b[2]); hi  = x64_ifma8_madd52hi(z, a[0], b[2]);
    lo  = x64_ifma8_madd52lo(lo, a[1], b[1]); hi = x64_ifma8_madd52hi(hi, a[1], b[1]);
    lo  = x64_ifma8_madd52lo(lo, a[2], b[0]); hi = x64_ifma8_madd52hi(hi, a[2], b[0]);
    ulo = x64_ifma8_madd52lo(z, a[3], b[4]); uhi = x64_ifma8_madd52hi(z, a[3], b[4]);
    ulo = x64_ifma8_madd52lo(ulo, a[4], b[3]); uhi = x64_ifma8_madd52hi(uhi, a[4], b[3]);
    out[2] = lo + (phi << 1) + x64_ifma8_mul19(ulo + (puhi << 1));
    phi = hi; puhi = uhi;

    lo  = x64_ifma8_madd52lo(z, a[0], b[3]); hi  = x64_ifma8_madd52hi(z, a[0], b[3]);
    lo  = x64_ifma8_madd52lo(lo, a[1], b[2]); hi = x64_ifma8_madd52hi(hi, a[1], b[2]);
    lo  = x64_ifma8_madd52lo(lo, a[2], b[1]); hi = x64_ifma8_madd52hi(hi, a[2], b[1]);
    lo  = x64_ifma8_madd52lo(lo, a[3], b[0]); hi = x64_ifma8_madd52hi(hi, a[3], b[0]);
    ulo = x64_ifma8_madd52lo(z, a[4], b[4]); uhi = x64_ifma8_madd52hi(z, a[4], b[4]);
    out[3] = lo + (phi << 1) + x64_ifma8_mul19(ulo + (puhi << 1));
    phi = hi; puhi = uhi;

    lo  = x64_ifma8_madd52lo(z, a[0], b[4]); hi  = x64_ifma8_madd52hi(z, a[0], b[4]);
    lo  = x64_ifma8_madd52lo(lo, a[1], b[3]); hi = x64_ifma8_madd52hi(hi, a[1], b[3]);
    lo  = x64_ifma8_madd52lo(lo, a[2], b[2]); hi = x64_ifma8_madd52hi(hi, a[2], b[2]);
    lo  = x64_ifma8_madd52lo(lo, a[3], b[1]); hi = x64_ifma8_madd52hi(hi, a[3], b[1]);
    lo  = x64_ifma8_madd52lo(lo, a[4], b[0]); hi = x64_ifma8_madd52hi(hi, a[4], b[0]);
    out[4] = lo + (phi << 1) + x64_ifma8_mul19(puhi << 1);
    out[0] += x64_ifma8_mul19(hi << 1);

    x64_ifma8_carry_par(out);
    x64_ifma8_carry_par(out);
}

/* Simultaneous complete extended+Niels addition on TWO independent Ed25519 accumulators
   packed in 512-bit zmm (lanes 0..3 = P_A, lanes 4..7 = P_B): 2 mul8 total. */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ifma_ed_add8(x64_u64x8 P[5], const x64_u64x8 C[5]) {
    const x64_u64x8 p2_0 = {
        X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0,
        X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0
    };
    const x64_u64x8 p2_1 = {
        X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1,
        X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1
    };
    x64_u64x8 u[5], m1[5], op1[5], op2[5];

#define _A8_U(k_) do { \
        x64_u64x8 p2 = ((k_) == 0) ? p2_0 : p2_1; \
        x64_u64x8 psw, pb0, df0, sm, df; \
        X64_IFMA8_PERM(0xB1, P[k_], psw); \
        sm = P[k_] + psw; \
        df = psw + p2 - P[k_]; \
        X64_IFMA8_PERM(0xB0, P[k_], pb0); \
        X64_IFMA8_PERM(0x00, df, df0); \
        u[k_] = x64_ifma8_blend(0x22u, x64_ifma8_blend(0x11u, pb0, sm), df0); \
    } while (0)
    X64_IFMA8_STEP5(_A8_U);
#undef _A8_U
    x64_ifma8_carry_par(u);
    x64_ifma_mul8(m1, u, C);

#define _A8_OP(k_) do { \
        x64_u64x8 p2 = ((k_) == 0) ? p2_0 : p2_1; \
        x64_u64x8 sw, sm, df, d30, saa, s20, dff; \
        X64_IFMA8_PERM(0xB1, m1[k_], sw); \
        sm = m1[k_] + sw; \
        df = m1[k_] + p2 - sw; \
        X64_IFMA8_PERM(0x30, df, d30); \
        X64_IFMA8_PERM(0xAA, sm, saa); \
        X64_IFMA8_PERM(0x20, sm, s20); \
        X64_IFMA8_PERM(0xFF, df, dff); \
        op1[k_] = x64_ifma8_blend(0x22u, d30, saa); \
        op2[k_] = x64_ifma8_blend(0x11u, s20, dff); \
    } while (0)
    X64_IFMA8_STEP5(_A8_OP);
#undef _A8_OP
    x64_ifma8_carry_par(op1);
    x64_ifma8_carry_par(op2);
    x64_ifma_mul8(P, op1, op2);
}

#if !uECC_USE_X64_FRONTIER_OPT
/* Pack two 96-byte Niels points into 8-way zmm (lanes 0..3 = na, lanes 4..7 = nb) and
   apply independent constant-time negations neg_a / neg_b in zmm registers. */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ifma_load_niels8_cneg(x64_u64x8 C[5],
                                           const uint64_t na[12],
                                           uint32_t neg_a,
                                           const uint64_t nb[12],
                                           uint32_t neg_b) {
    const x64_u64x8 p2_0 = {
        X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0,
        X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0
    };
    const x64_u64x8 p2_1 = {
        X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1,
        X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1
    };
    uint64_t ypa[5], yma[5], d2a[5], ypb[5], ymb[5], d2b[5];
    uint32_t ba = neg_a, bb = neg_b, km;

    x64_ifma_fe_to_51(ypa, na);
    x64_ifma_fe_to_51(yma, na + 4);
    x64_ifma_fe_to_51(d2a, na + 8);
    x64_ifma_fe_to_51(ypb, nb);
    x64_ifma_fe_to_51(ymb, nb + 4);
    x64_ifma_fe_to_51(d2b, nb + 8);

    uECC_BARRIER_R(ba);
    uECC_BARRIER_R(bb);
    km = ((0u - ba) & 0x0Fu) | ((0u - bb) & 0xF0u);

#define _LN8(i_) do { \
        uint64_t two = ((i_) == 0) ? 2ull : 0ull; \
        x64_u64x8 v = { ypa[i_], yma[i_], d2a[i_], two, ypb[i_], ymb[i_], d2b[i_], two }; \
        x64_u64x8 sw, negv, cneg; \
        x64_u64x8 p2 = ((i_) == 0) ? p2_0 : p2_1; \
        X64_IFMA8_PERM(0xE1, v, sw); \
        negv = p2 - v; \
        cneg = x64_ifma8_blend(0x44u, sw, negv); \
        C[i_] = x64_ifma8_blend(km, v, cneg); \
    } while (0)
    X64_IFMA8_STEP5(_LN8);
#undef _LN8
}
#endif /* !uECC_USE_X64_FRONTIER_OPT */

#if uECC_USE_X64_FRONTIER_OPT
/* Zero-vextracti64x4 512-bit ZMM constant-time pair scanner for 96-byte Niels entries:
   3 aligned unconditional 64-byte loads + 1 vpcmpeqq per 2 entries; returns 3 YMM
   registers directly (zero stack bounce, 100% cache-safe). */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ed25519_sel_niels_zmm_vec(x64_u64x4 *yp_out,
                                               x64_u64x4 *ym_out,
                                               x64_u64x4 *d2_out,
                                               const uint64_t *tbl,
                                               uint32_t count,
                                               uint32_t abs_d) {
    static const uint64_t id_zmm[24] __attribute__((aligned(64))) = {
        1ull, 0ull, 0ull, 0ull,  1ull, 0ull, 0ull, 0ull, /* e_yp=1 | e_ym=1 */
        0ull, 0ull, 0ull, 0ull,  1ull, 0ull, 0ull, 0ull, /* e_d2=0 | o_yp=1 */
        1ull, 0ull, 0ull, 0ull,  0ull, 0ull, 0ull, 0ull  /* o_ym=1 | o_d2=0 */
    };
    uint64_t pair_tgt = (uint64_t)((uint32_t)(abs_d - 1u) >> 1);
    uint64_t one = 1ull;
    uint32_t nz = (abs_d | (0u - abs_d)) >> 31;
    uint32_t ev = (abs_d ^ 1u) & 1u;
    uint32_t is_o = nz & ev;
    uint32_t k_odd;
    const uint64_t *p = tbl;
    uint32_t pairs = count >> 1;
    x64_u64x4 oyp, oym, od2;

    uECC_BARRIER_R(is_o);
    k_odd = (0u - is_o) & 0x0Fu;

    __asm__ volatile (
        "vmovdqa64     0(%[id]), %%zmm0\n\t"
        "vmovdqa64     64(%[id]), %%zmm1\n\t"
        "vmovdqa64     128(%[id]), %%zmm2\n\t"
        "vpbroadcastq  %[tgt], %%zmm3\n\t"
        "vpxorq        %%zmm4, %%zmm4, %%zmm4\n\t"
        "vpbroadcastq  %[one], %%zmm5\n\t"
        ".p2align 4\n\t"
        "1:\n\t"
        "vmovdqa64     0(%[p]), %%zmm6\n\t"
        "vmovdqa64     64(%[p]), %%zmm7\n\t"
        "vmovdqa64     128(%[p]), %%zmm8\n\t"
        "vpcmpeqq      %%zmm3, %%zmm4, %%k1\n\t"
        "vpaddq        %%zmm5, %%zmm4, %%zmm4\n\t"
        "vmovdqa64     %%zmm6, %%zmm0%{%%k1%}\n\t"
        "vmovdqa64     %%zmm7, %%zmm1%{%%k1%}\n\t"
        "vmovdqa64     %%zmm8, %%zmm2%{%%k1%}\n\t"
        "addq          $192, %[p]\n\t"
        "decl          %[pairs]\n\t"
        "jnz           1b\n\t"
        "kmovw         %[kodd], %%k1\n\t"
        "vextracti64x4 $1, %%zmm0, %%ymm4\n\t"
        "vextracti64x4 $1, %%zmm1, %%ymm5\n\t"
        "vextracti64x4 $1, %%zmm2, %%ymm6\n\t"
        "vmovdqa64     %%ymm5, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64     %%ymm2, %%ymm4%{%%k1%}\n\t"
        "vmovdqa64     %%ymm6, %%ymm1%{%%k1%}\n\t"
        "vmovdqa64     %%ymm0, %[oyp]\n\t"
        "vmovdqa64     %%ymm4, %[oym]\n\t"
        "vmovdqa64     %%ymm1, %[od2]\n\t"
        : [p] "+&r"(p), [pairs] "+&r"(pairs),
          [oyp] "=v"(oyp), [oym] "=v"(oym), [od2] "=v"(od2)
        : [tgt] "r"(pair_tgt), [one] "r"(one), [kodd] "r"(k_odd), [id] "r"(id_zmm)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5", "zmm6", "zmm7", "zmm8",
          "k1", "cc", "memory"
    );
    *yp_out = oyp;
    *ym_out = oym;
    *d2_out = od2;
}

/* Vectorized 8-way ZMM 4x4 transpose + 4x64->5x51 conversion + independent CT negation
   directly from YMM Niels coordinates (eliminates 6 scalar fe_to_51 calls & GPR scatter). */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ifma_niels8_vec_cneg(x64_u64x8 C[5],
                                          x64_u64x4 ypa,
                                          x64_u64x4 yma,
                                          x64_u64x4 d2a,
                                          uint32_t neg_a,
                                          x64_u64x4 ypb,
                                          x64_u64x4 ymb,
                                          x64_u64x4 d2b,
                                          uint32_t neg_b) {
    static const uint64_t consts[48] __attribute__((aligned(64))) = {
        /* 0: z_two */
        2ull, 0ull, 0ull, 0ull, 2ull, 0ull, 0ull, 0ull,
        /* 64: idx_lo */
        0ull, 1ull, 8ull, 9ull, 4ull, 5ull, 12ull, 13ull,
        /* 128: idx_hi */
        2ull, 3ull, 10ull, 11ull, 6ull, 7ull, 14ull, 15ull,
        /* 192: m51 */
        X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51,
        X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51,
        /* 256: p2_0 */
        X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0,
        X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0, X64_IFMA8_2P0,
        /* 320: p2_1 */
        X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1,
        X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1, X64_IFMA8_2P1
    };
    uint32_t ba = neg_a, bb = neg_b, km, c44 = 0x44u;
    x64_u64x8 c0, c1, c2, c3, c4;

    uECC_BARRIER_R(ba);
    uECC_BARRIER_R(bb);
    km = ((0u - ba) & 0x0Fu) | ((0u - bb) & 0xF0u);

    __asm__ (
        "vmovdqa64     %[ypa], %%ymm0\n\t"
        "vinserti64x4  $1, %[ypb], %%zmm0, %%zmm0\n\t"
        "vmovdqa64     %[yma], %%ymm1\n\t"
        "vinserti64x4  $1, %[ymb], %%zmm1, %%zmm1\n\t"
        "vmovdqa64     %[d2a], %%ymm2\n\t"
        "vinserti64x4  $1, %[d2b], %%zmm2, %%zmm2\n\t"
        "vmovdqa64     0(%[k]), %%zmm3\n\t"
        "vpunpcklqdq   %%zmm1, %%zmm0, %%zmm4\n\t"
        "vpunpckhqdq   %%zmm1, %%zmm0, %%zmm5\n\t"
        "vpunpcklqdq   %%zmm3, %%zmm2, %%zmm6\n\t"
        "vpunpckhqdq   %%zmm3, %%zmm2, %%zmm7\n\t"
        "vmovdqa64     64(%[k]), %%zmm8\n\t"
        "vmovdqa64     128(%[k]), %%zmm9\n\t"
        "vmovdqa64     %%zmm4, %%zmm0\n\t"
        "vpermt2q      %%zmm6, %%zmm8, %%zmm0\n\t"
        "vmovdqa64     %%zmm5, %%zmm1\n\t"
        "vpermt2q      %%zmm7, %%zmm8, %%zmm1\n\t"
        "vmovdqa64     %%zmm4, %%zmm2\n\t"
        "vpermt2q      %%zmm6, %%zmm9, %%zmm2\n\t"
        "vmovdqa64     %%zmm5, %%zmm3\n\t"
        "vpermt2q      %%zmm7, %%zmm9, %%zmm3\n\t"
        /* 4x64 -> 5x51 in ZMM (all dtbl entries < 2^255 - 19, bit 63 == 0) */
        "vmovdqa64     192(%[k]), %%zmm10\n\t"
        "vpandq        %%zmm10, %%zmm0, %%zmm4\n\t"
        "vpsrlq        $51, %%zmm0, %%zmm5\n\t"
        "vpsllq        $13, %%zmm1, %%zmm11\n\t"
        "vpternlogq    $0xA8, %%zmm10, %%zmm11, %%zmm5\n\t"
        "vpsrlq        $38, %%zmm1, %%zmm6\n\t"
        "vpsllq        $26, %%zmm2, %%zmm11\n\t"
        "vpternlogq    $0xA8, %%zmm10, %%zmm11, %%zmm6\n\t"
        "vpsrlq        $25, %%zmm2, %%zmm7\n\t"
        "vpsllq        $39, %%zmm3, %%zmm11\n\t"
        "vpternlogq    $0xA8, %%zmm10, %%zmm11, %%zmm7\n\t"
        "vpsrlq        $12, %%zmm3, %%zmm8\n\t"
        "vpandq        %%zmm10, %%zmm8, %%zmm8\n\t"
        /* Independent CT negation via km (k1) and lane-2/6 blend mask 0x44 (k2) */
        "kmovw         %[km], %%k1\n\t"
        "kmovw         %[c44], %%k2\n\t"
        "vmovdqa64     256(%[k]), %%zmm9\n\t"
        "vmovdqa64     320(%[k]), %%zmm10\n\t"
        "vpermq        $0xE1, %%zmm4, %%zmm0\n\t"
        "vpsubq        %%zmm4, %%zmm9, %%zmm1\n\t"
        "vpblendmq     %%zmm1, %%zmm0, %%zmm0%{%%k2%}\n\t"
        "vpblendmq     %%zmm0, %%zmm4, %[c0]%{%%k1%}\n\t"
        "vpermq        $0xE1, %%zmm5, %%zmm0\n\t"
        "vpsubq        %%zmm5, %%zmm10, %%zmm1\n\t"
        "vpblendmq     %%zmm1, %%zmm0, %%zmm0%{%%k2%}\n\t"
        "vpblendmq     %%zmm0, %%zmm5, %[c1]%{%%k1%}\n\t"
        "vpermq        $0xE1, %%zmm6, %%zmm0\n\t"
        "vpsubq        %%zmm6, %%zmm10, %%zmm1\n\t"
        "vpblendmq     %%zmm1, %%zmm0, %%zmm0%{%%k2%}\n\t"
        "vpblendmq     %%zmm0, %%zmm6, %[c2]%{%%k1%}\n\t"
        "vpermq        $0xE1, %%zmm7, %%zmm0\n\t"
        "vpsubq        %%zmm7, %%zmm10, %%zmm1\n\t"
        "vpblendmq     %%zmm1, %%zmm0, %%zmm0%{%%k2%}\n\t"
        "vpblendmq     %%zmm0, %%zmm7, %[c3]%{%%k1%}\n\t"
        "vpermq        $0xE1, %%zmm8, %%zmm0\n\t"
        "vpsubq        %%zmm8, %%zmm10, %%zmm1\n\t"
        "vpblendmq     %%zmm1, %%zmm0, %%zmm0%{%%k2%}\n\t"
        "vpblendmq     %%zmm0, %%zmm8, %[c4]%{%%k1%}\n\t"
        : [c0] "=v"(c0), [c1] "=v"(c1), [c2] "=v"(c2), [c3] "=v"(c3), [c4] "=v"(c4)
        : [ypa] "v"(ypa), [yma] "v"(yma), [d2a] "v"(d2a),
          [ypb] "v"(ypb), [ymb] "v"(ymb), [d2b] "v"(d2b),
          [k] "r"(consts), [km] "r"(km), [c44] "r"(c44),
          "m"(*(const uint64_t (*)[48])consts)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5",
          "zmm6", "zmm7", "zmm8", "zmm9", "zmm10", "zmm11", "k1", "k2"
    );
    C[0] = c0; C[1] = c1; C[2] = c2; C[3] = c3; C[4] = c4;
}

/* Vectorized 4-way YMM 4x4 transpose + 4x64->5x51 conversion for window 42 (non-negative). */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ifma_niels4_vec(x64_u64x4 C[5],
                                     x64_u64x4 yp,
                                     x64_u64x4 ym,
                                     x64_u64x4 d2) {
    static const uint64_t consts4[8] __attribute__((aligned(32))) = {
        2ull, 0ull, 0ull, 0ull,
        X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51, X64_IFMA8_M51
    };
    x64_u64x4 c0, c1, c2, c3, c4;
    __asm__ (
        "vmovdqa64   0(%[k]), %%ymm3\n\t"
        "vpunpcklqdq %[ym], %[yp], %%ymm4\n\t"
        "vpunpckhqdq %[ym], %[yp], %%ymm5\n\t"
        "vpunpcklqdq %%ymm3, %[d2], %%ymm6\n\t"
        "vpunpckhqdq %%ymm3, %[d2], %%ymm7\n\t"
        "vperm2i128  $0x20, %%ymm6, %%ymm4, %%ymm0\n\t"
        "vperm2i128  $0x20, %%ymm7, %%ymm5, %%ymm1\n\t"
        "vperm2i128  $0x31, %%ymm6, %%ymm4, %%ymm2\n\t"
        "vperm2i128  $0x31, %%ymm7, %%ymm5, %%ymm3\n\t"
        "vmovdqa64   32(%[k]), %%ymm8\n\t"
        "vpandq      %%ymm8, %%ymm0, %[c0]\n\t"
        "vpsrlq      $51, %%ymm0, %%ymm4\n\t"
        "vpsllq      $13, %%ymm1, %%ymm5\n\t"
        "vpternlogq  $0xA8, %%ymm8, %%ymm5, %%ymm4\n\t"
        "vmovdqa64   %%ymm4, %[c1]\n\t"
        "vpsrlq      $38, %%ymm1, %%ymm4\n\t"
        "vpsllq      $26, %%ymm2, %%ymm5\n\t"
        "vpternlogq  $0xA8, %%ymm8, %%ymm5, %%ymm4\n\t"
        "vmovdqa64   %%ymm4, %[c2]\n\t"
        "vpsrlq      $25, %%ymm2, %%ymm4\n\t"
        "vpsllq      $39, %%ymm3, %%ymm5\n\t"
        "vpternlogq  $0xA8, %%ymm8, %%ymm5, %%ymm4\n\t"
        "vmovdqa64   %%ymm4, %[c3]\n\t"
        "vpsrlq      $12, %%ymm3, %%ymm4\n\t"
        "vpandq      %%ymm8, %%ymm4, %[c4]\n\t"
        : [c0] "=&v"(c0), [c1] "=&v"(c1), [c2] "=&v"(c2), [c3] "=&v"(c3), [c4] "=&v"(c4)
        : [yp] "v"(yp), [ym] "v"(ym), [d2] "v"(d2), [k] "r"(consts4),
          "m"(*(const uint64_t (*)[8])consts4)
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6", "ymm7", "ymm8"
    );
    C[0] = c0; C[1] = c1; C[2] = c2; C[3] = c3; C[4] = c4;
}

/* Wipe all ZMM0..31 registers + vzeroupper on secret exit paths (ZMM16..31 are NOT
   cleared by vzeroupper alone). */
uECC_X64_TARGET_IFMA
uECC_INLINE void x64_ed25519_wipe_zmm_and_vzeroupper(void) {
#if uECC_CONSTANT_TIME
    __asm__ volatile (
        "vpxorq %%zmm0,  %%zmm0,  %%zmm0\n\t" "vpxorq %%zmm1,  %%zmm1,  %%zmm1\n\t"
        "vpxorq %%zmm2,  %%zmm2,  %%zmm2\n\t" "vpxorq %%zmm3,  %%zmm3,  %%zmm3\n\t"
        "vpxorq %%zmm4,  %%zmm4,  %%zmm4\n\t" "vpxorq %%zmm5,  %%zmm5,  %%zmm5\n\t"
        "vpxorq %%zmm6,  %%zmm6,  %%zmm6\n\t" "vpxorq %%zmm7,  %%zmm7,  %%zmm7\n\t"
        "vpxorq %%zmm8,  %%zmm8,  %%zmm8\n\t" "vpxorq %%zmm9,  %%zmm9,  %%zmm9\n\t"
        "vpxorq %%zmm10, %%zmm10, %%zmm10\n\t" "vpxorq %%zmm11, %%zmm11, %%zmm11\n\t"
        "vpxorq %%zmm12, %%zmm12, %%zmm12\n\t" "vpxorq %%zmm13, %%zmm13, %%zmm13\n\t"
        "vpxorq %%zmm14, %%zmm14, %%zmm14\n\t" "vpxorq %%zmm15, %%zmm15, %%zmm15\n\t"
        "vpxorq %%zmm16, %%zmm16, %%zmm16\n\t" "vpxorq %%zmm17, %%zmm17, %%zmm17\n\t"
        "vpxorq %%zmm18, %%zmm18, %%zmm18\n\t" "vpxorq %%zmm19, %%zmm19, %%zmm19\n\t"
        "vpxorq %%zmm20, %%zmm20, %%zmm20\n\t" "vpxorq %%zmm21, %%zmm21, %%zmm21\n\t"
        "vpxorq %%zmm22, %%zmm22, %%zmm22\n\t" "vpxorq %%zmm23, %%zmm23, %%zmm23\n\t"
        "vpxorq %%zmm24, %%zmm24, %%zmm24\n\t" "vpxorq %%zmm25, %%zmm25, %%zmm25\n\t"
        "vpxorq %%zmm26, %%zmm26, %%zmm26\n\t" "vpxorq %%zmm27, %%zmm27, %%zmm27\n\t"
        "vpxorq %%zmm28, %%zmm28, %%zmm28\n\t" "vpxorq %%zmm29, %%zmm29, %%zmm29\n\t"
        "vpxorq %%zmm30, %%zmm30, %%zmm30\n\t" "vpxorq %%zmm31, %%zmm31, %%zmm31\n\t"
        "vzeroupper"
        : :
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5", "zmm6", "zmm7",
          "zmm8", "zmm9", "zmm10", "zmm11", "zmm12", "zmm13", "zmm14", "zmm15",
          "zmm16", "zmm17", "zmm18", "zmm19", "zmm20", "zmm21", "zmm22", "zmm23",
          "zmm24", "zmm25", "zmm26", "zmm27", "zmm28", "zmm29", "zmm30", "zmm31",
          "memory"
    );
#else
    __asm__ volatile (
        "vzeroupper"
        : :
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5", "zmm6", "zmm7",
          "zmm8", "zmm9", "zmm10", "zmm11", "zmm12", "zmm13", "zmm14", "zmm15",
          "memory"
    );
#endif
}
#endif /* uECC_USE_X64_FRONTIER_OPT */


uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void x64_ed25519_scalarmult_base_desktop_ifma(uint64_t X_out[4],
                                                     uint64_t Y_out[4],
                                                     uint64_t Z_out[4],
                                                     const uint64_t Z_init[4],
                                                     const uint8_t scalar[32]) {
    static const uint64_t d2_51[5] = {
        0x00069B9426B2F159ull, 0x00035050762ADD7Aull, 0x0003CF44C0038052ull,
        0x0006738CC7407977ull, 0x0002406D9DC56DFFull
    };
    int8_t d[43];
    uint64_t z_51[5];
#if !uECC_USE_X64_FRONTIER_OPT
    uint64_t na[12], nb[12];
#endif
    x64_u64x8 P8[5], C8[5];
    x64_u64x4 PA[5], PB[5], C4[5], d2_v[5];
    unsigned k;
    int i;

    x64_ed25519_recode_w6(d, scalar);
    x64_ifma_fe_to_51(z_51, Z_init);

    /* Initialize both independent accumulators to Z-blinded identity (0 : z : z : 0). */
    for (i = 0; i < 5; ++i) {
        x64_u64x8 v = { 0ull, z_51[i], z_51[i], 0ull, 0ull, z_51[i], z_51[i], 0ull };
        P8[i] = v;
    }

    /* 21 dual-accumulator steps covering windows 0..20 (Acc_A) and 21..41 (Acc_B). */
    for (k = 0u; k < 21u; ++k) {
        uint32_t neg_a = 0u, neg_b = 0u;
        uint32_t abs_a = x64_ed25519_digit_abs(d[k], &neg_a);
        uint32_t abs_b = x64_ed25519_digit_abs(d[k + 21u], &neg_b);
#if uECC_USE_X64_FRONTIER_OPT
        x64_u64x4 ypa, yma, d2a, ypb, ymb, d2b;
        x64_ed25519_sel_niels_zmm_vec(&ypa, &yma, &d2a,
                                      x64_ed25519_dtbl + (size_t)k * 32u * 12u, 32u, abs_a);
        x64_ed25519_sel_niels_zmm_vec(&ypb, &ymb, &d2b,
                                      x64_ed25519_dtbl + (size_t)(k + 21u) * 32u * 12u, 32u, abs_b);
        x64_ifma_niels8_vec_cneg(C8, ypa, yma, d2a, neg_a, ypb, ymb, d2b, neg_b);
#else
        x64_ed25519_sel_niels_zmm(na, x64_ed25519_dtbl + (size_t)k * 32u * 12u, 32u, abs_a);
        x64_ed25519_sel_niels_zmm(nb, x64_ed25519_dtbl + (size_t)(k + 21u) * 32u * 12u, 32u, abs_b);
        x64_ifma_load_niels8_cneg(C8, na, neg_a, nb, neg_b);
#endif
        x64_ifma_ed_add8(P8, C8);
    }

    /* Split 512-bit P8 into two 256-bit extended points PA and PB. */
    for (i = 0; i < 5; ++i) {
        x64_u64x4 lo, hi;
        __asm__ ("vextracti64x4 $0, %[s], %[d]" : [d] "=v"(lo) : [s] "v"(P8[i]));
        __asm__ ("vextracti64x4 $1, %[s], %[d]" : [d] "=v"(hi) : [s] "v"(P8[i]));
        PA[i] = lo;
        PB[i] = hi;
    }

    /* Add top window 42 (16 entries, d[42] in 0..16, always non-negative) to PA. */
#if uECC_USE_X64_FRONTIER_OPT
    {
        x64_u64x4 yp42, ym42, d242;
        x64_ed25519_sel_niels_zmm_vec(&yp42, &ym42, &d242,
                                      x64_ed25519_dtbl + (size_t)42u * 32u * 12u, 16u,
                                      (uint32_t)d[42]);
        x64_ifma_niels4_vec(C4, yp42, ym42, d242);
    }
#else
    x64_ed25519_sel_niels_zmm(na, x64_ed25519_dtbl + (size_t)42u * 32u * 12u, 16u, (uint32_t)d[42]);
    x64_ifma_load_niels(C4, na);
#endif
    x64_ifma_ed_add(PA, C4);

    /* Final merge PA += PB (convert PB to cached, then complete extended+cached add). */
    for (i = 0; i < 5; ++i) {
        x64_u64x4 dv = { 0ull, 0ull, 0ull, d2_51[i] };
        d2_v[i] = dv;
    }
    x64_ifma_to_cached(C4, PB, d2_v);
    x64_ifma_ed_add(PA, C4);

    /* Extract (X, Y, Z) to 4x64-bit limbs. */
    {
        uint64_t lx[5], ly[5], lz[5];
        for (i = 0; i < 5; ++i) {
            uint64_t lanes[4] __attribute__((aligned(32)));
            __asm__ ("vmovdqa64 %[s], 0(%[p])" : : [s] "v"(PA[i]), [p] "r"(lanes) : "memory");
            lx[i] = lanes[0];
            ly[i] = lanes[1];
            lz[i] = lanes[2];
        }
        x64_ifma_51_to_fe(X_out, lx);
        x64_ifma_51_to_fe(Y_out, ly);
        x64_ifma_51_to_fe(Z_out, lz);
#if uECC_USE_X64_FRONTIER_OPT
        X64_WIPE(lx); X64_WIPE(ly); X64_WIPE(lz);
#endif
    }
    X64_WIPE(d);
#if uECC_USE_X64_FRONTIER_OPT
    X64_WIPE(z_51);
    X64_WIPE(P8); X64_WIPE(C8); X64_WIPE(PA); X64_WIPE(PB); X64_WIPE(C4);
    x64_ed25519_wipe_zmm_and_vzeroupper();
#endif
}

#if uECC_SUPPORTS_ed25519 && uECC_ED25519_HALFSIZE_VERIFY
/* Variable-time 0-doubling 8-way ZMM [w]B addition into extended point (X, Y, Z, T):
   direct-indexed reads into x64_ed25519_dtbl (zero CT scans, 21 dual-acc ZMM steps). */
uECC_MAYBE_UNUSED uECC_NOINLINE uECC_X64_TARGET_IFMA
static void x64_ed25519_add_base_desktop_ifma_vt(uint64_t X[4],
                                                 uint64_t Y[4],
                                                 uint64_t Z[4],
                                                 const uint64_t T[4],
                                                 const uint8_t w[32]) {
    static const uint64_t d2_51[5] = {
        0x00069B9426B2F159ull, 0x00035050762ADD7Aull, 0x0003CF44C0038052ull,
        0x0006738CC7407977ull, 0x0002406D9DC56DFFull
    };
    static const uint64_t id_niels[12] = {
        1ull, 0ull, 0ull, 0ull,
        1ull, 0ull, 0ull, 0ull
        , 0ull, 0ull, 0ull, 0ull
    };
    int8_t d[43];
    x64_u64x8 P8[5], C8[5];
    x64_u64x4 PA[5], PB[5], Pin[5], C4[5], d2_v[5];
    uint64_t lx[5], ly[5], lz[5], lt[5];
    unsigned k;
    int i;

    x64_ed25519_recode_w6(d, w);

    {
        x64_u64x8 p0 = { 0ull, 1ull, 1ull, 0ull, 0ull, 1ull, 1ull, 0ull };
        x64_u64x8 pz = { 0ull, 0ull, 0ull, 0ull, 0ull, 0ull, 0ull, 0ull };
        P8[0] = p0;
        for (i = 1; i < 5; ++i) { P8[i] = pz; }
    }

    for (k = 0u; k < 21u; ++k) {
        int da = (int)d[k];
        int db = (int)d[k + 21u];
        const uint64_t *pa;
        const uint64_t *pb;
        uint32_t neg_a = 0u, neg_b = 0u;
        if (da == 0 && db == 0) {
            continue;
        }
        if (da == 0) {
            pa = id_niels;
        } else {
            if (da < 0) { neg_a = 1u; da = -da; }
            pa = x64_ed25519_dtbl + ((size_t)k * 32u + (size_t)(da - 1)) * (size_t)12;
        }
        if (db == 0) {
            pb = id_niels;
        } else {
            if (db < 0) { neg_b = 1u; db = -db; }
            pb = x64_ed25519_dtbl + ((size_t)(k + 21u) * 32u + (size_t)(db - 1)) * (size_t)12;
        }
#if uECC_USE_X64_FRONTIER_OPT
        {
            x64_u64x4 ypa, yma, d2a, ypb, ymb, d2b;
            __asm__ (
                "vmovdqu64 0(%[pa]),  %[ypa]\n\t"
                "vmovdqu64 32(%[pa]), %[yma]\n\t"
                "vmovdqu64 64(%[pa]), %[d2a]\n\t"
                "vmovdqu64 0(%[pb]),  %[ypb]\n\t"
                "vmovdqu64 32(%[pb]), %[ymb]\n\t"
                "vmovdqu64 64(%[pb]), %[d2b]\n\t"
                : [ypa] "=v"(ypa), [yma] "=v"(yma), [d2a] "=v"(d2a),
                  [ypb] "=v"(ypb), [ymb] "=v"(ymb), [d2b] "=v"(d2b)
                : [pa] "r"(pa), [pb] "r"(pb)
                : "memory"
            );
            x64_ifma_niels8_vec_cneg(C8, ypa, yma, d2a, neg_a, ypb, ymb, d2b, neg_b);
        }
#else
        x64_ifma_load_niels8_cneg(C8, pa, neg_a, pb, neg_b);
#endif
        x64_ifma_ed_add8(P8, C8);
    }

    for (i = 0; i < 5; ++i) {
        x64_u64x4 lo, hi;
        __asm__ ("vextracti64x4 $0, %[s], %[d]" : [d] "=v"(lo) : [s] "v"(P8[i]));
        __asm__ ("vextracti64x4 $1, %[s], %[d]" : [d] "=v"(hi) : [s] "v"(P8[i]));
        PA[i] = lo;
        PB[i] = hi;
    }

    if (d[42] != 0) {
        const uint64_t *p42 = x64_ed25519_dtbl +
            ((size_t)42u * 32u + (size_t)((int)d[42] - 1)) * (size_t)12;
#if uECC_USE_X64_FRONTIER_OPT
        {
            x64_u64x4 yp42, ym42, d242;
            __asm__ (
                "vmovdqu64 0(%[p]),  %[yp]\n\t"
                "vmovdqu64 32(%[p]), %[ym]\n\t"
                "vmovdqu64 64(%[p]), %[d2]\n\t"
                : [yp] "=v"(yp42), [ym] "=v"(ym42), [d2] "=v"(d242)
                : [p] "r"(p42)
                : "memory"
            );
            x64_ifma_niels4_vec(C4, yp42, ym42, d242);
        }
#else
        x64_ifma_load_niels(C4, p42);
#endif
        x64_ifma_ed_add(PA, C4);
    }

    for (i = 0; i < 5; ++i) {
        x64_u64x4 dv = { 0ull, 0ull, 0ull, d2_51[i] };
        d2_v[i] = dv;
    }
    x64_ifma_to_cached(C4, PB, d2_v);
    x64_ifma_ed_add(PA, C4);

    /* Merge Pin += PA where Pin is the input extended point (X, Y, Z, T). */
    x64_ifma_fe_to_51(lx, X);
    x64_ifma_fe_to_51(ly, Y);
    x64_ifma_fe_to_51(lz, Z);
    x64_ifma_fe_to_51(lt, T);
    for (i = 0; i < 5; ++i) {
        x64_u64x4 pv = { lx[i], ly[i], lz[i], lt[i] };
        Pin[i] = pv;
    }
    x64_ifma_to_cached(C4, PA, d2_v);
    x64_ifma_ed_add(Pin, C4);

    for (i = 0; i < 5; ++i) {
        uint64_t lanes[4] __attribute__((aligned(32)));
        __asm__ ("vmovdqa64 %[s], 0(%[p])" : : [s] "v"(Pin[i]), [p] "r"(lanes) : "memory");
        lx[i] = lanes[0];
        ly[i] = lanes[1];
        lz[i] = lanes[2];
    }
    x64_ifma_51_to_fe(X, lx);
    x64_ifma_51_to_fe(Y, ly);
    x64_ifma_51_to_fe(Z, lz);
#if uECC_USE_X64_FRONTIER_OPT
    __asm__ volatile (
        "vzeroupper"
        : :
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5", "zmm6", "zmm7",
          "zmm8", "zmm9", "zmm10", "zmm11", "zmm12", "zmm13", "zmm14", "zmm15",
          "memory"
    );
#endif
}
#endif /* uECC_SUPPORTS_ed25519 && uECC_ED25519_HALFSIZE_VERIFY */

#undef X64_IFMA8_PERM
#undef X64_IFMA8_STEP5
#undef X64_IFMA8_M51
#undef X64_IFMA8_2P0
#undef X64_IFMA8_2P1
#endif /* asm_x25519_x64_ifma */

/* ============================================================================
   Non-IFMA AVX2 / SSE2 + ADX/base 0-doubling w=6 fixed-base engine
   ============================================================================ */

#if !(asm_x25519_x64_ifma && uECC_X64_STATIC_IFMA)

#if uECC_X64_CAN_AVX2
uECC_MAYBE_UNUSED uECC_X64_TARGET_AVX2
static void x64_ed25519_sel_niels_avx2(uint64_t out[12],
                                       const uint64_t *tbl,
                                       uint32_t count,
                                       uint32_t abs_d) {
    uint64_t buf[12] __attribute__((aligned(32)));
    const uint64_t *p = tbl;
    uint32_t n = count;
    uint32_t one = 1u;
    buf[0] = 1ull; buf[1] = 0ull; buf[2] = 0ull; buf[3] = 0ull;
    buf[4] = 1ull; buf[5] = 0ull; buf[6] = 0ull; buf[7] = 0ull;
    buf[8] = 0ull; buf[9] = 0ull; buf[10] = 0ull; buf[11] = 0ull;

    __asm__ volatile (
        "vmovdqa      0(%[buf]), %%ymm0\n\t"
        "vmovdqa      32(%[buf]), %%ymm1\n\t"
        "vmovdqa      64(%[buf]), %%ymm2\n\t"
        "vmovd        %[tgt], %%xmm3\n\t"
        "vpbroadcastd %%xmm3, %%ymm3\n\t"
        "vmovd        %[one], %%xmm5\n\t"
        "vpbroadcastd %%xmm5, %%ymm5\n\t"
        "vmovdqa      %%ymm5, %%ymm4\n\t"   /* cur = 1 */
        "1:\n\t"
        "vmovdqa      0(%[p]), %%ymm7\n\t"
        "vmovdqa      32(%[p]), %%ymm8\n\t"
        "vmovdqa      64(%[p]), %%ymm9\n\t"
        "vpcmpeqd     %%ymm3, %%ymm4, %%ymm6\n\t"
        "vpaddd       %%ymm5, %%ymm4, %%ymm4\n\t"
        "vpxor        %%ymm0, %%ymm7, %%ymm7\n\t"
        "vpxor        %%ymm1, %%ymm8, %%ymm8\n\t"
        "vpxor        %%ymm2, %%ymm9, %%ymm9\n\t"
        "vpand        %%ymm6, %%ymm7, %%ymm7\n\t"
        "vpand        %%ymm6, %%ymm8, %%ymm8\n\t"
        "vpand        %%ymm6, %%ymm9, %%ymm9\n\t"
        "vpxor        %%ymm7, %%ymm0, %%ymm0\n\t"
        "vpxor        %%ymm8, %%ymm1, %%ymm1\n\t"
        "vpxor        %%ymm9, %%ymm2, %%ymm2\n\t"
        "addq         $96, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          1b\n\t"
        "vmovdqa      %%ymm0, 0(%[buf])\n\t"
        "vmovdqa      %%ymm1, 32(%[buf])\n\t"
        "vmovdqa      %%ymm2, 64(%[buf])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "r"(abs_d), [one] "r"(one), [buf] "r"(buf)
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6",
          "ymm7", "ymm8", "ymm9", "cc", "memory"
    );
    out[0] = buf[0]; out[1] = buf[1]; out[2] = buf[2]; out[3] = buf[3];
    out[4] = buf[4]; out[5] = buf[5]; out[6] = buf[6]; out[7] = buf[7];
    out[8] = buf[8]; out[9] = buf[9]; out[10] = buf[10]; out[11] = buf[11];
}
#endif /* uECC_X64_CAN_AVX2 */


#if !uECC_X64_STATIC_AVX2
uECC_MAYBE_UNUSED
static void x64_ed25519_sel_niels_sse2(uint64_t out[12],
                                       const uint64_t *tbl,
                                       uint32_t count,
                                       uint32_t abs_d) {
    uint64_t buf[12] __attribute__((aligned(16)));
    const uint64_t *p = tbl;
    uint32_t n = count;
    uint32_t one = 1u;
    buf[0] = 1ull; buf[1] = 0ull; buf[2] = 0ull; buf[3] = 0ull;
    buf[4] = 1ull; buf[5] = 0ull; buf[6] = 0ull; buf[7] = 0ull;
    buf[8] = 0ull; buf[9] = 0ull; buf[10] = 0ull; buf[11] = 0ull;

    __asm__ volatile (
        "movdqa  0(%[buf]), %%xmm0\n\t"
        "movdqa  16(%[buf]), %%xmm1\n\t"
        "movdqa  32(%[buf]), %%xmm2\n\t"
        "movdqa  48(%[buf]), %%xmm3\n\t"
        "movdqa  64(%[buf]), %%xmm4\n\t"
        "movdqa  80(%[buf]), %%xmm5\n\t"
        "movd    %[tgt], %%xmm6\n\t"
        "pshufd  $0x00, %%xmm6, %%xmm6\n\t"
        "movd    %[one], %%xmm8\n\t"
        "pshufd  $0x00, %%xmm8, %%xmm8\n\t"
        "movdqa  %%xmm8, %%xmm7\n\t"         /* cur = 1 */
        "1:\n\t"
        "movdqa  %%xmm7, %%xmm9\n\t"
        "pcmpeqd %%xmm6, %%xmm9\n\t"
        "paddd   %%xmm8, %%xmm7\n\t"
        "movdqa  0(%[p]), %%xmm10\n\t"
        "movdqa  16(%[p]), %%xmm11\n\t"
        "movdqa  32(%[p]), %%xmm12\n\t"
        "movdqa  48(%[p]), %%xmm13\n\t"
        "movdqa  64(%[p]), %%xmm14\n\t"
        "movdqa  80(%[p]), %%xmm15\n\t"
        "pxor    %%xmm0, %%xmm10\n\t"
        "pxor    %%xmm1, %%xmm11\n\t"
        "pxor    %%xmm2, %%xmm12\n\t"
        "pxor    %%xmm3, %%xmm13\n\t"
        "pxor    %%xmm4, %%xmm14\n\t"
        "pxor    %%xmm5, %%xmm15\n\t"
        "pand    %%xmm9, %%xmm10\n\t"
        "pand    %%xmm9, %%xmm11\n\t"
        "pand    %%xmm9, %%xmm12\n\t"
        "pand    %%xmm9, %%xmm13\n\t"
        "pand    %%xmm9, %%xmm14\n\t"
        "pand    %%xmm9, %%xmm15\n\t"
        "pxor    %%xmm10, %%xmm0\n\t"
        "pxor    %%xmm11, %%xmm1\n\t"
        "pxor    %%xmm12, %%xmm2\n\t"
        "pxor    %%xmm13, %%xmm3\n\t"
        "pxor    %%xmm14, %%xmm4\n\t"
        "pxor    %%xmm15, %%xmm5\n\t"
        "addq    $96, %[p]\n\t"
        "decl    %[n]\n\t"
        "jnz     1b\n\t"
        "movdqa  %%xmm0, 0(%[buf])\n\t"
        "movdqa  %%xmm1, 16(%[buf])\n\t"
        "movdqa  %%xmm2, 32(%[buf])\n\t"
        "movdqa  %%xmm3, 48(%[buf])\n\t"
        "movdqa  %%xmm4, 64(%[buf])\n\t"
        "movdqa  %%xmm5, 80(%[buf])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "r"(abs_d), [one] "r"(one), [buf] "r"(buf)
        : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
          "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14", "xmm15",
          "cc", "memory"
    );
    out[0] = buf[0]; out[1] = buf[1]; out[2] = buf[2]; out[3] = buf[3];
    out[4] = buf[4]; out[5] = buf[5]; out[6] = buf[6]; out[7] = buf[7];
    out[8] = buf[8]; out[9] = buf[9]; out[10] = buf[10]; out[11] = buf[11];
}
#endif /* !uECC_X64_STATIC_AVX2 */

uECC_MAYBE_UNUSED
static void x64_ed25519_scalarmult_base_desktop_base(uECC_word_t *X,
                                                     uECC_word_t *Y,
                                                     uECC_word_t *Z,
                                                     const uint8_t scalar[32],
                                                     int need_X) {
    int8_t d[43];
    uECC_word_t T[uECC_X25519_WORDS];
    uECC_word_t niels[3 * uECC_X25519_WORDS];
    uECC_word_t t0[uECC_X25519_WORDS], t1[uECC_X25519_WORDS], t2[uECC_X25519_WORDS];
    unsigned j;

    x64_ed25519_recode_w6(d, scalar);

    /* Z-blinded identity (0 : z : z : 0) */
    uECC_vli_clear(X, uECC_X25519_WORDS);
    (void)fe25519_random_z(Z);
    uECC_vli_set(Y, Z, uECC_X25519_WORDS);
    uECC_vli_clear(T, uECC_X25519_WORDS);

    for (j = 0u; j < 43u; ++j) {
        uint32_t neg = 0u;
        uint32_t abs_d = x64_ed25519_digit_abs(d[j], &neg);
        uint32_t cnt = (j == 42u) ? 16u : 32u;
        const uint64_t *win = x64_ed25519_dtbl + (size_t)j * 32u * (size_t)12;

#if uECC_X64_STATIC_AVX2
        x64_ed25519_sel_niels_avx2(niels, win, cnt, abs_d);
#elif uECC_X64_CAN_AVX2
        if (uECC_X64_HAS_AVX2()) {
            x64_ed25519_sel_niels_avx2(niels, win, cnt, abs_d);
        } else {
            x64_ed25519_sel_niels_sse2(niels, win, cnt, abs_d);
        }
#else
        x64_ed25519_sel_niels_sse2(niels, win, cnt, abs_d);
#endif
        /* Constant-time Niels negation when neg == 1: swap (yp, ym) and negate d2xy. */
        fe25519_cswap(niels, niels + uECC_X25519_WORDS, (uECC_word_t)neg);
        uECC_vli_clear(t1, uECC_X25519_WORDS);
        fe25519_sub(t0, t1, niels + 2u * uECC_X25519_WORDS);
        {
            uECC_word_t bn = (uECC_word_t)neg;
            uECC_word_t mask;
            unsigned w;
            uECC_BARRIER_R(bn);
            mask = (uECC_word_t)0 - bn;
            for (w = 0u; w < (unsigned)uECC_X25519_WORDS; ++w) {
                niels[2u * uECC_X25519_WORDS + w] ^=
                    (niels[2u * uECC_X25519_WORDS + w] ^ t0[w]) & mask;
            }
        }
        ed25519_ge_add_niels(X, Y, Z, T, niels, t0, t1, t2,
                             (j < 42u) ? 1 : 0, (j < 42u) ? 1 : need_X);
    }
    X64_WIPE(d);
}
#endif /* !(asm_x25519_x64_ifma && uECC_X64_STATIC_IFMA) */

uECC_MAYBE_UNUSED
static void x64_ed25519_scalarmult_base_desktop(uECC_word_t *X,
                                                uECC_word_t *Y,
                                                uECC_word_t *Z,
                                                const uint8_t scalar[32],
                                                int need_X) {
#if asm_x25519_x64_ifma
#if uECC_X64_STATIC_IFMA
    (void)need_X;
    (void)fe25519_random_z(Z);
    x64_ed25519_scalarmult_base_desktop_ifma(X, Y, Z, Z, scalar);
#else
    if (uECC_X64_HAS_IFMA()) {
        (void)fe25519_random_z(Z);
        x64_ed25519_scalarmult_base_desktop_ifma(X, Y, Z, Z, scalar);
        return;
    }
    x64_ed25519_scalarmult_base_desktop_base(X, Y, Z, scalar, need_X);
#endif
#else
    x64_ed25519_scalarmult_base_desktop_base(X, Y, Z, scalar, need_X);
#endif
}

#define asm_ed25519_scalarmult_base_desktop 1

#endif /* uECC_X64_DESKTOP_TABLES && uECC_X25519_COMB && x86-64 GNU asm */
#endif /* _UECC_ASM_X25519_X64_DESKTOP_H_ */
