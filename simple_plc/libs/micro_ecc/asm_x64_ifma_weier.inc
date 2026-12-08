/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* AVX-512 IFMA (vpmadd52luq / vpmadd52huq) parallel Montgomery Weierstrass
   engines for x86-64 (freestanding GNU vector extensions, zero <immintrin.h>,
   strict C99 & C++11 clean, runtime CPUID+XGETBV dispatch).

   Covers:
   - 8x52 limbs (R = 2^416, 32-bit headroom):
       * secp384r1: hybrid sparse CIOS (-p384^{-1} mod 2^52 = 2^32 + 1,
         limbs 3..6 collapsed to a single -m subtraction), a = -3.
       * brainpoolP384r1: general 8x52 CIOS (k52 = 0xea96cea9ec825),
         uses RFC 5639 a=-3 twisted Montgomery form.
   - 5x52 limbs (R = 2^260, 4-bit headroom):
       * secp256r1: non-negative hybrid sparse CIOS (-p256^{-1} mod 2^52 = 1,
         6 vpmadd52s per iteration, zero subtractions), a = -3.
       * brainpoolP256r1: general 5x52 CIOS (k52 = 0x75590cefd89b9),
         uses RFC 5639 a=-3 twisted Montgomery form.

   Invariants & Security Audit Properties:
   1. Strict < 2^52 limb normalization: carry propagation (iw_carry8 / iw_carry5)
      runs before EVERY vpmadd52luq/vpmadd52huq so limbs 0..NL-1 are strictly
      < 2^52. For 8x52 lazy ops, inputs are strictly < 64*p => CIOS output is
      strictly < 1.00001*p < 2*p; for 5x52, inputs are strictly < 4*p => CIOS
      output is strictly < 2*p.
   2. Single-copy inline CIOS per point op (dbln4, madd4, madd8, jac_add,
      precomp_coz) eliminates inter-call vzeroupper stalls while keeping code
      footprint compact and CIOS inner loops zero-spill.
   3. 8-way zmm fixed-base desktop accumulation (strided-8 window assignment,
      mathematically proven zero intra-lane collisions for all scalars across
      all 4 curves) followed by a 3-round binary-tree complete constant-time
      Jacobian merge handling P==O, Q==O, P==Q, and P==-Q.
   4. Exact 3-stage doubling (3*n muls with bidirectional delta = Z^2 handoff)
      and 4-stage mixed addition (when a=-3 and delta is valid) for ECDH (w=5
      with Co-Z batch precomp), L5 Comb, and ECDSA Verify.
   5. Secret hygiene: every secret-key entry point wipes all ymm/zmm vector
      registers, executes vzeroupper, and wipes all secret stack scratch.
   6. Uses only avx512f, avx512vl, avx512ifma, avx2 (no avx512dq required). */

#ifndef _UECC_ASM_X64_IFMA_WEIER_H_
#define _UECC_ASM_X64_IFMA_WEIER_H_

#if uECC_ACTIVE_X64_IFMA_WEIER

typedef uint64_t iw_u64x4 __attribute__((vector_size(32), aligned(32)));
typedef uint64_t iw_u64x8 __attribute__((vector_size(64), aligned(64)));

#if uECC_USE_MONT
    #define IW_CURVE_IS_MONT(curve) uECC_IS_MONT_CURVE(curve)
#else
    #define IW_CURVE_IS_MONT(curve) 0
#endif

#define IW_MASK52 0x000FFFFFFFFFFFFFull
#define IW_NOINLINE __attribute__((noinline))

#define IW_UNROLL_8(...) do { \
    { const int i = 0; __VA_ARGS__ } { const int i = 1; __VA_ARGS__ } \
    { const int i = 2; __VA_ARGS__ } { const int i = 3; __VA_ARGS__ } \
    { const int i = 4; __VA_ARGS__ } { const int i = 5; __VA_ARGS__ } \
    { const int i = 6; __VA_ARGS__ } { const int i = 7; __VA_ARGS__ } \
} while (0)

#define IW_UNROLL_5(...) do { \
    { const int i = 0; __VA_ARGS__ } { const int i = 1; __VA_ARGS__ } \
    { const int i = 2; __VA_ARGS__ } { const int i = 3; __VA_ARGS__ } \
    { const int i = 4; __VA_ARGS__ } \
} while (0)

#define IW_UNROLL_DISPATCH(NL, ...) IW_UNROLL_##NL(__VA_ARGS__)
#define IW_UNROLL(NL, ...) IW_UNROLL_DISPATCH(NL, __VA_ARGS__)

