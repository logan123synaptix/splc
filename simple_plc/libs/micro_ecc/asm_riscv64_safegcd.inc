/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* 62-bit signed-limb SafeGCD modular inversion for 64-bit RISC-V with M extension (RV64IM).
   Implements Bernstein-Yang half-delta divsteps in 62-bit limbs (base RV64IM, no Zbb required):
   - Strictly branchless s62_divsteps using srai / xor / and / sub (zero secret branches)
   - Zero-libcall s62_divsteps_var when uECC_SAFEGCD_VT is enabled
   - Native RV64IM mul / mulh + sltu carry-chain s62_update_de and s62_update_fg
   - Supports uECC_SAFEGCD_OPT (exact public-B batches + deterministic f/g limb shrinking)
     and uECC_SAFEGCD_MONT_DIRECT (generalized e_init scaling).
   - Fixed-register kernels avoid s0/fp, sp, ra, gp, and tp so they work safely under both
     GCC and Clang with or without -fomit-frame-pointer.
   Included from modinv.inc when uECC_SAFEGCD == 1 && uECC_IS_RISCV64_ASM && uECC_RV_SAFEGCD_ASM. */

#ifndef _UECC_ASM_RISCV64_SAFEGCD_H_
#define _UECC_ASM_RISCV64_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define S62_LIMBS_MAX 7                     /* 7 * 62 = 434 >= 384 + 2 bits */
#else
    #define S62_LIMBS_MAX 5                     /* 5 * 62 = 310 >= 256 + 2 bits */
#endif
#define S62_MASK ((uint64_t)0x3FFFFFFFFFFFFFFFull)

/* Transition matrix [u v; q r] for a batch of 62 divsteps (scaled by 2^62). */
typedef struct {
    int64_t u, v, q, r;
} s62_trans;

#if uECC_SAFEGCD_OPT
    #define S62_LEN_BITS_RAW(bits) ((wordcount_t)(((bits) + 2u + 61u) / 62u))
    #define S62_LEN_BITS(bits) ((wordcount_t)((S62_LEN_BITS_RAW(bits) < 2) ? 2 : S62_LEN_BITS_RAW(bits)))
#else
    #define S62_LEN_RAW(num_words) ((wordcount_t)(((num_words) * 64 + 2 + 61) / 62))
    #define S62_LEN(num_words) ((wordcount_t)((S62_LEN_RAW(num_words) < 2) ? 2 : S62_LEN_RAW(num_words)))
#endif

/* Opaque arithmetic sign mask (-1 if x < 0, else 0) preventing secret-sign branches. */
static int64_t rv64_s62_sign_mask(int64_t x) {
    int64_t m;
    __asm__ volatile (
        "srai  %[m], %[x], 63 \n\t"
        : [m] "=r" (m)
        : [x] "r" (x)
    );
    return m;
}

#if uECC_SAFEGCD_CT
/* Freestanding volatile stack wipe for secret inversion buffers. */
static void rv64_s62_wipe(int64_t *buf, unsigned count) {
    volatile int64_t *p = buf;
    unsigned i;
    for (i = 0; i < count; ++i) {
        p[i] = 0;
    }
}
#define RV64_S62_WIPE(arr) rv64_s62_wipe((arr), (unsigned)(sizeof(arr) / sizeof((arr)[0])))

#if !uECC_SAFEGCD_OPT
static wordcount_t s62_batches_for(wordcount_t num_words) {
    if (num_words == 4) {
        return 10;
    }
#if uECC_SUPPORTS_384
    if (num_words == 6) {
        return 15;
    }
#endif
    if (num_words == 3) {
        return 8;
    }
    {
        uint32_t bits = (uint32_t)num_words * 64u;
        uint32_t steps = (45907u * bits + 26313u) / 19929u;
        return (wordcount_t)((steps + 61u) / 62u);
    }
}
#endif /* !uECC_SAFEGCD_OPT */
#endif /* uECC_SAFEGCD_CT */

