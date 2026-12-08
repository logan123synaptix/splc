/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* All-ASM register-resident x86-64 secp256r1 (Montgomery domain) point engine
   and constant-time 64-byte table scanners (AVX-512 zmm / AVX2 ymm / SSE2 xmm).

   Design goals:
   - Single top-level CPUID dispatch per scalar multiplication or verification
     (x64_p256_get_engine() + x64_p256_get_sel_64b()), eliminating per-field-op
     dispatch overhead inside point loops.
   - Register-resident field arithmetic (accumulator in r8..r11, p3 in rbx,
     workspace pointer in rdi) with interleaved data-independent operation pairs
     and local-label SQR/MUL/MONT_REDUCE subroutines inside one uECC_NOINLINE
     engine per ISA (BMI2+ADX and baseline mulq/addq/adcq).
   - Single register input ("D"(ws)) and zero touch of rbp so the engine compiles
     cleanly at -O0..-O3/-Os, -fPIC, -fno-omit-frame-pointer, C99, and C++11.
   - Subtracts/restores 128 bytes on rsp around internal call/ret pairs so the
     System V AMD64 red zone is never clobbered.
   - 100% constant-time: zero secret-dependent branches or memory accesses
     (op and n_dbl are always public control values). */

#ifndef _UECC_ASM_X64_P256_POINT_H_
#define _UECC_ASM_X64_P256_POINT_H_

#if uECC_USE_X64_P256_POINT_ASM

/* Public engine opcodes (never secret). */
#define X64_P256_OP_DBL_N       0ull /* n_dbl doublings on (X, Y, Z) */
#define X64_P256_OP_DBL_MADD    1ull /* n_dbl doublings + madd(Qx, Qy); sets hs_or */
#define X64_P256_OP_APPLY_ZMUL  2ull /* X *= Z^2, Y *= Z^3; if (n_dbl) Z *= Qx */
#define X64_P256_OP_COZ_STEP    3ull /* T0 = Qx - X; Z *= T0; XYcZ_add((X,Y),(Qx,Qy)) */
#define X64_P256_OP_FROM_MONT   4ull /* X = mont_red(X), Y = mont_red(Y) */

/* Fixed-offset workspace passed via rdi. Qx/Qy sit at offset 256 (64-byte aligned
   when ws is 64-byte aligned) and X/Y sit contiguously at offset 0 for direct
   64-byte SIMD table-select stores. */
typedef struct {
    uint64_t X[4];     /*   0 */
    uint64_t Y[4];     /*  32 */
    uint64_t Z[4];     /*  64 */
    uint64_t T0[4];    /*  96 */
    uint64_t T1[4];    /* 128 */
    uint64_t T2[4];    /* 160 */
    uint64_t T3[4];    /* 192 */
    uint64_t T4[4];    /* 224 */
    uint64_t Qx[4];    /* 256 */
    uint64_t Qy[4];    /* 288 */
    uint64_t n_dbl;    /* 320 */
    uint64_t op;       /* 328 */
    uint64_t hs_or;    /* 336 */
    uint64_t pad;      /* 344 */
} x64_p256_ws;

typedef void (*x64_p256_engine_fn_t)(x64_p256_ws *);
typedef void (*x64_p256_sel_fn_t)(uint64_t *, const uint64_t *, uint32_t, uint32_t);

/* R = 2^256 mod p256 (Montgomery representation of 1). */
static const uint64_t x64_p256_mont_one[4] = {
    0x0000000000000001ull,
    0xFFFFFFFF00000000ull,
    0xFFFFFFFFFFFFFFFFull,
    0x00000000FFFFFFFEull
};

/* Constant-time all-ones mask iff v == 0. */
uECC_INLINE uECC_MAYBE_UNUSED uint64_t x64_p256_is_zero_mask(uint64_t v) {
    uint64_t mask = (uint64_t)(ct_is_nonzero_bit(v) - (uint64_t)1u);
    uECC_BARRIER_R(mask);
    return mask;
}

/* Constant-time conditional negation modulo p256: if (neg != 0 && y != 0) y = p256 - y. */
uECC_INLINE uECC_MAYBE_UNUSED void x64_p256_cneg_y(uint64_t *y, uint64_t neg) {
    uint64_t y0 = y[0], y1 = y[1], y2 = y[2], y3 = y[3];
    uint64_t nz = y0 | y1 | y2 | y3;
    uint64_t mask = (uint64_t)0 - (ct_is_nonzero_bit(neg) & ct_is_nonzero_bit(nz));
    uint64_t d0, d1, d2, d3;
    uECC_BARRIER_R(mask);
    __asm__ volatile (
        "movq    $-1, %[d0]\n\t"
        "movl    $0xFFFFFFFF, %k[d1]\n\t"
        "xorl    %k[d2], %k[d2]\n\t"
        "movabsq $0xFFFFFFFF00000001, %[d3]\n\t"
        "subq    %[y0], %[d0]\n\t"
        "sbbq    %[y1], %[d1]\n\t"
        "sbbq    %[y2], %[d2]\n\t"
        "sbbq    %[y3], %[d3]\n\t"
        "testq   %[m], %[m]\n\t"
        "cmovnzq %[d0], %[y0]\n\t"
        "cmovnzq %[d1], %[y1]\n\t"
        "cmovnzq %[d2], %[y2]\n\t"
        "cmovnzq %[d3], %[y3]\n\t"
        : [y0] "+&r"(y0), [y1] "+&r"(y1), [y2] "+&r"(y2), [y3] "+&r"(y3),
          [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2), [d3] "=&r"(d3)
        : [m] "r"(mask)
        : "cc"
    );
    y[0] = y0; y[1] = y1; y[2] = y2; y[3] = y3;
}

/* Public conditional negation modulo p256 (for ECDSA verification). */
uECC_INLINE uECC_MAYBE_UNUSED void x64_p256_neg_y_pub(uint64_t *y, int neg) {
    if (neg && (y[0] | y[1] | y[2] | y[3])) {
        uint64_t y0 = y[0], y1 = y[1], y2 = y[2], y3 = y[3];
        uint64_t d0, d1, d2, d3;
        __asm__ volatile (
            "movq    $-1, %[d0]\n\t"
            "movl    $0xFFFFFFFF, %k[d1]\n\t"
            "xorl    %k[d2], %k[d2]\n\t"
            "movabsq $0xFFFFFFFF00000001, %[d3]\n\t"
            "subq    %[y0], %[d0]\n\t"
            "sbbq    %[y1], %[d1]\n\t"
            "sbbq    %[y2], %[d2]\n\t"
            "sbbq    %[y3], %[d3]\n\t"
            : [d0] "=&r"(d0), [d1] "=&r"(d1), [d2] "=&r"(d2), [d3] "=&r"(d3)
            : [y0] "r"(y0), [y1] "r"(y1), [y2] "r"(y2), [y3] "r"(y3)
            : "cc"
        );
        y[0] = d0; y[1] = d1; y[2] = d2; y[3] = d3;
    }
}

/* ============================================================================
   Constant-time 64-byte affine point scanners (unconditional linear loads)
   ============================================================================ */