/* ============================================================================
   Freestanding AVX-512 IFMA / VL Primitives (C99 & C++11 clean, zero AVX512DQ)
   ============================================================================ */

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_set1_4(uint64_t v) {
    iw_u64x4 r = { v, v, v, v };
    return r;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_set1_8(uint64_t v) {
    iw_u64x8 r = { v, v, v, v, v, v, v, v };
    return r;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_madd52lo4(iw_u64x4 acc, iw_u64x4 a, iw_u64x4 b) {
    __asm__ ("vpmadd52luq %[b], %[a], %[acc]"
             : [acc] "+v"(acc) : [a] "v"(a), [b] "v"(b));
    return acc;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_madd52hi4(iw_u64x4 acc, iw_u64x4 a, iw_u64x4 b) {
    __asm__ ("vpmadd52huq %[b], %[a], %[acc]"
             : [acc] "+v"(acc) : [a] "v"(a), [b] "v"(b));
    return acc;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_madd52lo8(iw_u64x8 acc, iw_u64x8 a, iw_u64x8 b) {
    __asm__ ("vpmadd52luq %[b], %[a], %[acc]"
             : [acc] "+v"(acc) : [a] "v"(a), [b] "v"(b));
    return acc;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_madd52hi8(iw_u64x8 acc, iw_u64x8 a, iw_u64x8 b) {
    __asm__ ("vpmadd52huq %[b], %[a], %[acc]"
             : [acc] "+v"(acc) : [a] "v"(a), [b] "v"(b));
    return acc;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_sra52_4(iw_u64x4 x) {
    iw_u64x4 o;
    __asm__ ("vpsraq $52, %[x], %[o]" : [o] "=v"(o) : [x] "v"(x));
    return o;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_sra63_4(iw_u64x4 x) {
    iw_u64x4 o;
    __asm__ ("vpsraq $63, %[x], %[o]" : [o] "=v"(o) : [x] "v"(x));
    return o;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_sra52_8(iw_u64x8 x) {
    iw_u64x8 o;
    __asm__ ("vpsraq $52, %[x], %[o]" : [o] "=v"(o) : [x] "v"(x));
    return o;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_sra63_8(iw_u64x8 x) {
    iw_u64x8 o;
    __asm__ ("vpsraq $63, %[x], %[o]" : [o] "=v"(o) : [x] "v"(x));
    return o;
}

#define IW_PERM4(x_, imm_) __extension__ ({ \
    iw_u64x4 _in = (x_), _out; \
    __asm__ ("vpermq %[m], %[in], %[out]" \
             : [out] "=v"(_out) : [in] "v"(_in), [m] "i"(imm_)); \
    _out; \
})

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_blend4(uint32_t km, iw_u64x4 a, iw_u64x4 b) {
    iw_u64x4 out;
    __asm__ ("kmovw %[k], %%k1\n\t"
             "vpblendmq %[b], %[a], %[out]%{%%k1%}"
             : [out] "=v"(out) : [a] "v"(a), [b] "v"(b), [k] "r"(km) : "k1");
    return out;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_blend8(uint32_t km, iw_u64x8 a, iw_u64x8 b) {
    iw_u64x8 out;
    __asm__ ("kmovw %[k], %%k1\n\t"
             "vpblendmq %[b], %[a], %[out]%{%%k1%}"
             : [out] "=v"(out) : [a] "v"(a), [b] "v"(b), [k] "r"(km) : "k1");
    return out;
}

#define IW_BLEND4(km_, a_, b_) iw_blend4((km_), (a_), (b_))
#define IW_BLEND8(km_, a_, b_) iw_blend8((km_), (a_), (b_))

typedef union { iw_u64x4 v; uint64_t u[4]; } iw_v4_u;
typedef union { iw_u64x8 v; uint64_t u[8]; iw_u64x4 h[2]; } iw_v8_u;

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_extract_lo4(iw_u64x8 x) {
    iw_v8_u u; u.v = x; return u.h[0];
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_extract_hi4(iw_u64x8 x) {
    iw_v8_u u; u.v = x; return u.h[1];
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
uint64_t iw_lane0_4(iw_u64x4 x) {
    iw_v4_u u; u.v = x; return u.u[0];
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x4 iw_is_zero4(iw_u64x4 x) {
    iw_u64x4 zero = iw_set1_4(0ull);
    iw_u64x4 one = iw_set1_4(1ull);
    iw_u64x4 nz = x | (zero - x);
    return (nz >> 63) - one;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
iw_u64x8 iw_is_zero8(iw_u64x8 x) {
    iw_u64x8 zero = iw_set1_8(0ull);
    iw_u64x8 one = iw_set1_8(1ull);
    iw_u64x8 nz = x | (zero - x);
    return (nz >> 63) - one;
}

/* Wipe all YMM0..31 registers + vzeroupper (avoids 512-bit execution license). */
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_wipe_ymm(void) {
    __asm__ volatile (
        "vpxorq %%ymm0,  %%ymm0,  %%ymm0\n\t"
        "vpxorq %%ymm1,  %%ymm1,  %%ymm1\n\t"
        "vpxorq %%ymm2,  %%ymm2,  %%ymm2\n\t"
        "vpxorq %%ymm3,  %%ymm3,  %%ymm3\n\t"
        "vpxorq %%ymm4,  %%ymm4,  %%ymm4\n\t"
        "vpxorq %%ymm5,  %%ymm5,  %%ymm5\n\t"
        "vpxorq %%ymm6,  %%ymm6,  %%ymm6\n\t"
        "vpxorq %%ymm7,  %%ymm7,  %%ymm7\n\t"
        "vpxorq %%ymm8,  %%ymm8,  %%ymm8\n\t"
        "vpxorq %%ymm9,  %%ymm9,  %%ymm9\n\t"
        "vpxorq %%ymm10, %%ymm10, %%ymm10\n\t"
        "vpxorq %%ymm11, %%ymm11, %%ymm11\n\t"
        "vpxorq %%ymm12, %%ymm12, %%ymm12\n\t"
        "vpxorq %%ymm13, %%ymm13, %%ymm13\n\t"
        "vpxorq %%ymm14, %%ymm14, %%ymm14\n\t"
        "vpxorq %%ymm15, %%ymm15, %%ymm15\n\t"
        "vpxorq %%ymm16, %%ymm16, %%ymm16\n\t"
        "vpxorq %%ymm17, %%ymm17, %%ymm17\n\t"
        "vpxorq %%ymm18, %%ymm18, %%ymm18\n\t"
        "vpxorq %%ymm19, %%ymm19, %%ymm19\n\t"
        "vpxorq %%ymm20, %%ymm20, %%ymm20\n\t"
        "vpxorq %%ymm21, %%ymm21, %%ymm21\n\t"
        "vpxorq %%ymm22, %%ymm22, %%ymm22\n\t"
        "vpxorq %%ymm23, %%ymm23, %%ymm23\n\t"
        "vpxorq %%ymm24, %%ymm24, %%ymm24\n\t"
        "vpxorq %%ymm25, %%ymm25, %%ymm25\n\t"
        "vpxorq %%ymm26, %%ymm26, %%ymm26\n\t"
        "vpxorq %%ymm27, %%ymm27, %%ymm27\n\t"
        "vpxorq %%ymm28, %%ymm28, %%ymm28\n\t"
        "vpxorq %%ymm29, %%ymm29, %%ymm29\n\t"
        "vpxorq %%ymm30, %%ymm30, %%ymm30\n\t"
        "vpxorq %%ymm31, %%ymm31, %%ymm31\n\t"
        "vzeroupper\n\t"
        :
        :
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6", "ymm7",
          "ymm8", "ymm9", "ymm10", "ymm11", "ymm12", "ymm13", "ymm14", "ymm15",
          "ymm16", "ymm17", "ymm18", "ymm19", "ymm20", "ymm21", "ymm22", "ymm23",
          "ymm24", "ymm25", "ymm26", "ymm27", "ymm28", "ymm29", "ymm30", "ymm31",
          "memory"
    );
}

/* Wipe all ZMM0..31 registers + vzeroupper. */
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_wipe_zmm(void) {
    __asm__ volatile (
        "vpxorq %%zmm0,  %%zmm0,  %%zmm0\n\t"
        "vpxorq %%zmm1,  %%zmm1,  %%zmm1\n\t"
        "vpxorq %%zmm2,  %%zmm2,  %%zmm2\n\t"
        "vpxorq %%zmm3,  %%zmm3,  %%zmm3\n\t"
        "vpxorq %%zmm4,  %%zmm4,  %%zmm4\n\t"
        "vpxorq %%zmm5,  %%zmm5,  %%zmm5\n\t"
        "vpxorq %%zmm6,  %%zmm6,  %%zmm6\n\t"
        "vpxorq %%zmm7,  %%zmm7,  %%zmm7\n\t"
        "vpxorq %%zmm8,  %%zmm8,  %%zmm8\n\t"
        "vpxorq %%zmm9,  %%zmm9,  %%zmm9\n\t"
        "vpxorq %%zmm10, %%zmm10, %%zmm10\n\t"
        "vpxorq %%zmm11, %%zmm11, %%zmm11\n\t"
        "vpxorq %%zmm12, %%zmm12, %%zmm12\n\t"
        "vpxorq %%zmm13, %%zmm13, %%zmm13\n\t"
        "vpxorq %%zmm14, %%zmm14, %%zmm14\n\t"
        "vpxorq %%zmm15, %%zmm15, %%zmm15\n\t"
        "vpxorq %%zmm16, %%zmm16, %%zmm16\n\t"
        "vpxorq %%zmm17, %%zmm17, %%zmm17\n\t"
        "vpxorq %%zmm18, %%zmm18, %%zmm18\n\t"
        "vpxorq %%zmm19, %%zmm19, %%zmm19\n\t"
        "vpxorq %%zmm20, %%zmm20, %%zmm20\n\t"
        "vpxorq %%zmm21, %%zmm21, %%zmm21\n\t"
        "vpxorq %%zmm22, %%zmm22, %%zmm22\n\t"
        "vpxorq %%zmm23, %%zmm23, %%zmm23\n\t"
        "vpxorq %%zmm24, %%zmm24, %%zmm24\n\t"
        "vpxorq %%zmm25, %%zmm25, %%zmm25\n\t"
        "vpxorq %%zmm26, %%zmm26, %%zmm26\n\t"
        "vpxorq %%zmm27, %%zmm27, %%zmm27\n\t"
        "vpxorq %%zmm28, %%zmm28, %%zmm28\n\t"
        "vpxorq %%zmm29, %%zmm29, %%zmm29\n\t"
        "vpxorq %%zmm30, %%zmm30, %%zmm30\n\t"
        "vpxorq %%zmm31, %%zmm31, %%zmm31\n\t"
        "vzeroupper\n\t"
        :
        :
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5", "zmm6", "zmm7",
          "zmm8", "zmm9", "zmm10", "zmm11", "zmm12", "zmm13", "zmm14", "zmm15",
          "zmm16", "zmm17", "zmm18", "zmm19", "zmm20", "zmm21", "zmm22", "zmm23",
          "zmm24", "zmm25", "zmm26", "zmm27", "zmm28", "zmm29", "zmm30", "zmm31",
          "memory"
    );
}

/* ============================================================================
   64-bit <-> 52-bit Limb Packing / Unpacking
   ============================================================================ */

#if uECC_SUPPORTS_secp384r1 || uECC_SUPPORTS_brainpoolP384r1
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_u64_to_u52_8(uint64_t out[8], const uint64_t in[6]) {
    out[0] =  in[0] & IW_MASK52;
    out[1] = ((in[0] >> 52) | (in[1] << 12)) & IW_MASK52;
    out[2] = ((in[1] >> 40) | (in[2] << 24)) & IW_MASK52;
    out[3] = ((in[2] >> 28) | (in[3] << 36)) & IW_MASK52;
    out[4] = ((in[3] >> 16) | (in[4] << 48)) & IW_MASK52;
    out[5] =  (in[4] >> 4) & IW_MASK52;
    out[6] = ((in[4] >> 56) | (in[5] << 8)) & IW_MASK52;
    out[7] =   in[5] >> 44;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_u52_to_u64_8(uint64_t out[6], const uint64_t in[8]) {
    out[0] =  in[0]        | (in[1] << 52);
    out[1] = (in[1] >> 12) | (in[2] << 40);
    out[2] = (in[2] >> 24) | (in[3] << 28);
    out[3] = (in[3] >> 36) | (in[4] << 16);
    out[4] = (in[4] >> 48) | (in[5] << 4) | (in[6] << 56);
    out[5] = (in[6] >> 8)  | (in[7] << 44);
}
#endif

#if uECC_SUPPORTS_secp256r1 || uECC_SUPPORTS_brainpoolP256r1
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_u64_to_u52_5(uint64_t out[5], const uint64_t in[4]) {
    out[0] =  in[0] & IW_MASK52;
    out[1] = ((in[0] >> 52) | (in[1] << 12)) & IW_MASK52;
    out[2] = ((in[1] >> 40) | (in[2] << 24)) & IW_MASK52;
    out[3] = ((in[2] >> 28) | (in[3] << 36)) & IW_MASK52;
    out[4] =   in[3] >> 16;
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_u52_to_u64_5(uint64_t out[4], const uint64_t in[5]) {
    out[0] =  in[0]        | (in[1] << 52);
    out[1] = (in[1] >> 12) | (in[2] << 40);
    out[2] = (in[2] >> 24) | (in[3] << 28);
    out[3] = (in[3] >> 36) | (in[4] << 16);
}
#endif

/* ============================================================================
   Constant-Time Vector Table Scanners (unconditional linear scan, zero secret
   branches or addresses)
   ============================================================================ */

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_ct_sel_96b(uint64_t out[12], const uint64_t *tbl, uint32_t count, uint32_t idx) {
#if uECC_USE_X64_FRONTIER_OPT
    uint64_t pair_tgt = (uint64_t)(idx >> 1);
    uint64_t one = 1ull;
    uint32_t is_o = idx & 1u;
    uint32_t k_odd;
    uint64_t last_idx = (uint64_t)(count - 1u);
    uint64_t full_tgt = (uint64_t)idx;
    const uint64_t *p = tbl;
    uint32_t pairs = count >> 1;
    uECC_BARRIER_R(is_o);
    k_odd = (0u - is_o) & 0x0Fu;
    __asm__ volatile (
        "vpxorq        %%zmm0, %%zmm0, %%zmm0\n\t"
        "vpxorq        %%zmm1, %%zmm1, %%zmm1\n\t"
        "vpxorq        %%zmm2, %%zmm2, %%zmm2\n\t"
        "vpbroadcastq  %[ptgt], %%zmm3\n\t"
        "vpxorq        %%zmm4, %%zmm4, %%zmm4\n\t"
        "vpbroadcastq  %[one], %%zmm5\n\t"
        "testl         %[pairs], %[pairs]\n\t"
        "jz            2f\n\t"
        ".p2align 4\n\t"
        "1:\n\t"
        "vmovdqu64     0(%[p]), %%zmm6\n\t"
        "vmovdqu64     64(%[p]), %%zmm7\n\t"
        "vmovdqu64     128(%[p]), %%zmm8\n\t"
        "vpcmpeqq      %%zmm3, %%zmm4, %%k1\n\t"
        "vpaddq        %%zmm5, %%zmm4, %%zmm4\n\t"
        "vmovdqa64     %%zmm6, %%zmm0%{%%k1%}\n\t"
        "vmovdqa64     %%zmm7, %%zmm1%{%%k1%}\n\t"
        "vmovdqa64     %%zmm8, %%zmm2%{%%k1%}\n\t"
        "addq          $192, %[p]\n\t"
        "decl          %[pairs]\n\t"
        "jnz           1b\n\t"
        "2:\n\t"
        "kmovw         %[kodd], %%k1\n\t"
        "vextracti64x4 $1, %%zmm0, %%ymm4\n\t"
        "vextracti64x4 $1, %%zmm1, %%ymm5\n\t"
        "vextracti64x4 $1, %%zmm2, %%ymm6\n\t"
        "vmovdqa64     %%ymm5, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64     %%ymm2, %%ymm4%{%%k1%}\n\t"
        "vmovdqa64     %%ymm6, %%ymm1%{%%k1%}\n\t"
        "testl         $1, %[cnt]\n\t"
        "jz            3f\n\t"
        "vmovdqu64     0(%[p]), %%ymm6\n\t"
        "vmovdqu64     32(%[p]), %%ymm7\n\t"
        "vmovdqu64     64(%[p]), %%ymm8\n\t"
        "vpbroadcastq  %[ftgt], %%ymm3\n\t"
        "vpbroadcastq  %[lidx], %%ymm5\n\t"
        "vpcmpeqq      %%ymm3, %%ymm5, %%k1\n\t"
        "vmovdqa64     %%ymm6, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64     %%ymm7, %%ymm4%{%%k1%}\n\t"
        "vmovdqa64     %%ymm8, %%ymm1%{%%k1%}\n\t"
        "3:\n\t"
        "vmovdqu64     %%ymm0, 0(%[out])\n\t"
        "vmovdqu64     %%ymm4, 32(%[out])\n\t"
        "vmovdqu64     %%ymm1, 64(%[out])\n\t"
        : [p] "+&r"(p), [pairs] "+&r"(pairs)
        : [ptgt] "r"(pair_tgt), [one] "r"(one), [kodd] "r"(k_odd),
          [cnt] "r"(count), [ftgt] "m"(full_tgt), [lidx] "m"(last_idx), [out] "r"(out)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5",
          "zmm6", "zmm7", "zmm8", "k1", "cc", "memory"
    );
#else
    uint64_t target = (uint64_t)idx;
    uint64_t one = 1ull;
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "vpxorq       %%ymm0, %%ymm0, %%ymm0\n\t"
        "vpxorq       %%ymm1, %%ymm1, %%ymm1\n\t"
        "vpxorq       %%ymm2, %%ymm2, %%ymm2\n\t"
        "vpbroadcastq %[tgt], %%ymm3\n\t"
        "vpxorq       %%ymm4, %%ymm4, %%ymm4\n\t"
        "vpbroadcastq %[one], %%ymm5\n\t"
        "1:\n\t"
        "vmovdqu64    0(%[p]),  %%ymm6\n\t"
        "vmovdqu64    32(%[p]), %%ymm7\n\t"
        "vmovdqu64    64(%[p]), %%ymm8\n\t"
        "vpcmpeqq     %%ymm3, %%ymm4, %%k1\n\t"
        "vpaddq       %%ymm5, %%ymm4, %%ymm4\n\t"
        "vmovdqa64    %%ymm6, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64    %%ymm7, %%ymm1%{%%k1%}\n\t"
        "vmovdqa64    %%ymm8, %%ymm2%{%%k1%}\n\t"
        "addq         $96, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          1b\n\t"
        "vmovdqu64    %%ymm0, 0(%[out])\n\t"
        "vmovdqu64    %%ymm1, 32(%[out])\n\t"
        "vmovdqu64    %%ymm2, 64(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "m"(target), [one] "m"(one), [out] "r"(out)
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5",
          "ymm6", "ymm7", "ymm8", "k1", "cc", "memory"
    );
#endif
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_ct_sel_64b(uint64_t out[8], const uint64_t *tbl, uint32_t count, uint32_t idx) {
#if uECC_USE_X64_FRONTIER_OPT
    uint64_t target = (uint64_t)idx;
    uint64_t one = 1ull, two = 2ull;
    const uint64_t *p = tbl;
    uint32_t pairs = count >> 1;
    __asm__ volatile (
        "vpxorq       %%zmm0, %%zmm0, %%zmm0\n\t"
        "vpbroadcastq %[tgt], %%zmm1\n\t"
        "vpxorq       %%zmm2, %%zmm2, %%zmm2\n\t"
        "vpbroadcastq %[one], %%zmm3\n\t"
        "vpbroadcastq %[two], %%zmm4\n\t"
        "testl        %[pairs], %[pairs]\n\t"
        "jz           2f\n\t"
        ".p2align 4\n\t"
        "1:\n\t"
        "vmovdqu64    0(%[p]), %%zmm5\n\t"
        "vmovdqu64    64(%[p]), %%zmm6\n\t"
        "vpcmpeqq     %%zmm1, %%zmm2, %%k1\n\t"
        "vpaddq       %%zmm3, %%zmm2, %%zmm7\n\t"
        "vpcmpeqq     %%zmm1, %%zmm7, %%k2\n\t"
        "vpaddq       %%zmm4, %%zmm2, %%zmm2\n\t"
        "vmovdqa64    %%zmm5, %%zmm0%{%%k1%}\n\t"
        "vmovdqa64    %%zmm6, %%zmm0%{%%k2%}\n\t"
        "addq         $128, %[p]\n\t"
        "decl         %[pairs]\n\t"
        "jnz          1b\n\t"
        "2:\n\t"
        "testl        $1, %[cnt]\n\t"
        "jz           3f\n\t"
        "vmovdqu64    0(%[p]), %%zmm5\n\t"
        "vpcmpeqq     %%zmm1, %%zmm2, %%k1\n\t"
        "vmovdqa64    %%zmm5, %%zmm0%{%%k1%}\n\t"
        "3:\n\t"
        "vmovdqu64    %%zmm0, 0(%[out])\n\t"
        : [p] "+&r"(p), [pairs] "+&r"(pairs)
        : [tgt] "m"(target), [one] "m"(one), [two] "m"(two), [cnt] "r"(count), [out] "r"(out)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "zmm5", "zmm6", "zmm7",
          "k1", "k2", "cc", "memory"
    );
#else
    uint64_t target = (uint64_t)idx;
    uint64_t one = 1ull;
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "vpxorq       %%zmm0, %%zmm0, %%zmm0\n\t"
        "vpbroadcastq %[tgt], %%zmm1\n\t"
        "vpxorq       %%zmm2, %%zmm2, %%zmm2\n\t"
        "vpbroadcastq %[one], %%zmm3\n\t"
        "1:\n\t"
        "vmovdqu64    0(%[p]), %%zmm4\n\t"
        "vpcmpeqq     %%zmm1, %%zmm2, %%k1\n\t"
        "vpaddq       %%zmm3, %%zmm2, %%zmm2\n\t"
        "vmovdqa64    %%zmm4, %%zmm0%{%%k1%}\n\t"
        "addq         $64, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          1b\n\t"
        "vmovdqu64    %%zmm0, 0(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "m"(target), [one] "m"(one), [out] "r"(out)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "k1", "cc", "memory"
    );
#endif
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_ct_sel_128b_ymm(uint64_t out[16], const uint64_t *tbl, uint32_t count, uint32_t idx) {
    uint64_t target = (uint64_t)idx;
    uint64_t one = 1ull;
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "vpxorq       %%ymm0, %%ymm0, %%ymm0\n\t"
        "vpxorq       %%ymm1, %%ymm1, %%ymm1\n\t"
        "vpxorq       %%ymm2, %%ymm2, %%ymm2\n\t"
        "vpxorq       %%ymm3, %%ymm3, %%ymm3\n\t"
        "vpbroadcastq %[tgt], %%ymm4\n\t"
        "vpxorq       %%ymm5, %%ymm5, %%ymm5\n\t"
        "vpbroadcastq %[one], %%ymm6\n\t"
        "1:\n\t"
        "vmovdqu64    0(%[p]),  %%ymm7\n\t"
        "vmovdqu64    32(%[p]), %%ymm8\n\t"
        "vmovdqu64    64(%[p]), %%ymm9\n\t"
        "vmovdqu64    96(%[p]), %%ymm10\n\t"
        "vpcmpeqq     %%ymm4, %%ymm5, %%k1\n\t"
        "vpaddq       %%ymm6, %%ymm5, %%ymm5\n\t"
        "vmovdqa64    %%ymm7,  %%ymm0%{%%k1%}\n\t"
        "vmovdqa64    %%ymm8,  %%ymm1%{%%k1%}\n\t"
        "vmovdqa64    %%ymm9,  %%ymm2%{%%k1%}\n\t"
        "vmovdqa64    %%ymm10, %%ymm3%{%%k1%}\n\t"
        "addq         $128, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          1b\n\t"
        "vmovdqu64    %%ymm0, 0(%[out])\n\t"
        "vmovdqu64    %%ymm1, 32(%[out])\n\t"
        "vmovdqu64    %%ymm2, 64(%[out])\n\t"
        "vmovdqu64    %%ymm3, 96(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "m"(target), [one] "m"(one), [out] "r"(out)
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6",
          "ymm7", "ymm8", "ymm9", "ymm10", "k1", "cc", "memory"
    );
}

uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED
void iw_ct_sel_64b_ymm(uint64_t out[8], const uint64_t *tbl, uint32_t count, uint32_t idx) {
    uint64_t target = (uint64_t)idx;
    uint64_t one = 1ull;
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "vpxorq       %%ymm0, %%ymm0, %%ymm0\n\t"
        "vpxorq       %%ymm1, %%ymm1, %%ymm1\n\t"
        "vpbroadcastq %[tgt], %%ymm2\n\t"
        "vpxorq       %%ymm3, %%ymm3, %%ymm3\n\t"
        "vpbroadcastq %[one], %%ymm4\n\t"
        "1:\n\t"
        "vmovdqu64    0(%[p]),  %%ymm5\n\t"
        "vmovdqu64    32(%[p]), %%ymm6\n\t"
        "vpcmpeqq     %%ymm2, %%ymm3, %%k1\n\t"
        "vpaddq       %%ymm4, %%ymm3, %%ymm3\n\t"
        "vmovdqa64    %%ymm5, %%ymm0%{%%k1%}\n\t"
        "vmovdqa64    %%ymm6, %%ymm1%{%%k1%}\n\t"
        "addq         $64, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          1b\n\t"
        "vmovdqu64    %%ymm0, 0(%[out])\n\t"
        "vmovdqu64    %%ymm1, 32(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "m"(target), [one] "m"(one), [out] "r"(out)
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6",
          "k1", "cc", "memory"
    );
}

/* ============================================================================
   Unrolled Limb Carry & Modular Add / Sub / Dbl / Canon / Cneg / IsZero
   ============================================================================ */

#define IW_DEF_CARRY8(W, VTYPE, SET1, SRA52) \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_carry8_##W(VTYPE a[8]) { \
    const VTYPE m52 = SET1(IW_MASK52); \
    VTYPE t0 = a[0], t1 = a[1], t2 = a[2], t3 = a[3]; \
    VTYPE t4 = a[4], t5 = a[5], t6 = a[6], t7 = a[7]; \
    t1 += SRA52(t0); t0 &= m52; \
    t2 += SRA52(t1); t1 &= m52; \
    t3 += SRA52(t2); t2 &= m52; \
    t4 += SRA52(t3); t3 &= m52; \
    t5 += SRA52(t4); t4 &= m52; \
    t6 += SRA52(t5); t5 &= m52; \
    t7 += SRA52(t6); t6 &= m52; \
    a[0] = t0; a[1] = t1; a[2] = t2; a[3] = t3; \
    a[4] = t4; a[5] = t5; a[6] = t6; a[7] = t7; \
}

#define IW_DEF_CARRY5(W, VTYPE, SET1, SRA52) \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_carry5_##W(VTYPE a[5]) { \
    const VTYPE m52 = SET1(IW_MASK52); \
    VTYPE t0 = a[0], t1 = a[1], t2 = a[2], t3 = a[3], t4 = a[4]; \
    t1 += SRA52(t0); t0 &= m52; \
    t2 += SRA52(t1); t1 &= m52; \
    t3 += SRA52(t2); t2 &= m52; \
    t4 += SRA52(t3); t3 &= m52; \
    a[0] = t0; a[1] = t1; a[2] = t2; a[3] = t3; a[4] = t4; \
}

IW_DEF_CARRY8(4, iw_u64x4, iw_set1_4, iw_sra52_4)
IW_DEF_CARRY8(8, iw_u64x8, iw_set1_8, iw_sra52_8)
IW_DEF_CARRY5(4, iw_u64x4, iw_set1_4, iw_sra52_4)
IW_DEF_CARRY5(8, iw_u64x8, iw_set1_8, iw_sra52_8)
#undef IW_DEF_CARRY8
#undef IW_DEF_CARRY5

#define IW_DEF_FE_OPS(NL, W, VTYPE, SET1, SRA52, SRA63, ISZERO) \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_fe##NL##_add_##W(VTYPE out[NL], const VTYPE a[NL], const VTYPE b[NL], \
                         const uint64_t p2[NL]) { \
    VTYPE s[NL], d[NL], mask; \
    IW_UNROLL(NL, s[i] = a[i] + b[i];); \
    iw_carry##NL##_##W(s); \
    IW_UNROLL(NL, d[i] = s[i] - SET1(p2[i]);); \
    iw_carry##NL##_##W(d); \
    mask = SRA63(d[NL - 1]); \
    IW_UNROLL(NL, out[i] = (s[i] & mask) | (d[i] & ~mask);); \
} \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_fe##NL##_dbl_##W(VTYPE out[NL], const VTYPE a[NL], const uint64_t p2[NL]) { \
    VTYPE s[NL], d[NL], mask; \
    IW_UNROLL(NL, s[i] = a[i] + a[i];); \
    iw_carry##NL##_##W(s); \
    IW_UNROLL(NL, d[i] = s[i] - SET1(p2[i]);); \
    iw_carry##NL##_##W(d); \
    mask = SRA63(d[NL - 1]); \
    IW_UNROLL(NL, out[i] = (s[i] & mask) | (d[i] & ~mask);); \
} \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_fe##NL##_sub_##W(VTYPE out[NL], const VTYPE a[NL], const VTYPE b[NL], \
                         const uint64_t p2[NL]) { \
    VTYPE s[NL], d[NL], mask; \
    IW_UNROLL(NL, s[i] = a[i] + SET1(p2[i]) - b[i];); \
    iw_carry##NL##_##W(s); \
    IW_UNROLL(NL, d[i] = s[i] - SET1(p2[i]);); \
    iw_carry##NL##_##W(d); \
    mask = SRA63(d[NL - 1]); \
    IW_UNROLL(NL, out[i] = (s[i] & mask) | (d[i] & ~mask);); \
} \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_fe##NL##_canon_##W(VTYPE out[NL], const VTYPE a[NL], const uint64_t p[NL]) { \
    VTYPE d[NL], mask; \
    IW_UNROLL(NL, d[i] = a[i] - SET1(p[i]);); \
    iw_carry##NL##_##W(d); \
    mask = SRA63(d[NL - 1]); \
    IW_UNROLL(NL, out[i] = (a[i] & mask) | (d[i] & ~mask);); \
} \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
void iw_fe##NL##_cneg_##W(VTYPE out[NL], const VTYPE a[NL], VTYPE neg_mask, \
                          const uint64_t p[NL]) { \
    VTYPE c[NL], neg[NL], or_all = SET1(0ull), nz_mask, eff; \
    iw_fe##NL##_canon_##W(c, a, p); \
    IW_UNROLL(NL, or_all |= c[i];); \
    nz_mask = ~ISZERO(or_all); \
    eff = neg_mask & nz_mask; \
    IW_UNROLL(NL, neg[i] = SET1(p[i]) - c[i];); \
    iw_carry##NL##_##W(neg); \
    IW_UNROLL(NL, out[i] = (neg[i] & eff) | (c[i] & ~eff);); \
} \
uECC_X64_TARGET_IFMA uECC_INLINE uECC_MAYBE_UNUSED \
VTYPE iw_fe##NL##_is_zero_##W(const VTYPE a[NL], const uint64_t p[NL]) { \
    VTYPE or0 = SET1(0ull), orp = SET1(0ull); \
    IW_UNROLL(NL, or0 |= a[i]; orp |= (a[i] ^ SET1(p[i]));); \
    return ISZERO(or0) | ISZERO(orp); \
}

#if uECC_SUPPORTS_secp384r1 || uECC_SUPPORTS_brainpoolP384r1
IW_DEF_FE_OPS(8, 4, iw_u64x4, iw_set1_4, iw_sra52_4, iw_sra63_4, iw_is_zero4)
IW_DEF_FE_OPS(8, 8, iw_u64x8, iw_set1_8, iw_sra52_8, iw_sra63_8, iw_is_zero8)
#endif
#if uECC_SUPPORTS_secp256r1 || uECC_SUPPORTS_brainpoolP256r1
IW_DEF_FE_OPS(5, 4, iw_u64x4, iw_set1_4, iw_sra52_4, iw_sra63_4, iw_is_zero4)
IW_DEF_FE_OPS(5, 8, iw_u64x8, iw_set1_8, iw_sra52_8, iw_sra63_8, iw_is_zero8)
#endif
#undef IW_DEF_FE_OPS

/* Unrolled array-level helpers */
#define IW_LOAD_CONST4(dst_, arr_, NL_) \
    IW_UNROLL(NL_, (dst_)[i] = iw_set1_4((arr_)[i]);)

#define IW_LOAD_CONST8(dst_, arr_, NL_) \
    IW_UNROLL(NL_, (dst_)[i] = iw_set1_8((arr_)[i]);)

#define IW_PERM4_ARR(dst_, src_, imm_, NL_) \
    IW_UNROLL(NL_, (dst_)[i] = IW_PERM4((src_)[i], (imm_));)

#define IW_BLEND4_ARR(dst_, km_, a_, b_, NL_) \
    IW_UNROLL(NL_, (dst_)[i] = IW_BLEND4((km_), (a_)[i], (b_)[i]);)

#define IW_BLEND8_ARR(dst_, km_, a_, b_, NL_) \
    IW_UNROLL(NL_, (dst_)[i] = IW_BLEND8((km_), (a_)[i], (b_)[i]);)

#define IW_SEL_MASK4_ARR(dst_, mask_, a_, b_, NL_) do { \
    iw_u64x4 _sm = (mask_); \
    IW_UNROLL(NL_, (dst_)[i] = ((a_)[i] & _sm) | ((b_)[i] & ~_sm);); \
} while (0)

#define IW_PACK_L0_4(dst_, u52_, NL_) \
    IW_UNROLL(NL_, iw_u64x4 _v = { (u52_)[i], 0ull, 0ull, 0ull }; (dst_)[i] = _v;)

#define IW_PACK_4LANES(dst_, l0_, l1_, l2_, l3_, NL_) \
    IW_UNROLL(NL_, iw_u64x4 _v = { (l0_)[i], (l1_)[i], (l2_)[i], (l3_)[i] }; (dst_)[i] = _v;)

#define IW_UNPACK_LANE4(u52_, src_, lane_, NL_) \
    IW_UNROLL(NL_, iw_v4_u _u; _u.v = (src_)[i]; (u52_)[i] = _u.u[(lane_)];)


/* ============================================================================
   Per-Curve Constants & Single-Copy Inline CIOS Macros
   ============================================================================ */

#define IW_ONE_8 iw_one_8
#define IW_ONE_5 iw_one_5
#define IW_ONE_CONST(NL) IW_ONE_##NL
uECC_MAYBE_UNUSED static const uint64_t iw_one_8[8] = { 1ull, 0, 0, 0, 0, 0, 0, 0 };
uECC_MAYBE_UNUSED static const uint64_t iw_one_5[5] = { 1ull, 0, 0, 0, 0 };

/* -------- secp384r1 (8x52 hybrid sparse CIOS, -p384^-1 mod 2^52 = 2^32+1) --- */
#if uECC_SUPPORTS_secp384r1
static const uint64_t iw_p_secp384r1[8] = {
    0x00000ffffffffull, 0xff00000000000ull, 0xffffffeffffffull, 0xfffffffffffffull,
    0xfffffffffffffull, 0xfffffffffffffull, 0xfffffffffffffull, 0x00000000fffffull
};
static const uint64_t iw_p2_secp384r1[8] = {
    0x00001fffffffeull, 0xfe00000000000ull, 0xffffffdffffffull, 0xfffffffffffffull,
    0xfffffffffffffull, 0xfffffffffffffull, 0xfffffffffffffull, 0x00000001fffffull
};
static const uint64_t iw_p16_secp384r1[8] = {
    0x0000ffffffff0ull, 0xf000000000000ull, 0xfffffefffffffull, 0xfffffffffffffull,
    0xfffffffffffffull, 0xfffffffffffffull, 0xfffffffffffffull, 0x0000000ffffffull
};
static const uint64_t iw_p32_secp384r1[8] = {
    0x0001fffffffe0ull, 0xe000000000000ull, 0xfffffdfffffffull, 0xfffffffffffffull,
    0xfffffffffffffull, 0xfffffffffffffull, 0xfffffffffffffull, 0x0000001ffffffull
};
static const uint64_t iw_R_secp384r1[8] = {
    0x0000100000000ull, 0xffffffffff000ull, 0x0000000ffffffull, 0x0000000000010ull,
    0x0000000000000ull, 0x0000000000000ull, 0x0000000000000ull, 0x0000000000000ull
};
static const uint64_t iw_R2_secp384r1[8] = {
    0x0000000000000ull, 0xfe00000001000ull, 0x0000000ffffffull, 0x0000000000020ull,
    0x0fffffffe0000ull, 0x0000020000000ull, 0x0000000000100ull, 0x0000000000000ull
};
static const uint64_t iw_Ffrom_sm_secp384r1[8] = {
    0x0000000000000ull, 0xff00000001000ull, 0xfffffffffffffull, 0x000100000000full,
    0x0000000000000ull, 0x0000000000000ull, 0x0000000000000ull, 0x0000000000000ull
};
static const uint64_t iw_Fto_sm_secp384r1[8] = {
    0xfffff00000001ull, 0x00fffffffffffull, 0x0000001000000ull, 0x0000000000000ull,
    0x0000000000000ull, 0x0000000000000ull, 0x0000000000000ull, 0x0000000000000ull
};

/* Hybrid sparse 8x52 CIOS for secp384r1:
   p384 = p0 + p1*2^52 + p2*2^104 - 2^156 + 2^20*2^364
   => m*p384 uses 9 vpmadd52 + 1 sub (collapses limbs 3..6 = 0xFFFFFFFFFFFFF). */
#define IW_DO_MUL_secp384r1(OUT, L, R, VTYPE, SET1, LO, HI, SRA52) do { \
    const VTYPE _m52 = SET1(IW_MASK52); \
    const VTYPE _zero = SET1(0ull); \
    const VTYPE _k52 = SET1(0x0000100000001ull); \
    const VTYPE _p0 = SET1(0x00000ffffffffull); \
    const VTYPE _p1 = SET1(0xff00000000000ull); \
    const VTYPE _p2 = SET1(0xffffffeffffffull); \
    const VTYPE _c20 = SET1(0x0000000100000ull); \
    VTYPE _b0 = (R)[0], _b1 = (R)[1], _b2 = (R)[2], _b3 = (R)[3]; \
    VTYPE _b4 = (R)[4], _b5 = (R)[5], _b6 = (R)[6], _b7 = (R)[7]; \
    VTYPE _t0 = _zero, _t1 = _zero, _t2 = _zero, _t3 = _zero; \
    VTYPE _t4 = _zero, _t5 = _zero, _t6 = _zero, _t7 = _zero, _t8 = _zero; \
    int _i; \
    for (_i = 0; _i < 8; ++_i) { \
        VTYPE _ai = (L)[_i], _m; \
        _t0 = LO(_t0, _ai, _b0); _t1 = HI(_t1, _ai, _b0); \
        _t1 = LO(_t1, _ai, _b1); _t2 = HI(_t2, _ai, _b1); \
        _t2 = LO(_t2, _ai, _b2); _t3 = HI(_t3, _ai, _b2); \
        _t3 = LO(_t3, _ai, _b3); _t4 = HI(_t4, _ai, _b3); \
        _t4 = LO(_t4, _ai, _b4); _t5 = HI(_t5, _ai, _b4); \
        _t5 = LO(_t5, _ai, _b5); _t6 = HI(_t6, _ai, _b5); \
        _t6 = LO(_t6, _ai, _b6); _t7 = HI(_t7, _ai, _b6); \
        _t7 = LO(_t7, _ai, _b7); _t8 = HI(_t8, _ai, _b7); \
        _m = LO(_zero, _t0, _k52); \
        _t0 = LO(_t0, _m, _p0); _t1 = HI(_t1, _m, _p0); \
        _t1 = LO(_t1, _m, _p1); _t2 = HI(_t2, _m, _p1); \
        _t2 = LO(_t2, _m, _p2); _t3 = HI(_t3, _m, _p2); \
        _t3 -= _m; \
        _t7 = LO(_t7, _m, _c20); _t8 = HI(_t8, _m, _c20); \
        _t0 = _t1 + SRA52(_t0); \
        _t1 = _t2; _t2 = _t3; _t3 = _t4; _t4 = _t5; _t5 = _t6; _t6 = _t7; _t7 = _t8; _t8 = _zero; \
    } \
    _t1 += SRA52(_t0); _t0 &= _m52; \
    _t2 += SRA52(_t1); _t1 &= _m52; \
    _t3 += SRA52(_t2); _t2 &= _m52; \
    _t4 += SRA52(_t3); _t3 &= _m52; \
    _t5 += SRA52(_t4); _t4 &= _m52; \
    _t6 += SRA52(_t5); _t5 &= _m52; \
    _t7 += SRA52(_t6); _t6 &= _m52; \
    (OUT)[0] = _t0; (OUT)[1] = _t1; (OUT)[2] = _t2; (OUT)[3] = _t3; \
    (OUT)[4] = _t4; (OUT)[5] = _t5; (OUT)[6] = _t6; (OUT)[7] = _t7; \
} while (0)

IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_secp384r1_4(iw_u64x4 out[8], const iw_u64x4 a[8], const iw_u64x4 b[8]) {
    IW_DO_MUL_secp384r1(out, a, b, iw_u64x4, iw_set1_4, iw_madd52lo4, iw_madd52hi4, iw_sra52_4);
}
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_secp384r1_8(iw_u64x8 out[8], const iw_u64x8 a[8], const iw_u64x8 b[8]) {
    IW_DO_MUL_secp384r1(out, a, b, iw_u64x8, iw_set1_8, iw_madd52lo8, iw_madd52hi8, iw_sra52_8);
}
#endif /* uECC_SUPPORTS_secp384r1 */

/* -------- brainpoolP384r1 (8x52 general CIOS) ------------------------------- */
#if uECC_SUPPORTS_brainpoolP384r1
static const uint64_t iw_p_brainpoolP384r1[8] = {
    0x700133107ec53ull, 0x29901d1a71874ull, 0xfb71123acd3a7ull, 0x56b412b1da197ull,
    0xf152f7109ed54ull, 0x5d6f7e50e641dull, 0xe82a3386d280full, 0x000000008cb91ull
};
static const uint64_t iw_p2_brainpoolP384r1[8] = {
    0xe0026620fd8a6ull, 0x53203a34e30e8ull, 0xf6e224759a74eull, 0xad682563b432full,
    0xe2a5ee213daa8ull, 0xbadefca1cc83bull, 0xd054670da501eull, 0x0000000119723ull
};
static const uint64_t iw_p16_brainpoolP384r1[8] = {
    0x00133107ec530ull, 0x9901d1a718747ull, 0xb71123acd3a72ull, 0x6b412b1da197full,
    0x152f7109ed545ull, 0xd6f7e50e641dfull, 0x82a3386d280f5ull, 0x00000008cb91eull
};
static const uint64_t iw_p32_brainpoolP384r1[8] = {
    0x0026620fd8a60ull, 0x3203a34e30e8eull, 0x6e224759a74e5ull, 0xd682563b432ffull,
    0x2a5ee213daa8aull, 0xadefca1cc83beull, 0x054670da501ebull, 0x000000119723dull
};
static const uint64_t iw_R_brainpoolP384r1[8] = {
    0xf1e75a0d4ab9dull, 0xca25ce38581b3ull, 0xc723411171babull, 0x7c0c4557ba6f1ull,
    0x5b76e508cf9c9ull, 0x2fbe3e0c7c593ull, 0xde96adda3b367ull, 0x000000003c394ull
};
static const uint64_t iw_R2_brainpoolP384r1[8] = {
    0x304b5a1fde514ull, 0xcf4a221487a3eull, 0x808215bd4064eull, 0xf10d046166b82ull,
    0xbeb4107114d40ull, 0x330b827fed495ull, 0xeac2970be120dull, 0x0000000045350ull
};
static const uint64_t iw_Ffrom_sm_brainpoolP384r1[8] = {
    0x833e1347bf258ull, 0x9b024e09d1453ull, 0x1e5c6e6cef998ull, 0x0a084867ef1e0ull,
    0x120b401a7b1d2ull, 0x959a14f5397a6ull, 0xbc9d770ff441cull, 0x000000008c411ull
};
static const uint64_t iw_Fto_sm_brainpoolP384r1[8] = {
    0x8ffeccef813adull, 0xd66fe2e58e78bull, 0x048eedc532c58ull, 0xa94bed4e25e68ull,
    0x0ead08ef612abull, 0xa29081af19be2ull, 0x17d5cc792d7f0ull, 0x000000007346eull
};

#define IW_DO_MUL_brainpoolP384r1(OUT, L, R, VTYPE, SET1, LO, HI, SRA52) do { \
    const VTYPE _m52 = SET1(IW_MASK52); \
    const VTYPE _zero = SET1(0ull); \
    const VTYPE _k52 = SET1(0xea96cea9ec825ull); \
    const VTYPE _p0 = SET1(iw_p_brainpoolP384r1[0]), _p1 = SET1(iw_p_brainpoolP384r1[1]); \
    const VTYPE _p2 = SET1(iw_p_brainpoolP384r1[2]), _p3 = SET1(iw_p_brainpoolP384r1[3]); \
    const VTYPE _p4 = SET1(iw_p_brainpoolP384r1[4]), _p5 = SET1(iw_p_brainpoolP384r1[5]); \
    const VTYPE _p6 = SET1(iw_p_brainpoolP384r1[6]), _p7 = SET1(iw_p_brainpoolP384r1[7]); \
    VTYPE _b0 = (R)[0], _b1 = (R)[1], _b2 = (R)[2], _b3 = (R)[3]; \
    VTYPE _b4 = (R)[4], _b5 = (R)[5], _b6 = (R)[6], _b7 = (R)[7]; \
    VTYPE _t0 = _zero, _t1 = _zero, _t2 = _zero, _t3 = _zero; \
    VTYPE _t4 = _zero, _t5 = _zero, _t6 = _zero, _t7 = _zero, _t8 = _zero; \
    int _i; \
    for (_i = 0; _i < 8; ++_i) { \
        VTYPE _ai = (L)[_i], _m; \
        _t0 = LO(_t0, _ai, _b0); _t1 = HI(_t1, _ai, _b0); \
        _t1 = LO(_t1, _ai, _b1); _t2 = HI(_t2, _ai, _b1); \
        _t2 = LO(_t2, _ai, _b2); _t3 = HI(_t3, _ai, _b2); \
        _t3 = LO(_t3, _ai, _b3); _t4 = HI(_t4, _ai, _b3); \
        _t4 = LO(_t4, _ai, _b4); _t5 = HI(_t5, _ai, _b4); \
        _t5 = LO(_t5, _ai, _b5); _t6 = HI(_t6, _ai, _b5); \
        _t6 = LO(_t6, _ai, _b6); _t7 = HI(_t7, _ai, _b6); \
        _t7 = LO(_t7, _ai, _b7); _t8 = HI(_t8, _ai, _b7); \
        _m = LO(_zero, _t0, _k52); \
        _t0 = LO(_t0, _m, _p0); _t1 = HI(_t1, _m, _p0); \
        _t1 = LO(_t1, _m, _p1); _t2 = HI(_t2, _m, _p1); \
        _t2 = LO(_t2, _m, _p2); _t3 = HI(_t3, _m, _p2); \
        _t3 = LO(_t3, _m, _p3); _t4 = HI(_t4, _m, _p3); \
        _t4 = LO(_t4, _m, _p4); _t5 = HI(_t5, _m, _p4); \
        _t5 = LO(_t5, _m, _p5); _t6 = HI(_t6, _m, _p5); \
        _t6 = LO(_t6, _m, _p6); _t7 = HI(_t7, _m, _p6); \
        _t7 = LO(_t7, _m, _p7); _t8 = HI(_t8, _m, _p7); \
        _t0 = _t1 + (_t0 >> 52); \
        _t1 = _t2; _t2 = _t3; _t3 = _t4; _t4 = _t5; _t5 = _t6; _t6 = _t7; _t7 = _t8; _t8 = _zero; \
    } \
    _t1 += (_t0 >> 52); _t0 &= _m52; \
    _t2 += (_t1 >> 52); _t1 &= _m52; \
    _t3 += (_t2 >> 52); _t2 &= _m52; \
    _t4 += (_t3 >> 52); _t3 &= _m52; \
    _t5 += (_t4 >> 52); _t4 &= _m52; \
    _t6 += (_t5 >> 52); _t5 &= _m52; \
    _t7 += (_t6 >> 52); _t6 &= _m52; \
    (OUT)[0] = _t0; (OUT)[1] = _t1; (OUT)[2] = _t2; (OUT)[3] = _t3; \
    (OUT)[4] = _t4; (OUT)[5] = _t5; (OUT)[6] = _t6; (OUT)[7] = _t7; \
} while (0)

IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_brainpoolP384r1_4(iw_u64x4 out[8], const iw_u64x4 a[8], const iw_u64x4 b[8]) {
    IW_DO_MUL_brainpoolP384r1(out, a, b, iw_u64x4, iw_set1_4, iw_madd52lo4, iw_madd52hi4, iw_sra52_4);
}
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_brainpoolP384r1_8(iw_u64x8 out[8], const iw_u64x8 a[8], const iw_u64x8 b[8]) {
    IW_DO_MUL_brainpoolP384r1(out, a, b, iw_u64x8, iw_set1_8, iw_madd52lo8, iw_madd52hi8, iw_sra52_8);
}
#endif /* uECC_SUPPORTS_brainpoolP384r1 */

/* -------- secp256r1 (5x52 non-negative hybrid sparse CIOS, k52 = 1) --------- */
#if uECC_SUPPORTS_secp256r1 && uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE && uECC_USE_P256_MONT
static const uint64_t iw_p_secp256r1[5] = {
    0xfffffffffffffull, 0x00fffffffffffull, 0x0000000000000ull, 0x0001000000000ull,
    0x0ffffffff0000ull
};
static const uint64_t iw_p2_secp256r1[5] = {
    0xffffffffffffeull, 0x01fffffffffffull, 0x0000000000000ull, 0x0002000000000ull,
    0x1fffffffe0000ull
};
static const uint64_t iw_R_secp256r1[5] = {
    0x0000000000010ull, 0xf000000000000ull, 0xfffffffffffffull, 0xffeffffffffffull,
    0x00000000fffffull
};
static const uint64_t iw_R2_secp256r1[5] = {
    0x0000000000300ull, 0xffffffff00000ull, 0xffffefffffffbull, 0xfdfffffffffffull,
    0x0000004ffffffull
};
static const uint64_t iw_Ffrom_sm_secp256r1[5] = {
    0x0000000000100ull, 0x0000000000000ull, 0xfffffffffffffull, 0xfefffffffffffull,
    0x0000000ffffffull
};
static const uint64_t iw_Fto_sm_secp256r1[5] = {
    0x0000000000001ull, 0xff00000000000ull, 0xfffffffffffffull, 0xfffefffffffffull,
    0x000000000ffffull
};

/* Non-negative hybrid sparse 5x52 CIOS for secp256r1:
   p0 = 2^52 - 1 => m*p0 = m*2^52 - m, so (t0 + m*p0)/2^52 = (t0 >> 52) + m.
   p2 = 0 => only 6 vpmadd52s (p1, p3, p4), zero subtractions! */
#define IW_DO_MUL_secp256r1(OUT, L, R, VTYPE, SET1, LO, HI, SRA52) do { \
    const VTYPE _m52 = SET1(IW_MASK52); \
    const VTYPE _zero = SET1(0ull); \
    const VTYPE _p1 = SET1(0x00fffffffffffull); \
    const VTYPE _p3 = SET1(0x0001000000000ull); \
    const VTYPE _p4 = SET1(0x0ffffffff0000ull); \
    VTYPE _b0 = (R)[0], _b1 = (R)[1], _b2 = (R)[2], _b3 = (R)[3], _b4 = (R)[4]; \
    VTYPE _t0 = _zero, _t1 = _zero, _t2 = _zero, _t3 = _zero, _t4 = _zero, _t5 = _zero; \
    int _i; \
    for (_i = 0; _i < 5; ++_i) { \
        VTYPE _ai = (L)[_i], _m; \
        _t0 = LO(_t0, _ai, _b0); _t1 = HI(_t1, _ai, _b0); \
        _t1 = LO(_t1, _ai, _b1); _t2 = HI(_t2, _ai, _b1); \
        _t2 = LO(_t2, _ai, _b2); _t3 = HI(_t3, _ai, _b2); \
        _t3 = LO(_t3, _ai, _b3); _t4 = HI(_t4, _ai, _b3); \
        _t4 = LO(_t4, _ai, _b4); _t5 = HI(_t5, _ai, _b4); \
        _m = _t0 & _m52; \
        _t1 += _m + (_t0 >> 52); \
        _t1 = LO(_t1, _m, _p1); _t2 = HI(_t2, _m, _p1); \
        _t3 = LO(_t3, _m, _p3); _t4 = HI(_t4, _m, _p3); \
        _t4 = LO(_t4, _m, _p4); _t5 = HI(_t5, _m, _p4); \
        _t0 = _t1; _t1 = _t2; _t2 = _t3; _t3 = _t4; _t4 = _t5; _t5 = _zero; \
    } \
    _t1 += (_t0 >> 52); _t0 &= _m52; \
    _t2 += (_t1 >> 52); _t1 &= _m52; \
    _t3 += (_t2 >> 52); _t2 &= _m52; \
    _t4 += (_t3 >> 52); _t3 &= _m52; \
    (OUT)[0] = _t0; (OUT)[1] = _t1; (OUT)[2] = _t2; (OUT)[3] = _t3; (OUT)[4] = _t4; \
} while (0)

IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_secp256r1_4(iw_u64x4 out[5], const iw_u64x4 a[5], const iw_u64x4 b[5]) {
    IW_DO_MUL_secp256r1(out, a, b, iw_u64x4, iw_set1_4, iw_madd52lo4, iw_madd52hi4, iw_sra52_4);
}
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_secp256r1_8(iw_u64x8 out[5], const iw_u64x8 a[5], const iw_u64x8 b[5]) {
    IW_DO_MUL_secp256r1(out, a, b, iw_u64x8, iw_set1_8, iw_madd52lo8, iw_madd52hi8, iw_sra52_8);
}
#endif /* uECC_SUPPORTS_secp256r1 */

/* -------- brainpoolP256r1 (5x52 general CIOS) ------------------------------- */
#if uECC_SUPPORTS_brainpoolP256r1 && uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE
static const uint64_t iw_p_brainpoolP256r1[5] = {
    0x3481d1f6e5377ull, 0x23d5262028201ull, 0xd838d726e3bf6ull, 0xa9bc3e660a909ull,
    0x0a9fb57dba1eeull
};
static const uint64_t iw_p2_brainpoolP256r1[5] = {
    0x6903a3edca6eeull, 0x47aa4c4050402ull, 0xb071ae4dc77ecull, 0x53787ccc15213ull,
    0x153f6afb743ddull
};
static const uint64_t iw_R_brainpoolP256r1[5] = {
    0x13d450da82cd8ull, 0xa4046cfc3cfe3ull, 0xbaabd45aa60ecull, 0x165a266f02713ull,
    0x0106fc368d1a0ull
};
static const uint64_t iw_R2_brainpoolP256r1[5] = {
    0x0577a233e8943ull, 0x67365fdcc796dull, 0x4cbe888bb3c45ull, 0xb6f3d83462f94ull,
    0x00b9c6918e6beull
};
static const uint64_t iw_Ffrom_sm_brainpoolP256r1[5] = {
    0x08c33bb147a09ull, 0x1c71a9a3a7c30ull, 0xd2846e837d2d4ull, 0xbbe6288a1c831ull,
    0x05d00deb17812ull
};
static const uint64_t iw_Fto_sm_brainpoolP256r1[5] = {
    0xcb7e2e091ac89ull, 0xdc2ad9dfd7dfeull, 0x27c728d91c409ull, 0x5643c199f56f6ull,
    0x05604a8245e11ull
};

#define IW_DO_MUL_brainpoolP256r1(OUT, L, R, VTYPE, SET1, LO, HI, SRA52) do { \
    const VTYPE _m52 = SET1(IW_MASK52); \
    const VTYPE _zero = SET1(0ull); \
    const VTYPE _k52 = SET1(0x75590cefd89b9ull); \
    const VTYPE _p0 = SET1(iw_p_brainpoolP256r1[0]), _p1 = SET1(iw_p_brainpoolP256r1[1]); \
    const VTYPE _p2 = SET1(iw_p_brainpoolP256r1[2]), _p3 = SET1(iw_p_brainpoolP256r1[3]); \
    const VTYPE _p4 = SET1(iw_p_brainpoolP256r1[4]); \
    VTYPE _b0 = (R)[0], _b1 = (R)[1], _b2 = (R)[2], _b3 = (R)[3], _b4 = (R)[4]; \
    VTYPE _t0 = _zero, _t1 = _zero, _t2 = _zero, _t3 = _zero, _t4 = _zero, _t5 = _zero; \
    int _i; \
    for (_i = 0; _i < 5; ++_i) { \
        VTYPE _ai = (L)[_i], _m; \
        _t0 = LO(_t0, _ai, _b0); _t1 = HI(_t1, _ai, _b0); \
        _t1 = LO(_t1, _ai, _b1); _t2 = HI(_t2, _ai, _b1); \
        _t2 = LO(_t2, _ai, _b2); _t3 = HI(_t3, _ai, _b2); \
        _t3 = LO(_t3, _ai, _b3); _t4 = HI(_t4, _ai, _b3); \
        _t4 = LO(_t4, _ai, _b4); _t5 = HI(_t5, _ai, _b4); \
        _m = LO(_zero, _t0, _k52); \
        _t0 = LO(_t0, _m, _p0); _t1 = HI(_t1, _m, _p0); \
        _t1 = LO(_t1, _m, _p1); _t2 = HI(_t2, _m, _p1); \
        _t2 = LO(_t2, _m, _p2); _t3 = HI(_t3, _m, _p2); \
        _t3 = LO(_t3, _m, _p3); _t4 = HI(_t4, _m, _p3); \
        _t4 = LO(_t4, _m, _p4); _t5 = HI(_t5, _m, _p4); \
        _t0 = _t1 + (_t0 >> 52); \
        _t1 = _t2; _t2 = _t3; _t3 = _t4; _t4 = _t5; _t5 = _zero; \
    } \
    _t1 += (_t0 >> 52); _t0 &= _m52; \
    _t2 += (_t1 >> 52); _t1 &= _m52; \
    _t3 += (_t2 >> 52); _t2 &= _m52; \
    _t4 += (_t3 >> 52); _t3 &= _m52; \
    (OUT)[0] = _t0; (OUT)[1] = _t1; (OUT)[2] = _t2; (OUT)[3] = _t3; (OUT)[4] = _t4; \
} while (0)

IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_brainpoolP256r1_4(iw_u64x4 out[5], const iw_u64x4 a[5], const iw_u64x4 b[5]) {
    IW_DO_MUL_brainpoolP256r1(out, a, b, iw_u64x4, iw_set1_4, iw_madd52lo4, iw_madd52hi4, iw_sra52_4);
}
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void iw_mul_brainpoolP256r1_8(iw_u64x8 out[5], const iw_u64x8 a[5], const iw_u64x8 b[5]) {
    IW_DO_MUL_brainpoolP256r1(out, a, b, iw_u64x8, iw_set1_8, iw_madd52lo8, iw_madd52hi8, iw_sra52_8);
}
#endif /* uECC_SUPPORTS_brainpoolP256r1 */

#define IW_MUL4_INL(C, OUT, L, R) \
    IW_DO_MUL_##C(OUT, L, R, iw_u64x4, iw_set1_4, iw_madd52lo4, iw_madd52hi4, iw_sra52_4)
#define IW_MUL8_INL(C, OUT, L, R) \
    IW_DO_MUL_##C(OUT, L, R, iw_u64x8, iw_set1_8, iw_madd52lo8, iw_madd52hi8, iw_sra52_8)


/* ============================================================================
   Single-Copy-CIOS Point Arithmetic Kernels (Zero Inter-Call vzeroupper)
   ============================================================================ */