/* Convert num_words 64-bit words to len unsigned 62-bit limbs in r. */
static void vli_to_s62(int64_t *r,
                       const uECC_word_t *a,
                       wordcount_t num_words,
                       wordcount_t len) {
    if (num_words == 4 && len == 5) {
        uint64_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
        r[0] = (int64_t)(a0 & S62_MASK);
        r[1] = (int64_t)(((a0 >> 62) | (a1 << 2)) & S62_MASK);
        r[2] = (int64_t)(((a1 >> 60) | (a2 << 4)) & S62_MASK);
        r[3] = (int64_t)(((a2 >> 58) | (a3 << 6)) & S62_MASK);
        r[4] = (int64_t)(a3 >> 56);
        return;
    }
#if uECC_SUPPORTS_384
    if (num_words == 6 && len == 7) {
        uint64_t a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3], a4 = a[4], a5 = a[5];
        r[0] = (int64_t)(a0 & S62_MASK);
        r[1] = (int64_t)(((a0 >> 62) | (a1 << 2)) & S62_MASK);
        r[2] = (int64_t)(((a1 >> 60) | (a2 << 4)) & S62_MASK);
        r[3] = (int64_t)(((a2 >> 58) | (a3 << 6)) & S62_MASK);
        r[4] = (int64_t)(((a3 >> 56) | (a4 << 8)) & S62_MASK);
        r[5] = (int64_t)(((a4 >> 54) | (a5 << 10)) & S62_MASK);
        r[6] = (int64_t)(a5 >> 52);
        return;
    }
#endif
    {
        wordcount_t i;
        for (i = 0; i < len; ++i) {
            unsigned bit_pos = (unsigned)i * 62u;
            wordcount_t w = (wordcount_t)(bit_pos >> 6);
            unsigned sh = bit_pos & 63u;
            uint64_t lo = (w < num_words) ? (a[w] >> sh) : 0u;
            uint64_t hi = (sh > 2u && (w + 1) < num_words) ? (a[w + 1] << (64u - sh)) : 0u;
            r[i] = (int64_t)((lo | hi) & S62_MASK);
        }
    }
}

/* Convert normalized 62-bit limbs (all in [0, 2^62)) back to num_words 64-bit words. */
static void s62_to_vli(uECC_word_t *result,
                       const int64_t *r,
                       wordcount_t num_words,
                       wordcount_t len) {
    if (num_words == 4 && len == 5) {
        uint64_t r0 = (uint64_t)r[0], r1 = (uint64_t)r[1], r2 = (uint64_t)r[2];
        uint64_t r3 = (uint64_t)r[3], r4 = (uint64_t)r[4];
        result[0] = r0 | (r1 << 62);
        result[1] = (r1 >> 2) | (r2 << 60);
        result[2] = (r2 >> 4) | (r3 << 58);
        result[3] = (r3 >> 6) | (r4 << 56);
        return;
    }
#if uECC_SUPPORTS_384
    if (num_words == 6 && len == 7) {
        uint64_t r0 = (uint64_t)r[0], r1 = (uint64_t)r[1], r2 = (uint64_t)r[2];
        uint64_t r3 = (uint64_t)r[3], r4 = (uint64_t)r[4], r5 = (uint64_t)r[5];
        uint64_t r6 = (uint64_t)r[6];
        result[0] = r0 | (r1 << 62);
        result[1] = (r1 >> 2) | (r2 << 60);
        result[2] = (r2 >> 4) | (r3 << 58);
        result[3] = (r3 >> 6) | (r4 << 56);
        result[4] = (r4 >> 8) | (r5 << 54);
        result[5] = (r5 >> 10) | (r6 << 52);
        return;
    }
#endif
    {
        wordcount_t wi;
        for (wi = 0; wi < num_words; ++wi) {
            unsigned bit_pos = (unsigned)wi * 64u;
            wordcount_t li = (wordcount_t)(bit_pos / 62u);
            unsigned sh = bit_pos % 62u;
            uint64_t val = (li < len) ? ((uint64_t)r[li] >> sh) : 0u;
            unsigned rem = 62u - sh;
            if ((li + 1) < len) {
                val |= (uint64_t)r[li + 1] << rem;
            }
            if (rem < 2u && (li + 2) < len) {
                val |= (uint64_t)r[li + 2] << (rem + 62u);
            }
            result[wi] = val;
        }
    }
}

