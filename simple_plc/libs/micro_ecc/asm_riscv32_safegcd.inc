/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* 30-bit signed-limb SafeGCD kernels for 32-bit RISC-V with M extension (RV32IM, excluding RV32E).
   - Strictly branchless s30_divsteps using srai / xor / and / sub (zero secret branches)
   - Zero-libcall s30_divsteps_var when uECC_SAFEGCD_VT is enabled
   - Native RV32IM mul / mulh + sltu carry-chain s30_update_de_asm and s30_update_fg_asm
   - Fixed-register kernels avoid s0/fp, sp, ra, gp, and tp so they work safely under both
     GCC and Clang with or without -fomit-frame-pointer.
   Layout: de = { d[N], e[N], mod[N] } and fg = { f[N], g[N] } (signed 30-bit limbs,
   N = S30_LIMBS_MAX = 9 or 13 with 384-bit curves); t = { u, v, q, r }.
   Included from modinv.inc when uECC_SAFEGCD == 1 && uECC_IS_RISCV32_ASM && uECC_RV_SAFEGCD_ASM. */

#ifndef _UECC_ASM_RISCV32_SAFEGCD_H_
#define _UECC_ASM_RISCV32_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define RV32_S30_E0 "52"    /* 4 * 13 */
    #define RV32_S30_E4 "56"    /* 4 * 13 + 4 */
    #define RV32_S30_M0 "104"   /* 8 * 13 */
    #define RV32_S30_M4 "108"   /* 8 * 13 + 4 */
#else
    #define RV32_S30_E0 "36"    /* 4 * 9 */
    #define RV32_S30_E4 "40"    /* 4 * 9 + 4 */
    #define RV32_S30_M0 "72"    /* 8 * 9 */
    #define RV32_S30_M4 "76"    /* 8 * 9 + 4 */
#endif

#if uECC_SAFEGCD_CT
/* Constant-time 30 half-delta divsteps on the low 30 bits of f (odd) and g.
   Strictly branchless RV32I loop (only the public counter cnt == 0..30 branches). */
uECC_CT_NOINLINE static int32_t s30_divsteps(int32_t zeta, uint32_t f, uint32_t g, s30_trans *t) {
    uint32_t u = 1u, v = 0u, q = 0u, r = 1u;
    uint32_t cnt = 15u;
    uint32_t c1, c2, t0;
#define RV32_S30_DIVSTEP_BODY \
        "srai  %[c1], %[zeta], 31 \n\t" \
        "andi  %[c2], %[g], 1 \n\t" \
        "sub   %[c2], zero, %[c2] \n\t" \
        "xor   %[t0], %[f], %[c1] \n\t" \
        "sub   %[t0], %[t0], %[c1] \n\t" \
        "and   %[t0], %[t0], %[c2] \n\t" \
        "add   %[g], %[g], %[t0] \n\t" \
        "xor   %[t0], %[u], %[c1] \n\t" \
        "sub   %[t0], %[t0], %[c1] \n\t" \
        "and   %[t0], %[t0], %[c2] \n\t" \
        "add   %[q], %[q], %[t0] \n\t" \
        "xor   %[t0], %[v], %[c1] \n\t" \
        "sub   %[t0], %[t0], %[c1] \n\t" \
        "and   %[t0], %[t0], %[c2] \n\t" \
        "add   %[r], %[r], %[t0] \n\t" \
        "and   %[c1], %[c1], %[c2] \n\t" \
        "xor   %[zeta], %[zeta], %[c1] \n\t" \
        "addi  %[zeta], %[zeta], -1 \n\t" \
        "and   %[t0], %[g], %[c1] \n\t" \
        "add   %[f], %[f], %[t0] \n\t" \
        "and   %[t0], %[q], %[c1] \n\t" \
        "add   %[u], %[u], %[t0] \n\t" \
        "and   %[t0], %[r], %[c1] \n\t" \
        "add   %[v], %[v], %[t0] \n\t" \
        "srli  %[g], %[g], 1 \n\t" \
        "slli  %[u], %[u], 1 \n\t" \
        "slli  %[v], %[v], 1 \n\t"
    __asm__ volatile (
        "1: \n\t"
        RV32_S30_DIVSTEP_BODY
        RV32_S30_DIVSTEP_BODY
        "addi  %[cnt], %[cnt], -1 \n\t"
        "bnez  %[cnt], 1b \n\t"
#undef RV32_S30_DIVSTEP_BODY
        : [zeta] "+&r" (zeta), [f] "+&r" (f), [g] "+&r" (g),
          [u] "+&r" (u), [v] "+&r" (v), [q] "+&r" (q), [r] "+&r" (r),
          [cnt] "+&r" (cnt),
          [c1] "=&r" (c1), [c2] "=&r" (c2), [t0] "=&r" (t0)
        :
        :
    );
    t->u = (int32_t)u;
    t->v = (int32_t)v;
    t->q = (int32_t)q;
    t->r = (int32_t)r;
    return zeta;
}
#define asm_s30_divsteps 1
#endif /* uECC_SAFEGCD_CT */