/* -------- 8x52 a = -3 Doubling (exact 3*count muls when have_delta=1) ------- */
#define IW_DEF_DBL_A3_8(C) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_dbln4(iw_u64x4 S[8], int count, int have_delta) { \
    iw_u64x4 lhs[8], rhs[8], res[8], A[8], Zn[8], Dn[8], T8[8]; \
    int st = have_delta ? 1 : 0; \
    int rem = count; \
    for (;;) { \
        if (st == 0) { \
            IW_UNROLL_8( \
                iw_u64x4 z = IW_PERM4(S[i], 0xAA); \
                lhs[i] = z; rhs[i] = z; \
            ); \
            st = 10; \
        } else if (st == 1 || st == 10) { \
            if (st == 10) { IW_BLEND4_ARR(S, 0x8u, S, res, 8); } \
            /* Stage 1: [Y*Y, (2*Y)*Z, (X-D)*(X+D), Y*Y] */ \
            IW_UNROLL_8( \
                iw_u64x4 x = IW_PERM4(S[i], 0x00); \
                iw_u64x4 y = IW_PERM4(S[i], 0x55); \
                iw_u64x4 z = IW_PERM4(S[i], 0xAA); \
                iw_u64x4 d = IW_PERM4(S[i], 0xFF); \
                iw_u64x4 xm = x + iw_set1_4(iw_p2_##C[i]) - d; \
                iw_u64x4 xp = x + d; \
                lhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, y, y << 1), xm); \
                rhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, y, z), xp); \
            ); \
            iw_carry8_4(lhs); iw_carry8_4(rhs); \
            st = 2; \
        } else if (st == 2) { \
            /* res = [gamma, Z', alpha0]; Stage 2: [X*gamma, gamma^2, A^2, Z'^2] */ \
            IW_UNROLL_8( \
                iw_u64x4 a0 = IW_PERM4(res[i], 0xAA); \
                A[i] = a0 + (a0 << 1); \
                Zn[i] = IW_PERM4(res[i], 0x55); \
            ); \
            iw_carry8_4(A); \
            IW_UNROLL_8( \
                iw_u64x4 x = IW_PERM4(S[i], 0x00); \
                iw_u64x4 g = IW_PERM4(res[i], 0x00); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, x, g), A[i]), Zn[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, g, A[i]), Zn[i]); \
            ); \
            st = 3; \
        } else { \
            /* res = [beta, gamma2, alpha2, delta']; Stage 3: [A*d, X'*R_ifma] */ \
            iw_u64x4 xn[8], dd[8]; \
            IW_UNROLL_8( \
                iw_u64x4 b = IW_PERM4(res[i], 0x00); \
                iw_u64x4 g2 = IW_PERM4(res[i], 0x55); \
                iw_u64x4 a2 = IW_PERM4(res[i], 0xAA); \
                Dn[i] = IW_PERM4(res[i], 0xFF); \
                T8[i] = g2 << 3; \
                xn[i] = a2 + iw_set1_4(iw_p16_##C[i]) - (b << 3); \
                dd[i] = (b << 2) + iw_set1_4(iw_p32_##C[i]) - xn[i]; \
            ); \
            iw_carry8_4(xn); iw_carry8_4(dd); \
            IW_UNROLL_8( \
                lhs[i] = IW_BLEND4(0x2u, A[i], xn[i]); \
                rhs[i] = IW_BLEND4(0x2u, dd[i], iw_set1_4(iw_R_##C[i])); \
            ); \
            st = 4; \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
        if (st == 4) { \
            IW_UNROLL_8( \
                iw_u64x4 yn = IW_PERM4(res[i], 0x00) + iw_set1_4(iw_p16_##C[i]) - T8[i]; \
                iw_u64x4 xn = IW_PERM4(res[i], 0x55); \
                S[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, xn, yn), Zn[i]), Dn[i]); \
            ); \
            iw_carry8_4(S); \
            if (--rem == 0) { break; } \
            st = 1; \
        } \
    } \
} \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_dbl_par4(iw_u64x4 X3[8], iw_u64x4 Y3[8], iw_u64x4 Z3[8], \
                              const iw_u64x4 X1[8], const iw_u64x4 Y1[8], const iw_u64x4 Z1[8]) { \
    iw_u64x4 lhs[8], rhs[8], res[8], delta[8], gamma[8], beta[8], alpha[8], g2[8]; \
    int st; \
    for (st = 0; st < 8; ++st) { \
        switch (st) { \
            case 0: IW_UNROLL_8(lhs[i] = Z1[i]; rhs[i] = Z1[i];); break; \
            case 1: IW_UNROLL_8(delta[i] = res[i]; lhs[i] = Y1[i]; rhs[i] = Y1[i];); break; \
            case 2: IW_UNROLL_8(gamma[i] = res[i]; lhs[i] = X1[i]; rhs[i] = res[i];); break; \
            case 3: \
                IW_UNROLL_8( \
                    beta[i] = res[i]; \
                    lhs[i] = X1[i] + iw_set1_4(iw_p2_##C[i]) - delta[i]; \
                    rhs[i] = X1[i] + delta[i]; \
                ); \
                iw_carry8_4(lhs); iw_carry8_4(rhs); break; \
            case 4: \
                IW_UNROLL_8(alpha[i] = res[i] + (res[i] << 1);); \
                iw_carry8_4(alpha); \
                IW_UNROLL_8(lhs[i] = alpha[i]; rhs[i] = alpha[i];); break; \
            case 5: \
                IW_UNROLL_8( \
                    X3[i] = res[i] + iw_set1_4(iw_p16_##C[i]) - (beta[i] << 3); \
                    lhs[i] = gamma[i]; rhs[i] = gamma[i]; \
                ); \
                iw_carry8_4(X3); break; \
            case 6: \
                IW_UNROLL_8( \
                    g2[i] = res[i]; \
                    lhs[i] = alpha[i]; \
                    rhs[i] = (beta[i] << 2) + iw_set1_4(iw_p32_##C[i]) - X3[i]; \
                ); \
                iw_carry8_4(rhs); break; \
            default: \
                IW_UNROLL_8( \
                    Y3[i] = res[i] + iw_set1_4(iw_p16_##C[i]) - (g2[i] << 3); \
                    lhs[i] = Y1[i] << 1; rhs[i] = Z1[i]; \
                ); \
                iw_carry8_4(Y3); iw_carry8_4(lhs); break; \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
    } \
    IW_UNROLL_8(Z3[i] = res[i];); \
}

/* -------- 5x52 a = -3 Doubling (exact 3*count muls when have_delta=1) ------- */
#define IW_DEF_DBL_A3_5(C) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_dbln4(iw_u64x4 S[5], int count, int have_delta) { \
    iw_u64x4 lhs[5], rhs[5], res[5], A[5], Xn[5], Zn[5], Dn[5], T8[5]; \
    int st = have_delta ? 1 : 0; \
    int rem = count; \
    for (;;) { \
        if (st == 0) { \
            IW_UNROLL_5(iw_u64x4 z = IW_PERM4(S[i], 0xAA); lhs[i] = z; rhs[i] = z;); \
            st = 10; \
        } else if (st == 1 || st == 10) { \
            if (st == 10) { IW_BLEND4_ARR(S, 0x8u, S, res, 5); } \
            /* Stage 1: [Y*Y, (2*Y)*Z, (X-D)*(X+D)] (all < 4*p!) */ \
            IW_UNROLL_5( \
                iw_u64x4 x = IW_PERM4(S[i], 0x00); \
                iw_u64x4 y = IW_PERM4(S[i], 0x55); \
                iw_u64x4 z = IW_PERM4(S[i], 0xAA); \
                iw_u64x4 d = IW_PERM4(S[i], 0xFF); \
                iw_u64x4 xm = x + iw_set1_4(iw_p2_##C[i]) - d; \
                iw_u64x4 xp = x + d; \
                lhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, y, y << 1), xm); \
                rhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, y, z), xp); \
            ); \
            iw_carry5_4(lhs); iw_carry5_4(rhs); \
            st = 2; \
        } else if (st == 2) { \
            iw_u64x4 a0[5], a2t[5]; \
            IW_PERM4_ARR(a0, res, 0xAA, 5); \
            IW_PERM4_ARR(Zn, res, 0x55, 5); \
            iw_fe5_dbl_4(a2t, a0, iw_p2_##C); \
            iw_fe5_add_4(A, a0, a2t, iw_p2_##C); \
            IW_UNROLL_5( \
                iw_u64x4 x = IW_PERM4(S[i], 0x00); \
                iw_u64x4 g = IW_PERM4(res[i], 0x00); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, x, g), A[i]), Zn[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, g, A[i]), Zn[i]); \
            ); \
            st = 3; \
        } else { \
            iw_u64x4 b[5], b2[5], b4[5], b8[5], g2[5], a2[5]; \
            IW_PERM4_ARR(b, res, 0x00, 5); \
            IW_PERM4_ARR(g2, res, 0x55, 5); \
            IW_PERM4_ARR(a2, res, 0xAA, 5); \
            IW_PERM4_ARR(Dn, res, 0xFF, 5); \
            iw_fe5_dbl_4(b2, b, iw_p2_##C); \
            iw_fe5_dbl_4(b4, b2, iw_p2_##C); \
            iw_fe5_dbl_4(b8, b4, iw_p2_##C); \
            iw_fe5_sub_4(Xn, a2, b8, iw_p2_##C); \
            iw_fe5_dbl_4(T8, g2, iw_p2_##C); \
            iw_fe5_dbl_4(T8, T8, iw_p2_##C); \
            iw_fe5_dbl_4(T8, T8, iw_p2_##C); \
            IW_UNROLL_5( \
                lhs[i] = A[i]; \
                rhs[i] = b4[i] + iw_set1_4(iw_p2_##C[i]) - Xn[i]; \
            ); \
            iw_carry5_4(rhs); \
            st = 4; \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
        if (st == 4) { \
            iw_u64x4 yn[5]; \
            iw_fe5_sub_4(yn, res, T8, iw_p2_##C); \
            IW_UNROLL_5( \
                S[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, Xn[i], yn[i]), Zn[i]), Dn[i]); \
            ); \
            if (--rem == 0) { break; } \
            st = 1; \
        } \
    } \
} \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_dbl_par4(iw_u64x4 X3[5], iw_u64x4 Y3[5], iw_u64x4 Z3[5], \
                              const iw_u64x4 X1[5], const iw_u64x4 Y1[5], const iw_u64x4 Z1[5]) { \
    iw_u64x4 lhs[5], rhs[5], res[5], delta[5], gamma[5], beta[5], alpha[5], b4[5], b8[5], g2[5], t[5]; \
    int st; \
    for (st = 0; st < 8; ++st) { \
        switch (st) { \
            case 0: IW_UNROLL_5(lhs[i] = Z1[i]; rhs[i] = Z1[i];); break; \
            case 1: IW_UNROLL_5(delta[i] = res[i]; lhs[i] = Y1[i]; rhs[i] = Y1[i];); break; \
            case 2: IW_UNROLL_5(gamma[i] = res[i]; lhs[i] = X1[i]; rhs[i] = res[i];); break; \
            case 3: \
                IW_UNROLL_5( \
                    beta[i] = res[i]; \
                    lhs[i] = X1[i] + iw_set1_4(iw_p2_##C[i]) - delta[i]; \
                    rhs[i] = X1[i] + delta[i]; \
                ); \
                iw_carry5_4(lhs); iw_carry5_4(rhs); break; \
            case 4: \
                iw_fe5_dbl_4(t, res, iw_p2_##C); \
                iw_fe5_add_4(alpha, res, t, iw_p2_##C); \
                IW_UNROLL_5(lhs[i] = alpha[i]; rhs[i] = alpha[i];); break; \
            case 5: \
                iw_fe5_dbl_4(t, beta, iw_p2_##C); \
                iw_fe5_dbl_4(b4, t, iw_p2_##C); \
                iw_fe5_dbl_4(b8, b4, iw_p2_##C); \
                iw_fe5_sub_4(X3, res, b8, iw_p2_##C); \
                IW_UNROLL_5(lhs[i] = gamma[i]; rhs[i] = gamma[i];); break; \
            case 6: \
                IW_UNROLL_5(g2[i] = res[i]; lhs[i] = alpha[i]; rhs[i] = b4[i] + iw_set1_4(iw_p2_##C[i]) - X3[i];); \
                iw_carry5_4(rhs); break; \
            default: \
                iw_fe5_dbl_4(t, g2, iw_p2_##C); \
                iw_fe5_dbl_4(t, t, iw_p2_##C); \
                iw_fe5_dbl_4(t, t, iw_p2_##C); \
                iw_fe5_sub_4(Y3, res, t, iw_p2_##C); \
                IW_UNROLL_5(lhs[i] = Y1[i] << 1; rhs[i] = Z1[i];); \
                iw_carry5_4(lhs); break; \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
    } \
    IW_UNROLL_5(Z3[i] = res[i];); \
}

/* -------- 8x52 4-Stage Mixed Addition (outputs S = [X3<2p, Y3<4p, Z3<2p, D3<2p]) -- */
#define IW_DEF_MADD4_8(C) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static iw_u64x4 iw_##C##_madd4(iw_u64x4 S[8], const iw_u64x4 Qx_v[8], const iw_u64x4 Qy_v[8], \
                               int have_delta) { \
    iw_u64x4 X1[8], Y1[8], Z1[8], H[8], R[8], Z3[8], Hn[8], D3[8], lhs[8], rhs[8], res[8]; \
    int st; \
    IW_PERM4_ARR(X1, S, 0x00, 8); \
    IW_PERM4_ARR(Y1, S, 0x55, 8); \
    IW_PERM4_ARR(Z1, S, 0xAA, 8); \
    if (have_delta) { IW_PERM4_ARR(res, S, 0xFF, 8); } \
    for (st = have_delta ? 1 : 0; st < 5; ++st) { \
        if (st == 0) { \
            IW_UNROLL_8(lhs[i] = Z1[i]; rhs[i] = Z1[i];); \
        } else if (st == 1) { \
            IW_UNROLL_8( \
                iw_u64x4 qx = IW_PERM4(Qx_v[i], 0x00); \
                lhs[i] = IW_BLEND4(0x2u, qx, Z1[i]); \
                rhs[i] = res[i]; \
            ); \
        } else if (st == 2) { \
            IW_UNROLL_8( \
                iw_u64x4 u2 = IW_PERM4(res[i], 0x00); \
                H[i] = u2 + iw_set1_4(iw_p2_##C[i]) - X1[i]; \
            ); \
            iw_carry8_4(H); \
            IW_UNROLL_8( \
                iw_u64x4 qy = IW_PERM4(Qy_v[i], 0x00); \
                iw_u64x4 z3 = IW_PERM4(res[i], 0x55); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, qy, H[i]), Z1[i]), H[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x2u, z3, H[i]), iw_set1_4(iw_R_##C[i])); \
                rhs[i] = IW_BLEND4(0x4u, rhs[i], H[i]); \
            ); \
        } else if (st == 3) { \
            IW_UNROLL_8( \
                iw_u64x4 s2 = IW_PERM4(res[i], 0x00); \
                Z3[i] = IW_PERM4(res[i], 0xAA); \
                Hn[i] = IW_PERM4(res[i], 0xFF); \
                R[i] = s2 + iw_set1_4(iw_p32_##C[i]) - Y1[i]; \
            ); \
            iw_carry8_4(R); \
            IW_UNROLL_8( \
                iw_u64x4 hh = IW_PERM4(res[i], 0x55); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, R[i], H[i]), X1[i]), Z3[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, R[i], hh), hh), Z3[i]); \
            ); \
        } else { \
            iw_u64x4 x3[8], dd[8]; \
            IW_UNROLL_8( \
                iw_u64x4 r2 = IW_PERM4(res[i], 0x00); \
                iw_u64x4 hhh = IW_PERM4(res[i], 0x55); \
                iw_u64x4 v = IW_PERM4(res[i], 0xAA); \
                D3[i] = IW_PERM4(res[i], 0xFF); \
                x3[i] = r2 + iw_set1_4(iw_p16_##C[i]) - hhh - (v << 1); \
                dd[i] = v + iw_set1_4(iw_p32_##C[i]) - x3[i]; \
            ); \
            iw_carry8_4(x3); iw_carry8_4(dd); \
            IW_UNROLL_8( \
                iw_u64x4 hhh = IW_PERM4(res[i], 0x55); \
                iw_u64x4 r1 = iw_set1_4(iw_R_##C[i]); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, R[i], Y1[i]), R[i]), x3[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, dd[i], hhh), r1), r1); \
            ); \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
    } \
    { \
        iw_u64x4 Rn[8], y3[8], x3n[8]; \
        IW_UNROLL_8( \
            iw_u64x4 t0 = IW_PERM4(res[i], 0x00); \
            iw_u64x4 t1 = IW_PERM4(res[i], 0x55); \
            Rn[i] = IW_PERM4(res[i], 0xAA); \
            x3n[i] = IW_PERM4(res[i], 0xFF); \
            y3[i] = t0 + iw_set1_4(iw_p2_##C[i]) - t1; \
        ); \
        iw_carry8_4(y3); \
        IW_UNROLL_8( \
            S[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, x3n[i], y3[i]), Z3[i]), D3[i]); \
        ); \
        return iw_fe8_is_zero_4(Hn, iw_p_##C) & iw_fe8_is_zero_4(Rn, iw_p_##C); \
    } \
}

/* -------- 5x52 4-Stage Mixed Addition (outputs S = [X3<2p, Y3<2p, Z3<2p, D3<2p]) -- */
#define IW_DEF_MADD4_5(C) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static iw_u64x4 iw_##C##_madd4(iw_u64x4 S[5], const iw_u64x4 Qx_v[5], const iw_u64x4 Qy_v[5], \
                               int have_delta) { \
    iw_u64x4 X1[5], Y1[5], Z1[5], H[5], R[5], Z3[5], Hn[5], D3[5], X3[5], lhs[5], rhs[5], res[5]; \
    int st; \
    IW_PERM4_ARR(X1, S, 0x00, 5); \
    IW_PERM4_ARR(Y1, S, 0x55, 5); \
    IW_PERM4_ARR(Z1, S, 0xAA, 5); \
    if (have_delta) { IW_PERM4_ARR(res, S, 0xFF, 5); } \
    for (st = have_delta ? 1 : 0; st < 5; ++st) { \
        if (st == 0) { \
            IW_UNROLL_5(lhs[i] = Z1[i]; rhs[i] = Z1[i];); \
        } else if (st == 1) { \
            IW_UNROLL_5( \
                iw_u64x4 qx = IW_PERM4(Qx_v[i], 0x00); \
                lhs[i] = IW_BLEND4(0x2u, qx, Z1[i]); \
                rhs[i] = res[i]; \
            ); \
        } else if (st == 2) { \
            IW_UNROLL_5( \
                iw_u64x4 u2 = IW_PERM4(res[i], 0x00); \
                H[i] = u2 + iw_set1_4(iw_p2_##C[i]) - X1[i]; \
            ); \
            iw_carry5_4(H); \
            IW_UNROLL_5( \
                iw_u64x4 qy = IW_PERM4(Qy_v[i], 0x00); \
                iw_u64x4 z3 = IW_PERM4(res[i], 0x55); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, qy, H[i]), Z1[i]), H[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, z3, H[i]), H[i]), iw_set1_4(iw_R_##C[i])); \
            ); \
        } else if (st == 3) { \
            IW_UNROLL_5( \
                iw_u64x4 s2 = IW_PERM4(res[i], 0x00); \
                Z3[i] = IW_PERM4(res[i], 0xAA); \
                Hn[i] = IW_PERM4(res[i], 0xFF); \
                R[i] = s2 + iw_set1_4(iw_p2_##C[i]) - Y1[i]; \
            ); \
            iw_carry5_4(R); \
            IW_UNROLL_5( \
                iw_u64x4 hh = IW_PERM4(res[i], 0x55); \
                lhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, R[i], H[i]), X1[i]), Z3[i]); \
                rhs[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, R[i], hh), hh), Z3[i]); \
            ); \
        } else { \
            iw_u64x4 r2[5], hhh[5], v[5], v2[5], t[5], dd[5]; \
            IW_PERM4_ARR(r2, res, 0x00, 5); \
            IW_PERM4_ARR(hhh, res, 0x55, 5); \
            IW_PERM4_ARR(v, res, 0xAA, 5); \
            IW_PERM4_ARR(D3, res, 0xFF, 5); \
            iw_fe5_dbl_4(v2, v, iw_p2_##C); \
            iw_fe5_sub_4(t, r2, hhh, iw_p2_##C); \
            iw_fe5_sub_4(X3, t, v2, iw_p2_##C); \
            IW_UNROLL_5(dd[i] = v[i] + iw_set1_4(iw_p2_##C[i]) - X3[i];); \
            iw_carry5_4(dd); \
            IW_UNROLL_5( \
                iw_u64x4 r1 = iw_set1_4(iw_R_##C[i]); \
                lhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, R[i], Y1[i]), R[i]); \
                rhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, dd[i], hhh[i]), r1); \
            ); \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
    } \
    { \
        iw_u64x4 t0[5], t1[5], Rn[5], y3[5]; \
        IW_PERM4_ARR(t0, res, 0x00, 5); \
        IW_PERM4_ARR(t1, res, 0x55, 5); \
        IW_PERM4_ARR(Rn, res, 0xAA, 5); \
        iw_fe5_sub_4(y3, t0, t1, iw_p2_##C); \
        IW_UNROLL_5( \
            S[i] = IW_BLEND4(0x8u, IW_BLEND4(0x4u, IW_BLEND4(0x2u, X3[i], y3[i]), Z3[i]), D3[i]); \
        ); \
        return iw_fe5_is_zero_4(Hn, iw_p_##C) & iw_fe5_is_zero_4(Rn, iw_p_##C); \
    } \
}

/* -------- 8-Way zmm Mixed Addition (single-copy DO_MUL8, 11 stages) --------- */
#define IW_DEF_MADD8_8(C) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_madd8(iw_u64x8 X1[8], iw_u64x8 Y1[8], iw_u64x8 Z1[8], \
                           const iw_u64x8 Qx_raw[8], const iw_u64x8 Qy_raw[8], \
                           const uint64_t Fin_c[8], iw_u64x8 neg8, uint32_t lane_mask, int is_first) { \
    iw_u64x8 tA[8], tB[8], tC[8], tD[8], tE[8], lhs[8], rhs[8], res[8]; \
    int st; \
    for (st = -2; st < 11; ++st) { \
        switch (st) { \
            case -2: IW_UNROLL_8(lhs[i] = Qx_raw[i]; rhs[i] = iw_set1_8(Fin_c[i]);); break; \
            case -1: IW_UNROLL_8(tA[i] = res[i]; lhs[i] = Qy_raw[i]; rhs[i] = iw_set1_8(Fin_c[i]);); break; \
            case 0: \
                iw_fe8_cneg_8(tB, res, neg8, iw_p_##C); \
                if (is_first) { \
                    IW_UNROLL_8(X1[i] = tA[i]; Y1[i] = tB[i]; Z1[i] = iw_set1_8(iw_R_##C[i]);); \
                    return; \
                } \
                IW_UNROLL_8(lhs[i] = Z1[i]; rhs[i] = Z1[i];); break; \
            case 1: IW_UNROLL_8(tC[i] = res[i]; lhs[i] = tA[i]; rhs[i] = res[i];); break; \
            case 2: IW_UNROLL_8(tD[i] = res[i]; lhs[i] = Z1[i]; rhs[i] = tC[i];); break; \
            case 3: IW_UNROLL_8(lhs[i] = tB[i]; rhs[i] = res[i];); break; \
            case 4: \
                IW_UNROLL_8( \
                    tC[i] = tD[i] + iw_set1_8(iw_p32_##C[i]) - X1[i]; /* H */ \
                    tD[i] = res[i] + iw_set1_8(iw_p16_##C[i]) - Y1[i]; /* R */ \
                ); \
                iw_carry8_8(tC); iw_carry8_8(tD); \
                IW_UNROLL_8(lhs[i] = Z1[i]; rhs[i] = tC[i];); break; \
            case 5: IW_UNROLL_8(tA[i] = res[i]; /* Z3 */ lhs[i] = tC[i]; rhs[i] = tC[i];); break; \
            case 6: IW_UNROLL_8(tE[i] = res[i]; /* hh */ lhs[i] = res[i]; rhs[i] = tC[i];); break; \
            case 7: IW_UNROLL_8(tC[i] = res[i]; /* hhh */ lhs[i] = X1[i]; rhs[i] = tE[i];); break; \
            case 8: IW_UNROLL_8(tE[i] = res[i]; /* v */ lhs[i] = tD[i]; rhs[i] = tD[i];); break; \
            case 9: \
                IW_UNROLL_8( \
                    tB[i] = res[i] + iw_set1_8(iw_p16_##C[i]) - tC[i] - (tE[i] << 1); /* X3 */ \
                    lhs[i] = tD[i]; \
                    rhs[i] = tE[i] + iw_set1_8(iw_p32_##C[i]) - tB[i]; \
                ); \
                iw_carry8_8(tB); iw_carry8_8(rhs); break; \
            default: IW_UNROLL_8(tE[i] = res[i]; /* t0 */ lhs[i] = Y1[i]; rhs[i] = tC[i];); break; \
        } \
        IW_MUL8_INL(C, res, lhs, rhs); \
    } \
    IW_UNROLL_8(tE[i] = tE[i] + iw_set1_8(iw_p2_##C[i]) - res[i]; /* Y3 */); \
    iw_carry8_8(tE); \
    IW_BLEND8_ARR(X1, lane_mask, X1, tB, 8); \
    IW_BLEND8_ARR(Y1, lane_mask, Y1, tE, 8); \
    IW_BLEND8_ARR(Z1, lane_mask, Z1, tA, 8); \
}

#define IW_DEF_MADD8_5(C) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_madd8(iw_u64x8 X1[5], iw_u64x8 Y1[5], iw_u64x8 Z1[5], \
                           const iw_u64x8 Qx_raw[5], const iw_u64x8 Qy_raw[5], \
                           const uint64_t Fin_c[5], iw_u64x8 neg8, uint32_t lane_mask, int is_first) { \
    iw_u64x8 tA[5], tB[5], tC[5], tD[5], tE[5], lhs[5], rhs[5], res[5]; \
    int st; \
    for (st = -2; st < 11; ++st) { \
        switch (st) { \
            case -2: IW_UNROLL_5(lhs[i] = Qx_raw[i]; rhs[i] = iw_set1_8(Fin_c[i]);); break; \
            case -1: IW_UNROLL_5(tA[i] = res[i]; lhs[i] = Qy_raw[i]; rhs[i] = iw_set1_8(Fin_c[i]);); break; \
            case 0: \
                iw_fe5_cneg_8(tB, res, neg8, iw_p_##C); \
                if (is_first) { \
                    IW_UNROLL_5(X1[i] = tA[i]; Y1[i] = tB[i]; Z1[i] = iw_set1_8(iw_R_##C[i]);); \
                    return; \
                } \
                IW_UNROLL_5(lhs[i] = Z1[i]; rhs[i] = Z1[i];); break; \
            case 1: IW_UNROLL_5(tC[i] = res[i]; lhs[i] = tA[i]; rhs[i] = res[i];); break; \
            case 2: IW_UNROLL_5(tD[i] = res[i]; lhs[i] = Z1[i]; rhs[i] = tC[i];); break; \
            case 3: IW_UNROLL_5(lhs[i] = tB[i]; rhs[i] = res[i];); break; \
            case 4: \
                IW_UNROLL_5( \
                    tC[i] = tD[i] + iw_set1_8(iw_p2_##C[i]) - X1[i]; /* H */ \
                    tD[i] = res[i] + iw_set1_8(iw_p2_##C[i]) - Y1[i]; /* R */ \
                ); \
                iw_carry5_8(tC); iw_carry5_8(tD); \
                IW_UNROLL_5(lhs[i] = Z1[i]; rhs[i] = tC[i];); break; \
            case 5: IW_UNROLL_5(tA[i] = res[i]; /* Z3 */ lhs[i] = tC[i]; rhs[i] = tC[i];); break; \
            case 6: IW_UNROLL_5(tE[i] = res[i]; /* hh */ lhs[i] = res[i]; rhs[i] = tC[i];); break; \
            case 7: IW_UNROLL_5(tC[i] = res[i]; /* hhh */ lhs[i] = X1[i]; rhs[i] = tE[i];); break; \
            case 8: IW_UNROLL_5(tE[i] = res[i]; /* v */ lhs[i] = tD[i]; rhs[i] = tD[i];); break; \
            case 9: \
                iw_fe5_dbl_8(lhs, tE, iw_p2_##C); /* 2*v */ \
                iw_fe5_sub_8(rhs, res, tC, iw_p2_##C); /* r2 - hhh */ \
                iw_fe5_sub_8(tB, rhs, lhs, iw_p2_##C); /* X3 */ \
                IW_UNROLL_5(lhs[i] = tD[i]; rhs[i] = tE[i] + iw_set1_8(iw_p2_##C[i]) - tB[i];); \
                iw_carry5_8(rhs); break; \
            default: IW_UNROLL_5(tE[i] = res[i]; /* t0 */ lhs[i] = Y1[i]; rhs[i] = tC[i];); break; \
        } \
        IW_MUL8_INL(C, res, lhs, rhs); \
    } \
    iw_fe5_sub_8(tE, tE, res, iw_p2_##C); /* Y3 */ \
    IW_BLEND8_ARR(X1, lane_mask, X1, tB, 5); \
    IW_BLEND8_ARR(Y1, lane_mask, Y1, tE, 5); \
    IW_BLEND8_ARR(Z1, lane_mask, Z1, tA, 5); \
}


/* -------- Complete Constant-Time 4-Way Jacobian Addition + Merge + Finalize + Precomp -------- */
#define IW_DEF_AUX_KERNELS(C, NL, NW, FE_STRIDE, U64_TO_52, U52_TO_U64) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_jac_add_complete4(iw_u64x4 X3[NL], iw_u64x4 Y3[NL], iw_u64x4 Z3[NL], \
                                       const iw_u64x4 X1[NL], const iw_u64x4 Y1[NL], const iw_u64x4 Z1[NL], \
                                       const iw_u64x4 X2[NL], const iw_u64x4 Y2[NL], const iw_u64x4 Z2[NL]) { \
    iw_u64x4 z1z1[NL], z2z2[NL], u1[NL], u2[NL], s1[NL], s2[NL], H[NL], R[NL]; \
    iw_u64x4 hh[NL], hhh[NL], v[NL], v2[NL], x3[NL], y3[NL], z3[NL], t0[NL], tmp[NL]; \
    iw_u64x4 Xd[NL], Yd[NL], Zd[NL], lhs[NL], rhs[NL], res[NL]; \
    iw_u64x4 z1_zero, z2_zero, h_zero, r_zero, both_nz, is_dbl, is_inv; \
    int st; \
    for (st = 0; st < 16; ++st) { \
        switch (st) { \
            case 0:  IW_UNROLL(NL, lhs[i] = Z1[i]; rhs[i] = Z1[i];); break; \
            case 1:  IW_UNROLL(NL, z1z1[i] = res[i]; lhs[i] = Z2[i]; rhs[i] = Z2[i];); break; \
            case 2:  IW_UNROLL(NL, z2z2[i] = res[i]; lhs[i] = X1[i]; rhs[i] = res[i];); break; \
            case 3:  IW_UNROLL(NL, u1[i] = res[i]; lhs[i] = X2[i]; rhs[i] = z1z1[i];); break; \
            case 4:  IW_UNROLL(NL, u2[i] = res[i]; lhs[i] = Z1[i]; rhs[i] = z1z1[i];); break; \
            case 5:  IW_UNROLL(NL, t0[i] = res[i]; lhs[i] = Z2[i]; rhs[i] = z2z2[i];); break; \
            case 6:  IW_UNROLL(NL, lhs[i] = Y1[i]; rhs[i] = res[i];); break; \
            case 7:  IW_UNROLL(NL, s1[i] = res[i]; lhs[i] = Y2[i]; rhs[i] = t0[i];); break; \
            case 8: \
                IW_UNROLL(NL, s2[i] = res[i];); \
                iw_fe##NL##_sub_4(H, u2, u1, iw_p2_##C); \
                iw_fe##NL##_sub_4(R, s2, s1, iw_p2_##C); \
                IW_UNROLL(NL, lhs[i] = H[i]; rhs[i] = H[i];); break; \
            case 9:  IW_UNROLL(NL, hh[i] = res[i]; lhs[i] = res[i]; rhs[i] = H[i];); break; \
            case 10: IW_UNROLL(NL, hhh[i] = res[i]; lhs[i] = u1[i]; rhs[i] = hh[i];); break; \
            case 11: IW_UNROLL(NL, v[i] = res[i]; lhs[i] = R[i]; rhs[i] = R[i];); break; \
            case 12: \
                iw_fe##NL##_dbl_4(v2, v, iw_p2_##C); \
                iw_fe##NL##_sub_4(tmp, res, hhh, iw_p2_##C); \
                iw_fe##NL##_sub_4(x3, tmp, v2, iw_p2_##C); \
                iw_fe##NL##_sub_4(tmp, v, x3, iw_p2_##C); \
                IW_UNROLL(NL, lhs[i] = R[i]; rhs[i] = tmp[i];); break; \
            case 13: IW_UNROLL(NL, t0[i] = res[i]; lhs[i] = s1[i]; rhs[i] = hhh[i];); break; \
            case 14: \
                iw_fe##NL##_sub_4(y3, t0, res, iw_p2_##C); \
                IW_UNROLL(NL, lhs[i] = Z1[i]; rhs[i] = Z2[i];); break; \
            default: IW_UNROLL(NL, lhs[i] = res[i]; rhs[i] = H[i];); break; \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
    } \
    IW_UNROLL(NL, z3[i] = res[i];); \
    iw_##C##_dbl_par4(Xd, Yd, Zd, X1, Y1, Z1); \
    z1_zero = iw_fe##NL##_is_zero_4(Z1, iw_p_##C); \
    z2_zero = iw_fe##NL##_is_zero_4(Z2, iw_p_##C); \
    h_zero  = iw_fe##NL##_is_zero_4(H,  iw_p_##C); \
    r_zero  = iw_fe##NL##_is_zero_4(R,  iw_p_##C); \
    both_nz = ~z1_zero & ~z2_zero; \
    is_dbl  = both_nz & h_zero & r_zero; \
    is_inv  = both_nz & h_zero & ~r_zero; \
    IW_UNROLL(NL, \
        iw_u64x4 rx = x3[i]; \
        iw_u64x4 ry = y3[i]; \
        iw_u64x4 rz = z3[i]; \
        rx = (iw_set1_4(0ull) & is_inv) | (rx & ~is_inv); \
        ry = (iw_set1_4(iw_R_##C[i]) & is_inv) | (ry & ~is_inv); \
        rz = (iw_set1_4(0ull) & is_inv) | (rz & ~is_inv); \
        rx = (Xd[i] & is_dbl) | (rx & ~is_dbl); \
        ry = (Yd[i] & is_dbl) | (ry & ~is_dbl); \
        rz = (Zd[i] & is_dbl) | (rz & ~is_dbl); \
        rx = (X1[i] & z2_zero) | (rx & ~z2_zero); \
        ry = (Y1[i] & z2_zero) | (ry & ~z2_zero); \
        rz = (Z1[i] & z2_zero) | (rz & ~z2_zero); \
        X3[i] = (X2[i] & z1_zero) | (rx & ~z1_zero); \
        Y3[i] = (Y2[i] & z1_zero) | (ry & ~z1_zero); \
        Z3[i] = (Z2[i] & z1_zero) | (rz & ~z1_zero); \
    ); \
} \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_merge8_ct(iw_u64x4 X_out[NL], iw_u64x4 Y_out[NL], iw_u64x4 Z_out[NL], \
                        const iw_u64x8 X8[NL], const iw_u64x8 Y8[NL], const iw_u64x8 Z8[NL]) { \
    iw_u64x4 X4a[NL], Y4a[NL], Z4a[NL], X4b[NL], Y4b[NL], Z4b[NL]; \
    iw_u64x4 X2a[NL], Y2a[NL], Z2a[NL], X2b[NL], Y2b[NL], Z2b[NL]; \
    iw_u64x4 X1b[NL], Y1b[NL], Z1b[NL]; \
    IW_UNROLL(NL, \
        X4a[i] = iw_extract_lo4(X8[i]); Y4a[i] = iw_extract_lo4(Y8[i]); Z4a[i] = iw_extract_lo4(Z8[i]); \
        X4b[i] = iw_extract_hi4(X8[i]); Y4b[i] = iw_extract_hi4(Y8[i]); Z4b[i] = iw_extract_hi4(Z8[i]); \
    ); \
    iw_##C##_jac_add_complete4(X4a, Y4a, Z4a, X4a, Y4a, Z4a, X4b, Y4b, Z4b); \
    IW_PERM4_ARR(X2b, X4a, 0xEE, NL); \
    IW_PERM4_ARR(Y2b, Y4a, 0xEE, NL); \
    IW_PERM4_ARR(Z2b, Z4a, 0xEE, NL); \
    iw_##C##_jac_add_complete4(X2a, Y2a, Z2a, X4a, Y4a, Z4a, X2b, Y2b, Z2b); \
    IW_PERM4_ARR(X1b, X2a, 0x55, NL); \
    IW_PERM4_ARR(Y1b, Y2a, 0x55, NL); \
    IW_PERM4_ARR(Z1b, Z2a, 0x55, NL); \
    iw_##C##_jac_add_complete4(X_out, Y_out, Z_out, X2a, Y2a, Z2a, X1b, Y1b, Z1b); \
} \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void iw_##C##_finalize_affine(uECC_word_t *result, \
                                     const iw_u64x4 Xv[NL], const iw_u64x4 Yv[NL], const iw_u64x4 Zv[NL], \
                                     uint64_t even, uECC_Curve curve) { \
    iw_u64x4 Fout[NL], Fin[NL], z_dom[NL], z_inv_v[NL], z2[NL], z3[NL]; \
    iw_u64x4 lhs[NL], rhs[NL], res[NL], xy_out[NL], neg_m; \
    uint64_t z52[NL], z64[NW], x52[NL], y52[NL]; \
    int is_mont = IW_CURVE_IS_MONT(curve); \
    IW_LOAD_CONST4(Fout, is_mont ? iw_Fto_sm_##C : IW_ONE_CONST(NL), NL); \
    IW_LOAD_CONST4(Fin,  is_mont ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    iw_mul_##C##_4(z_dom, Zv, Fout); \
    iw_fe##NL##_canon_4(z_dom, z_dom, iw_p_##C); \
    IW_UNPACK_LANE4(z52, z_dom, 0, NL); \
    U52_TO_U64(z64, z52); \
    vli_field_inv(z64, curve); \
    U64_TO_52(z52, z64); \
    IW_PACK_L0_4(z_inv_v, z52, NL); \
    iw_mul_##C##_4(z_inv_v, z_inv_v, Fin); \
    IW_PERM4_ARR(z_inv_v, z_inv_v, 0x00, NL); \
    iw_mul_##C##_4(z2, z_inv_v, z_inv_v); \
    iw_mul_##C##_4(z3, z2, z_inv_v); \
    IW_PERM4_ARR(rhs, Yv, 0x00, NL); \
    IW_BLEND4_ARR(lhs, 0x2u, Xv, rhs, NL); \
    IW_BLEND4_ARR(rhs, 0x2u, z2, z3, NL); \
    iw_mul_##C##_4(res, lhs, rhs); \
    { \
        uint64_t ev_b = even; uint64_t em; uECC_BARRIER_R(ev_b); em = (uint64_t)0 - ev_b; \
        iw_u64x4 nm = { 0ull, em, 0ull, 0ull }; \
        neg_m = nm; \
    } \
    iw_fe##NL##_cneg_4(res, res, neg_m, iw_p_##C); \
    iw_mul_##C##_4(xy_out, res, Fout); \
    iw_fe##NL##_canon_4(xy_out, xy_out, iw_p_##C); \
    IW_UNPACK_LANE4(x52, xy_out, 0, NL); \
    IW_UNPACK_LANE4(y52, xy_out, 1, NL); \
    U52_TO_U64(result, x52); \
    U52_TO_U64(result + NW, y52); \
    vli_field_point_from_mont(result, curve); \
    X64_WIPE(z52); X64_WIPE(z64); X64_WIPE(x52); X64_WIPE(y52); \
} \


#define IW_DEF_PRECOMP_COZ(C, NL, NW, FE_STRIDE, U64_TO_52, U52_TO_U64) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static int iw_##C##_precomp_coz(uint64_t *tab, const uint64_t Px52[NL], const uint64_t Py52[NL], \
                                unsigned m, int is_pub, uECC_Curve curve) { \
    iw_u64x4 S[NL], A_x[NL], A_y[NL], B_x[NL], B_y[NL], Z_acc[NL]; \
    iw_u64x4 dz[NL], dy[NL], W1[NL], X3[NL], lhs[NL], rhs[NL], res[NL], R1[NL]; \
    iw_u64x4 tmp[NL], Fout[NL], Fin[NL]; \
    uint64_t dz_arr[16][NL] __attribute__((aligned(32))); \
    uint64_t z52[NL], z64[NW], tx52[NL], ty52[NL]; \
    int is_mont = IW_CURVE_IS_MONT(curve); \
    unsigned iw_step, k; \
    int phase; \
    for (k = 0; k < NL; ++k) { tab[k] = Px52[k]; tab[NL + k] = Py52[k]; } \
    if (m <= 1u) { return 1; } \
    { \
        uint64_t z0[NL] = {0}; \
        IW_PACK_4LANES(S, Px52, Py52, iw_R_##C, z0, NL); \
    } \
    iw_##C##_dbln4(S, 1, 0); \
    IW_PERM4_ARR(Z_acc, S, 0xAA, NL); \
    if (is_pub) { \
        iw_u64x4 zm = iw_fe##NL##_is_zero_4(Z_acc, iw_p_##C); \
        if (iw_lane0_4(zm) != 0ull) { return 0; } \
    } \
    /* Single-copy CIOS state machine covering init (phase 0..2), forward Co-Z (phase 3..5), \
       Fout/Fin conversion (phase 6..7), and backward affine recovery (phase 8..10). */ \
    iw_step = 1u; \
    phase = 0; \
    for (;;) { \
        if (phase == 0) { \
            IW_UNROLL(NL, lhs[i] = Z_acc[i]; rhs[i] = Z_acc[i];); \
        } else if (phase == 1) { \
            IW_UNROLL(NL, R1[i] = res[i]; lhs[i] = res[i]; rhs[i] = Z_acc[i];); \
        } else if (phase == 2) { \
            IW_PACK_4LANES(lhs, Px52, Py52, Px52, Py52, NL); \
            IW_UNROLL(NL, \
                iw_u64x4 ay = IW_PERM4(S[i], 0x55); \
                lhs[i] = IW_BLEND4(0x4u, lhs[i], ay); \
                rhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, R1[i], res[i]), iw_set1_4(iw_R_##C[i])); \
            ); \
        } else if (phase == 3) { \
            iw_fe##NL##_sub_4(dz, B_x, A_x, iw_p2_##C); \
            iw_fe##NL##_sub_4(dy, B_y, A_y, iw_p2_##C); \
            { uint64_t *_dzp = dz_arr[(iw_step - 1u) & 15u]; IW_UNPACK_LANE4(_dzp, dz, 0, NL); } \
            IW_UNROLL(NL, \
                lhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, dz[i], dy[i]), Z_acc[i]); \
                rhs[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, dz[i], dy[i]), dz[i]); \
            ); \
        } else if (phase == 4) { \
            IW_UNROLL(NL, \
                R1[i] = res[i]; \
                iw_u64x4 c = IW_PERM4(res[i], 0x00); \
                lhs[i] = IW_BLEND4(0x2u, A_x[i], B_x[i]); \
                rhs[i] = c; \
            ); \
        } else if (phase == 5) { \
            iw_u64x4 W2[NL], D[NL], d1[NL], d2[NL]; \
            IW_PERM4_ARR(W1, res, 0x00, NL); \
            IW_PERM4_ARR(W2, res, 0x55, NL); \
            IW_PERM4_ARR(D, R1, 0x55, NL); \
            iw_fe##NL##_sub_4(tmp, D, W1, iw_p2_##C); \
            iw_fe##NL##_sub_4(X3, tmp, W2, iw_p2_##C); \
            iw_fe##NL##_sub_4(d1, W1, X3, iw_p2_##C); \
            iw_fe##NL##_sub_4(d2, W2, W1, iw_p2_##C); \
            IW_BLEND4_ARR(lhs, 0x2u, dy, A_y, NL); \
            IW_BLEND4_ARR(rhs, 0x2u, d1, d2, NL); \
        } else if (phase == 6) { \
            IW_LOAD_CONST4(Fout, is_mont ? iw_Fto_sm_##C : IW_ONE_CONST(NL), NL); \
            IW_UNROLL(NL, lhs[i] = Z_acc[i]; rhs[i] = Fout[i];); \
        } else if (phase == 7) { \
            IW_LOAD_CONST4(Fin, is_mont ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
            IW_PACK_L0_4(lhs, z52, NL); \
            IW_UNROLL(NL, rhs[i] = Fin[i];); \
        } else if (phase == 8) { \
            { const uint64_t *_dzp = dz_arr[(iw_step - 1u) & 15u]; IW_PACK_L0_4(dz, _dzp, NL); } \
            IW_PERM4_ARR(dz, dz, 0x00, NL); \
            IW_UNROLL(NL, lhs[i] = Z_acc[i]; rhs[i] = IW_BLEND4(0x2u, Z_acc[i], dz[i]);); \
        } else if (phase == 9) { \
            uint64_t *ent = tab + (size_t)iw_step * (FE_STRIDE); \
            iw_u64x4 ex[NL]; \
            IW_UNROLL(NL, R1[i] = res[i];); \
            IW_PACK_L0_4(ex, ent, NL); \
            IW_PERM4_ARR(ex, ex, 0x00, NL); \
            IW_UNROLL(NL, \
                iw_u64x4 z2v = IW_PERM4(res[i], 0x00); \
                lhs[i] = IW_BLEND4(0x2u, Z_acc[i], ex[i]); \
                rhs[i] = z2v; \
            ); \
        } else { \
            uint64_t *ent = tab + (size_t)iw_step * (FE_STRIDE); \
            iw_u64x4 ey[NL]; \
            IW_PACK_L0_4(ey, ent + NL, NL); \
            IW_PERM4_ARR(ey, ey, 0x00, NL); \
            IW_UNROLL(NL, lhs[i] = ey[i]; rhs[i] = IW_PERM4(res[i], 0x00);); \
            IW_UNPACK_LANE4(tx52, res, 1, NL); \
        } \
        IW_MUL4_INL(C, res, lhs, rhs); \
        if (phase == 0) { \
            phase = 1; \
        } else if (phase == 1) { \
            phase = 2; \
        } else if (phase == 2) { \
            IW_PERM4_ARR(A_x, S, 0x00, NL); \
            IW_PERM4_ARR(A_y, res, 0xAA, NL); \
            IW_PERM4_ARR(B_x, res, 0x00, NL); \
            IW_PERM4_ARR(B_y, res, 0x55, NL); \
            phase = 3; \
        } else if (phase == 3) { \
            phase = 4; \
        } else if (phase == 4) { \
            phase = 5; \
        } else if (phase == 5) { \
            uint64_t *ent = tab + (size_t)iw_step * (FE_STRIDE); \
            iw_u64x4 t0v[NL], Y1s[NL], Y3[NL]; \
            IW_PERM4_ARR(t0v, res, 0x00, NL); \
            IW_PERM4_ARR(Y1s, res, 0x55, NL); \
            iw_fe##NL##_sub_4(Y3, t0v, Y1s, iw_p2_##C); \
            IW_UNPACK_LANE4(ent, X3, 0, NL); \
            IW_UNPACK_LANE4(ent + NL, Y3, 0, NL); \
            IW_UNROLL(NL, \
                B_x[i] = X3[i]; B_y[i] = Y3[i]; \
                A_x[i] = W1[i]; A_y[i] = Y1s[i]; \
                Z_acc[i] = IW_PERM4(R1[i], 0xAA); \
            ); \
            if (++iw_step < m) { phase = 3; } \
            else { phase = 6; } \
        } else if (phase == 6) { \
            iw_fe##NL##_canon_4(res, res, iw_p_##C); \
            IW_UNPACK_LANE4(z52, res, 0, NL); \
            U52_TO_U64(z64, z52); \
            if (is_pub) { \
                uint64_t zor = 0ull; \
                for (k = 0; k < NW; ++k) { zor |= z64[k]; } \
                if (zor == 0ull) { return 0; } \
                vli_field_inv_pub(z64, curve); \
            } else { \
                vli_field_inv(z64, curve); \
            } \
            U64_TO_52(z52, z64); \
            phase = 7; \
        } else if (phase == 7) { \
            IW_PERM4_ARR(Z_acc, res, 0x00, NL); \
            iw_step = m - 1u; \
            phase = 8; \
        } else if (phase == 8) { \
            phase = 9; \
        } else if (phase == 9) { \
            phase = 10; \
        } else { \
            uint64_t *ent = tab + (size_t)iw_step * (FE_STRIDE); \
            IW_UNPACK_LANE4(ty52, res, 0, NL); \
            for (k = 0; k < NL; ++k) { ent[k] = tx52[k]; ent[NL + k] = ty52[k]; } \
            IW_PERM4_ARR(Z_acc, R1, 0x55, NL); \
            if (iw_step <= 1u) { break; } \
            --iw_step; \
            phase = 8; \
        } \
    } \
    if (!is_pub) { \
        X64_WIPE(dz_arr); X64_WIPE(z52); X64_WIPE(z64); \
        X64_WIPE(tx52); X64_WIPE(ty52); \
    } \
    return 1; \
}


/* ============================================================================
   High-Level Scalar Multiplication & Verification Entry Points
   ============================================================================ */

/* ---------- 1. L6 Desktop Fixed-Base 8-Way zmm Engine ---------- */
#if uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE
#define IW_DEF_DESKTOP_BODY(C, NL, NW, SEL_U64_FN, U64_TO_52, DTBL_SYM, DTBL_W, DTBL_TOP, TBL_IS_SM) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void x64_ifma_mult_G_desktop_##C(uECC_word_t *result, \
                                        const uECC_word_t *scalar, \
                                        const uECC_word_t *initial_Z, \
                                        uECC_Curve curve) { \
    uint64_t k_red[NW], k_odd[NW]; \
    uint64_t borrow, bmask, even, emask; \
    iw_u64x8 X8[NL], Y8[NL], Z8[NL]; \
    iw_v8_u Qx8[NL], Qy8[NL], neg_u; \
    iw_u64x4 X1[NL], Y1[NL], Z1[NL]; \
    uint64_t p_buf[2 * NW] __attribute__((aligned(32))); \
    uint64_t px52[NL], py52[NL]; \
    const uint64_t *Fin_c = (TBL_IS_SM) ? iw_Ffrom_sm_##C : iw_R2_##C; \
    unsigned r, l, k; \
    const unsigned n_rounds = ((DTBL_W) + 7u) / 8u; \
    k_odd[0] = 0ull; \
    borrow = uECC_vli_sub(k_odd, scalar, curve->n, NW); \
    uECC_BARRIER_R(borrow); \
    bmask = (uint64_t)0 - borrow; \
    for (k = 0; k < NW; ++k) { k_red[k] = (k_odd[k] & ~bmask) | (scalar[k] & bmask); } \
    even = (k_red[0] & 1ull) ^ 1ull; \
    uECC_BARRIER_R(even); \
    emask = (uint64_t)0 - even; \
    uECC_vli_sub(k_odd, curve->n, k_red, NW); \
    for (k = 0; k < NW; ++k) { k_odd[k] = (k_red[k] & ~emask) | (k_odd[k] & emask); } \
    for (r = 0u; r < n_rounds; ++r) { \
        uint32_t lane_mask = 0u; \
        for (l = 0u; l < 8u; ++l) { \
            unsigned j = r * 8u + l; \
            if (j < (DTBL_W)) { \
                unsigned b0 = j * 7u + 1u; \
                unsigned wi = b0 >> 6; \
                unsigned sh = b0 & 63u; \
                uint64_t wv = (wi < NW) ? (k_odd[wi] >> sh) : 0ull; \
                uint8_t raw, c_next, neg, idx; \
                uint32_t cnt = (j == (DTBL_W) - 1u) ? (DTBL_TOP) : 64u; \
                const uint64_t *wptr = DTBL_SYM + (size_t)j * 64u * (2u * NW); \
                if (sh > 58u && (wi + 1u) < NW) { wv |= k_odd[wi + 1u] << (64u - sh); } \
                raw = (uint8_t)(wv & 63u); \
                if (j == (DTBL_W) - 1u) { c_next = 1u; } \
                else { unsigned bc = (j + 1u) * 7u; c_next = (uint8_t)((k_odd[bc >> 6] >> (bc & 63u)) & 1u); } \
                neg = (uint8_t)(c_next ^ 1u); \
                uECC_BARRIER_R(neg); \
                idx = (uint8_t)(raw ^ ((uint8_t)(0u - neg) & 63u)); \
                SEL_U64_FN(p_buf, wptr, cnt, (uint32_t)idx); \
                U64_TO_52(px52, p_buf); \
                U64_TO_52(py52, p_buf + NW); \
                for (k = 0; k < NL; ++k) { Qx8[k].u[l] = px52[k]; Qy8[k].u[l] = py52[k]; } \
                { uint64_t ng_ = (uint64_t)neg; uECC_BARRIER_R(ng_); neg_u.u[l] = (uint64_t)0 - ng_; } \
                lane_mask |= (1u << l); \
            } else { \
                for (k = 0; k < NL; ++k) { Qx8[k].u[l] = 0ull; Qy8[k].u[l] = 0ull; } \
                neg_u.u[l] = 0ull; \
            } \
        } \
        { \
            iw_u64x8 qxv[NL], qyv[NL]; \
            IW_UNROLL(NL, qxv[i] = Qx8[i].v; qyv[i] = Qy8[i].v;); \
            iw_##C##_madd8(X8, Y8, Z8, qxv, qyv, Fin_c, neg_u.v, lane_mask, (r == 0u)); \
        } \
        if (r == 0u && initial_Z) { \
            uint64_t z52[NL]; \
            iw_u64x8 z8[NL], z2_8[NL], z3_8[NL], R2_8[NL]; \
            U64_TO_52(z52, initial_Z); \
            IW_LOAD_CONST8(z8, z52, NL); \
            IW_LOAD_CONST8(R2_8, iw_R2_##C, NL); \
            iw_mul_##C##_8(Z8, z8, R2_8); \
            iw_mul_##C##_8(z2_8, Z8, Z8); \
            iw_mul_##C##_8(z3_8, z2_8, Z8); \
            iw_mul_##C##_8(X8, X8, z2_8); \
            iw_mul_##C##_8(Y8, Y8, z3_8); \
            X64_WIPE(z52); \
        } \
    } \
    iw_##C##_merge8_ct(X1, Y1, Z1, X8, Y8, Z8); \
    iw_##C##_finalize_affine(result, X1, Y1, Z1, even, curve); \
    X64_WIPE(k_red); X64_WIPE(k_odd); X64_WIPE(p_buf); \
    X64_WIPE(px52); X64_WIPE(py52); X64_WIPE(neg_u); \
    X64_WIPE(X8); X64_WIPE(Y8); X64_WIPE(Z8); X64_WIPE(Qx8); X64_WIPE(Qy8); \
    X64_WIPE(X1); X64_WIPE(Y1); X64_WIPE(Z1); \
    iw_wipe_zmm(); \
}
#else
#define IW_DEF_DESKTOP_BODY(C, NL, NW, SEL_U64_FN, U64_TO_52, DTBL_SYM, DTBL_W, DTBL_TOP, TBL_IS_SM)
#endif

/* ---------- 2. Windowed ECDH 4-Way ymm Engine ---------- */
#if uECC_MULT_WINDOW
#define IW_DEF_WINDOWED_BODY(C, NL, NW, IS_A3, SEL_FE_FN, FE_STRIDE, U64_TO_52, NBITS, WIN_W) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void x64_ifma_mult_windowed_##C(uECC_word_t *result, \
                                       const uECC_word_t *point, \
                                       const uECC_word_t *scalar, \
                                       const uECC_word_t *initial_Z, \
                                       uECC_Curve curve) { \
    const unsigned W = (WIN_W); \
    const unsigned tbl_sz = 1u << (W - 1u); \
    const unsigned n_win = ((NBITS) + W) / W; \
    uint64_t k_red[NW], k_odd[NW]; \
    uint64_t borrow, bmask, even, emask; \
    uint64_t tab[16 * (FE_STRIDE)] __attribute__((aligned(32))); \
    uint64_t p_sel[FE_STRIDE] __attribute__((aligned(32))); \
    uint64_t px52[NL], py52[NL]; \
    iw_u64x4 S[NL], Qx[NL], Qy[NL], Fin[NL], lhs[NL], tmp[NL]; \
    int is_mont = IW_CURVE_IS_MONT(curve); \
    int have_d = 0; \
    unsigned w_idx, k; \
    k_odd[0] = 0ull; \
    borrow = uECC_vli_sub(k_odd, scalar, curve->n, NW); \
    uECC_BARRIER_R(borrow); \
    bmask = (uint64_t)0 - borrow; \
    for (k = 0; k < NW; ++k) { k_red[k] = (k_odd[k] & ~bmask) | (scalar[k] & bmask); } \
    even = (k_red[0] & 1ull) ^ 1ull; \
    uECC_BARRIER_R(even); \
    emask = (uint64_t)0 - even; \
    uECC_vli_sub(k_odd, curve->n, k_red, NW); \
    for (k = 0; k < NW; ++k) { k_odd[k] = (k_red[k] & ~emask) | (k_odd[k] & emask); } \
    U64_TO_52(px52, point); \
    U64_TO_52(py52, point + NW); \
    IW_LOAD_CONST4(Fin, is_mont ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    IW_PACK_4LANES(lhs, px52, py52, px52, py52, NL); \
    iw_mul_##C##_4(tmp, lhs, Fin); \
    IW_UNPACK_LANE4(px52, tmp, 0, NL); \
    IW_UNPACK_LANE4(py52, tmp, 1, NL); \
    iw_##C##_precomp_coz(tab, px52, py52, tbl_sz, 0, curve); \
    for (w_idx = n_win; w_idx > 0u; --w_idx) { \
        unsigned j = w_idx - 1u; \
        unsigned b0 = j * W + 1u; \
        unsigned wi = b0 >> 6; \
        unsigned sh = b0 & 63u; \
        uint64_t wv = (wi < NW) ? (k_odd[wi] >> sh) : 0ull; \
        uint8_t raw, c_next, neg, idx; \
        if (sh > (64u - W) && (wi + 1u) < NW) { wv |= k_odd[wi + 1u] << (64u - sh); } \
        raw = (uint8_t)(wv & ((1u << (W - 1u)) - 1u)); \
        if (j == n_win - 1u) { c_next = 1u; } \
        else { \
            unsigned bc = (j + 1u) * W; \
            unsigned cwi = bc >> 6; \
            c_next = (cwi < NW) ? (uint8_t)((k_odd[cwi] >> (bc & 63u)) & 1u) : 0u; \
        } \
        neg = (uint8_t)(c_next ^ 1u); \
        uECC_BARRIER_R(neg); \
        idx = (uint8_t)(raw ^ ((uint8_t)(0u - neg) & ((1u << (W - 1u)) - 1u))); \
        SEL_FE_FN(p_sel, tab, tbl_sz, (uint32_t)idx); \
        IW_PACK_L0_4(Qx, p_sel, NL); \
        IW_PACK_L0_4(Qy, p_sel + NL, NL); \
        IW_PERM4_ARR(Qx, Qx, 0x00, NL); \
        IW_PERM4_ARR(Qy, Qy, 0x00, NL); \
        { uint64_t ng_ = (uint64_t)neg; uECC_BARRIER_R(ng_); \
          iw_fe##NL##_cneg_4(Qy, Qy, iw_set1_4((uint64_t)0 - ng_), iw_p_##C); } \
        if (j == n_win - 1u) { \
            if (initial_Z) { \
                uint64_t z52[NL]; \
                iw_u64x4 zv[NL], R2v[NL], z2[NL], z3[NL], rhs[NL]; \
                U64_TO_52(z52, initial_Z); \
                IW_PACK_L0_4(zv, z52, NL); \
                IW_LOAD_CONST4(R2v, iw_R2_##C, NL); \
                iw_mul_##C##_4(zv, zv, R2v); \
                IW_PERM4_ARR(zv, zv, 0x00, NL); \
                iw_mul_##C##_4(z2, zv, zv); \
                iw_mul_##C##_4(z3, z2, zv); \
                IW_BLEND4_ARR(lhs, 0x2u, Qx, Qy, NL); \
                IW_BLEND4_ARR(rhs, 0x2u, z2, z3, NL); \
                iw_mul_##C##_4(S, lhs, rhs); \
                IW_BLEND4_ARR(S, 0x4u, S, zv, NL); \
                IW_BLEND4_ARR(S, 0x8u, S, z2, NL); \
                have_d = (IS_A3); \
                X64_WIPE(z52); \
            } else { \
                IW_BLEND4_ARR(S, 0x2u, Qx, Qy, NL); \
                IW_LOAD_CONST4(tmp, iw_R_##C, NL); \
                IW_BLEND4_ARR(S, 0x4u, S, tmp, NL); \
                have_d = 0; \
            } \
        } else { \
            iw_u64x4 eqm; \
            iw_##C##_dbln4(S, (int)W, have_d); \
            have_d = (IS_A3); \
            eqm = iw_##C##_madd4(S, Qx, Qy, have_d); \
            have_d = (IS_A3); \
            if (j == 0u) { \
                iw_u64x4 Sd[NL], em; \
                IW_BLEND4_ARR(Sd, 0x2u, Qx, Qy, NL); \
                IW_LOAD_CONST4(tmp, iw_R_##C, NL); \
                IW_BLEND4_ARR(Sd, 0x4u, Sd, tmp, NL); \
                iw_##C##_dbln4(Sd, 1, 0); \
                em = IW_PERM4(eqm, 0x00); \
                IW_SEL_MASK4_ARR(S, em, Sd, S, NL); \
            } \
        } \
    } \
    IW_PERM4_ARR(Qx, S, 0x00, NL); \
    IW_PERM4_ARR(Qy, S, 0x55, NL); \
    IW_PERM4_ARR(lhs, S, 0xAA, NL); \
    iw_##C##_finalize_affine(result, Qx, Qy, lhs, even, curve); \
    X64_WIPE(k_red); X64_WIPE(k_odd); X64_WIPE(tab); X64_WIPE(p_sel); \
    X64_WIPE(px52); X64_WIPE(py52); X64_WIPE(S); X64_WIPE(Qx); X64_WIPE(Qy); X64_WIPE(lhs); \
    iw_wipe_ymm(); \
}
#else
#define IW_DEF_WINDOWED_BODY(C, NL, NW, IS_A3, SEL_FE_FN, FE_STRIDE, U64_TO_52, NBITS, WIN_W)
#endif

/* ---------- 3. L5 Comb Fixed-Base 4-Way ymm Engine ---------- */
#if defined(uECC_IFMA_COMB_ACTIVE) && uECC_IFMA_COMB_ACTIVE
#define IW_DEF_COMB_BODY(C, NL, NW, IS_A3, SEL_U64_FN, U64_TO_52, TBL_IS_SM) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static void x64_ifma_mult_comb_G_##C(uECC_word_t *result, \
                                     const uECC_word_t *scalar, \
                                     const uECC_word_t *initial_Z, \
                                     uECC_Curve curve) { \
    uint64_t k_red[NW], k_odd[uECC_MAX_WORDS + 2]; \
    uint64_t borrow, bmask, even, emask; \
    uint64_t p_buf[2 * NW] __attribute__((aligned(32))); \
    uint64_t px52[NL], py52[NL]; \
    iw_u64x4 S[NL], Qx[NL], Qy[NL], Fin[NL], lhs[NL], tmp[NL]; \
    bitcount_t d = uECC_CURVE_COMB_D(curve); \
    bitcount_t total_bits = (bitcount_t)(d * uECC_COMB_TEETH); \
    bitcount_t cols = (bitcount_t)(d / uECC_COMB_TABLES); \
    unsigned tbl_words = (unsigned)uECC_COMB_PTS * (2u * NW); \
    const uint64_t *last_tbl = (const uint64_t *)curve->comb_G + (unsigned)(uECC_COMB_TABLES - 1) * tbl_words; \
    uint8_t idx, neg; \
    int have_d = 0; \
    bitcount_t bi; \
    unsigned k; \
    k_odd[0] = 0ull; \
    borrow = uECC_vli_sub(k_odd, scalar, curve->n, NW); \
    uECC_BARRIER_R(borrow); \
    bmask = (uint64_t)0 - borrow; \
    for (k = 0; k < NW; ++k) { k_red[k] = (k_odd[k] & ~bmask) | (scalar[k] & bmask); } \
    even = (k_red[0] & 1ull) ^ 1ull; \
    uECC_BARRIER_R(even); \
    emask = (uint64_t)0 - even; \
    uECC_vli_sub(k_odd, curve->n, k_red, NW); \
    for (k = 0; k < NW; ++k) { k_odd[k] = (k_red[k] & ~emask) | (k_odd[k] & emask); } \
    for (k = NW; k < uECC_MAX_WORDS + 2u; ++k) { k_odd[k] = 0ull; } \
    IW_LOAD_CONST4(Fin, (TBL_IS_SM) ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    idx = comb_index(k_odd, (bitcount_t)(d - 1), d, total_bits, &neg); \
    SEL_U64_FN(p_buf, last_tbl, (uint32_t)uECC_COMB_PTS, (uint32_t)idx); \
    U64_TO_52(px52, p_buf); U64_TO_52(py52, p_buf + NW); \
    IW_PACK_4LANES(lhs, px52, py52, px52, py52, NL); \
    iw_mul_##C##_4(tmp, lhs, Fin); \
    IW_PERM4_ARR(Qx, tmp, 0x00, NL); \
    IW_PERM4_ARR(Qy, tmp, 0x55, NL); \
    { uint64_t ng_ = (uint64_t)neg; uECC_BARRIER_R(ng_); \
      iw_fe##NL##_cneg_4(Qy, Qy, iw_set1_4((uint64_t)0 - ng_), iw_p_##C); } \
    if (initial_Z) { \
        uint64_t z52[NL]; \
        iw_u64x4 zv[NL], R2v[NL], z2[NL], z3[NL], rhs[NL]; \
        U64_TO_52(z52, initial_Z); \
        IW_PACK_L0_4(zv, z52, NL); \
        IW_LOAD_CONST4(R2v, iw_R2_##C, NL); \
        iw_mul_##C##_4(zv, zv, R2v); \
        IW_PERM4_ARR(zv, zv, 0x00, NL); \
        iw_mul_##C##_4(z2, zv, zv); \
        iw_mul_##C##_4(z3, z2, zv); \
        IW_BLEND4_ARR(lhs, 0x2u, Qx, Qy, NL); \
        IW_BLEND4_ARR(rhs, 0x2u, z2, z3, NL); \
        iw_mul_##C##_4(S, lhs, rhs); \
        IW_BLEND4_ARR(S, 0x4u, S, zv, NL); \
        IW_BLEND4_ARR(S, 0x8u, S, z2, NL); \
        have_d = (IS_A3); \
        X64_WIPE(z52); \
    } else { \
        IW_BLEND4_ARR(S, 0x2u, Qx, Qy, NL); \
        IW_LOAD_CONST4(tmp, iw_R_##C, NL); \
        IW_BLEND4_ARR(S, 0x4u, S, tmp, NL); \
        have_d = 0; \
    } \
    for (bi = (bitcount_t)(cols - 1); bi >= 0; --bi) { \
        const uint64_t *tbl = last_tbl; \
        bitcount_t col = (bitcount_t)(d - cols + bi); \
        if (bi < (bitcount_t)(cols - 1)) { \
            iw_##C##_dbln4(S, 1, have_d); \
            have_d = (IS_A3); \
        } else { \
            tbl -= tbl_words; \
            col = (bitcount_t)(col - cols); \
        } \
        for (; col >= 0; col = (bitcount_t)(col - cols), tbl -= tbl_words) { \
            iw_u64x4 eqm; \
            idx = comb_index(k_odd, col, d, total_bits, &neg); \
            SEL_U64_FN(p_buf, tbl, (uint32_t)uECC_COMB_PTS, (uint32_t)idx); \
            U64_TO_52(px52, p_buf); U64_TO_52(py52, p_buf + NW); \
            IW_PACK_4LANES(lhs, px52, py52, px52, py52, NL); \
            iw_mul_##C##_4(tmp, lhs, Fin); \
            IW_PERM4_ARR(Qx, tmp, 0x00, NL); \
            IW_PERM4_ARR(Qy, tmp, 0x55, NL); \
            { uint64_t ng_ = (uint64_t)neg; uECC_BARRIER_R(ng_); \
              iw_fe##NL##_cneg_4(Qy, Qy, iw_set1_4((uint64_t)0 - ng_), iw_p_##C); } \
            eqm = iw_##C##_madd4(S, Qx, Qy, have_d); \
            have_d = (IS_A3); \
            if (bi == 0) { \
                iw_u64x4 Sd[NL], em; \
                IW_BLEND4_ARR(Sd, 0x2u, Qx, Qy, NL); \
                IW_LOAD_CONST4(tmp, iw_R_##C, NL); \
                IW_BLEND4_ARR(Sd, 0x4u, Sd, tmp, NL); \
                iw_##C##_dbln4(Sd, 1, 0); \
                em = IW_PERM4(eqm, 0x00); \
                IW_SEL_MASK4_ARR(S, em, Sd, S, NL); \
            } \
        } \
    } \
    IW_PERM4_ARR(Qx, S, 0x00, NL); \
    IW_PERM4_ARR(Qy, S, 0x55, NL); \
    IW_PERM4_ARR(lhs, S, 0xAA, NL); \
    iw_##C##_finalize_affine(result, Qx, Qy, lhs, even, curve); \
    X64_WIPE(k_red); X64_WIPE(k_odd); X64_WIPE(p_buf); \
    X64_WIPE(px52); X64_WIPE(py52); X64_WIPE(S); X64_WIPE(Qx); X64_WIPE(Qy); X64_WIPE(lhs); \
    iw_wipe_ymm(); \
}
#else
#define IW_DEF_COMB_BODY(C, NL, NW, IS_A3, SEL_U64_FN, U64_TO_52, TBL_IS_SM)
#endif


/* ---------- 4. ECDSA Verify (YMM-only Shamir wMOF: wG=8 desktop window 0 at L6,
   curve->verify_G at L3-L5, or comb_G + wMOF when uECC_WEIER_VERIFY_COMB_REUSE=1) ---------- */
#if uECC_HAS_ECDSA && ((uECC_NEED_NON_GLV_VERIFY && (uECC_VERIFY_METHOD == 3)) || uECC_USE_VERIFY_RECOVERABLE_HALFSIZE)

#if uECC_SUPPORT_RECOVER_PUBKEY
    #define IW_STORE_RY(NL, U52_TO_U64, ry_, tmp_) do { \
        uint64_t _ry52[NL]; \
        IW_UNPACK_LANE4(_ry52, (tmp_), 1, NL); \
        U52_TO_U64((ry_), _ry52); \
    } while (0)
#else
    #define IW_STORE_RY(NL, U52_TO_U64, ry_, tmp_) ((void)0)
#endif

#if (uECC_COMB_TEETH == 5)
    #define IW_COMB5_BIT(k_, b0_, d_, col_, tb_) \
        | (((b0_) ^ comb_bit((k_), (bitcount_t)(4 * (d_) + (col_) + 1), (tb_))) << 3)
#else
    #define IW_COMB5_BIT(k_, b0_, d_, col_, tb_)
#endif

#define IW_VERIFY_ADD_PUB(C, NL, IS_A3, S_, z_zero_, nd_, hd_, Qxv_, Qyv_) do { \
    if (*(z_zero_)) { \
        IW_PERM4_ARR(tmp, (Qyv_), 0x00, NL); \
        IW_BLEND4_ARR((S_), 0x2u, (Qxv_), tmp, NL); \
        IW_LOAD_CONST4(tmp, iw_R_##C, NL); \
        IW_BLEND4_ARR((S_), 0x4u, (S_), tmp, NL); \
        *(z_zero_) = 0; \
        *(nd_) = 0; \
        *(hd_) = 0; \
    } else { \
        iw_u64x4 _eqm, _zchk; \
        if (*(nd_) > 0) { \
            iw_##C##_dbln4((S_), *(nd_), *(hd_)); \
            *(hd_) = (IS_A3); \
            *(nd_) = 0; \
        } \
        _eqm = iw_##C##_madd4((S_), (Qxv_), (Qyv_), *(hd_)); \
        *(hd_) = (IS_A3); \
        if (iw_lane0_4(_eqm) != 0ull) { \
            IW_PERM4_ARR(tmp, (Qyv_), 0x00, NL); \
            IW_BLEND4_ARR((S_), 0x2u, (Qxv_), tmp, NL); \
            IW_LOAD_CONST4(tmp, iw_R_##C, NL); \
            IW_BLEND4_ARR((S_), 0x4u, (S_), tmp, NL); \
            iw_##C##_dbln4((S_), 1, 0); \
            *(hd_) = (IS_A3); \
        } \
        IW_PERM4_ARR(tmp, (S_), 0xAA, NL); \
        _zchk = iw_fe##NL##_is_zero_4(tmp, iw_p_##C); \
        if (iw_lane0_4(_zchk) != 0ull) { \
            *(z_zero_) = 1; \
            *(hd_) = 0; \
        } \
    } \
} while (0)

#endif /* (uECC_NEED_NON_GLV_VERIFY && (uECC_VERIFY_METHOD == 3)) || uECC_USE_VERIFY_RECOVERABLE_HALFSIZE */

#if uECC_HAS_ECDSA && uECC_NEED_NON_GLV_VERIFY && (uECC_VERIFY_METHOD == 3)
#if (uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE) || !uECC_WEIER_VERIFY_COMB_REUSE
#if uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE
    #define IW_VER_G_TBL(DTBL_SYM) (DTBL_SYM)
    #define IW_VER_G_WIN 8
#else
    #define IW_VER_G_TBL(DTBL_SYM) ((const uint64_t *)curve->verify_G)
    #define IW_VER_G_WIN uECC_VERIFY_G_WINDOW
#endif
#define IW_VERIFY_LOOP_BODY(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, NBITS) \
    { \
        const uint64_t *tabG = IW_VER_G_TBL(DTBL_SYM); \
        uint64_t gx52[NL], gy52[NL]; \
        bitcount_t gpos = (NBITS), qpos = (NBITS); \
        int8_t gd, qd; \
        bitcount_t bpos; \
        int nd = 0, hd = 0; \
        gd = wmof_next(u1, &gpos, IW_VER_G_WIN, NW); \
        qd = wmof_next(u2, &qpos, uECC_VERIFY_Q_WINDOW, NW); \
        bpos = (gpos > qpos) ? gpos : qpos; \
        while (bpos >= 0) { \
            if (!z_zero) { ++nd; } \
            if (gpos == bpos) { \
                int neg = (gd < 0); \
                unsigned idx = (unsigned)((neg ? -gd : gd) >> 1); \
                const uint64_t *pt = tabG + (size_t)idx * (2u * NW); \
                U64_TO_52(gx52, pt); U64_TO_52(gy52, pt + NW); \
                IW_PACK_4LANES(lhs, gx52, gy52, gx52, gy52, NL); \
                iw_mul_##C##_4(tmp, lhs, FinG); \
                IW_PERM4_ARR(Qxv, tmp, 0x00, NL); \
                IW_PERM4_ARR(Qyv, tmp, 0x55, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                --gpos; \
                gd = wmof_next(u1, &gpos, IW_VER_G_WIN, NW); \
            } \
            if (qpos == bpos) { \
                int neg = (qd < 0); \
                unsigned idx = (unsigned)((neg ? -qd : qd) >> 1); \
                const uint64_t *pt = tabQ + (size_t)idx * (FE_STRIDE); \
                IW_PACK_L0_4(Qxv, pt, NL); \
                IW_PACK_L0_4(Qyv, pt + NL, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                --qpos; \
                qd = wmof_next(u2, &qpos, uECC_VERIFY_Q_WINDOW, NW); \
            } \
            --bpos; \
        } \
        if (!z_zero && nd > 0) { iw_##C##_dbln4(S, nd, hd); } \
    }
#else /* uECC_WEIER_VERIFY_COMB_REUSE at L3-L5 */
#define IW_VERIFY_LOOP_BODY(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, NBITS) \
    { \
        iw_u64x4 P1x[NL], P1y[NL], P1z[NL], P2x[NL], P2y[NL], P2z[NL]; \
        iw_u64x4 Rx[NL], Ry[NL], Rz[NL], zchk; \
        uint64_t u1_or = 0ull, u2_or = 0ull; \
        for (k = 0; k < NW; ++k) { u1_or |= u1[k]; u2_or |= u2[k]; } \
        if (u1_or == 0ull) { \
            IW_UNROLL(NL, P1x[i] = iw_set1_4(0ull); P1y[i] = iw_set1_4(0ull); P1z[i] = iw_set1_4(0ull);); \
        } else { \
            uint64_t k_odd[uECC_MAX_WORDS + 2]; \
            int u1_even = ((u1[0] & 1ull) == 0ull); \
            bitcount_t d = uECC_CURVE_COMB_D(curve); \
            bitcount_t total_bits = (bitcount_t)(d * uECC_COMB_TEETH); \
            bitcount_t cols = (bitcount_t)(d / uECC_COMB_TABLES); \
            unsigned tbl_words = (unsigned)uECC_COMB_PTS * (2u * NW); \
            const uint64_t *last_tbl = (const uint64_t *)curve->comb_G + (unsigned)(uECC_COMB_TABLES - 1) * tbl_words; \
            int p1_zero = 1, nd1 = 0, hd1 = 0; \
            bitcount_t ci; \
            if (u1_even) { uECC_vli_sub(k_odd, curve->n, u1, NW); } \
            else { for (k = 0; k < NW; ++k) { k_odd[k] = u1[k]; } } \
            for (k = NW; k < uECC_MAX_WORDS + 2u; ++k) { k_odd[k] = 0ull; } \
            for (ci = (bitcount_t)(cols - 1); ci >= 0; --ci) { \
                const uint64_t *tbl = last_tbl; \
                bitcount_t col = (bitcount_t)(d - cols + ci); \
                if (ci < (bitcount_t)(cols - 1)) { nd1 += 1; } \
                for (; col >= 0; col = (bitcount_t)(col - cols), tbl -= tbl_words) { \
                    uint8_t b0 = comb_bit(k_odd, (bitcount_t)(col + 1), total_bits); \
                    uint8_t b1 = comb_bit(k_odd, (bitcount_t)(d + col + 1), total_bits); \
                    uint8_t b2 = comb_bit(k_odd, (bitcount_t)(2 * d + col + 1), total_bits); \
                    uint8_t b3 = comb_bit(k_odd, (bitcount_t)(3 * d + col + 1), total_bits); \
                    uint8_t idx = (uint8_t)((b0 ^ b1) | ((b0 ^ b2) << 1) | ((b0 ^ b3) << 2) \
                        IW_COMB5_BIT(k_odd, b0, d, col, total_bits)); \
                    int neg = (int)(b0 ^ 1u); \
                    const uint64_t *pt = tbl + (size_t)idx * (2u * NW); \
                    uint64_t gx52[NL], gy52[NL]; \
                    U64_TO_52(gx52, pt); U64_TO_52(gy52, pt + NW); \
                    IW_PACK_4LANES(lhs, gx52, gy52, gx52, gy52, NL); \
                    iw_mul_##C##_4(tmp, lhs, FinG); \
                    IW_PERM4_ARR(Qxv, tmp, 0x00, NL); \
                    IW_PERM4_ARR(Qyv, tmp, 0x55, NL); \
                    if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                    IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &p1_zero, &nd1, &hd1, Qxv, Qyv); \
                } \
            } \
            if (p1_zero) { \
                IW_UNROLL(NL, P1x[i] = iw_set1_4(0ull); P1y[i] = iw_set1_4(0ull); P1z[i] = iw_set1_4(0ull);); \
            } else { \
                IW_PERM4_ARR(P1x, S, 0x00, NL); \
                IW_PERM4_ARR(P1y, S, 0x55, NL); \
                IW_PERM4_ARR(P1z, S, 0xAA, NL); \
                if (u1_even) { \
                    iw_u64x4 Rv[NL]; \
                    IW_LOAD_CONST4(Rv, iw_R_##C, NL); \
                    iw_mul_##C##_4(P1y, P1y, Rv); \
                    iw_fe##NL##_cneg_4(P1y, P1y, iw_set1_4(~0ull), iw_p_##C); \
                } \
            } \
        } \
        if (u2_or == 0ull) { \
            IW_UNROLL(NL, P2x[i] = iw_set1_4(0ull); P2y[i] = iw_set1_4(0ull); P2z[i] = iw_set1_4(0ull);); \
        } else { \
            bitcount_t qpos = (NBITS); \
            int8_t qd = wmof_next(u2, &qpos, uECC_VERIFY_Q_WINDOW, NW); \
            bitcount_t bi = qpos; \
            int p2_zero = 1, nd2 = 0, hd2 = 0; \
            while (bi >= 0) { \
                int neg = (qd < 0); \
                unsigned idx = (unsigned)((neg ? -qd : qd) >> 1); \
                const uint64_t *pt = tabQ + (size_t)idx * (FE_STRIDE); \
                IW_PACK_L0_4(Qxv, pt, NL); \
                IW_PACK_L0_4(Qyv, pt + NL, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &p2_zero, &nd2, &hd2, Qxv, Qyv); \
                --qpos; \
                qd = wmof_next(u2, &qpos, uECC_VERIFY_Q_WINDOW, NW); \
                if (qpos < 0) { \
                    if (!p2_zero && bi > 0) { iw_##C##_dbln4(S, (int)bi, hd2); } \
                    break; \
                } \
                nd2 = (int)(bi - qpos); \
                bi = qpos; \
            } \
            if (p2_zero) { \
                IW_UNROLL(NL, P2x[i] = iw_set1_4(0ull); P2y[i] = iw_set1_4(0ull); P2z[i] = iw_set1_4(0ull);); \
            } else { \
                IW_PERM4_ARR(P2x, S, 0x00, NL); \
                IW_PERM4_ARR(P2y, S, 0x55, NL); \
                IW_PERM4_ARR(P2z, S, 0xAA, NL); \
            } \
        } \
        iw_##C##_jac_add_complete4(Rx, Ry, Rz, P1x, P1y, P1z, P2x, P2y, P2z); \
        IW_UNROLL(NL, S[i] = IW_BLEND4(0x4u, IW_BLEND4(0x2u, Rx[i], IW_PERM4(Ry[i], 0x00)), IW_PERM4(Rz[i], 0x00));); \
        zchk = iw_fe##NL##_is_zero_4(Rz, iw_p_##C); \
        z_zero = (iw_lane0_4(zchk) != 0ull); \
    }
#endif

#define IW_DEF_VERIFY_BODY(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, U52_TO_U64, DTBL_SYM, DTBL_W, DTBL_TOP, NBITS, TBL_IS_SM) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static int x64_ifma_verify_##C(uECC_word_t *rx, uECC_RY_PARAM uECC_word_t *z, \
                               const uECC_word_t *u1, const uECC_word_t *u2, \
                               const uECC_word_t *Q, uECC_Curve curve) { \
    iw_u64x4 S[NL], Qxv[NL], Qyv[NL], Fin4[NL], FinG[NL], Fout4[NL], lhs[NL], tmp[NL]; \
    uint64_t tabQ[16 * (FE_STRIDE)] __attribute__((aligned(32))); \
    uint64_t qx52[NL], qy52[NL], rx52[NL], rz52[NL]; \
    int is_mont = IW_CURVE_IS_MONT(curve); \
    int z_zero = 1; \
    unsigned k; \
    (void)FinG; (void)k; \
    IW_LOAD_CONST4(Fin4, is_mont ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    IW_LOAD_CONST4(FinG, (TBL_IS_SM) ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    U64_TO_52(qx52, Q); \
    U64_TO_52(qy52, Q + NW); \
    IW_PACK_4LANES(lhs, qx52, qy52, qx52, qy52, NL); \
    iw_mul_##C##_4(tmp, lhs, Fin4); \
    IW_UNPACK_LANE4(qx52, tmp, 0, NL); \
    IW_UNPACK_LANE4(qy52, tmp, 1, NL); \
    if (!iw_##C##_precomp_coz(tabQ, qx52, qy52, (1u << (uECC_VERIFY_Q_WINDOW - 2)), 1, curve)) { \
        return 0; \
    } \
    IW_VERIFY_LOOP_##C(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, NBITS) \
    if (z_zero) { for (k = 0; k < NW; ++k) { z[k] = 0ull; } return 1; } \
    IW_LOAD_CONST4(Fout4, is_mont ? iw_Fto_sm_##C : IW_ONE_CONST(NL), NL); \
    iw_mul_##C##_4(tmp, S, Fout4); \
    iw_fe##NL##_canon_4(tmp, tmp, iw_p_##C); \
    IW_UNPACK_LANE4(rx52, tmp, 0, NL); \
    IW_UNPACK_LANE4(rz52, tmp, 2, NL); \
    U52_TO_U64(rx, rx52); \
    U52_TO_U64(z, rz52); \
    IW_STORE_RY(NL, U52_TO_U64, ry, tmp); \
    return 1; \
}
#else
#define IW_DEF_VERIFY_BODY(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, U52_TO_U64, DTBL_SYM, DTBL_W, DTBL_TOP, NBITS, TBL_IS_SM)
#endif /* uECC_NEED_NON_GLV_VERIFY && (uECC_VERIFY_METHOD == 3) */

#if uECC_USE_VERIFY_RECOVERABLE_HALFSIZE
#if uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE
#define IW_VERIFY_HALFSIZE_LOOP(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, DTBL_W) \
    { \
        bitcount_t qpos = uECC_vli_numBits(v1, (NW)); \
        bitcount_t rpos = uECC_vli_numBits(v0, (NW)); \
        int8_t qd = wmof_next(v1, &qpos, 4, (NW)); \
        int8_t rd = wmof_next(v0, &rpos, 4, (NW)); \
        bitcount_t bpos = smax(qpos, rpos); \
        int nd = 0, hd = 0; \
        while (bpos >= 0) { \
            bitcount_t next = smax(qpos, rpos); \
            if (next < 0) { \
                if (!z_zero) { iw_##C##_dbln4(S, (int)(bpos + 1), hd); } \
                break; \
            } \
            nd += (int)(bpos - next + 1); \
            bpos = next; \
            if (bpos == qpos) { \
                int neg = (qd < 0); \
                unsigned idx = (unsigned)((neg ? -qd : qd) >> 1); \
                const uint64_t *pt = tabQ + (size_t)idx * (FE_STRIDE); \
                IW_PACK_L0_4(Qxv, pt, NL); \
                IW_PACK_L0_4(Qyv, pt + NL, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                --qpos; \
                qd = wmof_next(v1, &qpos, 4, (NW)); \
            } \
            if (bpos == rpos) { \
                int neg = (rd < 0); \
                unsigned idx = (unsigned)((neg ? -rd : rd) >> 1); \
                const uint64_t *pt = tabR + (size_t)idx * (FE_STRIDE); \
                IW_PACK_L0_4(Qxv, pt, NL); \
                IW_PACK_L0_4(Qyv, pt + NL, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                --rpos; \
                rd = wmof_next(v0, &rpos, 4, (NW)); \
            } \
            --bpos; \
        } \
        if (w_nz) { \
            uint32_t j; \
            hd = 0; \
            for (j = 0u; j < (DTBL_W); ++j) { \
                unsigned b0 = j * 7u + 1u; \
                unsigned wi = b0 >> 6; \
                unsigned sh = b0 & 63u; \
                uint64_t wv = (wi < (NW)) ? (w[wi] >> sh) : 0ull; \
                uint8_t raw, c_next, raw_neg, idx; \
                const uint64_t *pt; \
                uint64_t gx52[NL], gy52[NL]; \
                if (sh > 58u && (wi + 1u) < (NW)) { \
                    wv |= w[wi + 1u] << (64u - sh); \
                } \
                raw = (uint8_t)(wv & 63u); \
                if (j == (DTBL_W) - 1u) { \
                    c_next = 1u; \
                } else { \
                    unsigned bc = (j + 1u) * 7u; \
                    c_next = (uint8_t)((w[bc >> 6] >> (bc & 63u)) & 1u); \
                } \
                raw_neg = (uint8_t)(c_next ^ 1u); \
                idx = (uint8_t)(raw ^ ((uint8_t)(0u - raw_neg) & 63u)); \
                pt = (DTBL_SYM) + ((size_t)j * 64u + (size_t)idx) * (2u * (NW)); \
                U64_TO_52(gx52, pt); \
                U64_TO_52(gy52, pt + (NW)); \
                IW_PACK_4LANES(lhs, gx52, gy52, gx52, gy52, NL); \
                iw_mul_##C##_4(tmp, lhs, FinG); \
                IW_PERM4_ARR(Qxv, tmp, 0x00, NL); \
                IW_PERM4_ARR(Qyv, tmp, 0x55, NL); \
                if ((raw_neg ^ (uint8_t)w_even) != 0u) { \
                    iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); \
                } \
                nd = 0; \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
            } \
        } \
    }
#else
#define IW_VERIFY_HALFSIZE_LOOP(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, DTBL_W) \
    { \
        bitcount_t d = uECC_CURVE_COMB_D(curve); \
        bitcount_t cols = (bitcount_t)(d / uECC_COMB_TABLES); \
        unsigned tbl_words = (unsigned)uECC_COMB_PTS * (2u * (NW)); \
        bitcount_t qpos = uECC_vli_numBits(v1, (NW)); \
        bitcount_t rpos = uECC_vli_numBits(v0, (NW)); \
        int8_t qd = wmof_next(v1, &qpos, 4, (NW)); \
        int8_t rd = wmof_next(v0, &rpos, 4, (NW)); \
        bitcount_t bi = smax(w_nz ? (bitcount_t)(cols - 1) : (bitcount_t)-1, smax(qpos, rpos)); \
        int nd = 0, hd = 0; \
        while (bi >= 0) { \
            bitcount_t gnext = w_nz ? ((bi < cols) ? bi : (bitcount_t)(cols - 1)) : (bitcount_t)-1; \
            bitcount_t next = smax(gnext, smax(qpos, rpos)); \
            if (next < 0) { \
                if (!z_zero) { iw_##C##_dbln4(S, (int)(bi + 1), hd); } \
                break; \
            } \
            nd += (int)(bi - next + 1); \
            bi = next; \
            if (w_nz && bi < cols) { \
                const uint64_t *tbl = (const uint64_t *)curve->comb_G; \
                bitcount_t col; \
                for (col = bi; col < d; col = (bitcount_t)(col + cols), tbl += tbl_words) { \
                    uint8_t dig = verify_comb_digit(w, col, d, (NW)); \
                    int neg = ((dig & 0x80u) != 0) ^ w_even; \
                    const uint64_t *pt = tbl + (size_t)(dig & 0x7fu) * (2u * (NW)); \
                    uint64_t gx52[NL], gy52[NL]; \
                    U64_TO_52(gx52, pt); \
                    U64_TO_52(gy52, pt + (NW)); \
                    IW_PACK_4LANES(lhs, gx52, gy52, gx52, gy52, NL); \
                    iw_mul_##C##_4(tmp, lhs, FinG); \
                    IW_PERM4_ARR(Qxv, tmp, 0x00, NL); \
                    IW_PERM4_ARR(Qyv, tmp, 0x55, NL); \
                    if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                    IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                } \
            } \
            if (bi == qpos) { \
                int neg = (qd < 0); \
                unsigned idx = (unsigned)((neg ? -qd : qd) >> 1); \
                const uint64_t *pt = tabQ + (size_t)idx * (FE_STRIDE); \
                IW_PACK_L0_4(Qxv, pt, NL); \
                IW_PACK_L0_4(Qyv, pt + NL, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                --qpos; \
                qd = wmof_next(v1, &qpos, 4, (NW)); \
            } \
            if (bi == rpos) { \
                int neg = (rd < 0); \
                unsigned idx = (unsigned)((neg ? -rd : rd) >> 1); \
                const uint64_t *pt = tabR + (size_t)idx * (FE_STRIDE); \
                IW_PACK_L0_4(Qxv, pt, NL); \
                IW_PACK_L0_4(Qyv, pt + NL, NL); \
                if (neg) { iw_fe##NL##_cneg_4(Qyv, Qyv, iw_set1_4(~0ull), iw_p_##C); } \
                IW_VERIFY_ADD_PUB(C, NL, IS_A3, S, &z_zero, &nd, &hd, Qxv, Qyv); \
                --rpos; \
                rd = wmof_next(v0, &rpos, 4, (NW)); \
            } \
            --bi; \
        } \
    }
#endif

#define IW_DEF_VERIFY_HALFSIZE_BODY(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, DTBL_W, TBL_IS_SM) \
IW_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA \
static int x64_ifma_verify_halfsize_##C(uECC_word_t *w, \
                                        const uECC_word_t *v1, \
                                        const uECC_word_t *v0, \
                                        const uECC_word_t *Q, \
                                        const uECC_word_t *R, \
                                        uECC_Curve curve) { \
    iw_u64x4 S[NL], Qxv[NL], Qyv[NL], Fin4[NL], FinG[NL], lhs[NL], tmp[NL]; \
    uint64_t tabQ[4 * (FE_STRIDE)] __attribute__((aligned(32))); \
    uint64_t tabR[4 * (FE_STRIDE)] __attribute__((aligned(32))); \
    uint64_t qx52[NL], qy52[NL], rx52[NL], ry52[NL]; \
    int is_mont = IW_CURVE_IS_MONT(curve); \
    int w_nz = !uECC_vli_isZero(w, (NW)); \
    int w_even = 0; \
    int z_zero = 1; \
    IW_LOAD_CONST4(Fin4, is_mont ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    IW_LOAD_CONST4(FinG, (TBL_IS_SM) ? iw_Ffrom_sm_##C : iw_R2_##C, NL); \
    U64_TO_52(qx52, Q); \
    U64_TO_52(qy52, Q + (NW)); \
    U64_TO_52(rx52, R); \
    U64_TO_52(ry52, R + (NW)); \
    IW_PACK_4LANES(lhs, qx52, qy52, rx52, ry52, NL); \
    iw_mul_##C##_4(tmp, lhs, Fin4); \
    IW_UNPACK_LANE4(qx52, tmp, 0, NL); \
    IW_UNPACK_LANE4(qy52, tmp, 1, NL); \
    IW_UNPACK_LANE4(rx52, tmp, 2, NL); \
    IW_UNPACK_LANE4(ry52, tmp, 3, NL); \
    if (!iw_##C##_precomp_coz(tabQ, qx52, qy52, 4u, 1, curve) || \
        !iw_##C##_precomp_coz(tabR, rx52, ry52, 4u, 1, curve)) { \
        return 0; \
    } \
    if (w_nz && !(w[0] & 1ull)) { \
        w_even = 1; \
        uECC_vli_sub(w, curve->n, w, (NW)); \
    } \
    IW_VERIFY_HALFSIZE_LOOP(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, DTBL_W) \
    return z_zero; \
}
#else
#define IW_DEF_VERIFY_HALFSIZE_BODY(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, DTBL_W, TBL_IS_SM)
#endif /* uECC_USE_VERIFY_RECOVERABLE_HALFSIZE */


#define IW_DEF_CURVE_ENGINE(C, NL, NW, IS_A3, SEL_DTBL_FN, SEL_COMB_FN, SEL_FE_FN, FE_STRIDE, \
                            U64_TO_52, U52_TO_U64, DTBL_SYM, DTBL_W, DTBL_TOP, NBITS, WIN_W, TBL_IS_SM) \
    IW_DEF_MADD4_##NL(C) \
    IW_DEF_MADD8_##NL(C) \
    IW_DEF_AUX_KERNELS(C, NL, NW, FE_STRIDE, U64_TO_52, U52_TO_U64) \
    IW_DEF_PRECOMP_COZ(C, NL, NW, FE_STRIDE, U64_TO_52, U52_TO_U64) \
    IW_DEF_DESKTOP_##C(C, NL, NW, SEL_DTBL_FN, U64_TO_52, DTBL_SYM, DTBL_W, DTBL_TOP, TBL_IS_SM) \
    IW_DEF_WINDOWED_##C(C, NL, NW, IS_A3, SEL_FE_FN, FE_STRIDE, U64_TO_52, NBITS, WIN_W) \
    IW_DEF_COMB_##C(C, NL, NW, IS_A3, SEL_COMB_FN, U64_TO_52, TBL_IS_SM) \
    IW_DEF_VERIFY_##C(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, U52_TO_U64, DTBL_SYM, DTBL_W, DTBL_TOP, NBITS, TBL_IS_SM) \
    IW_DEF_VERIFY_HALFSIZE_##C(C, NL, NW, IS_A3, FE_STRIDE, U64_TO_52, DTBL_SYM, DTBL_W, TBL_IS_SM)

/* 256-bit curves: scalar 4x64 BMI2+ADX beats single-lane 5x52 IFMA on ECDH,
   L5 Comb, and Verify, while 8-way zmm IFMA beats scalar ADX by -18% to -35%
   on L6 Desktop fixed-base KeyGen & Sign! Instantiate Desktop-only for 256-bit
   so there are ZERO regressions and ZERO L5 code bloat on 256-bit curves. */
#define IW_DEF_DESKTOP_ONLY_ENGINE(C, NL, NW, SEL_DTBL_FN, U64_TO_52, U52_TO_U64, DTBL_SYM, DTBL_W, DTBL_TOP, TBL_IS_SM) \
    IW_DEF_MADD8_##NL(C) \
    IW_DEF_AUX_KERNELS(C, NL, NW, 12u, U64_TO_52, U52_TO_U64) \
    IW_DEF_DESKTOP_BODY(C, NL, NW, SEL_DTBL_FN, U64_TO_52, DTBL_SYM, DTBL_W, DTBL_TOP, TBL_IS_SM)

/* ============================================================================
   Instantiate Engines for Enabled Curves
   ============================================================================ */

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif

#if uECC_SUPPORTS_secp384r1
#define IW_DEF_DESKTOP_secp384r1  IW_DEF_DESKTOP_BODY
#define IW_DEF_WINDOWED_secp384r1 IW_DEF_WINDOWED_BODY
#define IW_DEF_COMB_secp384r1     IW_DEF_COMB_BODY
#define IW_DEF_VERIFY_secp384r1   IW_DEF_VERIFY_BODY
#define IW_DEF_VERIFY_HALFSIZE_secp384r1 IW_DEF_VERIFY_HALFSIZE_BODY
#define IW_VERIFY_LOOP_secp384r1  IW_VERIFY_LOOP_BODY
IW_DEF_DBL_A3_8(secp384r1)
IW_DEF_CURVE_ENGINE(secp384r1, 8, 6, 1, iw_ct_sel_96b, iw_ct_sel_96b, iw_ct_sel_128b_ymm, 16u,
                    iw_u64_to_u52_8, iw_u52_to_u64_8,
                    x64_dtbl_secp384r1, uECC_X64_DTBL_W_secp384r1, uECC_X64_DTBL_TOP_secp384r1,
                    384, 5, 0)
#endif

#if uECC_SUPPORTS_brainpoolP384r1
#define IW_DEF_DESKTOP_brainpoolP384r1  IW_DEF_DESKTOP_BODY
#define IW_DEF_WINDOWED_brainpoolP384r1 IW_DEF_WINDOWED_BODY
#define IW_DEF_COMB_brainpoolP384r1     IW_DEF_COMB_BODY
#define IW_DEF_VERIFY_brainpoolP384r1   IW_DEF_VERIFY_BODY
#define IW_DEF_VERIFY_HALFSIZE_brainpoolP384r1 IW_DEF_VERIFY_HALFSIZE_BODY
#define IW_VERIFY_LOOP_brainpoolP384r1  IW_VERIFY_LOOP_BODY
IW_DEF_DBL_A3_8(brainpoolP384r1)
IW_DEF_CURVE_ENGINE(brainpoolP384r1, 8, 6, 1, iw_ct_sel_96b, iw_ct_sel_96b, iw_ct_sel_128b_ymm, 16u,
                    iw_u64_to_u52_8, iw_u52_to_u64_8,
                    x64_dtbl_brainpoolP384r1, uECC_X64_DTBL_W_brainpoolP384r1, uECC_X64_DTBL_TOP_brainpoolP384r1,
                    384, 5, (uECC_USE_BRAINPOOL_MONT && !uECC_USE_UNIFIED_MONT))
#endif

#if uECC_SUPPORTS_secp256r1 && uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE && uECC_USE_P256_MONT
IW_DEF_DBL_A3_5(secp256r1)
IW_DEF_DESKTOP_ONLY_ENGINE(secp256r1, 5, 4, iw_ct_sel_64b,
                           iw_u64_to_u52_5, iw_u52_to_u64_5,
                           x64_dtbl_secp256r1, uECC_X64_DTBL_W_secp256r1, uECC_X64_DTBL_TOP_secp256r1,
                           (uECC_USE_P256_MONT && !uECC_USE_UNIFIED_MONT))
#endif

#if uECC_SUPPORTS_brainpoolP256r1 && uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE
IW_DEF_DBL_A3_5(brainpoolP256r1)
IW_DEF_DESKTOP_ONLY_ENGINE(brainpoolP256r1, 5, 4, iw_ct_sel_64b,
                           iw_u64_to_u52_5, iw_u52_to_u64_5,
                           x64_dtbl_brainpoolP256r1, uECC_X64_DTBL_W_brainpoolP256r1, uECC_X64_DTBL_TOP_brainpoolP256r1,
                           (uECC_USE_BRAINPOOL_MONT && !uECC_USE_UNIFIED_MONT))
#endif

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

/* ============================================================================
   Curve Dispatch Wrappers (called behind uECC_X64_HAS_IFMA() runtime check)
   ============================================================================ */

#define IW_IS_BP384(curve) (uECC_IS_BRAINPOOL(curve) && (uECC_CURVE_NUM_WORDS(curve) == 6))
#define IW_IS_BP256(curve) (uECC_IS_BRAINPOOL(curve) && (uECC_CURVE_NUM_WORDS(curve) == 4))

#if uECC_X64_DESKTOP_TABLES && uECC_WEIER_DESKTOP_ACTIVE
uECC_MAYBE_UNUSED
static int x64_ifma_mult_G_desktop(uECC_word_t *result,
                                   const uECC_word_t *scalar,
                                   const uECC_word_t *initial_Z,
                                   uECC_Curve curve) {
#if uECC_SUPPORTS_secp384r1
    if (uECC_IS_SECP384R1(curve)) {
        x64_ifma_mult_G_desktop_secp384r1(result, scalar, initial_Z, curve);
        return 1;
    }
#endif
#if uECC_SUPPORTS_brainpoolP384r1
    if (IW_IS_BP384(curve)) {
        x64_ifma_mult_G_desktop_brainpoolP384r1(result, scalar, initial_Z, curve);
        return 1;
    }
#endif
#if uECC_SUPPORTS_secp256r1 && uECC_USE_P256_MONT
    if (uECC_IS_SECP256R1(curve)) {
        x64_ifma_mult_G_desktop_secp256r1(result, scalar, initial_Z, curve);
        return 1;
    }
#endif
#if uECC_SUPPORTS_brainpoolP256r1
    if (IW_IS_BP256(curve)) {
        x64_ifma_mult_G_desktop_brainpoolP256r1(result, scalar, initial_Z, curve);
        return 1;
    }
#endif
    (void)result; (void)scalar; (void)initial_Z; (void)curve;
    return 0;
}
#endif

#if uECC_MULT_WINDOW
uECC_MAYBE_UNUSED
static int x64_ifma_mult_windowed(uECC_word_t *result,
                                  const uECC_word_t *point,
                                  const uECC_word_t *scalar,
                                  const uECC_word_t *initial_Z,
                                  uECC_Curve curve) {
#if uECC_SUPPORTS_secp384r1
    if (uECC_IS_SECP384R1(curve)) {
        x64_ifma_mult_windowed_secp384r1(result, point, scalar, initial_Z, curve);
        return 1;
    }
#endif
#if uECC_SUPPORTS_brainpoolP384r1
    if (IW_IS_BP384(curve)) {
        x64_ifma_mult_windowed_brainpoolP384r1(result, point, scalar, initial_Z, curve);
        return 1;
    }
#endif
    (void)result; (void)point; (void)scalar; (void)initial_Z; (void)curve;
    return 0;
}
#endif

#if defined(uECC_IFMA_COMB_ACTIVE) && uECC_IFMA_COMB_ACTIVE
uECC_MAYBE_UNUSED
static int x64_ifma_mult_comb_G(uECC_word_t *result,
                                const uECC_word_t *scalar,
                                const uECC_word_t *initial_Z,
                                uECC_Curve curve) {
#if uECC_SUPPORTS_secp384r1
    if (uECC_IS_SECP384R1(curve)) {
        x64_ifma_mult_comb_G_secp384r1(result, scalar, initial_Z, curve);
        return 1;
    }
#endif
#if uECC_SUPPORTS_brainpoolP384r1
    if (IW_IS_BP384(curve)) {
        x64_ifma_mult_comb_G_brainpoolP384r1(result, scalar, initial_Z, curve);
        return 1;
    }
#endif
    (void)result; (void)scalar; (void)initial_Z; (void)curve;
    return 0;
}
#endif

#if uECC_HAS_ECDSA && uECC_NEED_NON_GLV_VERIFY && (uECC_VERIFY_METHOD == 3)
uECC_MAYBE_UNUSED
static int x64_ifma_verify_wmof(int *handled,
                                uECC_word_t *rx,
                                uECC_RY_PARAM
                                uECC_word_t *z,
                                const uECC_word_t *u1,
                                const uECC_word_t *u2,
                                const uECC_word_t *Q,
                                uECC_Curve curve) {
#if uECC_SUPPORTS_secp384r1
    if (uECC_IS_SECP384R1(curve)) {
        *handled = 1;
        return x64_ifma_verify_secp384r1(rx, uECC_RY_ARG(ry) z, u1, u2, Q, curve);
    }
#endif
#if uECC_SUPPORTS_brainpoolP384r1
    if (IW_IS_BP384(curve)) {
        *handled = 1;
        return x64_ifma_verify_brainpoolP384r1(rx, uECC_RY_ARG(ry) z, u1, u2, Q, curve);
    }
#endif
    *handled = 0;
    (void)rx; (void)z; (void)u1; (void)u2; (void)Q; (void)curve;
#if uECC_SUPPORT_RECOVER_PUBKEY
    (void)ry;
#endif
    return 0;
}
#endif

#if uECC_USE_VERIFY_RECOVERABLE_HALFSIZE
uECC_MAYBE_UNUSED
static int x64_ifma_verify_halfsize(int *handled,
                                    uECC_word_t *w,
                                    const uECC_word_t *v1,
                                    const uECC_word_t *v0,
                                    const uECC_word_t *Q,
                                    const uECC_word_t *R,
                                    uECC_Curve curve) {
#if uECC_SUPPORTS_secp384r1
    if (uECC_IS_SECP384R1(curve)) {
        *handled = 1;
        return x64_ifma_verify_halfsize_secp384r1(w, v1, v0, Q, R, curve);
    }
#endif
#if uECC_SUPPORTS_brainpoolP384r1
    if (IW_IS_BP384(curve)) {
        *handled = 1;
        return x64_ifma_verify_halfsize_brainpoolP384r1(w, v1, v0, Q, R, curve);
    }
#endif
    *handled = 0;
    (void)w; (void)v1; (void)v0; (void)Q; (void)R; (void)curve;
    return 0;
}
#endif /* uECC_USE_VERIFY_RECOVERABLE_HALFSIZE */

#endif /* uECC_ACTIVE_X64_IFMA_WEIER */
#endif /* _UECC_ASM_X64_IFMA_WEIER_H_ */