#if uECC_SAFEGCD_CT
/* Constant-time 62 half-delta divsteps on the low 62 bits of f (odd) and g.
   Strictly branchless RV64I loop (only the public counter cnt == 0..62 branches). */
uECC_CT_NOINLINE static int64_t s62_divsteps(int64_t zeta, uint64_t f, uint64_t g, s62_trans *t) {
    uint64_t u = 1u, v = 0u, q = 0u, r = 1u;
    uint64_t cnt = 31u;
    uint64_t c1, c2, t0;
#define RV64_S62_DIVSTEP_BODY \
        "srai  %[c1], %[zeta], 63 \n\t" \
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
        RV64_S62_DIVSTEP_BODY
        RV64_S62_DIVSTEP_BODY
        "addi  %[cnt], %[cnt], -1 \n\t"
        "bnez  %[cnt], 1b \n\t"
#undef RV64_S62_DIVSTEP_BODY
        : [zeta] "+&r" (zeta), [f] "+&r" (f), [g] "+&r" (g),
          [u] "+&r" (u), [v] "+&r" (v), [q] "+&r" (q), [r] "+&r" (r),
          [cnt] "+&r" (cnt),
          [c1] "=&r" (c1), [c2] "=&r" (c2), [t0] "=&r" (t0)
        :
        :
    );
    t->u = (int64_t)u;
    t->v = (int64_t)v;
    t->q = (int64_t)q;
    t->r = (int64_t)r;
    return zeta;
}
#endif /* uECC_SAFEGCD_CT */

#if uECC_SAFEGCD_VT
/* Freestanding 64-bit count-trailing-zeros (zero libgcc dependency on base RV64IM). */
static int rv64_s62_ctz64(uint64_t x) {
#if defined(__riscv_zbb)
    return __builtin_ctzll(x);
#else
    int n = 0;
    if ((x & 0xFFFFFFFFull) == 0) { n += 32; x >>= 32; }
    if ((x & 0xFFFFull) == 0)     { n += 16; x >>= 16; }
    if ((x & 0xFFull) == 0)       { n += 8;  x >>= 8;  }
    if ((x & 0xFull) == 0)        { n += 4;  x >>= 4;  }
    if ((x & 0x3ull) == 0)        { n += 2;  x >>= 2;  }
    if ((x & 0x1ull) == 0)        { n += 1; }
    return n;
#endif
}

/* Variable-time 62 divsteps (libsecp256k1 modinv64_divsteps_62_var). */
uECC_CT_NOINLINE static int64_t s62_divsteps_var(int64_t eta, uint64_t f, uint64_t g, s62_trans *t) {
    uint64_t u = 1u, v = 0u, q = 0u, r = 1u;
    int i = 62;
    for (;;) {
        int zeros = rv64_s62_ctz64(g | ((~(uint64_t)0) << i));
        uint64_t m, w, x;
        int limit;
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
            x = f; f = g; g = (uint64_t)0 - x;
            x = u; u = q; q = (uint64_t)0 - x;
            x = v; v = r; r = (uint64_t)0 - x;
        }
        limit = ((int)eta + 1) > i ? i : ((int)eta + 1);
        m = ((~(uint64_t)0) >> (64 - limit)) & 63u;
        w = (f * g * (f * f - 2u)) & m;
        g += f * w;
        q += u * w;
        r += v * w;
    }
    t->u = (int64_t)u;
    t->v = (int64_t)v;
    t->q = (int64_t)q;
    t->r = (int64_t)r;
    return eta;
}
#endif /* uECC_SAFEGCD_VT */