#if uECC_X64_CAN_IFMA
uECC_CT_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_IFMA
static void x64_p256_sel_64b_zmm(uint64_t *out,
                                 const uint64_t *tbl,
                                 uint32_t count,
                                 uint32_t idx) {
    uint64_t target = (uint64_t)idx;
    uint64_t one = 1ull;
    const uint64_t *p = tbl;
    uint32_t n = count;
    __asm__ volatile (
        "vpxorq       %%zmm0, %%zmm0, %%zmm0\n\t"
        "vpbroadcastq %[tgt], %%zmm2\n\t"
        "vpxorq       %%zmm3, %%zmm3, %%zmm3\n\t"
        "vpbroadcastq %[one], %%zmm4\n\t"
        ".Lp256_zmm_%=:\n\t"
        "vmovdqu64    0(%[p]), %%zmm1\n\t"
        "vpcmpeqq     %%zmm2, %%zmm3, %%k1\n\t"
        "vpaddq       %%zmm4, %%zmm3, %%zmm3\n\t"
        "vmovdqa64    %%zmm1, %%zmm0%{%%k1%}\n\t"
        "addq         $64, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          .Lp256_zmm_%=\n\t"
        "vmovdqu64    %%zmm0, 0(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [tgt] "r"(target), [one] "r"(one), [out] "r"(out)
        : "zmm0", "zmm1", "zmm2", "zmm3", "zmm4", "k1", "cc", "memory"
    );
}
#endif /* uECC_X64_CAN_IFMA */

#if uECC_X64_CAN_AVX2
uECC_CT_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_AVX2
static void x64_p256_sel_64b_avx2(uint64_t *out,
                                  const uint64_t *tbl,
                                  uint32_t count,
                                  uint32_t idx) {
    const uint64_t *p = tbl;
    uint32_t n = count;
    uint32_t one = 1u;
    __asm__ volatile (
        "vpxor        %%ymm0, %%ymm0, %%ymm0\n\t"
        "vpxor        %%ymm1, %%ymm1, %%ymm1\n\t"
        "vmovd        %[idx], %%xmm2\n\t"
        "vpbroadcastd %%xmm2, %%ymm2\n\t"
        "vpxor        %%ymm3, %%ymm3, %%ymm3\n\t"
        "vmovd        %[one], %%xmm4\n\t"
        "vpbroadcastd %%xmm4, %%ymm4\n\t"
        ".Lp256_avx2_%=:\n\t"
        "vmovdqu      0(%[p]), %%ymm6\n\t"
        "vmovdqu      32(%[p]), %%ymm7\n\t"
        "vpcmpeqd     %%ymm2, %%ymm3, %%ymm5\n\t"
        "vpaddd       %%ymm4, %%ymm3, %%ymm3\n\t"
        "vpand        %%ymm5, %%ymm6, %%ymm6\n\t"
        "vpand        %%ymm5, %%ymm7, %%ymm7\n\t"
        "vpor         %%ymm6, %%ymm0, %%ymm0\n\t"
        "vpor         %%ymm7, %%ymm1, %%ymm1\n\t"
        "addq         $64, %[p]\n\t"
        "decl         %[n]\n\t"
        "jnz          .Lp256_avx2_%=\n\t"
        "vmovdqu      %%ymm0, 0(%[out])\n\t"
        "vmovdqu      %%ymm1, 32(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [idx] "r"(idx), [one] "r"(one), [out] "r"(out)
        : "ymm0", "ymm1", "ymm2", "ymm3", "ymm4", "ymm5", "ymm6", "ymm7", "cc", "memory"
    );
}
#endif /* uECC_X64_CAN_AVX2 */

#if !uECC_X64_STATIC_AVX2
uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_sel_64b_sse2(uint64_t *out,
                                  const uint64_t *tbl,
                                  uint32_t count,
                                  uint32_t idx) {
    const uint64_t *p = tbl;
    uint32_t n = count;
    uint32_t one = 1u;
    __asm__ volatile (
        "pxor     %%xmm0, %%xmm0\n\t"
        "pxor     %%xmm1, %%xmm1\n\t"
        "pxor     %%xmm2, %%xmm2\n\t"
        "pxor     %%xmm3, %%xmm3\n\t"
        "movd     %[idx], %%xmm4\n\t"
        "pshufd   $0, %%xmm4, %%xmm4\n\t"
        "pxor     %%xmm5, %%xmm5\n\t"
        "movd     %[one], %%xmm6\n\t"
        "pshufd   $0, %%xmm6, %%xmm6\n\t"
        ".Lp256_sse2_%=:\n\t"
        "movdqa   %%xmm5, %%xmm7\n\t"
        "pcmpeqd  %%xmm4, %%xmm7\n\t"
        "paddd    %%xmm6, %%xmm5\n\t"
        "movdqu   0(%[p]), %%xmm8\n\t"
        "pand     %%xmm7, %%xmm8\n\t"
        "por      %%xmm8, %%xmm0\n\t"
        "movdqu   16(%[p]), %%xmm8\n\t"
        "pand     %%xmm7, %%xmm8\n\t"
        "por      %%xmm8, %%xmm1\n\t"
        "movdqu   32(%[p]), %%xmm8\n\t"
        "pand     %%xmm7, %%xmm8\n\t"
        "por      %%xmm8, %%xmm2\n\t"
        "movdqu   48(%[p]), %%xmm8\n\t"
        "pand     %%xmm7, %%xmm8\n\t"
        "por      %%xmm8, %%xmm3\n\t"
        "addq     $64, %[p]\n\t"
        "decl     %[n]\n\t"
        "jnz      .Lp256_sse2_%=\n\t"
        "movdqu   %%xmm0, 0(%[out])\n\t"
        "movdqu   %%xmm1, 16(%[out])\n\t"
        "movdqu   %%xmm2, 32(%[out])\n\t"
        "movdqu   %%xmm3, 48(%[out])\n\t"
        : [p] "+&r"(p), [n] "+&r"(n)
        : [idx] "r"(idx), [one] "r"(one), [out] "r"(out)
        : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "cc", "memory"
    );
}
#endif /* !uECC_X64_STATIC_AVX2 */

/* Small-table scanner (<= 16 entries: windowed ECDH and fixed-base comb).
   Prefers AVX2 over 512-bit ZMM to avoid Xeon AVX-512 frequency-license transitions
   during long integer doubling chains. */
uECC_INLINE uECC_MAYBE_UNUSED x64_p256_sel_fn_t x64_p256_get_sel_64b_small(void) {
#if uECC_X64_STATIC_AVX2
    return x64_p256_sel_64b_avx2;
#elif uECC_X64_CAN_AVX2
    return uECC_X64_HAS_AVX2() ? x64_p256_sel_64b_avx2 : x64_p256_sel_64b_sse2;
#else
    return x64_p256_sel_64b_sse2;
#endif
}

/* Large-table scanner (64-entry w=7 desktop table with 0 doublings). */
uECC_INLINE uECC_MAYBE_UNUSED x64_p256_sel_fn_t x64_p256_get_sel_64b_large(void) {
#if uECC_X64_STATIC_IFMA
    return x64_p256_sel_64b_zmm;
#elif uECC_X64_STATIC_AVX2
#if uECC_X64_CAN_IFMA
    if (uECC_X64_HAS_IFMA()) {
        return x64_p256_sel_64b_zmm;
    }
#endif
    return x64_p256_sel_64b_avx2;
#else
#if uECC_X64_CAN_IFMA
    if (uECC_X64_HAS_IFMA()) {
        return x64_p256_sel_64b_zmm;
    }
#endif
#if uECC_X64_CAN_AVX2
    if (uECC_X64_HAS_AVX2()) {
        return x64_p256_sel_64b_avx2;
    }
#endif
    return x64_p256_sel_64b_sse2;
#endif
}

/* ============================================================================
   Register-ABI ASM building blocks for the unified secp256r1 point engine
   Invariants inside engine:
     rdi     = pointer to x64_p256_ws
     rbx     = p3 = 0xFFFFFFFF00000001
     r8..r11 = live 256-bit accumulator A
     xmm7    = doubling loop counter (during DBL_N / DBL_MADD)
   ============================================================================ */

