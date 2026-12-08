/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* 62-bit signed-limb SafeGCD modular inversion for x86-64 (uECC_WORD_SIZE == 8).
   Implements Bernstein-Yang divsteps in 62-bit limbs (5 limbs / 10 batches for <=256 bits,
   7 limbs / 15 batches for <=384 bits), replacing the 30-bit s30 implementation on x86-64
   for ~2-3x faster constant-time and variable-time modular inversion.
   Included from modinv.inc when uECC_SAFEGCD == 1 and uECC_X64_SAFEGCD62 != 0. */

#ifndef _UECC_ASM_X64_SAFEGCD_H_
#define _UECC_ASM_X64_SAFEGCD_H_

__extension__ typedef __int128 s62_int128_t;

#if uECC_SUPPORTS_384
    #define S62_LIMBS_MAX 7                     /* 7 * 62 = 434 >= 384 + 2 bits */
#else
    #define S62_LIMBS_MAX 5                     /* 5 * 62 = 310 >= 256 + 2 bits */
#endif
#define S62_MASK ((uint64_t)0x3FFFFFFFFFFFFFFFull)

#if uECC_USE_X64_FRONTIER_OPT && uECC_SAFEGCD_CT && uECC_X64_CAN_ADX
    #define S62_BASE_UNUSED uECC_MAYBE_UNUSED
#else
    #define S62_BASE_UNUSED
#endif

/* Transition matrix [u v; q r] for a batch of 62 divsteps (scaled by 2^62). */
typedef struct {
    int64_t u, v, q, r;
} s62_trans;

/* Number of 62-bit limbs for num_words 64-bit words + 2 bits sign/range headroom.
   Clamped to >= 2 so m[1] read in s62_setup is always valid even for num_words == 1. */
#if uECC_SAFEGCD_OPT
    #define S62_LEN_BITS_RAW(bits) ((wordcount_t)(((bits) + 2u + 61u) / 62u))
    #define S62_LEN_BITS(bits) ((wordcount_t)((S62_LEN_BITS_RAW(bits) < 2) ? 2 : S62_LEN_BITS_RAW(bits)))
#else
    #define S62_LEN_RAW(num_words) ((wordcount_t)(((num_words) * 64 + 2 + 61) / 62))
    #define S62_LEN(num_words) ((wordcount_t)((S62_LEN_RAW(num_words) < 2) ? 2 : S62_LEN_RAW(num_words)))
#endif

/* Exact batch count of 62 half-delta divsteps guaranteeing g == 0 for <= 64*num_words bits:
   ceil(floor((45907 * B + 26313) / 19929) / 62).
   num_words=1 -> 3, 2 -> 5, 3 -> 8, 4 -> 10 (620 >= 590), 5 -> 12 (744 >= 738), 6 -> 15 (930 >= 885). */
#if uECC_SAFEGCD_CT && !uECC_SAFEGCD_OPT
S62_BASE_UNUSED static wordcount_t s62_batches_for(wordcount_t num_words) {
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
        uECC_dword_t acc = 0;
        unsigned nbits = 0;
        wordcount_t wi = 0, i;
        for (i = 0; i < len; ++i) {
            if (nbits < 62u && wi < num_words) {
                acc |= (uECC_dword_t)a[wi++] << nbits;
                nbits += 64u;
            }
            r[i] = (int64_t)((uint64_t)acc & S62_MASK);
            acc >>= 62;
            nbits = (nbits > 62u) ? (nbits - 62u) : 0u;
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
        uECC_dword_t acc = 0;
        unsigned nbits = 0;
        wordcount_t li = 0, wi;
        for (wi = 0; wi < num_words; ++wi) {
            while (nbits < 64u && li < len) {
                acc |= (uECC_dword_t)(uint64_t)r[li++] << nbits;
                nbits += 62u;
            }
            result[wi] = (uint64_t)acc;
            acc >>= 64;
            nbits = (nbits > 64u) ? (nbits - 64u) : 0u;
        }
    }
}

#if uECC_SAFEGCD_CT
/* Constant-time 62 half-delta divsteps on the low 62 bits of f (odd) and g.
   Uses 12 GPRs with branchless cmovnzq; since f is always odd, (g & 1) is invariant
   under swapping (f, g) -> (g, -f) when g is odd. */
S62_BASE_UNUSED static int64_t s62_divsteps(int64_t zeta, uint64_t f, uint64_t g, s62_trans *t) {
    uint64_t u = 1u, v = 0u, q = 0u, r = 1u;
    uint64_t cnt = 62u;
    uint64_t t0, nf, nu, nv;
    __asm__ volatile (
        "1:\n\t"
        "movq    %[zeta], %[t0]\n\t"
        "sarq    $63, %[t0]\n\t"
        "andq    %[g], %[t0]\n\t"
        "movq    %[f], %[nf]\n\t"
        "negq    %[nf]\n\t"
        "movq    %[u], %[nu]\n\t"
        "negq    %[nu]\n\t"
        "movq    %[v], %[nv]\n\t"
        "negq    %[nv]\n\t"
        "testq   $1, %[t0]\n\t"
        "cmovnzq %[g], %[f]\n\t"
        "cmovnzq %[nf], %[g]\n\t"
        "cmovnzq %[q], %[u]\n\t"
        "cmovnzq %[nu], %[q]\n\t"
        "cmovnzq %[r], %[v]\n\t"
        "cmovnzq %[nv], %[r]\n\t"
        "movq    %[zeta], %[nf]\n\t"
        "notq    %[nf]\n\t"
        "cmovnzq %[nf], %[zeta]\n\t"
        "leaq    (%[g], %[f]), %[nf]\n\t"
        "leaq    (%[q], %[u]), %[nu]\n\t"
        "leaq    (%[r], %[v]), %[nv]\n\t"
        "testq   $1, %[g]\n\t"
        "cmovnzq %[nf], %[g]\n\t"
        "cmovnzq %[nu], %[q]\n\t"
        "cmovnzq %[nv], %[r]\n\t"
        "decq    %[zeta]\n\t"
        "shrq    $1, %[g]\n\t"
        "addq    %[u], %[u]\n\t"
        "addq    %[v], %[v]\n\t"
        "decl    %k[cnt]\n\t"
        "jnz     1b\n\t"
        : [zeta] "+&r"(zeta), [f] "+&r"(f), [g] "+&r"(g),
          [u] "+&r"(u), [v] "+&r"(v), [q] "+&r"(q), [r] "+&r"(r),
          [cnt] "+&r"(cnt),
          [t0] "=&r"(t0), [nf] "=&r"(nf), [nu] "=&r"(nu), [nv] "=&r"(nv)
        :
        : "cc"
    );
    t->u = (int64_t)u;
    t->v = (int64_t)v;
    t->q = (int64_t)q;
    t->r = (int64_t)r;
    return zeta;
}
#endif /* uECC_SAFEGCD_CT */

#if uECC_SAFEGCD_VT
/* Variable-time 62 divsteps (libsecp256k1 modinv64_divsteps_62_var):
   skips runs of zero bits of g via bsfq/tzcntq and cancels up to 6 low bits per step. */