/* Signed 128-bit MAC: (ch:cl) += (int128_t)a * (int128_t)b using RV64IM mul/mulh + sltu carry. */
#define RV64_S62_MAC(cl, ch, a, b) \
    "mul   t1, " a ", " b " \n\t" \
    "mulh  t2, " a ", " b " \n\t" \
    "add   " cl ", " cl ", t1 \n\t" \
    "sltu  t3, " cl ", t1 \n\t" \
    "add   " ch ", " ch ", t2 \n\t" \
    "add   " ch ", " ch ", t3 \n\t"

/* Arithmetic right shift by 62 of signed 128-bit (ch:cl). */
#if uECC_RV_HAS_ZBA
#define RV64_S62_SHR62(cl, ch) \
    "srli  " cl ", " cl ", 62 \n\t" \
    "sh2add " cl ", " ch ", " cl " \n\t" \
    "srai  " ch ", " ch ", 62 \n\t"
#else
#define RV64_S62_SHR62(cl, ch) \
    "srli  " cl ", " cl ", 62 \n\t" \
    "slli  t3, " ch ", 2 \n\t" \
    "or    " cl ", " cl ", t3 \n\t" \
    "srai  " ch ", " ch ", 62 \n\t"
#endif

/* (d, e) = t * (d, e) / 2^62 mod modulus, keeping d and e in (-2 * modulus, modulus). */
uECC_CT_NOINLINE static void s62_update_de(int64_t *d,
                                           int64_t *e,
                                           const s62_trans *t,
                                           const int64_t *mod,
                                           uint64_t mod_inv62,
                                           wordcount_t len) {
    register int64_t *a0 __asm__("a0") = d;
    register int64_t *a1 __asm__("a1") = e;
    register const s62_trans *a2 __asm__("a2") = t;
    register const int64_t *a3 __asm__("a3") = mod;
    register uint64_t a4 __asm__("a4") = mod_inv62;
    register uint64_t a5 __asm__("a5") = (uint64_t)(uint8_t)len;
    __asm__ volatile (
        /* Load transition matrix u=s1, v=s2, q=s3, r=s4. */
        "ld    s1, 0(a2) \n\t"
        "ld    s2, 8(a2) \n\t"
        "ld    s3, 16(a2) \n\t"
        "ld    s4, 24(a2) \n\t"
        /* cnt = len - 1; sd = d[len-1] >> 63; se = e[len-1] >> 63. */
        "addi  a5, a5, -1 \n\t"
#if uECC_RV_HAS_ZBA
        "sh3add t1, a5, a0 \n\t"
        "ld    t2, 0(t1) \n\t"
        "srai  t2, t2, 63 \n\t"
        "sh3add t1, a5, a1 \n\t"
#else
        "slli  t0, a5, 3 \n\t"
        "add   t1, a0, t0 \n\t"
        "ld    t2, 0(t1) \n\t"
        "srai  t2, t2, 63 \n\t"
        "add   t1, a1, t0 \n\t"
#endif
        "ld    t3, 0(t1) \n\t"
        "srai  t3, t3, 63 \n\t"
        /* md = (u & sd) + (v & se) -> s5; me = (q & sd) + (r & se) -> s6. */
        "and   s5, s1, t2 \n\t"
        "and   t1, s2, t3 \n\t"
        "add   s5, s5, t1 \n\t"
        "and   s6, s3, t2 \n\t"
        "and   t1, s4, t3 \n\t"
        "add   s6, s6, t1 \n\t"
        /* Reuse a2 as 62-bit mask 0x3FFFFFFFFFFFFFFF. */
        "li    a2, -1 \n\t"
        "srli  a2, a2, 2 \n\t"
        /* Limb 0: cd = u*d0 + v*e0 (t4:s7), ce = q*d0 + r*e0 (t6:t5). */
        "ld    a6, 0(a0) \n\t"
        "ld    a7, 0(a1) \n\t"
        "ld    t0, 0(a3) \n\t"
        "mul   s7, s1, a6 \n\t"
        "mulh  t4, s1, a6 \n\t"
        RV64_S62_MAC("s7", "t4", "s2", "a7")
        "mul   t5, s3, a6 \n\t"
        "mulh  t6, s3, a6 \n\t"
        RV64_S62_MAC("t5", "t6", "s4", "a7")
        /* Adjust md, me so bottom 62 bits of cd + m0*md and ce + m0*me are zero. */
        "mul   t1, a4, s7 \n\t"
        "add   t1, t1, s5 \n\t"
        "and   t1, t1, a2 \n\t"
        "sub   s5, s5, t1 \n\t"
        "mul   t1, a4, t5 \n\t"
        "add   t1, t1, s6 \n\t"
        "and   t1, t1, a2 \n\t"
        "sub   s6, s6, t1 \n\t"
        RV64_S62_MAC("s7", "t4", "t0", "s5")
        RV64_S62_MAC("t5", "t6", "t0", "s6")
        RV64_S62_SHR62("s7", "t4")
        RV64_S62_SHR62("t5", "t6")
        "beqz  a5, 2f \n\t"
        /* Limbs 1..len-1. */
        "1: \n\t"
        "ld    a6, 8(a0) \n\t"
        "ld    a7, 8(a1) \n\t"
        "ld    t0, 8(a3) \n\t"
        "addi  a3, a3, 8 \n\t"
        RV64_S62_MAC("s7", "t4", "s1", "a6")
        RV64_S62_MAC("s7", "t4", "s2", "a7")
        RV64_S62_MAC("s7", "t4", "t0", "s5")
        "and   t1, s7, a2 \n\t"
        "sd    t1, 0(a0) \n\t"
        "addi  a0, a0, 8 \n\t"
        RV64_S62_SHR62("s7", "t4")
        RV64_S62_MAC("t5", "t6", "s3", "a6")
        RV64_S62_MAC("t5", "t6", "s4", "a7")
        RV64_S62_MAC("t5", "t6", "t0", "s6")
        "and   t1, t5, a2 \n\t"
        "sd    t1, 0(a1) \n\t"
        "addi  a1, a1, 8 \n\t"
        RV64_S62_SHR62("t5", "t6")
        "addi  a5, a5, -1 \n\t"
        "bnez  a5, 1b \n\t"
        "2: \n\t"
        "sd    s7, 0(a0) \n\t"
        "sd    t5, 0(a1) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3), "+r" (a4), "+r" (a5)
        :
        : "a6", "a7", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7",
          "memory"
    );
}