#if uECC_SAFEGCD_VT
/* Freestanding 32-bit count-trailing-zeros (zero libgcc dependency on base RV32IM). */
static int rv32_s30_ctz32(uint32_t x) {
#if defined(__riscv_zbb)
    return __builtin_ctz(x);
#else
    int n = 0;
    if ((x & 0xFFFFu) == 0) { n += 16; x >>= 16; }
    if ((x & 0xFFu) == 0)   { n += 8;  x >>= 8;  }
    if ((x & 0xFu) == 0)    { n += 4;  x >>= 4;  }
    if ((x & 0x3u) == 0)    { n += 2;  x >>= 2;  }
    if ((x & 0x1u) == 0)    { n += 1; }
    return n;
#endif
}

/* Variable-time 30 divsteps (libsecp256k1 divsteps_30_var). */
uECC_NOINLINE static int32_t s30_divsteps_var(int32_t eta, uint32_t f, uint32_t g, s30_trans *t) {
    uint32_t u = 1u, v = 0u, q = 0u, r = 1u;
    uint32_t m, w, x;
    int i = 30, limit, zeros;
    for (;;) {
        zeros = rv32_s30_ctz32(g | (0xFFFFFFFFu << i));
        g >>= zeros;
        u <<= zeros;
        v <<= zeros;
        eta -= zeros;
        i -= zeros;
        if (i == 0) {
            break;
        }
        if (eta < 0) {
            eta = -eta;
            x = f; f = g; g = (uint32_t)0 - x;
            x = u; u = q; q = (uint32_t)0 - x;
            x = v; v = r; r = (uint32_t)0 - x;
        }
        limit = ((int)eta + 1) > i ? i : ((int)eta + 1);
        m = (0xFFFFFFFFu >> (32 - limit)) & 63u;
        w = (f * g * (f * f - 2u)) & m;
        g += f * w;
        q += u * w;
        r += v * w;
    }
    t->u = (int32_t)u;
    t->v = (int32_t)v;
    t->q = (int32_t)q;
    t->r = (int32_t)r;
    return eta;
}
#define asm_s30_divsteps_var 1
#endif /* uECC_SAFEGCD_VT */

/* Signed 64-bit MAC: (ch:cl) += (int64_t)a * (int64_t)b using RV32IM mul/mulh + sltu carry. */
#define RV32_S30_MAC(cl, ch, a, b) \
    "mul   t1, " a ", " b " \n\t" \
    "mulh  t2, " a ", " b " \n\t" \
    "add   " cl ", " cl ", t1 \n\t" \
    "sltu  t3, " cl ", t1 \n\t" \
    "add   " ch ", " ch ", t2 \n\t" \
    "add   " ch ", " ch ", t3 \n\t"

/* Arithmetic right shift by 30 of signed 64-bit (ch:cl). */
#if uECC_RV_HAS_ZBA
#define RV32_S30_SHR30(cl, ch) \
    "srli  " cl ", " cl ", 30 \n\t" \
    "sh2add " cl ", " ch ", " cl " \n\t" \
    "srai  " ch ", " ch ", 30 \n\t"