static int64_t s62_divsteps_var(int64_t eta, uint64_t f, uint64_t g, s62_trans *t) {
    uint64_t u = 1u, v = 0u, q = 0u, r = 1u;
    int i = 62;
    for (;;) {
        int zeros = __builtin_ctzll(g | ((~(uint64_t)0) << i));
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

/* (d, e) = t * (d, e) / 2^62 mod modulus, keeping d and e in (-2 * modulus, modulus). */
S62_BASE_UNUSED static void s62_update_de(int64_t *d,
                          int64_t *e,
                          const s62_trans *t,
                          const int64_t *mod,
                          uint64_t mod_inv62,
                          wordcount_t len) {
    const int64_t u = t->u, v = t->v, q = t->q, r = t->r;
    int64_t sd = (int64_t)((uint64_t)0 - ((uint64_t)d[len - 1] >> 63));
    int64_t se = (int64_t)((uint64_t)0 - ((uint64_t)e[len - 1] >> 63));
    int64_t md, me;
    s62_int128_t cd, ce;

    uECC_BARRIER_R(sd);
    uECC_BARRIER_R(se);
    md = (u & sd) + (v & se);
    me = (q & sd) + (r & se);

    {
        int64_t d0 = d[0], e0 = e[0];
        cd = (s62_int128_t)u * d0 + (s62_int128_t)v * e0;
        ce = (s62_int128_t)q * d0 + (s62_int128_t)r * e0;
    }
    md -= (int64_t)((mod_inv62 * (uint64_t)cd + (uint64_t)md) & S62_MASK);
    me -= (int64_t)((mod_inv62 * (uint64_t)ce + (uint64_t)me) & S62_MASK);
    cd += (s62_int128_t)mod[0] * md;
    ce += (s62_int128_t)mod[0] * me;
    cd >>= 62;
    ce >>= 62;

    if (len == 5) {
#define S62_DE_STEP(K) do { \
            int64_t dk = d[(K)], ek = e[(K)], mk = mod[(K)]; \
            cd += (s62_int128_t)u * dk + (s62_int128_t)v * ek + (s62_int128_t)mk * md; \
            ce += (s62_int128_t)q * dk + (s62_int128_t)r * ek + (s62_int128_t)mk * me; \
            d[(K) - 1] = (int64_t)((uint64_t)cd & S62_MASK); \
            e[(K) - 1] = (int64_t)((uint64_t)ce & S62_MASK); \
            cd >>= 62; \
            ce >>= 62; \
        } while (0)
        S62_DE_STEP(1);
        S62_DE_STEP(2);
        S62_DE_STEP(3);
        S62_DE_STEP(4);
#undef S62_DE_STEP
        d[4] = (int64_t)cd;
        e[4] = (int64_t)ce;
        return;
    }
    {
        wordcount_t i;
        for (i = 1; i < len; ++i) {
            int64_t di = d[i], ei = e[i], mi = mod[i];
            cd += (s62_int128_t)u * di + (s62_int128_t)v * ei + (s62_int128_t)mi * md;
            ce += (s62_int128_t)q * di + (s62_int128_t)r * ei + (s62_int128_t)mi * me;
            d[i - 1] = (int64_t)((uint64_t)cd & S62_MASK);
            e[i - 1] = (int64_t)((uint64_t)ce & S62_MASK);
            cd >>= 62;
            ce >>= 62;
        }
        d[len - 1] = (int64_t)cd;
        e[len - 1] = (int64_t)ce;
    }
}

/* (f, g) = t * (f, g) / 2^62 (exact). */
S62_BASE_UNUSED static void s62_update_fg(int64_t *f, int64_t *g, const s62_trans *t, wordcount_t len) {
    const int64_t u = t->u, v = t->v, q = t->q, r = t->r;
    s62_int128_t cf, cg;
    {
        int64_t f0 = f[0], g0 = g[0];
        cf = (s62_int128_t)u * f0 + (s62_int128_t)v * g0;
        cg = (s62_int128_t)q * f0 + (s62_int128_t)r * g0;
    }
    cf >>= 62;
    cg >>= 62;

    if (len == 5) {
#define S62_FG_STEP(K) do { \
            int64_t fk = f[(K)], gk = g[(K)]; \
            cf += (s62_int128_t)u * fk + (s62_int128_t)v * gk; \
            cg += (s62_int128_t)q * fk + (s62_int128_t)r * gk; \
            f[(K) - 1] = (int64_t)((uint64_t)cf & S62_MASK); \
            g[(K) - 1] = (int64_t)((uint64_t)cg & S62_MASK); \
            cf >>= 62; \
            cg >>= 62; \
        } while (0)
        S62_FG_STEP(1);
        S62_FG_STEP(2);
        S62_FG_STEP(3);
        S62_FG_STEP(4);
#undef S62_FG_STEP
        f[4] = (int64_t)cf;
        g[4] = (int64_t)cg;
        return;
    }
    {
        wordcount_t i;
        for (i = 1; i < len; ++i) {
            int64_t fi = f[i], gi = g[i];
            cf += (s62_int128_t)u * fi + (s62_int128_t)v * gi;
            cg += (s62_int128_t)q * fi + (s62_int128_t)r * gi;
            f[i - 1] = (int64_t)((uint64_t)cf & S62_MASK);
            g[i - 1] = (int64_t)((uint64_t)cg & S62_MASK);
            cf >>= 62;
            cg >>= 62;
        }
        f[len - 1] = (int64_t)cf;
        g[len - 1] = (int64_t)cg;
    }
}

/* Brings r from (-2 * modulus, modulus) to [0, modulus), negating first if sign < 0. */
static void s62_normalize(int64_t *r, int64_t sign, const int64_t *mod, wordcount_t len) {
    int64_t cond;
    wordcount_t i;
    int pass;
    cond = (int64_t)((uint64_t)0 - ((uint64_t)r[len - 1] >> 63));
    uECC_BARRIER_G(cond);
    for (i = 0; i < len; ++i) {
        r[i] += mod[i] & cond;
    }
    cond = (int64_t)((uint64_t)0 - ((uint64_t)sign >> 63));
    uECC_BARRIER_G(cond);
    for (i = 0; i < len; ++i) {
        r[i] = (int64_t)(((uint64_t)r[i] ^ (uint64_t)cond) - (uint64_t)cond);
    }
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < len - 1; ++i) {
            r[i + 1] += r[i] >> 62;
            r[i] = (int64_t)((uint64_t)r[i] & S62_MASK);
        }
        if (pass == 0) {
            cond = (int64_t)((uint64_t)0 - ((uint64_t)r[len - 1] >> 63));
            uECC_BARRIER_G(cond);
            for (i = 0; i < len; ++i) {
                r[i] += mod[i] & cond;
            }
        }
    }
}

/* Converts mod and input to 62-bit limbs and returns 1 / mod (mod 2^64). */
S62_BASE_UNUSED static uint64_t s62_setup(int64_t *de,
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
    /* Newton iteration for 1 / mod (mod 2^64): 5 steps from 3-bit initial accuracy. */
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
#if uECC_SAFEGCD_MONT_DIRECT
    for (i = 0; i < len; ++i) {
        d[i] = 0;
        f[i] = m[i];
    }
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
        d[i] = 0;
        e[i] = 0;
        f[i] = m[i];
    }
    e[0] = 1;
#endif
    vli_to_s62(g, input, num_words, len);
    return inv;
}

#if uECC_SAFEGCD_CT
#if uECC_SAFEGCD_OPT
/* Constant-time s62 loop with exact public-B Wuille bound and deterministic f/g shrinking:
   when rem = Wuille(B) - t <= 80*(L - 1) - 2, proven |f|,|g| < 2^(62*(L-1)) (>4.3 bits margin). */