/* (f, g) = t * (f, g) / 2^62 (exact). */
uECC_CT_NOINLINE static void s62_update_fg(int64_t *f, int64_t *g, const s62_trans *t, wordcount_t len) {
    register int64_t *a0 __asm__("a0") = f;
    register int64_t *a1 __asm__("a1") = g;
    register const s62_trans *a2 __asm__("a2") = t;
    register uint64_t a3 __asm__("a3") = (uint64_t)(uint8_t)len;
    __asm__ volatile (
        "ld    s1, 0(a2) \n\t"
        "ld    s2, 8(a2) \n\t"
        "ld    a6, 16(a2) \n\t"
        "ld    a7, 24(a2) \n\t"
        "li    a2, -1 \n\t"
        "srli  a2, a2, 2 \n\t"
        "addi  a3, a3, -1 \n\t"
        /* Limb 0: cf = u*f0 + v*g0 (t4:t0), cg = q*f0 + r*g0 (t6:t5). */
        "ld    a4, 0(a0) \n\t"
        "ld    a5, 0(a1) \n\t"
        "mul   t0, s1, a4 \n\t"
        "mulh  t4, s1, a4 \n\t"
        RV64_S62_MAC("t0", "t4", "s2", "a5")
        "mul   t5, a6, a4 \n\t"
        "mulh  t6, a6, a4 \n\t"
        RV64_S62_MAC("t5", "t6", "a7", "a5")
        RV64_S62_SHR62("t0", "t4")
        RV64_S62_SHR62("t5", "t6")
        "beqz  a3, 2f \n\t"
        "1: \n\t"
        "ld    a4, 8(a0) \n\t"
        "ld    a5, 8(a1) \n\t"
        RV64_S62_MAC("t0", "t4", "s1", "a4")
        RV64_S62_MAC("t0", "t4", "s2", "a5")
        "and   t1, t0, a2 \n\t"
        "sd    t1, 0(a0) \n\t"
        "addi  a0, a0, 8 \n\t"
        RV64_S62_SHR62("t0", "t4")
        RV64_S62_MAC("t5", "t6", "a6", "a4")
        RV64_S62_MAC("t5", "t6", "a7", "a5")
        "and   t1, t5, a2 \n\t"
        "sd    t1, 0(a1) \n\t"
        "addi  a1, a1, 8 \n\t"
        RV64_S62_SHR62("t5", "t6")
        "addi  a3, a3, -1 \n\t"
        "bnez  a3, 1b \n\t"
        "2: \n\t"
        "sd    t0, 0(a0) \n\t"
        "sd    t5, 0(a1) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3)
        :
        : "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2",
          "memory"
    );
}