#else
#define RV32_S30_SHR30(cl, ch) \
    "srli  " cl ", " cl ", 30 \n\t" \
    "slli  t3, " ch ", 2 \n\t" \
    "or    " cl ", " cl ", t3 \n\t" \
    "srai  " ch ", " ch ", 30 \n\t"
#endif

/* (d, e) = t * (d, e) / 2^30 mod modulus (see s30_update_de in modinv.inc). */
uECC_CT_NOINLINE static void s30_update_de_asm(int32_t *de,
                                               const int32_t *t,
                                               uint32_t mod_inv30,
                                               uint32_t len) {
    register int32_t *a0 __asm__("a0") = de;
    register const int32_t *a1 __asm__("a1") = t;
    register uint32_t a2 __asm__("a2") = mod_inv30;
    register uint32_t a3 __asm__("a3") = len;
    __asm__ volatile (
        /* Load u=s1, v=s2, q=s3, r=s4. */
        "lw    s1, 0(a1) \n\t"
        "lw    s2, 4(a1) \n\t"
        "lw    s3, 8(a1) \n\t"
        "lw    s4, 12(a1) \n\t"
        /* cnt = len - 1; sd = d[len-1] >> 31; se = e[len-1] >> 31. */
        "addi  a3, a3, -1 \n\t"
#if uECC_RV_HAS_ZBA
        "sh2add t1, a3, a0 \n\t"
#else
        "slli  t0, a3, 2 \n\t"
        "add   t1, a0, t0 \n\t"
#endif
        "lw    t2, 0(t1) \n\t"
        "srai  t2, t2, 31 \n\t"
        "lw    t3, " RV32_S30_E0 "(t1) \n\t"
        "srai  t3, t3, 31 \n\t"
        /* md = (u & sd) + (v & se) -> s5; me = (q & sd) + (r & se) -> a6. */
        "and   s5, s1, t2 \n\t"
        "and   t1, s2, t3 \n\t"
        "add   s5, s5, t1 \n\t"
        "and   a6, s3, t2 \n\t"
        "and   t1, s4, t3 \n\t"
        "add   a6, a6, t1 \n\t"
        /* Reuse a1 as 30-bit mask 0x3FFFFFFF. */
        "li    a1, -1 \n\t"
        "srli  a1, a1, 2 \n\t"
        /* Limb 0: cd = u*d0 + v*e0 (t4:a7), ce = q*d0 + r*e0 (t6:t5). */
        "lw    a4, 0(a0) \n\t"
        "lw    a5, " RV32_S30_E0 "(a0) \n\t"
        "lw    t0, " RV32_S30_M0 "(a0) \n\t"
        "mul   a7, s1, a4 \n\t"
        "mulh  t4, s1, a4 \n\t"
        RV32_S30_MAC("a7", "t4", "s2", "a5")
        "mul   t5, s3, a4 \n\t"
        "mulh  t6, s3, a4 \n\t"
        RV32_S30_MAC("t5", "t6", "s4", "a5")
        /* md -= (inv * cd + md) & 0x3FFFFFFF; me -= (inv * ce + me) & 0x3FFFFFFF. */
        "mul   t1, a2, a7 \n\t"
        "add   t1, t1, s5 \n\t"
        "and   t1, t1, a1 \n\t"
        "sub   s5, s5, t1 \n\t"
        "mul   t1, a2, t5 \n\t"
        "add   t1, t1, a6 \n\t"
        "and   t1, t1, a1 \n\t"
        "sub   a6, a6, t1 \n\t"
        RV32_S30_MAC("a7", "t4", "t0", "s5")
        RV32_S30_MAC("t5", "t6", "t0", "a6")
        RV32_S30_SHR30("a7", "t4")
        RV32_S30_SHR30("t5", "t6")
        "beqz  a3, 2f \n\t"
        /* Limbs 1..len-1. */
        "1: \n\t"
        "lw    a4, 4(a0) \n\t"
        "lw    a5, " RV32_S30_E4 "(a0) \n\t"
        "lw    t0, " RV32_S30_M4 "(a0) \n\t"
        RV32_S30_MAC("a7", "t4", "s1", "a4")
        RV32_S30_MAC("a7", "t4", "s2", "a5")
        RV32_S30_MAC("a7", "t4", "t0", "s5")
        "and   t1, a7, a1 \n\t"
        "sw    t1, 0(a0) \n\t"
        RV32_S30_SHR30("a7", "t4")
        RV32_S30_MAC("t5", "t6", "s3", "a4")
        RV32_S30_MAC("t5", "t6", "s4", "a5")
        RV32_S30_MAC("t5", "t6", "t0", "a6")
        "and   t1, t5, a1 \n\t"
        "sw    t1, " RV32_S30_E0 "(a0) \n\t"
        RV32_S30_SHR30("t5", "t6")
        "addi  a0, a0, 4 \n\t"
        "addi  a3, a3, -1 \n\t"
        "bnez  a3, 1b \n\t"
        "2: \n\t"
        "sw    a7, 0(a0) \n\t"
        "sw    t5, " RV32_S30_E0 "(a0) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3)
        :
        : "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5",
          "memory"
    );
}