S62_BASE_UNUSED static int64_t s62_loop_ct(int64_t *de,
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
            uint64_t sf = (uint64_t)0 - ((uint64_t)f[len_fg - 1] >> 63);
            uint64_t sg = (uint64_t)0 - ((uint64_t)g[len_fg - 1] >> 63);
            uECC_BARRIER_R(sf);
            uECC_BARRIER_R(sg);
            --len_fg;
            f[len_fg - 1] = (int64_t)((uint64_t)f[len_fg - 1] | (sf << 62));
            g[len_fg - 1] = (int64_t)((uint64_t)g[len_fg - 1] | (sg << 62));
            thresh -= 80;
        }
    }
    return f[len_fg - 1];
}
#else
S62_BASE_UNUSED static int64_t s62_loop_ct(int64_t *de,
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


#if uECC_USE_X64_FRONTIER_OPT && uECC_SAFEGCD_CT && uECC_X64_CAN_ADX

/* ============================================================================
   X64-6: Constant-time Pornin 31-step sign-invariant inner loop + one-pass
   BMI2+ADX (mulx/adcx/adox) submul31 + paired 62-bit s62_update_de for
   256-bit (4-word / 5-limb) and 384-bit (6-word / 7-limb) modular inversion.
   Strictly constant-time: zero secret-dependent branches or memory accesses;
   all secret stack buffers are wiped with X64_WIPE() before returning.
   ============================================================================ */

/* Single-swap sign-invariant Pornin inner loop (steps in 1..31):
   Maintains fg0 = f0 | (g0 << 32), fg1 = f1 | (g1 << 32) with f0,g0,f1,g1 >= 0
   and f0 + g0 <= 2^steps, f1 + g1 <= 2^steps. */
uECC_X64_TARGET_ADX
uECC_INLINE void s62_pornin_inner_n(uint64_t xa,
                                           uint64_t xb,
                                           uint32_t steps,
                                           uint64_t *f0_o,
                                           uint64_t *g0_o,
                                           uint64_t *f1_o,
                                           uint64_t *g1_o) {
    uint64_t fg0 = 1ull, fg1 = 1ull << 32, cnt = steps, zero = 0ull, t1, t2, t3, t4;
    __asm__ volatile (
        ".p2align 4\n\t"
        "1:\n\t"
        "movq   %[xa], %[t1]\n\t"
        "movq   %[fg0], %[t2]\n\t"
        "movq   %[xb], %[t4]\n\t"
        "testq  $1, %[xb]\n\t"
        "cmovzq %[zero], %[t1]\n\t"
        "cmovzq %[zero], %[t2]\n\t"
        "movq   %[t1], %[t3]\n\t"
        "subq   %[xb], %[t3]\n\t"
        "subq   %[t1], %[xb]\n\t"
        "cmovcq %[t3], %[xb]\n\t"
        "cmovcq %[t4], %[xa]\n\t"
        "cmovcq %[fg1], %[fg0]\n\t"
        "addq   %[t2], %[fg1]\n\t"
        "shrq   $1, %[xb]\n\t"
        "addq   %[fg0], %[fg0]\n\t"
        "subl   $1, %k[cnt]\n\t"
        "jnz    1b\n\t"
        : [xa] "+&r"(xa), [xb] "+&r"(xb), [fg0] "+&r"(fg0), [fg1] "+&r"(fg1),
          [cnt] "+&r"(cnt), [t1] "=&r"(t1), [t2] "=&r"(t2), [t3] "=&r"(t3), [t4] "=&r"(t4)
        : [zero] "r"(zero)
        : "cc"
    );
    *f0_o = (uint32_t)fg0;
    *g0_o = fg0 >> 32;
    *f1_o = (uint32_t)fg1;
    *g1_o = fg1 >> 32;
}

/* Constant-time 64-bit approximation (top 33 bits of a|b + low 31 bits of a, b). */
uECC_X64_TARGET_ADX
uECC_INLINE void s62_pornin_extract(const uint64_t *a,
                                           const uint64_t *b,
                                           int nw,
                                           uint64_t *xa_o,
                                           uint64_t *xb_o) {
    uint64_t ch = a[1] | b[1], ah = a[1], al = a[0], bh = b[1], bl = b[0];
    uint64_t bsr, ta, tb, xa, xb;
    uint8_t sh;
    int i;
    for (i = 2; i < nw; ++i) {
        uint64_t ci = a[i] | b[i];
        __asm__ (
            "testq   %[ci], %[ci]\n\t"
            "cmovnzq %[ci], %[ch]\n\t"
            "cmovnzq %[ai], %[ah]\n\t"
            "cmovnzq %[ap], %[al]\n\t"
            "cmovnzq %[bi], %[bh]\n\t"
            "cmovnzq %[bp], %[bl]\n\t"
            : [ch] "+&r"(ch), [ah] "+&r"(ah), [al] "+&r"(al),
              [bh] "+&r"(bh), [bl] "+&r"(bl)
            : [ci] "r"(ci), [ai] "r"(a[i]), [ap] "r"(a[i - 1]),
              [bi] "r"(b[i]), [bp] "r"(b[i - 1])
            : "cc"
        );
    }
    __asm__ ("bsrq %[v], %[r]" : [r] "=r"(bsr) : [v] "r"(ch | 1ull) : "cc");
    sh = (uint8_t)(63u - bsr);
    ta = ah;
    tb = bh;
    __asm__ ("shldq %%cl, %[lo], %[hi]" : [hi] "+r"(ta) : [lo] "r"(al), "c"(sh) : "cc");
    __asm__ ("shldq %%cl, %[lo], %[hi]" : [hi] "+r"(tb) : [lo] "r"(bl), "c"(sh) : "cc");
    xa = (ta & ~0x7FFFFFFFull) | (a[0] & 0x7FFFFFFFull);
    xb = (tb & ~0x7FFFFFFFull) | (b[0] & 0x7FFFFFFFull);
    __asm__ (
        "testq  %[ch], %[ch]\n\t"
        "cmovzq %[a0], %[xa]\n\t"
        "cmovzq %[b0], %[xb]\n\t"
        : [xa] "+&r"(xa), [xb] "+&r"(xb)
        : [ch] "r"(ch), [a0] "r"(a[0]), [b0] "r"(b[0])
        : "cc"
    );
    *xa_o = xa;
    *xb_o = xb;
}

/* One-pass BMI2+ADX linear combination:
   Computes |f*a - g*b| / 2^31 using algebraic identity:
     f*a - g*b = f*a + g*(~b) + g - g*2^(64*nw)
   (notq preserves CF and OF, enabling dual adcx/adox carry chains with zero stack q[]).
   Returns sign mask (~0ull if f*a - g*b < 0, else 0). */
uECC_X64_TARGET_ADX
uECC_INLINE uint64_t s62_pornin_submul31_2w(uint64_t out[2],
                                                   const uint64_t a[2],
                                                   const uint64_t b[2],
                                                   uint64_t f,
                                                   uint64_t g) {
    uint64_t r0, r1, r2, lo, hi, nb = g;
    __asm__ volatile (
        "xorl  %k[r2], %k[r2]\n\t"
        "mulx  0(%[a]), %[r0], %[r1]\n\t"
        "mulx  8(%[a]), %[lo], %[hi]\n\t" "adcx %[lo], %[r1]\n\t" "adcx %[hi], %[r2]\n\t"
        "movq  %[nb], %%rdx\n\t"
        "addq  %%rdx, %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        "xorl  %k[nb], %k[nb]\n\t"
        "movq  0(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r0]\n\t" "adox %[hi], %[r1]\n\t"
        "movq  8(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r1]\n\t" "adox %[hi], %[r2]\n\t"
        "movl  $0, %k[nb]\n\t" "adcx %[nb], %[r2]\n\t"
        "subq  %%rdx, %[r2]\n\t"
        "shrdq $31, %[r1], %[r0]\n\t" "shrdq $31, %[r2], %[r1]\n\t"
        "sarq  $63, %[r2]\n\t"
        "xorq  %[r2], %[r0]\n\t" "xorq %[r2], %[r1]\n\t"
        "movq  %[r2], %[lo]\n\t" "andl $1, %k[lo]\n\t"
        "addq  %[lo], %[r0]\n\t" "adcq $0, %[r1]\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2),
          [lo] "=&r"(lo), [hi] "=&r"(hi), [nb] "+&r"(nb), "+&d"(f)
        : [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
    out[0] = r0; out[1] = r1;
    return r2;
}

uECC_X64_TARGET_ADX
uECC_INLINE uint64_t s62_pornin_submul31_3w(uint64_t out[3],
                                                   const uint64_t a[3],
                                                   const uint64_t b[3],
                                                   uint64_t f,
                                                   uint64_t g) {
    uint64_t r0, r1, r2, r3, lo, hi, nb = g;
    __asm__ volatile (
        "xorl  %k[r3], %k[r3]\n\t"
        "mulx  0(%[a]),  %[r0], %[r1]\n\t"
        "mulx  8(%[a]),  %[lo], %[r2]\n\t" "adcx %[lo], %[r1]\n\t"
        "mulx  16(%[a]), %[lo], %[hi]\n\t" "adcx %[lo], %[r2]\n\t" "adcx %[hi], %[r3]\n\t"
        "movq  %[nb], %%rdx\n\t"
        "addq  %%rdx, %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t" "adcq $0, %[r3]\n\t"
        "xorl  %k[nb], %k[nb]\n\t"
        "movq  0(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r0]\n\t" "adox %[hi], %[r1]\n\t"
        "movq  8(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r1]\n\t" "adox %[hi], %[r2]\n\t"
        "movq  16(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r2]\n\t" "adox %[hi], %[r3]\n\t"
        "movl  $0, %k[nb]\n\t" "adcx %[nb], %[r3]\n\t"
        "subq  %%rdx, %[r3]\n\t"
        "shrdq $31, %[r1], %[r0]\n\t" "shrdq $31, %[r2], %[r1]\n\t" "shrdq $31, %[r3], %[r2]\n\t"
        "sarq  $63, %[r3]\n\t"
        "xorq  %[r3], %[r0]\n\t" "xorq %[r3], %[r1]\n\t" "xorq %[r3], %[r2]\n\t"
        "movq  %[r3], %[lo]\n\t" "andl $1, %k[lo]\n\t"
        "addq  %[lo], %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2), [r3] "=&r"(r3),
          [lo] "=&r"(lo), [hi] "=&r"(hi), [nb] "+&r"(nb), "+&d"(f)
        : [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
    out[0] = r0; out[1] = r1; out[2] = r2;
    return r3;
}

uECC_X64_TARGET_ADX
uECC_INLINE uint64_t s62_pornin_submul31_4w(uint64_t out[4],
                                                   const uint64_t a[4],
                                                   const uint64_t b[4],
                                                   uint64_t f,
                                                   uint64_t g) {
    uint64_t r0, r1, r2, r3, r4, lo, hi, nb = g;
    __asm__ volatile (
        "xorl  %k[r4], %k[r4]\n\t"
        "mulx  0(%[a]),  %[r0], %[r1]\n\t"
        "mulx  8(%[a]),  %[lo], %[r2]\n\t" "adcx %[lo], %[r1]\n\t"
        "mulx  16(%[a]), %[lo], %[r3]\n\t" "adcx %[lo], %[r2]\n\t"
        "mulx  24(%[a]), %[lo], %[hi]\n\t" "adcx %[lo], %[r3]\n\t" "adcx %[hi], %[r4]\n\t"
        "movq  %[nb], %%rdx\n\t"
        "addq  %%rdx, %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        "adcq  $0, %[r3]\n\t"    "adcq $0, %[r4]\n\t"
        "xorl  %k[nb], %k[nb]\n\t"
        "movq  0(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r0]\n\t" "adox %[hi], %[r1]\n\t"
        "movq  8(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r1]\n\t" "adox %[hi], %[r2]\n\t"
        "movq  16(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r2]\n\t" "adox %[hi], %[r3]\n\t"
        "movq  24(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r3]\n\t" "adox %[hi], %[r4]\n\t"
        "movl  $0, %k[nb]\n\t" "adcx %[nb], %[r4]\n\t"
        "subq  %%rdx, %[r4]\n\t"
        "shrdq $31, %[r1], %[r0]\n\t" "shrdq $31, %[r2], %[r1]\n\t"
        "shrdq $31, %[r3], %[r2]\n\t" "shrdq $31, %[r4], %[r3]\n\t"
        "sarq  $63, %[r4]\n\t"
        "xorq  %[r4], %[r0]\n\t" "xorq %[r4], %[r1]\n\t"
        "xorq  %[r4], %[r2]\n\t" "xorq %[r4], %[r3]\n\t"
        "movq  %[r4], %[lo]\n\t" "andl $1, %k[lo]\n\t"
        "addq  %[lo], %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t" "adcq $0, %[r3]\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2), [r3] "=&r"(r3), [r4] "=&r"(r4),
          [lo] "=&r"(lo), [hi] "=&r"(hi), [nb] "+&r"(nb), "+&d"(f)
        : [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
    out[0] = r0; out[1] = r1; out[2] = r2; out[3] = r3;
    return r4;
}

#if uECC_SUPPORTS_384
uECC_X64_TARGET_ADX
uECC_INLINE uint64_t s62_pornin_submul31_5w(uint64_t out[5],
                                                   const uint64_t a[5],
                                                   const uint64_t b[5],
                                                   uint64_t f,
                                                   uint64_t g) {
    uint64_t r0, r1, r2, r3, r4, r5, lo, hi, nb = g;
    __asm__ volatile (
        "xorl  %k[r5], %k[r5]\n\t"
        "mulx  0(%[a]),  %[r0], %[r1]\n\t"
        "mulx  8(%[a]),  %[lo], %[r2]\n\t" "adcx %[lo], %[r1]\n\t"
        "mulx  16(%[a]), %[lo], %[r3]\n\t" "adcx %[lo], %[r2]\n\t"
        "mulx  24(%[a]), %[lo], %[r4]\n\t" "adcx %[lo], %[r3]\n\t"
        "mulx  32(%[a]), %[lo], %[hi]\n\t" "adcx %[lo], %[r4]\n\t" "adcx %[hi], %[r5]\n\t"
        "movq  %[nb], %%rdx\n\t"
        "addq  %%rdx, %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        "adcq  $0, %[r3]\n\t"    "adcq $0, %[r4]\n\t" "adcq $0, %[r5]\n\t"
        "xorl  %k[nb], %k[nb]\n\t"
        "movq  0(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r0]\n\t" "adox %[hi], %[r1]\n\t"
        "movq  8(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r1]\n\t" "adox %[hi], %[r2]\n\t"
        "movq  16(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r2]\n\t" "adox %[hi], %[r3]\n\t"
        "movq  24(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r3]\n\t" "adox %[hi], %[r4]\n\t"
        "movq  32(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r4]\n\t" "adox %[hi], %[r5]\n\t"
        "movl  $0, %k[nb]\n\t" "adcx %[nb], %[r5]\n\t"
        "subq  %%rdx, %[r5]\n\t"
        "shrdq $31, %[r1], %[r0]\n\t" "shrdq $31, %[r2], %[r1]\n\t" "shrdq $31, %[r3], %[r2]\n\t"
        "shrdq $31, %[r4], %[r3]\n\t" "shrdq $31, %[r5], %[r4]\n\t"
        "sarq  $63, %[r5]\n\t"
        "xorq  %[r5], %[r0]\n\t" "xorq %[r5], %[r1]\n\t" "xorq %[r5], %[r2]\n\t"
        "xorq  %[r5], %[r3]\n\t" "xorq %[r5], %[r4]\n\t"
        "movq  %[r5], %[lo]\n\t" "andl $1, %k[lo]\n\t"
        "addq  %[lo], %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        "adcq  $0, %[r3]\n\t"    "adcq $0, %[r4]\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2), [r3] "=&r"(r3),
          [r4] "=&r"(r4), [r5] "=&r"(r5), [lo] "=&r"(lo), [hi] "=&r"(hi),
          [nb] "+&r"(nb), "+&d"(f)
        : [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
    out[0] = r0; out[1] = r1; out[2] = r2; out[3] = r3; out[4] = r4;
    return r5;
}

uECC_X64_TARGET_ADX
uECC_INLINE uint64_t s62_pornin_submul31_6w(uint64_t out[6],
                                                   const uint64_t a[6],
                                                   const uint64_t b[6],
                                                   uint64_t f,
                                                   uint64_t g) {
    uint64_t r0, r1, r2, r3, r4, r5, r6, lo, hi, nb = g;
    __asm__ volatile (
        "xorl  %k[r6], %k[r6]\n\t"
        "mulx  0(%[a]),  %[r0], %[r1]\n\t"
        "mulx  8(%[a]),  %[lo], %[r2]\n\t" "adcx %[lo], %[r1]\n\t"
        "mulx  16(%[a]), %[lo], %[r3]\n\t" "adcx %[lo], %[r2]\n\t"
        "mulx  24(%[a]), %[lo], %[r4]\n\t" "adcx %[lo], %[r3]\n\t"
        "mulx  32(%[a]), %[lo], %[r5]\n\t" "adcx %[lo], %[r4]\n\t"
        "mulx  40(%[a]), %[lo], %[hi]\n\t" "adcx %[lo], %[r5]\n\t" "adcx %[hi], %[r6]\n\t"
        "movq  %[nb], %%rdx\n\t"
        "addq  %%rdx, %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        "adcq  $0, %[r3]\n\t"    "adcq $0, %[r4]\n\t" "adcq $0, %[r5]\n\t" "adcq $0, %[r6]\n\t"
        "xorl  %k[nb], %k[nb]\n\t"
        "movq  0(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r0]\n\t" "adox %[hi], %[r1]\n\t"
        "movq  8(%[b]),  %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r1]\n\t" "adox %[hi], %[r2]\n\t"
        "movq  16(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r2]\n\t" "adox %[hi], %[r3]\n\t"
        "movq  24(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r3]\n\t" "adox %[hi], %[r4]\n\t"
        "movq  32(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r4]\n\t" "adox %[hi], %[r5]\n\t"
        "movq  40(%[b]), %[nb]\n\t" "notq %[nb]\n\t" "mulx %[nb], %[lo], %[hi]\n\t"
        "adcx  %[lo], %[r5]\n\t" "adox %[hi], %[r6]\n\t"
        "movl  $0, %k[nb]\n\t" "adcx %[nb], %[r6]\n\t"
        "subq  %%rdx, %[r6]\n\t"
        "shrdq $31, %[r1], %[r0]\n\t" "shrdq $31, %[r2], %[r1]\n\t" "shrdq $31, %[r3], %[r2]\n\t"
        "shrdq $31, %[r4], %[r3]\n\t" "shrdq $31, %[r5], %[r4]\n\t" "shrdq $31, %[r6], %[r5]\n\t"
        "sarq  $63, %[r6]\n\t"
        "xorq  %[r6], %[r0]\n\t" "xorq %[r6], %[r1]\n\t" "xorq %[r6], %[r2]\n\t"
        "xorq  %[r6], %[r3]\n\t" "xorq %[r6], %[r4]\n\t" "xorq %[r6], %[r5]\n\t"
        "movq  %[r6], %[lo]\n\t" "andl $1, %k[lo]\n\t"
        "addq  %[lo], %[r0]\n\t" "adcq $0, %[r1]\n\t" "adcq $0, %[r2]\n\t"
        "adcq  $0, %[r3]\n\t"    "adcq $0, %[r4]\n\t" "adcq $0, %[r5]\n\t"
        : [r0] "=&r"(r0), [r1] "=&r"(r1), [r2] "=&r"(r2), [r3] "=&r"(r3),
          [r4] "=&r"(r4), [r5] "=&r"(r5), [r6] "=&r"(r6),
          [lo] "=&r"(lo), [hi] "=&r"(hi), [nb] "+&r"(nb), "+&d"(f)
        : [a] "r"(a), [b] "r"(b)
        : "cc", "memory"
    );
    out[0] = r0; out[1] = r1; out[2] = r2; out[3] = r3; out[4] = r4; out[5] = r5;
    return r6;
}
#endif /* uECC_SUPPORTS_384 */

uECC_X64_TARGET_ADX
uECC_INLINE void s62_pornin_update_de(int64_t *d,
                                             int64_t *e,
                                             int64_t u,
                                             int64_t v,
                                             int64_t q,
                                             int64_t r,
                                             const int64_t *mod,
                                             uint64_t inv,
                                             int len) {
    int64_t sd = (int64_t)((uint64_t)0 - ((uint64_t)d[len - 1] >> 63));
    int64_t se = (int64_t)((uint64_t)0 - ((uint64_t)e[len - 1] >> 63));
    int64_t md, me;
    s62_int128_t cd, ce;
    int k;
    uECC_BARRIER_R(sd);
    uECC_BARRIER_R(se);
    md = (u & sd) + (v & se);
    me = (q & sd) + (r & se);
    cd = (s62_int128_t)u * d[0] + (s62_int128_t)v * e[0];
    ce = (s62_int128_t)q * d[0] + (s62_int128_t)r * e[0];
    md -= (int64_t)((inv * (uint64_t)cd + (uint64_t)md) & S62_MASK);
    me -= (int64_t)((inv * (uint64_t)ce + (uint64_t)me) & S62_MASK);
    cd = (cd + (s62_int128_t)mod[0] * md) >> 62;
    ce = (ce + (s62_int128_t)mod[0] * me) >> 62;
    for (k = 1; k < len; ++k) {
        int64_t dk = d[k], ek = e[k], mk = mod[k];
        cd += (s62_int128_t)u * dk + (s62_int128_t)v * ek + (s62_int128_t)mk * md;
        ce += (s62_int128_t)q * dk + (s62_int128_t)r * ek + (s62_int128_t)mk * me;
        d[k - 1] = (int64_t)((uint64_t)cd & S62_MASK);
        e[k - 1] = (int64_t)((uint64_t)ce & S62_MASK);
        cd >>= 62;
        ce >>= 62;
    }
    d[len - 1] = (int64_t)cd;
    e[len - 1] = (int64_t)ce;
}

uECC_X64_TARGET_ADX
uECC_INLINE void s62_pornin_update_d_only(int64_t *d,
                                                 const int64_t *e,
                                                 int64_t u,
                                                 int64_t v,
                                                 const int64_t *mod,
                                                 uint64_t inv,
                                                 int len) {
    int64_t sd = (int64_t)((uint64_t)0 - ((uint64_t)d[len - 1] >> 63));
    int64_t se = (int64_t)((uint64_t)0 - ((uint64_t)e[len - 1] >> 63));
    int64_t md;
    s62_int128_t cd;
    int k;
    uECC_BARRIER_R(sd);
    uECC_BARRIER_R(se);
    md = (u & sd) + (v & se);
    cd = (s62_int128_t)u * d[0] + (s62_int128_t)v * e[0];
    md -= (int64_t)((inv * (uint64_t)cd + (uint64_t)md) & S62_MASK);
    cd = (cd + (s62_int128_t)mod[0] * md) >> 62;
    for (k = 1; k < len; ++k) {
        cd += (s62_int128_t)u * d[k] + (s62_int128_t)v * e[k] + (s62_int128_t)mod[k] * md;
        d[k - 1] = (int64_t)((uint64_t)cd & S62_MASK);
        cd >>= 62;
    }
    d[len - 1] = (int64_t)cd;
}

uECC_X64_TARGET_ADX
uECC_INLINE void s62_pornin_normalize(int64_t *r, const int64_t *mod, int len) {
    int64_t cond;
    int i, pass;
    cond = (int64_t)((uint64_t)0 - ((uint64_t)r[len - 1] >> 63));
    uECC_BARRIER_G(cond);
    for (i = 0; i < len; ++i) {
        r[i] += mod[i] & cond;
    }
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < len - 1; ++i) {
            r[i + 1] += r[i] >> 62;
            r[i] = (int64_t)((uint64_t)r[i] & S62_MASK);
        }
        if (pass == 0) {
            cond = (int64_t)((uint64_t)0 - ((uint64_t)r[len - 1] >> 63));
            uECC_BARRIER_G(cond);
            for (i = 0; i < len; ++i) {
                r[i] += mod[i] & cond;
            }
        }
    }
}

/* Shared single-copy 31-step Pornin + 1-pass ADX half-step helper (shared by 256-bit
   and 384-bit paths, avoiding 4x inlined switch duplication and keeping .text compact). */
uECC_NOINLINE uECC_X64_TARGET_ADX
static void s62_pornin_half_adx(uint64_t *na,
                                uint64_t *nb,
                                const uint64_t *a,
                                const uint64_t *b,
                                int nw,
                                int64_t mat[4]) {
    uint64_t xa, xb, f0, g0, f1, g1, ma, mb;
    if (nw >= 2) {
        s62_pornin_extract(a, b, nw, &xa, &xb);
    } else {
        xa = a[0];
        xb = b[0];
    }
    s62_pornin_inner_n(xa, xb, 31u, &f0, &g0, &f1, &g1);
    switch (nw) {
#if uECC_SUPPORTS_384
    case 6:
        ma = s62_pornin_submul31_6w(na, a, b, f0, g0);
        mb = s62_pornin_submul31_6w(nb, b, a, g1, f1);
        break;
    case 5:
        ma = s62_pornin_submul31_5w(na, a, b, f0, g0);
        mb = s62_pornin_submul31_5w(nb, b, a, g1, f1);
        break;
#endif
    case 4:
        ma = s62_pornin_submul31_4w(na, a, b, f0, g0);
        mb = s62_pornin_submul31_4w(nb, b, a, g1, f1);
        break;
    case 3:
        ma = s62_pornin_submul31_3w(na, a, b, f0, g0);
        mb = s62_pornin_submul31_3w(nb, b, a, g1, f1);
        break;
    case 2:
        ma = s62_pornin_submul31_2w(na, a, b, f0, g0);
        mb = s62_pornin_submul31_2w(nb, b, a, g1, f1);
        break;
    default: {
        uECC_dword_t ua = (uECC_dword_t)f0 * a[0] - (uECC_dword_t)g0 * b[0];
        uECC_dword_t ub = (uECC_dword_t)g1 * b[0] - (uECC_dword_t)f1 * a[0];
        ma = (uint64_t)0 - (uint64_t)(ua >> 127);
        mb = (uint64_t)0 - (uint64_t)(ub >> 127);
        uECC_BARRIER_R(ma);
        uECC_BARRIER_R(mb);
        na[0] = ((uint64_t)(ua >> 31) ^ ma) - ma;
        nb[0] = ((uint64_t)(ub >> 31) ^ mb) - mb;
        break;
    }
    }
    mat[0] = (int64_t)((f0 ^ ma) - ma);
    mat[1] = (int64_t)((((uint64_t)0 - g0) ^ ma) - ma);
    mat[2] = (int64_t)((((uint64_t)0 - f1) ^ mb) - mb);
    mat[3] = (int64_t)((g1 ^ mb) - mb);
}

/* 256-bit (4-word / 5-limb) CT Pornin + ADX modular inversion (supports optional e_init).
   16 batches of 31 steps (shrinking 4->3->2->1 words with proven >= 30 bits/batch drop) +
   final exact (31 + 2 = 33)-step pair guarantees b == 0 for all a, b < 2^256 (512 bits). */
uECC_MAYBE_UNUSED uECC_NOINLINE uECC_X64_TARGET_ADX
static void s62_modinv_pornin_256_adx(uECC_word_t *result,
                                      const uECC_word_t *input,
                                      const uECC_word_t *e_init,
                                      const uECC_word_t *mod) {
    static const uint8_t nw1[8] = {4u, 4u, 4u, 4u, 4u, 4u, 3u, 2u};
    static const uint8_t nw2[8] = {4u, 4u, 4u, 4u, 4u, 3u, 2u, 1u};
    uint64_t a[4], b[4], na[4], nb[4];
    int64_t m[5], d[5], e[5], ma[4], mb[4];
    uint64_t m0 = mod[0], inv = m0;
    int p;

    a[0] = mod[0]; a[1] = mod[1]; a[2] = mod[2]; a[3] = mod[3];
    b[0] = input[0]; b[1] = input[1]; b[2] = input[2]; b[3] = input[3];
    m[0] = (int64_t)(mod[0] & S62_MASK);
    m[1] = (int64_t)(((mod[0] >> 62) | (mod[1] << 2)) & S62_MASK);
    m[2] = (int64_t)(((mod[1] >> 60) | (mod[2] << 4)) & S62_MASK);
    m[3] = (int64_t)(((mod[2] >> 58) | (mod[3] << 6)) & S62_MASK);
    m[4] = (int64_t)(mod[3] >> 56);
    d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d[4] = 0;
    if (e_init) {
        e[0] = (int64_t)(e_init[0] & S62_MASK);
        e[1] = (int64_t)(((e_init[0] >> 62) | (e_init[1] << 2)) & S62_MASK);
        e[2] = (int64_t)(((e_init[1] >> 60) | (e_init[2] << 4)) & S62_MASK);
        e[3] = (int64_t)(((e_init[2] >> 58) | (e_init[3] << 6)) & S62_MASK);
        e[4] = (int64_t)(e_init[3] >> 56);
    } else {
        e[0] = 1; e[1] = 0; e[2] = 0; e[3] = 0; e[4] = 0;
    }
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;

    for (p = 0; p < 8; ++p) {
        uECC_LOOP_BARRIER(p);
        s62_pornin_half_adx(na, nb, a, b, (int)nw1[p], ma);
        s62_pornin_half_adx(a, b, na, nb, (int)nw2[p], mb);
        s62_pornin_update_de(d, e,
                             mb[0] * ma[0] + mb[1] * ma[2], mb[0] * ma[1] + mb[1] * ma[3],
                             mb[2] * ma[0] + mb[3] * ma[2], mb[2] * ma[1] + mb[3] * ma[3],
                             m, inv, 5);
    }
    {
        uint64_t f0b, g0b, f1b, g1b, sgn;
        uECC_dword_t ua;
        int64_t sf0b, sg0b, u_fin, v_fin;

        s62_pornin_half_adx(na, nb, a, b, 1, ma);
        s62_pornin_inner_n(na[0], nb[0], 2u, &f0b, &g0b, &f1b, &g1b);
        ua = (uECC_dword_t)f0b * na[0] - (uECC_dword_t)g0b * nb[0];
        sgn = (uint64_t)0 - (uint64_t)(ua >> 127);
        uECC_BARRIER_R(sgn);
        sf0b = (int64_t)((f0b ^ sgn) - sgn);
        sg0b = (int64_t)((((uint64_t)0 - g0b) ^ sgn) - sgn);
        u_fin = (int64_t)((uint64_t)(sf0b * ma[0] + sg0b * ma[2]) << 29);
        v_fin = (int64_t)((uint64_t)(sf0b * ma[1] + sg0b * ma[3]) << 29);
        s62_pornin_update_d_only(d, e, u_fin, v_fin, m, inv, 5);
    }
    s62_pornin_normalize(d, m, 5);
    result[0] = (uint64_t)d[0] | ((uint64_t)d[1] << 62);
    result[1] = ((uint64_t)d[1] >> 2) | ((uint64_t)d[2] << 60);
    result[2] = ((uint64_t)d[2] >> 4) | ((uint64_t)d[3] << 58);
    result[3] = ((uint64_t)d[3] >> 6) | ((uint64_t)d[4] << 56);
    X64_WIPE(a); X64_WIPE(b); X64_WIPE(na); X64_WIPE(nb);
    X64_WIPE(d); X64_WIPE(e); X64_WIPE(ma); X64_WIPE(mb);
}

#if uECC_SUPPORTS_384
/* 384-bit (6-word / 7-limb) CT Pornin + ADX modular inversion (supports optional e_init).
   24 batches of 31 steps (shrinking 6->5->4->3->2 words with proven >= 30 bits/batch drop) +
   final exact (31 + 18 = 49)-step pair guarantees b == 0 for all a, b < 2^384 (768 bits). */
uECC_MAYBE_UNUSED uECC_NOINLINE uECC_X64_TARGET_ADX
static void s62_modinv_pornin_384_adx(uECC_word_t *result,
                                      const uECC_word_t *input,
                                      const uECC_word_t *e_init,
                                      const uECC_word_t *mod) {
    static const uint8_t nw1[12] = {6u, 6u, 6u, 6u, 6u, 6u, 6u, 6u, 5u, 4u, 3u, 2u};
    static const uint8_t nw2[12] = {6u, 6u, 6u, 6u, 6u, 6u, 6u, 5u, 5u, 4u, 3u, 2u};
    uint64_t a[6], b[6], na[6], nb[6];
    int64_t m[7], d[7], e[7], ma[4], mb[4];
    uint64_t m0 = mod[0], inv = m0;
    int p;

    a[0] = mod[0]; a[1] = mod[1]; a[2] = mod[2];
    a[3] = mod[3]; a[4] = mod[4]; a[5] = mod[5];
    b[0] = input[0]; b[1] = input[1]; b[2] = input[2];
    b[3] = input[3]; b[4] = input[4]; b[5] = input[5];
    m[0] = (int64_t)(mod[0] & S62_MASK);
    m[1] = (int64_t)(((mod[0] >> 62) | (mod[1] << 2)) & S62_MASK);
    m[2] = (int64_t)(((mod[1] >> 60) | (mod[2] << 4)) & S62_MASK);
    m[3] = (int64_t)(((mod[2] >> 58) | (mod[3] << 6)) & S62_MASK);
    m[4] = (int64_t)(((mod[3] >> 56) | (mod[4] << 8)) & S62_MASK);
    m[5] = (int64_t)(((mod[4] >> 54) | (mod[5] << 10)) & S62_MASK);
    m[6] = (int64_t)(mod[5] >> 52);
    d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d[4] = 0; d[5] = 0; d[6] = 0;
    if (e_init) {
        e[0] = (int64_t)(e_init[0] & S62_MASK);
        e[1] = (int64_t)(((e_init[0] >> 62) | (e_init[1] << 2)) & S62_MASK);
        e[2] = (int64_t)(((e_init[1] >> 60) | (e_init[2] << 4)) & S62_MASK);
        e[3] = (int64_t)(((e_init[2] >> 58) | (e_init[3] << 6)) & S62_MASK);
        e[4] = (int64_t)(((e_init[3] >> 56) | (e_init[4] << 8)) & S62_MASK);
        e[5] = (int64_t)(((e_init[4] >> 54) | (e_init[5] << 10)) & S62_MASK);
        e[6] = (int64_t)(e_init[5] >> 52);
    } else {
        e[0] = 1; e[1] = 0; e[2] = 0; e[3] = 0; e[4] = 0; e[5] = 0; e[6] = 0;
    }
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;
    inv *= 2u - m0 * inv;

    for (p = 0; p < 12; ++p) {
        uECC_LOOP_BARRIER(p);
        s62_pornin_half_adx(na, nb, a, b, (int)nw1[p], ma);
        s62_pornin_half_adx(a, b, na, nb, (int)nw2[p], mb);
        s62_pornin_update_de(d, e,
                             mb[0] * ma[0] + mb[1] * ma[2], mb[0] * ma[1] + mb[1] * ma[3],
                             mb[2] * ma[0] + mb[3] * ma[2], mb[2] * ma[1] + mb[3] * ma[3],
                             m, inv, 7);
    }
    {
        uint64_t f0b, g0b, f1b, g1b, sgn;
        uECC_dword_t ua;
        int64_t sf0b, sg0b, u_fin, v_fin;

        s62_pornin_half_adx(na, nb, a, b, 1, ma);
        s62_pornin_inner_n(na[0], nb[0], 18u, &f0b, &g0b, &f1b, &g1b);
        ua = (uECC_dword_t)f0b * na[0] - (uECC_dword_t)g0b * nb[0];
        sgn = (uint64_t)0 - (uint64_t)(ua >> 127);
        uECC_BARRIER_R(sgn);
        sf0b = (int64_t)((f0b ^ sgn) - sgn);
        sg0b = (int64_t)((((uint64_t)0 - g0b) ^ sgn) - sgn);
        u_fin = (int64_t)((uint64_t)(sf0b * ma[0] + sg0b * ma[2]) << 13);
        v_fin = (int64_t)((uint64_t)(sf0b * ma[1] + sg0b * ma[3]) << 13);
        s62_pornin_update_d_only(d, e, u_fin, v_fin, m, inv, 7);
    }
    s62_pornin_normalize(d, m, 7);
    result[0] = (uint64_t)d[0] | ((uint64_t)d[1] << 62);
    result[1] = ((uint64_t)d[1] >> 2) | ((uint64_t)d[2] << 60);
    result[2] = ((uint64_t)d[2] >> 4) | ((uint64_t)d[3] << 58);
    result[3] = ((uint64_t)d[3] >> 6) | ((uint64_t)d[4] << 56);
    result[4] = ((uint64_t)d[4] >> 8) | ((uint64_t)d[5] << 54);
    result[5] = ((uint64_t)d[5] >> 10) | ((uint64_t)d[6] << 52);
    X64_WIPE(a); X64_WIPE(b); X64_WIPE(na); X64_WIPE(nb);
    X64_WIPE(d); X64_WIPE(e); X64_WIPE(ma); X64_WIPE(mb);
}
#endif /* uECC_SUPPORTS_384 */

#endif /* uECC_USE_X64_FRONTIER_OPT && uECC_SAFEGCD_CT && uECC_X64_CAN_ADX */

#if uECC_SAFEGCD_MONT_DIRECT
static void s62_modinv_impl(uECC_word_t *result,
                            const uECC_word_t *input,
                            const uECC_word_t *e_init,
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
#if uECC_USE_X64_FRONTIER_OPT && uECC_SAFEGCD_CT && uECC_X64_CAN_ADX
#if uECC_SAFEGCD_VT
    if (!vt && uECC_X64_HAS_ADX()) {
#else
    if (uECC_X64_HAS_ADX()) {
#endif
#if uECC_SUPPORTS_256 || uECC_SUPPORTS_224 || uECC_SUPPORTS_CURVE25519 || uECC_ENABLE_VLI_API
        if (num_words == 4 && len == 5) {
            s62_modinv_pornin_256_adx(result, input, e_init, mod);
            return;
        }
#endif
#if uECC_SUPPORTS_384
        if (num_words == 6 && len == 7) {
            s62_modinv_pornin_384_adx(result, input, e_init, mod);
            return;
        }
#endif
    }
#endif
    {
    const uint64_t inv = s62_setup(de, fg, input, e_init, mod, num_words, len);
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
        X64_WIPE(de);
        X64_WIPE(fg);
    }
#elif !uECC_SAFEGCD_VT
    X64_WIPE(de);
    X64_WIPE(fg);
#endif
    }
}
#if uECC_SAFEGCD_CT && uECC_SAFEGCD_VT
#define vli_modInv_ct(result, input, mod, num_words)     s62_modinv_impl((result), (input), 0, (mod), (num_words), 0)
#define vli_modInv_vt(result, input, mod, num_words)     s62_modinv_impl((result), (input), 0, (mod), (num_words), 1)
#define vli_modInv_scaled(result, input, e_init, mod, num_words)     s62_modinv_impl((result), (input), (e_init), (mod), (num_words), 0)
#define vli_modInv_pub_scaled(result, input, e_init, mod, num_words)     s62_modinv_impl((result), (input), (e_init), (mod), (num_words), 1)
#else
#define vli_modInv_scaled(result, input, e_init, mod, num_words)     s62_modinv_impl((result), (input), (e_init), (mod), (num_words))
#define vli_modInv_pub_scaled vli_modInv_scaled
uECC_VLI_MAYBE_UNUSED uECC_VLI_API void uECC_vli_modInv(uECC_word_t *result,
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
static void s62_modinv(uECC_word_t *result,
                       const uECC_word_t *input,
                       const uECC_word_t *mod,
                       wordcount_t num_words,
                       uint8_t vt) {
    int64_t de[3 * S62_LIMBS_MAX], fg[2 * S62_LIMBS_MAX];
#if uECC_SAFEGCD_OPT
    const unsigned bits = safegcd_mod_bits(mod, num_words);
    const wordcount_t len = S62_LEN_BITS(bits);
#else
    const wordcount_t len = S62_LEN(num_words);
#endif
#if uECC_USE_X64_FRONTIER_OPT && uECC_X64_CAN_ADX
    if (!vt && uECC_X64_HAS_ADX()) {
#if uECC_SUPPORTS_256 || uECC_SUPPORTS_224 || uECC_SUPPORTS_CURVE25519 || uECC_ENABLE_VLI_API
        if (num_words == 4 && len == 5) {
            s62_modinv_pornin_256_adx(result, input, 0, mod);
            return;
        }
#endif
#if uECC_SUPPORTS_384
        if (num_words == 6 && len == 7) {
            s62_modinv_pornin_384_adx(result, input, 0, mod);
            return;
        }
#endif
    }
#endif
    {
    const uint64_t inv = s62_setup(de, fg, input, mod, num_words, len);
    int64_t sign = vt ? s62_loop_vt(de, fg, inv, len)
#if uECC_SAFEGCD_OPT
                      : s62_loop_ct(de, fg, inv, bits, len);
#else
                      : s62_loop_ct(de, fg, inv, num_words, len);
#endif
    s62_normalize(de, sign, de + 2 * S62_LIMBS_MAX, len);
    s62_to_vli(result, de, num_words, len);
    if (!vt) {
        X64_WIPE(de);
        X64_WIPE(fg);
    }
    }
}
#define vli_modInv_ct(result, input, mod, num_words) s62_modinv(result, input, mod, num_words, 0)
#define vli_modInv_vt(result, input, mod, num_words) s62_modinv(result, input, mod, num_words, 1)
#else
uECC_VLI_MAYBE_UNUSED uECC_VLI_API void uECC_vli_modInv(uECC_word_t *result,
                                  const uECC_word_t *input,
                                  const uECC_word_t *mod,
                                  wordcount_t num_words) {
    int64_t de[3 * S62_LIMBS_MAX], fg[2 * S62_LIMBS_MAX];
#if uECC_SAFEGCD_OPT
    unsigned bits;
#endif
    wordcount_t len;
    uint64_t inv;
    int64_t sign;
#if uECC_ENABLE_VLI_API
    if (num_words <= 0 || num_words > uECC_MAX_WORDS) {
        return;
    }
    if (!(mod[0] & 1)) {
        uECC_vli_clear(result, num_words);
        return;
    }
#endif
#if uECC_SAFEGCD_OPT
    bits = safegcd_mod_bits(mod, num_words);
    len = S62_LEN_BITS(bits);
#else
    len = S62_LEN(num_words);
#endif
#if uECC_USE_X64_FRONTIER_OPT && uECC_SAFEGCD_CT && uECC_X64_CAN_ADX
    if (uECC_X64_HAS_ADX()) {
#if uECC_SUPPORTS_256 || uECC_SUPPORTS_224 || uECC_SUPPORTS_CURVE25519 || uECC_ENABLE_VLI_API
        if (num_words == 4 && len == 5) {
            s62_modinv_pornin_256_adx(result, input, 0, mod);
            return;
        }
#endif
#if uECC_SUPPORTS_384
        if (num_words == 6 && len == 7) {
            s62_modinv_pornin_384_adx(result, input, 0, mod);
            return;
        }
#endif
    }
#endif
    inv = s62_setup(de, fg, input, mod, num_words, len);
#if uECC_SAFEGCD_VT
    sign = s62_loop_vt(de, fg, inv, len);
#elif uECC_SAFEGCD_OPT
    sign = s62_loop_ct(de, fg, inv, bits, len);
#else
    sign = s62_loop_ct(de, fg, inv, num_words, len);
#endif
    s62_normalize(de, sign, de + 2 * S62_LIMBS_MAX, len);
    s62_to_vli(result, de, num_words, len);
#if !uECC_SAFEGCD_VT
    X64_WIPE(de);
    X64_WIPE(fg);
#endif
}
#endif

#undef S62_BASE_UNUSED
#endif /* _UECC_ASM_X64_SAFEGCD_H_ */