#undef RV64_S62_MAC
#undef RV64_S62_SHR62

/* Brings r from (-2 * modulus, modulus) to [0, modulus), negating first if sign < 0.
   Uses rv64_s62_sign_mask() so LLVM/GCC never emit secret-sign branches. */
uECC_CT_NOINLINE static void s62_normalize(int64_t *r, int64_t sign, const int64_t *mod, wordcount_t len) {
    int64_t cond;
    wordcount_t i;
    int pass;
    cond = rv64_s62_sign_mask(r[len - 1]);
    for (i = 0; i < len; ++i) {
        r[i] += mod[i] & cond;
    }
    cond = rv64_s62_sign_mask(sign);
    for (i = 0; i < len; ++i) {
        r[i] = (int64_t)(((uint64_t)r[i] ^ (uint64_t)cond) - (uint64_t)cond);
    }
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < len - 1; ++i) {
            r[i + 1] += r[i] >> 62;
            r[i] = (int64_t)((uint64_t)r[i] & S62_MASK);
        }
        if (pass == 0) {
            cond = rv64_s62_sign_mask(r[len - 1]);
            for (i = 0; i < len; ++i) {
                r[i] += mod[i] & cond;
            }
        }
    }
}

/* Converts mod and input to 62-bit limbs and returns 1 / mod (mod 2^64). */
static uint64_t s62_setup(int64_t *de,
                          int64_t *fg,
                          const uECC_word_t *input,
#if uECC_SAFEGCD_MONT_DIRECT
                          const uECC_word_t *e_init,
#endif
                          const uECC_word_t *mod,
                          wordcount_t num_words,
                          wordcount_t len) {
    int64_t *d = de, *e = de + S62_LIMBS_MAX, *m = de + 2 * S62_LIMBS_MAX;
    int64_t *f = fg, *g = fg + S62_LIMBS_MAX;
    uint64_t m0 = mod[0];
    uint64_t inv = m0;
    wordcount_t i;

    vli_to_s62(m, mod, num_words, len);
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    for (i = 0; i < len; ++i) {
        d[i] = 0;
        f[i] = m[i];
    }
#if uECC_SAFEGCD_MONT_DIRECT
    if (e_init) {
        vli_to_s62(e, e_init, num_words, len);
    } else {
        for (i = 0; i < len; ++i) {
            e[i] = 0;
        }
        e[0] = 1;
    }
#else
    for (i = 0; i < len; ++i) {
        e[i] = 0;
    }
    e[0] = 1;
#endif
    vli_to_s62(g, input, num_words, len);
    return inv;
}