#define X64_P256_LD_A(OFF) \
    "movq " #OFF "(%%rdi), %%r8\n\t" \
    "movq " #OFF "+8(%%rdi), %%r9\n\t" \
    "movq " #OFF "+16(%%rdi), %%r10\n\t" \
    "movq " #OFF "+24(%%rdi), %%r11\n\t"

#define X64_P256_ST_A(OFF) \
    "movq %%r8, " #OFF "(%%rdi)\n\t" \
    "movq %%r9, " #OFF "+8(%%rdi)\n\t" \
    "movq %%r10, " #OFF "+16(%%rdi)\n\t" \
    "movq %%r11, " #OFF "+24(%%rdi)\n\t"

/* A = (A - ws[OFF]) mod p256 */
#define X64_P256_SUB_M(OFF) \
    "subq " #OFF "(%%rdi), %%r8\n\t" \
    "sbbq " #OFF "+8(%%rdi), %%r9\n\t" \
    "sbbq " #OFF "+16(%%rdi), %%r10\n\t" \
    "sbbq " #OFF "+24(%%rdi), %%r11\n\t" \
    "sbbq %%rcx, %%rcx\n\t" \
    "movl %%ecx, %%eax\n\t" \
    "movq %%rbx, %%rdx\n\t" \
    "andq %%rcx, %%rdx\n\t" \
    "addq %%rcx, %%r8\n\t" \
    "adcq %%rax, %%r9\n\t" \
    "adcq $0, %%r10\n\t" \
    "adcq %%rdx, %%r11\n\t"

/* A = (ws[OFF] - A) mod p256 */
#define X64_P256_RSUB_M(OFF) \
    "movq " #OFF "(%%rdi), %%r12\n\t" \
    "subq %%r8, %%r12\n\t" \
    "movq " #OFF "+8(%%rdi), %%r13\n\t" \
    "sbbq %%r9, %%r13\n\t" \
    "movq " #OFF "+16(%%rdi), %%r14\n\t" \
    "sbbq %%r10, %%r14\n\t" \
    "movq " #OFF "+24(%%rdi), %%r8\n\t" \
    "sbbq %%r11, %%r8\n\t" \
    "sbbq %%rcx, %%rcx\n\t" \
    "movl %%ecx, %%eax\n\t" \
    "movq %%rbx, %%rdx\n\t" \
    "andq %%rcx, %%rdx\n\t" \
    "addq %%rcx, %%r12\n\t" \
    "adcq %%rax, %%r13\n\t" \
    "adcq $0, %%r14\n\t" \
    "adcq %%rdx, %%r8\n\t" \
    "movq %%r8, %%r11\n\t" \
    "movq %%r12, %%r8\n\t" \
    "movq %%r13, %%r9\n\t" \
    "movq %%r14, %%r10\n\t"

/* A = (A + ws[OFF]) mod p256 */
#define X64_P256_ADD_M(OFF) \
    "addq " #OFF "(%%rdi), %%r8\n\t" \
    "adcq " #OFF "+8(%%rdi), %%r9\n\t" \
    "adcq " #OFF "+16(%%rdi), %%r10\n\t" \
    "adcq " #OFF "+24(%%rdi), %%r11\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "movq %%r8, %%r12\n\t" \
    "movq %%r9, %%r13\n\t" \
    "movq %%r10, %%r14\n\t" \
    "movq %%r11, %%rax\n\t" \
    "subq $-1, %%r12\n\t" \
    "movl $0xFFFFFFFF, %%edx\n\t" \
    "sbbq %%rdx, %%r13\n\t" \
    "sbbq $0, %%r14\n\t" \
    "sbbq %%rbx, %%rax\n\t" \
    "sbbq $0, %%rcx\n\t" \
    "cmovncq %%r12, %%r8\n\t" \
    "cmovncq %%r13, %%r9\n\t" \
    "cmovncq %%r14, %%r10\n\t" \
    "cmovncq %%rax, %%r11\n\t"

/* A = (3/2) * A mod p256 = (A/2 + A) mod p256; preserves xmm0..xmm3 and xmm7. */
#define X64_P256_TRI_HALF_A \
    "movq %%r8, %%xmm4\n\t" \
    "movq %%r9, %%xmm5\n\t" \
    "movq %%r10, %%xmm6\n\t" \
    "movq %%r11, %%r14\n\t" \
    "movq %%r8, %%rcx\n\t" \
    "andq $1, %%rcx\n\t" \
    "negq %%rcx\n\t" \
    "movl %%ecx, %%eax\n\t" \
    "movq %%rbx, %%rdx\n\t" \
    "andq %%rcx, %%rdx\n\t" \
    "addq %%rcx, %%r8\n\t" \
    "adcq %%rax, %%r9\n\t" \
    "adcq $0, %%r10\n\t" \
    "adcq %%rdx, %%r11\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "shrdq $1, %%r9, %%r8\n\t" \
    "shrdq $1, %%r10, %%r9\n\t" \
    "shrdq $1, %%r11, %%r10\n\t" \
    "shrdq $1, %%rcx, %%r11\n\t" \
    "movq %%xmm4, %%r12\n\t" \
    "movq %%xmm5, %%r13\n\t" \
    "movq %%xmm6, %%rax\n\t" \
    "addq %%r12, %%r8\n\t" \
    "adcq %%r13, %%r9\n\t" \
    "adcq %%rax, %%r10\n\t" \
    "adcq %%r14, %%r11\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "movq %%r8, %%r12\n\t" \
    "movq %%r9, %%r13\n\t" \
    "movq %%r10, %%r14\n\t" \
    "movq %%r11, %%rax\n\t" \
    "subq $-1, %%r12\n\t" \
    "movl $0xFFFFFFFF, %%edx\n\t" \
    "sbbq %%rdx, %%r13\n\t" \
    "sbbq $0, %%r14\n\t" \
    "sbbq %%rbx, %%rax\n\t" \
    "sbbq $0, %%rcx\n\t" \
    "cmovncq %%r12, %%r8\n\t" \
    "cmovncq %%r13, %%r9\n\t" \
    "cmovncq %%r14, %%r10\n\t" \
    "cmovncq %%rax, %%r11\n\t"