/* (f, g) = t * (f, g) / 2^30 (exact; see s30_update_fg in modinv.inc). */
uECC_CT_NOINLINE static void s30_update_fg_asm(int32_t *fg, const int32_t *t, uint32_t len) {
    register int32_t *a0 __asm__("a0") = fg;
    register const int32_t *a1 __asm__("a1") = t;
    register uint32_t a2 __asm__("a2") = len;
    __asm__ volatile (
        "lw    s1, 0(a1) \n\t"
        "lw    a5, 4(a1) \n\t"
        "lw    a6, 8(a1) \n\t"
        "lw    a7, 12(a1) \n\t"
        "li    a1, -1 \n\t"
        "srli  a1, a1, 2 \n\t"
        "addi  a2, a2, -1 \n\t"
        /* Limb 0: cf = u*f0 + v*g0 (t4:t0), cg = q*f0 + r*g0 (t6:t5). */
        "lw    a3, 0(a0) \n\t"
        "lw    a4, " RV32_S30_E0 "(a0) \n\t"
        "mul   t0, s1, a3 \n\t"
        "mulh  t4, s1, a3 \n\t"
        RV32_S30_MAC("t0", "t4", "a5", "a4")
        "mul   t5, a6, a3 \n\t"
        "mulh  t6, a6, a3 \n\t"
        RV32_S30_MAC("t5", "t6", "a7", "a4")
        RV32_S30_SHR30("t0", "t4")
        RV32_S30_SHR30("t5", "t6")
        "beqz  a2, 2f \n\t"
        "1: \n\t"
        "lw    a3, 4(a0) \n\t"
        "lw    a4, " RV32_S30_E4 "(a0) \n\t"
        RV32_S30_MAC("t0", "t4", "s1", "a3")
        RV32_S30_MAC("t0", "t4", "a5", "a4")
        "and   t1, t0, a1 \n\t"
        "sw    t1, 0(a0) \n\t"
        RV32_S30_SHR30("t0", "t4")
        RV32_S30_MAC("t5", "t6", "a6", "a3")
        RV32_S30_MAC("t5", "t6", "a7", "a4")
        "and   t1, t5, a1 \n\t"
        "sw    t1, " RV32_S30_E0 "(a0) \n\t"
        RV32_S30_SHR30("t5", "t6")
        "addi  a0, a0, 4 \n\t"
        "addi  a2, a2, -1 \n\t"
        "bnez  a2, 1b \n\t"
        "2: \n\t"
        "sw    t0, 0(a0) \n\t"
        "sw    t5, " RV32_S30_E0 "(a0) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1",
          "memory"
    );
}

#undef RV32_S30_MAC
#undef RV32_S30_SHR30
#undef RV32_S30_E0
#undef RV32_S30_E4
#undef RV32_S30_M0
#undef RV32_S30_M4

#undef asm_s30_update
#define asm_s30_update 1

#endif /* _UECC_ASM_RISCV32_SAFEGCD_H_ */