#if uECC_SAFEGCD_CT
#if uECC_SAFEGCD_OPT
static int64_t s62_loop_ct(int64_t *de,
                           int64_t *fg,
                           uint64_t inv,
                           unsigned bits,
                           wordcount_t len) {
    int64_t *d = de, *e = de + S62_LIMBS_MAX, *m = de + 2 * S62_LIMBS_MAX;
    int64_t *f = fg, *g = fg + S62_LIMBS_MAX;
    s62_trans t;
    int64_t zeta = -1;
    wordcount_t len_fg = len;
    int rem = SAFEGCD_WUILLE_STEPS(bits);
    int thresh = ((int)len - 1) * 80 - 2;
    for (;;) {
        zeta = s62_divsteps(zeta, (uint64_t)f[0], (uint64_t)g[0], &t);
        s62_update_de(d, e, &t, m, inv, len);
        s62_update_fg(f, g, &t, len_fg);
        rem -= 62;
        if (rem <= 0) {
            break;
        }
        if (len_fg > 2 && rem <= thresh) {
            uint64_t sf = (uint64_t)rv64_s62_sign_mask(f[len_fg - 1]);
            uint64_t sg = (uint64_t)rv64_s62_sign_mask(g[len_fg - 1]);
            --len_fg;
            f[len_fg - 1] = (int64_t)((uint64_t)f[len_fg - 1] | (sf << 62));
            g[len_fg - 1] = (int64_t)((uint64_t)g[len_fg - 1] | (sg << 62));
            thresh -= 80;
        }
    }
    return f[len_fg - 1];
}
#else
static int64_t s62_loop_ct(int64_t *de,
                           int64_t *fg,
                           uint64_t inv,
                           wordcount_t num_words,
                           wordcount_t len) {
    int64_t *d = de, *e = de + S62_LIMBS_MAX, *m = de + 2 * S62_LIMBS_MAX;
    int64_t *f = fg, *g = fg + S62_LIMBS_MAX;
    s62_trans t;
    int64_t zeta = -1;
    const wordcount_t batches = s62_batches_for(num_words);
    wordcount_t i;
    for (i = 0; i < batches; ++i) {
        zeta = s62_divsteps(zeta, (uint64_t)f[0], (uint64_t)g[0], &t);
        s62_update_de(d, e, &t, m, inv, len);
        s62_update_fg(f, g, &t, len);
    }
    return f[len - 1];
}
#endif
#endif /* uECC_SAFEGCD_CT */

#if uECC_SAFEGCD_VT
static int64_t s62_loop_vt(int64_t *de, int64_t *fg, uint64_t inv, wordcount_t len) {
    int64_t *d = de, *e = de + S62_LIMBS_MAX, *m = de + 2 * S62_LIMBS_MAX;
    int64_t *f = fg, *g = fg + S62_LIMBS_MAX;
    s62_trans t;
    int64_t eta = -1;
    wordcount_t len_fg = len;
    for (;;) {
        int64_t fn, gn, c;
        wordcount_t i;
        eta = s62_divsteps_var(eta, (uint64_t)f[0], (uint64_t)g[0], &t);
        s62_update_de(d, e, &t, m, inv, len);
        s62_update_fg(f, g, &t, len_fg);
        if (g[0] == 0) {
            c = 0;
            for (i = 1; i < len_fg; ++i) {
                c |= g[i];
            }
            if (c == 0) {
                break;
            }
        }
        fn = f[len_fg - 1];
        gn = g[len_fg - 1];
        if (len_fg > 2 && ((fn ^ (fn >> 63)) | (gn ^ (gn >> 63))) == 0) {
            f[len_fg - 2] |= (int64_t)((uint64_t)fn << 62);
            g[len_fg - 2] |= (int64_t)((uint64_t)gn << 62);
            --len_fg;
        }
    }
    return f[len_fg - 1];
}
#endif /* uECC_SAFEGCD_VT */