/* Shared point-operation engine body (identical for ADX and baseline ISAs). */
#define X64_P256_ENGINE_BODY \
    "subq    $128, %%rsp\n\t" \
    "movabsq $0xFFFFFFFF00000001, %%rbx\n\t" \
    "movq    328(%%rdi), %%rax\n\t" \
    "cmpq    $1, %%rax\n\t" \
    "ja      .Lother_%=\n\t" \
    /* op 0 (DBL_N) or op 1 (DBL_MADD): optional n_dbl doublings */ \
    "movq    320(%%rdi), %%rcx\n\t" \
    "testq   %%rcx, %%rcx\n\t" \
    "jz      .Ldbl_done_%=\n\t" \
    "movq    %%rcx, %%xmm7\n\t" \
    /* Interleaved 4M+4S Jacobian doubling (a = -3, Z3 = Y*Z, B = 3/2*(X^2 - Z^4)) */ \
    ".Ldbl_loop_%=:\n\t" \
    "leaq    64(%%rdi), %%rsi\n\t"  "call .Lsqr_%=\n\t" X64_P256_ST_A(96) X64_P256_ADD_M(0) X64_P256_ST_A(128) \
    "leaq    32(%%rdi), %%rsi\n\t"  "call .Lsqr_%=\n\t" X64_P256_ST_A(160) \
    X64_P256_LD_A(64) "leaq 32(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_ST_A(64) \
    X64_P256_LD_A(96) X64_P256_RSUB_M(0) "leaq 128(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_TRI_HALF_A X64_P256_ST_A(128) \
    X64_P256_LD_A(160) "movq %%rdi, %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_ST_A(96) \
    "leaq    128(%%rdi), %%rsi\n\t" "call .Lsqr_%=\n\t" X64_P256_ST_A(192) \
    "leaq    160(%%rdi), %%rsi\n\t" "call .Lsqr_%=\n\t" X64_P256_ST_A(32) \
    X64_P256_LD_A(192) X64_P256_SUB_M(96) X64_P256_SUB_M(96) X64_P256_ST_A(0) \
    X64_P256_RSUB_M(96) "leaq 128(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_SUB_M(32) X64_P256_ST_A(32) \
    "movq    %%xmm7, %%rax\n\t" \
    "decq    %%rax\n\t" \
    "movq    %%rax, %%xmm7\n\t" \
    "jnz     .Ldbl_loop_%=\n\t" \
    ".Ldbl_done_%=:\n\t" \
    "cmpq    $0, 328(%%rdi)\n\t" \
    "je      .Ldone_%=\n\t" \
    /* Interleaved 8M+3S madd-2004-hmv with (Qx=256, Qy=288); stores hs_or at 336 */ \
    "leaq    64(%%rdi), %%rsi\n\t"  "call .Lsqr_%=\n\t" X64_P256_ST_A(96) \
    "leaq    64(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(128) \
    X64_P256_LD_A(96)  "leaq 256(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_SUB_M(0) X64_P256_ST_A(96) \
    "movq    %%r8, %%rax\n\t" "orq %%r9, %%rax\n\t" "orq %%r10, %%rax\n\t" "orq %%r11, %%rax\n\t" \
    "movq    %%rax, 336(%%rdi)\n\t" \
    X64_P256_LD_A(128) "leaq 288(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_SUB_M(32) X64_P256_ST_A(128) \
    "movq    %%r8, %%rax\n\t" "orq %%r9, %%rax\n\t" "orq %%r10, %%rax\n\t" "orq %%r11, %%rax\n\t" \
    "orq     %%rax, 336(%%rdi)\n\t" \
    "leaq    96(%%rdi), %%rsi\n\t"  "call .Lsqr_%=\n\t" X64_P256_ST_A(160) \
    "leaq    128(%%rdi), %%rsi\n\t" "call .Lsqr_%=\n\t" X64_P256_ST_A(224) \
    X64_P256_LD_A(64)  "leaq 96(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(64) \
    X64_P256_LD_A(160) "leaq 96(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(192) \
    X64_P256_LD_A(160) "movq %%rdi, %%rsi\n\t"      "call .Lmul_%=\n\t" X64_P256_ST_A(160) \
    X64_P256_LD_A(192) "leaq 32(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(32) \
    X64_P256_LD_A(224) X64_P256_SUB_M(192) X64_P256_SUB_M(160) X64_P256_SUB_M(160) X64_P256_ST_A(0) \
    X64_P256_RSUB_M(160) "leaq 128(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_SUB_M(32) X64_P256_ST_A(32) \
    "jmp     .Ldone_%=\n\t" \
    /* op 2 (APPLY_ZMUL), op 3 (COZ_STEP), op 4 (FROM_MONT) */ \
    ".Lother_%=:\n\t" \
    "cmpq    $3, %%rax\n\t" \
    "je      .Lcoz_%=\n\t" \
    "ja      .Lfmont_%=\n\t" \
    /* op 2: APPLY_ZMUL (X *= Z^2, Y *= Z^3; if (n_dbl != 0) Z *= Qx) */ \
    "leaq    64(%%rdi), %%rsi\n\t"  "call .Lsqr_%=\n\t" X64_P256_ST_A(96) \
    "leaq    64(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(128) \
    X64_P256_LD_A(96)  "movq %%rdi, %%rsi\n\t"      "call .Lmul_%=\n\t" X64_P256_ST_A(0) \
    X64_P256_LD_A(128) "leaq 32(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(32) \
    "cmpq    $0, 320(%%rdi)\n\t" \
    "je      .Ldone_%=\n\t" \
    X64_P256_LD_A(64)  "leaq 256(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_ST_A(64) \
    "jmp     .Ldone_%=\n\t" \
    /* op 3: COZ_STEP (5M+2S): T0 = Qx - X; Z *= T0; XYcZ_add((X,Y),(Qx,Qy)) */ \
    ".Lcoz_%=:\n\t" \
    X64_P256_LD_A(256) X64_P256_SUB_M(0)  X64_P256_ST_A(96) \
    X64_P256_LD_A(288) X64_P256_SUB_M(32) X64_P256_ST_A(128) \
    "leaq    96(%%rdi), %%rsi\n\t"  "call .Lsqr_%=\n\t" X64_P256_ST_A(160) \
    "leaq    128(%%rdi), %%rsi\n\t" "call .Lsqr_%=\n\t" X64_P256_ST_A(192) \
    X64_P256_LD_A(64)  "leaq 96(%%rdi), %%rsi\n\t"  "call .Lmul_%=\n\t" X64_P256_ST_A(64) \
    X64_P256_LD_A(0)   "leaq 160(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_ST_A(0) \
    X64_P256_LD_A(256) "leaq 160(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_ST_A(160) \
    X64_P256_LD_A(192) X64_P256_SUB_M(0) X64_P256_SUB_M(160) X64_P256_ST_A(256) \
    X64_P256_RSUB_M(0) X64_P256_ST_A(192) \
    X64_P256_LD_A(160) X64_P256_SUB_M(0) X64_P256_ST_A(160) \
    X64_P256_LD_A(32)  "leaq 160(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_ST_A(32) \
    X64_P256_LD_A(128) "leaq 192(%%rdi), %%rsi\n\t" "call .Lmul_%=\n\t" X64_P256_SUB_M(32) X64_P256_ST_A(288) \
    "jmp     .Ldone_%=\n\t" \
    /* op 4: FROM_MONT (X = mont_red(X, 0), Y = mont_red(Y, 0)) */ \
    ".Lfmont_%=:\n\t" \
    "movq    0(%%rdi), %%r12\n\t" \
    "movq    8(%%rdi), %%r13\n\t" \
    "movq    16(%%rdi), %%r14\n\t" \
    "movq    24(%%rdi), %%r15\n\t" \
    "xorl    %%r8d, %%r8d\n\t" \
    "xorl    %%r9d, %%r9d\n\t" \
    "xorl    %%r10d, %%r10d\n\t" \
    "xorl    %%r11d, %%r11d\n\t" \
    "call    .Lred_%=\n\t" \
    X64_P256_ST_A(0) \
    "movq    32(%%rdi), %%r12\n\t" \
    "movq    40(%%rdi), %%r13\n\t" \
    "movq    48(%%rdi), %%r14\n\t" \
    "movq    56(%%rdi), %%r15\n\t" \
    "xorl    %%r8d, %%r8d\n\t" \
    "xorl    %%r9d, %%r9d\n\t" \
    "xorl    %%r10d, %%r10d\n\t" \
    "xorl    %%r11d, %%r11d\n\t" \
    "call    .Lred_%=\n\t" \
    X64_P256_ST_A(32) \
    "jmp     .Ldone_%=\n\t"

/* ---- BMI2 + ADX field kernel subroutines ---- */
#if uECC_X64_CAN_ADX

#define X64_P256_SQR4X4_MEM_ADX \
    "movq 0(%%rsi), %%rdx\n\t" \
    "mulx 8(%%rsi), %%r13, %%r14\n\t" \
    "mulx 16(%%rsi), %%rcx, %%r15\n\t" \
    "addq %%rcx, %%r14\n\t" \
    "mulx 24(%%rsi), %%rcx, %%r8\n\t" \
    "adcq %%rcx, %%r15\n\t" \
    "adcq $0, %%r8\n\t" \
    "movq 8(%%rsi), %%rdx\n\t" \
    "xorl %%r9d, %%r9d\n\t" \
    "mulx 16(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r15\n\t" \
    "adox %%rax, %%r8\n\t" \
    "mulx 24(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r8\n\t" \
    "movl $0, %%ecx\n\t" \
    "adox %%rax, %%r9\n\t" \
    "adcx %%rcx, %%r9\n\t" \
    "movq 16(%%rsi), %%rdx\n\t" \
    "mulx 24(%%rsi), %%rcx, %%r10\n\t" \
    "addq %%rcx, %%r9\n\t" \
    "adcq $0, %%r10\n\t" \
    "xorl %%r11d, %%r11d\n\t" \
    "movq 0(%%rsi), %%rdx\n\t" \
    "mulx %%rdx, %%r12, %%rax\n\t" \
    "adcx %%r13, %%r13\n\t" \
    "adox %%rax, %%r13\n\t" \
    "movq 8(%%rsi), %%rdx\n\t" \
    "mulx %%rdx, %%rcx, %%rax\n\t" \
    "adcx %%r14, %%r14\n\t" \
    "adox %%rcx, %%r14\n\t" \
    "adcx %%r15, %%r15\n\t" \
    "adox %%rax, %%r15\n\t" \
    "movq 16(%%rsi), %%rdx\n\t" \
    "mulx %%rdx, %%rcx, %%rax\n\t" \
    "adcx %%r8, %%r8\n\t" \
    "adox %%rcx, %%r8\n\t" \
    "adcx %%r9, %%r9\n\t" \
    "adox %%rax, %%r9\n\t" \
    "movq 24(%%rsi), %%rdx\n\t" \
    "mulx %%rdx, %%rcx, %%rax\n\t" \
    "adcx %%r10, %%r10\n\t" \
    "adox %%rcx, %%r10\n\t" \
    "adcx %%r11, %%r11\n\t" \
    "adox %%rax, %%r11\n\t"

#define X64_P256_MUL4X4_TO_REGS_ADX \
    "movq %%r8, %%rdx\n\t" \
    "movq %%r9, %%xmm1\n\t" \
    "movq %%r10, %%xmm2\n\t" \
    "movq %%r11, %%xmm3\n\t" \
    "mulx 0(%%rsi), %%r12, %%r13\n\t" \
    "mulx 8(%%rsi), %%rcx, %%r14\n\t" \
    "addq %%rcx, %%r13\n\t" \
    "mulx 16(%%rsi), %%rcx, %%r15\n\t" \
    "adcq %%rcx, %%r14\n\t" \
    "mulx 24(%%rsi), %%rcx, %%r8\n\t" \
    "adcq %%rcx, %%r15\n\t" \
    "adcq $0, %%r8\n\t" \
    "movq %%xmm1, %%rdx\n\t" \
    "xorl %%r9d, %%r9d\n\t" \
    "mulx 0(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r13\n\t" "adox %%rax, %%r14\n\t" \
    "mulx 8(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r14\n\t" "adox %%rax, %%r15\n\t" \
    "mulx 16(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r15\n\t" "adox %%rax, %%r8\n\t" \
    "mulx 24(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r8\n\t" "adox %%rax, %%r9\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcx %%rcx, %%r9\n\t" \
    "movq %%xmm2, %%rdx\n\t" \
    "xorl %%r10d, %%r10d\n\t" \
    "mulx 0(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r14\n\t" "adox %%rax, %%r15\n\t" \
    "mulx 8(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r15\n\t" "adox %%rax, %%r8\n\t" \
    "mulx 16(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r8\n\t" "adox %%rax, %%r9\n\t" \
    "mulx 24(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r9\n\t" "adox %%rax, %%r10\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcx %%rcx, %%r10\n\t" \
    "movq %%xmm3, %%rdx\n\t" \
    "xorl %%r11d, %%r11d\n\t" \
    "mulx 0(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r15\n\t" "adox %%rax, %%r8\n\t" \
    "mulx 8(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r8\n\t" "adox %%rax, %%r9\n\t" \
    "mulx 16(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r9\n\t" "adox %%rax, %%r10\n\t" \
    "mulx 24(%%rsi), %%rcx, %%rax\n\t" \
    "adcx %%rcx, %%r10\n\t" "adox %%rax, %%r11\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcx %%rcx, %%r11\n\t"

#define X64_P256_RED_STEP_ADX(Q, PC, R1, R2, R3, R4) \
    "mulx " Q ", %%rcx, %%rsi\n\t" \
    "movq " Q ", %%rax\n\t" \
    "shlq $32, %%rax\n\t" \
    "shrq $32, " Q "\n\t" \
    "leaq (%%rsi, " PC "), %%rsi\n\t" \
    "addq %%rax, " R1 "\n\t" \
    "adcq " Q ", " R2 "\n\t" \
    "adcq %%rcx, " R3 "\n\t" \
    "adcq %%rsi, " R4 "\n\t" \
    "movl $0, " Q "d\n\t" \
    "adcq $0, " Q "\n\t"

#define X64_P256_MONT_REDUCE_TAIL_ADX \
    "movq %%rbx, %%rdx\n\t" \
    "mulx %%r12, %%rcx, %%rsi\n\t" \
    "movq %%r12, %%rax\n\t" \
    "shlq $32, %%rax\n\t" \
    "shrq $32, %%r12\n\t" \
    "addq %%rax, %%r13\n\t" \
    "adcq %%r12, %%r14\n\t" \
    "adcq %%rcx, %%r15\n\t" \
    "adcq %%rsi, %%r8\n\t" \
    "movl $0, %%r12d\n\t" \
    "adcq $0, %%r12\n\t" \
    X64_P256_RED_STEP_ADX("%%r13", "%%r12", "%%r14", "%%r15", "%%r8",  "%%r9") \
    X64_P256_RED_STEP_ADX("%%r14", "%%r13", "%%r15", "%%r8",  "%%r9",  "%%r10") \
    X64_P256_RED_STEP_ADX("%%r15", "%%r14", "%%r8",  "%%r9",  "%%r10", "%%r11") \
    "movq %%r8, %%r12\n\t" \
    "movq %%r9, %%r13\n\t" \
    "movq %%r10, %%r14\n\t" \
    "movq %%r11, %%rax\n\t" \
    "subq $-1, %%r12\n\t" \
    "movl $0xFFFFFFFF, %%esi\n\t" \
    "sbbq %%rsi, %%r13\n\t" \
    "sbbq $0, %%r14\n\t" \
    "sbbq %%rbx, %%rax\n\t" \
    "sbbq $0, %%r15\n\t" \
    "cmovncq %%r12, %%r8\n\t" \
    "cmovncq %%r13, %%r9\n\t" \
    "cmovncq %%r14, %%r10\n\t" \
    "cmovncq %%rax, %%r11\n\t"

uECC_CT_NOINLINE uECC_MAYBE_UNUSED uECC_X64_TARGET_ADX
static void x64_p256_engine_adx(x64_p256_ws *ws) {
    __asm__ volatile (
        X64_P256_ENGINE_BODY
        ".p2align 4\n\t"
        ".Lsqr_%=:\n\t"
        X64_P256_SQR4X4_MEM_ADX
        "jmp     .Lred_%=\n\t"
        ".p2align 4\n\t"
        ".Lmul_%=:\n\t"
        X64_P256_MUL4X4_TO_REGS_ADX
        ".Lred_%=:\n\t"
        X64_P256_MONT_REDUCE_TAIL_ADX
        "ret\n\t"
        ".Ldone_%=:\n\t"
        "addq    $128, %%rsp\n\t"
        :
        : "D"(ws)
        : "rax", "rbx", "rcx", "rdx", "rsi",
          "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
          "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
          "cc", "memory"
    );
}
#endif /* uECC_X64_CAN_ADX */

/* ---- Baseline x86-64 (mulq/addq/adcq) field kernel subroutines ---- */
#if !uECC_X64_STATIC_ADX

#define X64_P256_SQR4X4_MEM_BASE \
    "movq 0(%%rsi), %%rax\n\t" \
    "mulq 8(%%rsi)\n\t" \
    "movq %%rax, %%r13\n\t" \
    "movq %%rdx, %%r14\n\t" \
    "movq 0(%%rsi), %%rax\n\t" \
    "mulq 16(%%rsi)\n\t" \
    "xorl %%r15d, %%r15d\n\t" \
    "addq %%rax, %%r14\n\t" \
    "adcq %%rdx, %%r15\n\t" \
    "movq 0(%%rsi), %%rax\n\t" \
    "mulq 24(%%rsi)\n\t" \
    "xorl %%r8d, %%r8d\n\t" \
    "addq %%rax, %%r15\n\t" \
    "adcq %%rdx, %%r8\n\t" \
    "movq 8(%%rsi), %%rax\n\t" \
    "mulq 16(%%rsi)\n\t" \
    "addq %%rax, %%r15\n\t" \
    "movq %%rdx, %%rcx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "movq 8(%%rsi), %%rax\n\t" \
    "mulq 24(%%rsi)\n\t" \
    "xorl %%r9d, %%r9d\n\t" \
    "addq %%rcx, %%r8\n\t" \
    "adcq $0, %%r9\n\t" \
    "addq %%rax, %%r8\n\t" \
    "adcq %%rdx, %%r9\n\t" \
    "movq 16(%%rsi), %%rax\n\t" \
    "mulq 24(%%rsi)\n\t" \
    "xorl %%r10d, %%r10d\n\t" \
    "addq %%rax, %%r9\n\t" \
    "adcq %%rdx, %%r10\n\t" \
    "xorl %%r11d, %%r11d\n\t" \
    "addq %%r13, %%r13\n\t" \
    "adcq %%r14, %%r14\n\t" \
    "adcq %%r15, %%r15\n\t" \
    "adcq %%r8, %%r8\n\t" \
    "adcq %%r9, %%r9\n\t" \
    "adcq %%r10, %%r10\n\t" \
    "adcq $0, %%r11\n\t" \
    "movq 0(%%rsi), %%rax\n\t" \
    "mulq %%rax\n\t" \
    "movq %%rax, %%r12\n\t" \
    "movq %%rdx, %%rcx\n\t" \
    "movq 8(%%rsi), %%rax\n\t" \
    "mulq %%rax\n\t" \
    "addq %%rcx, %%r13\n\t" \
    "adcq %%rax, %%r14\n\t" \
    "adcq %%rdx, %%r15\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "movq 16(%%rsi), %%rax\n\t" \
    "mulq %%rax\n\t" \
    "addq %%rcx, %%rax\n\t" \
    "adcq $0, %%rdx\n\t" \
    "addq %%rax, %%r8\n\t" \
    "adcq %%rdx, %%r9\n\t" \
    "movl $0, %%ecx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "movq 24(%%rsi), %%rax\n\t" \
    "mulq %%rax\n\t" \
    "addq %%rcx, %%rax\n\t" \
    "adcq $0, %%rdx\n\t" \
    "addq %%rax, %%r10\n\t" \
    "adcq %%rdx, %%r11\n\t"

#define X64_P256_MUL_BASE_ROW(XMM_A, U0, U1, U2, U3, TOP) \
    "movq " XMM_A ", %%rax\n\t" \
    "mulq 0(%%rsi)\n\t" \
    "addq %%rax, " U0 "\n\t" \
    "movq %%rdx, %%rcx\n\t" \
    "adcq $0, %%rcx\n\t" \
    "movq " XMM_A ", %%rax\n\t" \
    "mulq 8(%%rsi)\n\t" \
    "xorl %%r12d, %%r12d\n\t" \
    "addq %%rcx, " U1 "\n\t" \
    "adcq $0, %%r12\n\t" \
    "addq %%rax, " U1 "\n\t" \
    "adcq %%rdx, %%r12\n\t" \
    "movq " XMM_A ", %%rax\n\t" \
    "mulq 16(%%rsi)\n\t" \
    "xorl %%ecx, %%ecx\n\t" \
    "addq %%r12, " U2 "\n\t" \
    "adcq $0, %%rcx\n\t" \
    "addq %%rax, " U2 "\n\t" \
    "adcq %%rdx, %%rcx\n\t" \
    "movq " XMM_A ", %%rax\n\t" \
    "mulq 24(%%rsi)\n\t" \
    "xorl " TOP "d, " TOP "d\n\t" \
    "addq %%rcx, " U3 "\n\t" \
    "adcq $0, " TOP "\n\t" \
    "addq %%rax, " U3 "\n\t" \
    "adcq %%rdx, " TOP "\n\t"

#define X64_P256_MUL4X4_TO_REGS_BASE \
    "movq %%r9, %%xmm1\n\t" \
    "movq %%r10, %%xmm2\n\t" \
    "movq %%r11, %%xmm3\n\t" \
    "movq %%r8, %%rax\n\t" \
    "mulq 0(%%rsi)\n\t" \
    "movq %%rax, %%xmm0\n\t" \
    "movq %%rdx, %%r13\n\t" \
    "movq %%r8, %%rax\n\t" \
    "mulq 8(%%rsi)\n\t" \
    "xorl %%r14d, %%r14d\n\t" \
    "addq %%rax, %%r13\n\t" \
    "adcq %%rdx, %%r14\n\t" \
    "movq %%r8, %%rax\n\t" \
    "mulq 16(%%rsi)\n\t" \
    "xorl %%r15d, %%r15d\n\t" \
    "addq %%rax, %%r14\n\t" \
    "adcq %%rdx, %%r15\n\t" \
    "movq %%r8, %%rax\n\t" \
    "mulq 24(%%rsi)\n\t" \
    "xorl %%r8d, %%r8d\n\t" \
    "addq %%rax, %%r15\n\t" \
    "adcq %%rdx, %%r8\n\t" \
    X64_P256_MUL_BASE_ROW("%%xmm1", "%%r13", "%%r14", "%%r15", "%%r8",  "%%r9") \
    X64_P256_MUL_BASE_ROW("%%xmm2", "%%r14", "%%r15", "%%r8",  "%%r9",  "%%r10") \
    X64_P256_MUL_BASE_ROW("%%xmm3", "%%r15", "%%r8",  "%%r9",  "%%r10", "%%r11") \
    "movq %%xmm0, %%r12\n\t"

#define X64_P256_RED_STEP_BASE(Q, PC, R1, R2, R3, R4) \
    "movq " Q ", %%rax\n\t" \
    "shlq $32, %%rax\n\t" \
    "movq " Q ", %%rcx\n\t" \
    "shrq $32, %%rcx\n\t" \
    "movq " Q ", %%rdx\n\t" \
    "subq %%rax, " Q "\n\t" \
    "sbbq %%rcx, %%rdx\n\t" \
    "addq " PC ", %%rdx\n\t" \
    "addq %%rax, " R1 "\n\t" \
    "adcq %%rcx, " R2 "\n\t" \
    "adcq " Q ", " R3 "\n\t" \
    "adcq %%rdx, " R4 "\n\t" \
    "movl $0, " Q "d\n\t" \
    "adcq $0, " Q "\n\t"

#define X64_P256_MONT_REDUCE_TAIL_BASE \
    "movq %%r12, %%rax\n\t" \
    "shlq $32, %%rax\n\t" \
    "movq %%r12, %%rcx\n\t" \
    "shrq $32, %%rcx\n\t" \
    "movq %%r12, %%rdx\n\t" \
    "subq %%rax, %%r12\n\t" \
    "sbbq %%rcx, %%rdx\n\t" \
    "addq %%rax, %%r13\n\t" \
    "adcq %%rcx, %%r14\n\t" \
    "adcq %%r12, %%r15\n\t" \
    "adcq %%rdx, %%r8\n\t" \
    "movl $0, %%r12d\n\t" \
    "adcq $0, %%r12\n\t" \
    X64_P256_RED_STEP_BASE("%%r13", "%%r12", "%%r14", "%%r15", "%%r8",  "%%r9") \
    X64_P256_RED_STEP_BASE("%%r14", "%%r13", "%%r15", "%%r8",  "%%r9",  "%%r10") \
    X64_P256_RED_STEP_BASE("%%r15", "%%r14", "%%r8",  "%%r9",  "%%r10", "%%r11") \
    "movq %%r8, %%r12\n\t" \
    "movq %%r9, %%r13\n\t" \
    "movq %%r10, %%r14\n\t" \
    "movq %%r11, %%rax\n\t" \
    "subq $-1, %%r12\n\t" \
    "movl $0xFFFFFFFF, %%ecx\n\t" \
    "sbbq %%rcx, %%r13\n\t" \
    "sbbq $0, %%r14\n\t" \
    "sbbq %%rbx, %%rax\n\t" \
    "sbbq $0, %%r15\n\t" \
    "cmovncq %%r12, %%r8\n\t" \
    "cmovncq %%r13, %%r9\n\t" \
    "cmovncq %%r14, %%r10\n\t" \
    "cmovncq %%rax, %%r11\n\t"

uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_engine_base(x64_p256_ws *ws) {
    __asm__ volatile (
        X64_P256_ENGINE_BODY
        ".p2align 4\n\t"
        ".Lsqr_%=:\n\t"
        X64_P256_SQR4X4_MEM_BASE
        "jmp     .Lred_%=\n\t"
        ".p2align 4\n\t"
        ".Lmul_%=:\n\t"
        X64_P256_MUL4X4_TO_REGS_BASE
        ".Lred_%=:\n\t"
        X64_P256_MONT_REDUCE_TAIL_BASE
        "ret\n\t"
        ".Ldone_%=:\n\t"
        "addq    $128, %%rsp\n\t"
        :
        : "D"(ws)
        : "rax", "rbx", "rcx", "rdx", "rsi",
          "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15",
          "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7",
          "cc", "memory"
    );
}
#endif /* !uECC_X64_STATIC_ADX */

/* Single top-level ISA dispatch for the secp256r1 point engine. */
uECC_INLINE uECC_MAYBE_UNUSED x64_p256_engine_fn_t x64_p256_get_engine(void) {
#if uECC_X64_STATIC_ADX
    return x64_p256_engine_adx;
#elif uECC_X64_CAN_ADX
    return uECC_X64_HAS_ADX() ? x64_p256_engine_adx : x64_p256_engine_base;
#else
    return x64_p256_engine_base;
#endif
}

/* ============================================================================
   Shared high-level secp256r1 point helpers (used by windowed, comb, desktop,
   verify, and standalone curve_double_jacobian / jacobian_madd_fast)
   ============================================================================ */

/* Constant-time post-madd completion on final secret-scalar iterations:
   - when dbl_mask is all-ones (P == Q), selects 2*(Qx, Qy, 1);
   - when z0_mask is all-ones (pre-madd Z == 0), selects (Qx, Qy, 1). */
uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_ct_finish_madd(x64_p256_ws *ws,
                                                           x64_p256_engine_fn_t engine,
                                                           uint64_t dbl_mask,
                                                           uint64_t z0_mask) {
    uint64_t sx[4], sy[4], sz[4];
    unsigned i;
    for (i = 0; i < 4; ++i) {
        sx[i] = ws->X[i];
        sy[i] = ws->Y[i];
        sz[i] = ws->Z[i];
        ws->X[i] = ws->Qx[i];
        ws->Y[i] = ws->Qy[i];
        ws->Z[i] = x64_p256_mont_one[i];
    }
    ws->n_dbl = 1ull;
    ws->op = X64_P256_OP_DBL_N;
    engine(ws);
    uECC_BARRIER_R(dbl_mask);
    uECC_BARRIER_R(z0_mask);
    for (i = 0; i < 4; ++i) {
        uint64_t x = sx[i] ^ ((sx[i] ^ ws->X[i]) & dbl_mask);
        uint64_t y = sy[i] ^ ((sy[i] ^ ws->Y[i]) & dbl_mask);
        uint64_t z = sz[i] ^ ((sz[i] ^ ws->Z[i]) & dbl_mask);
        ws->X[i] = x ^ ((x ^ ws->Qx[i]) & z0_mask);
        ws->Y[i] = y ^ ((y ^ ws->Qy[i]) & z0_mask);
        ws->Z[i] = z ^ ((z ^ x64_p256_mont_one[i]) & z0_mask);
    }
}

/* Build Co-Z odd multiples {3P, 5P, ..., (2*num_pts+1)P} into contiguous 64-byte
   entries out_pts[0..num_pts-1], saving Z-update deltas into dz[0..num_pts-2]
   and final cumulative Z into z_out. Kept uECC_NOINLINE so ws does not overlap
   with vli_field_inv_pub() on the stack. */
uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_precomp_coz(uint64_t *out_pts,
                                 uint64_t *dz,
                                 uint64_t *z_out,
                                 const uint64_t *base_pt,
                                 const uint64_t *initial_Z,
                                 unsigned num_pts,
                                 x64_p256_engine_fn_t engine) {
    x64_p256_ws ws __attribute__((aligned(32)));
    uint64_t x2[4], y2[4];
    unsigned i, k;

    for (k = 0; k < 4; ++k) {
        ws.X[k] = base_pt[k];
        ws.Y[k] = base_pt[4 + k];
    }
    if (initial_Z) {
        for (k = 0; k < 4; ++k) {
            ws.Z[k] = initial_Z[k];
        }
        ws.n_dbl = 0ull;
        ws.op = X64_P256_OP_APPLY_ZMUL;
        engine(&ws);
    } else {
        for (k = 0; k < 4; ++k) {
            ws.Z[k] = x64_p256_mont_one[k];
        }
    }
    ws.n_dbl = 1ull;
    ws.op = X64_P256_OP_DBL_N;
    engine(&ws); /* (ws.X, ws.Y, ws.Z) = 2*P */

    for (k = 0; k < 4; ++k) {
        x2[k] = ws.X[k];
        y2[k] = ws.Y[k];
        ws.X[k] = base_pt[k];
        ws.Y[k] = base_pt[4 + k];
    }
    ws.n_dbl = 0ull;
    ws.op = X64_P256_OP_APPLY_ZMUL;
    engine(&ws); /* scale 1*P to share Z with 2*P */

    for (k = 0; k < 4; ++k) {
        ws.Qx[k] = ws.X[k];
        ws.Qy[k] = ws.Y[k];
        ws.X[k] = x2[k];
        ws.Y[k] = y2[k];
    }

    for (i = 0; i < num_pts; ++i) {
        uint64_t *dst = out_pts + (size_t)i * 8u;
        ws.op = X64_P256_OP_COZ_STEP;
        engine(&ws);
        if (i > 0u) {
            uint64_t *d = dz + (size_t)(i - 1u) * 4u;
            for (k = 0; k < 4; ++k) {
                d[k] = ws.T0[k];
            }
        }
        for (k = 0; k < 4; ++k) {
            dst[k] = ws.Qx[k];
            dst[4 + k] = ws.Qy[k];
        }
    }
    for (k = 0; k < 4; ++k) {
        z_out[k] = ws.Z[k];
    }
    if (initial_Z) {
        X64_WIPE(ws);
    }
}

/* Convert Co-Z out_pts[0..num_pts-1] to affine coordinates using z_inv = Z_last^-1
   and dz[0..num_pts-2]. Kept uECC_NOINLINE so ws does not overlap vli_field_inv_pub(). */
uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_precomp_apply_z(uint64_t *out_pts,
                                     const uint64_t *dz,
                                     const uint64_t *z_inv,
                                     unsigned num_pts,
                                     x64_p256_engine_fn_t engine) {
    x64_p256_ws ws __attribute__((aligned(32)));
    unsigned i, k;

    for (k = 0; k < 4; ++k) {
        ws.Z[k] = z_inv[k];
    }
    for (i = num_pts; i-- > 0u; ) {
        uint64_t *dst = out_pts + (size_t)i * 8u;
        for (k = 0; k < 4; ++k) {
            ws.X[k] = dst[k];
            ws.Y[k] = dst[4 + k];
        }
        if (i > 0u) {
            const uint64_t *d = dz + (size_t)(i - 1u) * 4u;
            for (k = 0; k < 4; ++k) {
                ws.Qx[k] = d[k];
            }
            ws.n_dbl = 1ull;
        } else {
            ws.n_dbl = 0ull;
        }
        ws.op = X64_P256_OP_APPLY_ZMUL;
        engine(&ws);
        for (k = 0; k < 4; ++k) {
            dst[k] = ws.X[k];
            dst[4 + k] = ws.Y[k];
        }
    }
}

/* Finalize Jacobian (rx, ry) with inverted z_inv: apply_z, conditionally negate Y
   if scalar was even, exit Montgomery domain, and store affine (X, Y) into result.
   Kept uECC_NOINLINE so ws does not overlap with vli_field_inv() on the stack. */
uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_finalize_affine(uint64_t *result,
                                     const uint64_t *rx,
                                     const uint64_t *ry,
                                     const uint64_t *z_inv,
                                     uint64_t even,
                                     x64_p256_engine_fn_t engine) {
    x64_p256_ws ws __attribute__((aligned(32)));
    unsigned k;

    for (k = 0; k < 4; ++k) {
        ws.X[k] = rx[k];
        ws.Y[k] = ry[k];
        ws.Z[k] = z_inv[k];
    }
    ws.n_dbl = 0ull;
    ws.op = X64_P256_OP_APPLY_ZMUL;
    engine(&ws);
    x64_p256_cneg_y(ws.Y, even);
    ws.op = X64_P256_OP_FROM_MONT;
    engine(&ws);
    for (k = 0; k < 4; ++k) {
        result[k] = ws.X[k];
        result[4 + k] = ws.Y[k];
    }
    X64_WIPE(ws);
}

/* Public ECDSA verification step: apply *nd pending doublings (fused with madd),
   then add signed affine point (pt[0..3], +-pt[4..7]). Handles Z==0, P==Q, P==-Q. */
uECC_CT_NOINLINE uECC_MAYBE_UNUSED
static void x64_p256_verify_add_pt(x64_p256_ws *ws,
                                                          int *z_zero,
                                                          int *nd,
                                                          const uint64_t *pt,
                                                          int neg,
                                                          x64_p256_engine_fn_t engine) {
    unsigned k;
    if (*z_zero) {
        for (k = 0; k < 4; ++k) {
            ws->X[k] = pt[k];
            ws->Y[k] = pt[4 + k];
            ws->Z[k] = x64_p256_mont_one[k];
        }
        x64_p256_neg_y_pub(ws->Y, neg);
        *z_zero = 0;
        *nd = 0;
        return;
    }
    for (k = 0; k < 4; ++k) {
        ws->Qx[k] = pt[k];
        ws->Qy[k] = pt[4 + k];
    }
    x64_p256_neg_y_pub(ws->Qy, neg);
    ws->n_dbl = (uint64_t)(*nd);
    ws->op = X64_P256_OP_DBL_MADD;
    *nd = 0;
    engine(ws);
    if (ws->hs_or == 0ull) {
        for (k = 0; k < 4; ++k) {
            ws->X[k] = ws->Qx[k];
            ws->Y[k] = ws->Qy[k];
            ws->Z[k] = x64_p256_mont_one[k];
        }
        ws->n_dbl = 1ull;
        ws->op = X64_P256_OP_DBL_N;
        engine(ws);
    }
    *z_zero = ((ws->Z[0] | ws->Z[1] | ws->Z[2] | ws->Z[3]) == 0ull);
}

/* Standalone wrappers for curve_double_jacobian / jacobian_madd_fast (used by
   VM=0/1/2, uECC_point_add, and W=0 fallback paths). */
uECC_MAYBE_UNUSED
static void x64_double_jacobian_p256(uECC_word_t *X1, uECC_word_t *Y1, uECC_word_t *Z1) {
    x64_p256_ws ws __attribute__((aligned(32)));
    unsigned i;
    for (i = 0; i < 4; ++i) {
        ws.X[i] = X1[i];
        ws.Y[i] = Y1[i];
        ws.Z[i] = Z1[i];
    }
    ws.n_dbl = 1ull;
    ws.op = X64_P256_OP_DBL_N;
    x64_p256_get_engine()(&ws);
    for (i = 0; i < 4; ++i) {
        X1[i] = ws.X[i];
        Y1[i] = ws.Y[i];
        Z1[i] = ws.Z[i];
    }
}

uECC_MAYBE_UNUSED
static uECC_word_t x64_jacobian_madd_p256(uECC_word_t *X1, uECC_word_t *Y1, uECC_word_t *Z1,
                                          const uECC_word_t *x2, const uECC_word_t *y2) {
    x64_p256_ws ws __attribute__((aligned(32)));
    unsigned i;
    for (i = 0; i < 4; ++i) {
        ws.X[i] = X1[i];
        ws.Y[i] = Y1[i];
        ws.Z[i] = Z1[i];
        ws.Qx[i] = x2[i];
        ws.Qy[i] = y2[i];
    }
    ws.n_dbl = 0ull;
    ws.op = X64_P256_OP_DBL_MADD;
    x64_p256_get_engine()(&ws);
    for (i = 0; i < 4; ++i) {
        X1[i] = ws.X[i];
        Y1[i] = ws.Y[i];
        Z1[i] = ws.Z[i];
    }
    return x64_p256_is_zero_mask(ws.hs_or);
}

#define asm_double_jacobian_secp256r1 1
#define asm_jacobian_madd_secp256r1 1

#undef X64_P256_LD_A
#undef X64_P256_ST_A
#undef X64_P256_SUB_M
#undef X64_P256_RSUB_M
#undef X64_P256_ADD_M
#undef X64_P256_TRI_HALF_A
#undef X64_P256_ENGINE_BODY
#ifdef X64_P256_SQR4X4_MEM_ADX
    #undef X64_P256_SQR4X4_MEM_ADX
    #undef X64_P256_MUL4X4_TO_REGS_ADX
    #undef X64_P256_RED_STEP_ADX
    #undef X64_P256_MONT_REDUCE_TAIL_ADX
#endif
#ifdef X64_P256_SQR4X4_MEM_BASE
    #undef X64_P256_SQR4X4_MEM_BASE
    #undef X64_P256_MUL_BASE_ROW
    #undef X64_P256_MUL4X4_TO_REGS_BASE
    #undef X64_P256_RED_STEP_BASE
    #undef X64_P256_MONT_REDUCE_TAIL_BASE
#endif

#endif /* uECC_USE_X64_P256_POINT_ASM */
#endif /* _UECC_ASM_X64_P256_POINT_H_ */