static void s62_modinv_impl(uECC_word_t *result,
                            const uECC_word_t *input,
#if uECC_SAFEGCD_MONT_DIRECT
                            const uECC_word_t *e_init,
#endif
                            const uECC_word_t *mod,
                            wordcount_t num_words
#if uECC_SAFEGCD_CT && uECC_SAFEGCD_VT
                            , uint8_t vt
#endif
) {
    int64_t de[3 * S62_LIMBS_MAX], fg[2 * S62_LIMBS_MAX];
#if uECC_SAFEGCD_OPT
    const unsigned bits = safegcd_mod_bits(mod, num_words);
    const wordcount_t len = S62_LEN_BITS(bits);
#else
    const wordcount_t len = S62_LEN(num_words);
#endif
    const uint64_t inv = s62_setup(de, fg, input,
#if uECC_SAFEGCD_MONT_DIRECT
                                   e_init,
#endif
                                   mod, num_words, len);
#if uECC_SAFEGCD_CT && uECC_SAFEGCD_VT
    int64_t sign = vt ? s62_loop_vt(de, fg, inv, len)
#if uECC_SAFEGCD_OPT
                      : s62_loop_ct(de, fg, inv, bits, len);
#else
                      : s62_loop_ct(de, fg, inv, num_words, len);
#endif
#elif uECC_SAFEGCD_VT
    int64_t sign = s62_loop_vt(de, fg, inv, len);
#elif uECC_SAFEGCD_OPT
    int64_t sign = s62_loop_ct(de, fg, inv, bits, len);
#else
    int64_t sign = s62_loop_ct(de, fg, inv, num_words, len);
#endif
    s62_normalize(de, sign, de + 2 * S62_LIMBS_MAX, len);
    s62_to_vli(result, de, num_words, len);
#if uECC_SAFEGCD_CT && uECC_SAFEGCD_VT
    if (!vt) {
        RV64_S62_WIPE(de);
        RV64_S62_WIPE(fg);
    }
#elif !uECC_SAFEGCD_VT
    RV64_S62_WIPE(de);
    RV64_S62_WIPE(fg);
#endif
}

#if uECC_SAFEGCD_MONT_DIRECT
#if uECC_SAFEGCD_CT && uECC_SAFEGCD_VT
#define vli_modInv_ct(result, input, mod, num_words) \
    s62_modinv_impl((result), (input), 0, (mod), (num_words), 0)
#define vli_modInv_vt(result, input, mod, num_words) \
    s62_modinv_impl((result), (input), 0, (mod), (num_words), 1)
#define vli_modInv_scaled(result, input, e_init, mod, num_words) \
    s62_modinv_impl((result), (input), (e_init), (mod), (num_words), 0)
#define vli_modInv_pub_scaled(result, input, e_init, mod, num_words) \
    s62_modinv_impl((result), (input), (e_init), (mod), (num_words), 1)
#else
#define vli_modInv_scaled(result, input, e_init, mod, num_words) \
    s62_modinv_impl((result), (input), (e_init), (mod), (num_words))
#define vli_modInv_pub_scaled vli_modInv_scaled
uECC_VLI_API void uECC_vli_modInv(uECC_word_t *result,
                                  const uECC_word_t *input,
                                  const uECC_word_t *mod,
                                  wordcount_t num_words) {
#if uECC_ENABLE_VLI_API
    if (num_words <= 0 || num_words > uECC_MAX_WORDS) {
        return;
    }
    if (!(mod[0] & 1)) {
        uECC_vli_clear(result, num_words);
        return;
    }
#endif
    s62_modinv_impl(result, input, 0, mod, num_words);
}
#endif
#elif uECC_SAFEGCD_CT && uECC_SAFEGCD_VT
#define vli_modInv_ct(result, input, mod, num_words) \
    s62_modinv_impl((result), (input), (mod), (num_words), 0)
#define vli_modInv_vt(result, input, mod, num_words) \
    s62_modinv_impl((result), (input), (mod), (num_words), 1)
#else
uECC_VLI_API void uECC_vli_modInv(uECC_word_t *result,
                                  const uECC_word_t *input,
                                  const uECC_word_t *mod,
                                  wordcount_t num_words) {
#if uECC_ENABLE_VLI_API
    if (num_words <= 0 || num_words > uECC_MAX_WORDS) {
        return;
    }
    if (!(mod[0] & 1)) {
        uECC_vli_clear(result, num_words);
        return;
    }
#endif
    s62_modinv_impl(result, input, mod, num_words);
}
#endif

#endif /* _UECC_ASM_RISCV64_SAFEGCD_H_ */
