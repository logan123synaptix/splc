/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* 62-bit signed-limb SafeGCD modular inversion for AArch64 (uECC_WORD_SIZE == 8).
   Implements Bernstein-Yang divsteps in 62-bit limbs (5 limbs / 10 batches for <=256 bits,
   7 limbs / 15 batches for <=384 bits), replacing the 30-bit s30 implementation on AArch64:
   - Branchless ccmp/csel/csneg/csinv s62_divsteps (constant-time)
   - rbit+clz s62_divsteps_var (variable-time when uECC_SAFEGCD_VT)
   - AArch64 mul/smulh + adds/adc + extr/asr s62_update_de and s62_update_fg
   - Self-contained (no dependency on asm_arm64.inc or libc memset).
   Included from modinv.inc when uECC_SAFEGCD == 1 and uECC_ARM64_SAFEGCD62 != 0. */

#ifndef _UECC_ASM_ARM64_SAFEGCD_H_
#define _UECC_ASM_ARM64_SAFEGCD_H_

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

/* Number of 62-bit limbs for num_words 64-bit words + 2 bits sign/range headroom.
   Clamped to >= 2 so update loops always execute >= 1 iteration. */
#if uECC_SAFEGCD_OPT
    #define S62_LEN_BITS_RAW(bits) ((wordcount_t)(((bits) + 2u + 61u) / 62u))
    #define S62_LEN_BITS(bits) ((wordcount_t)((S62_LEN_BITS_RAW(bits) < 2) ? 2 : S62_LEN_BITS_RAW(bits)))
#else
    #define S62_LEN_RAW(num_words) ((wordcount_t)(((num_words) * 64 + 2 + 61) / 62))
    #define S62_LEN(num_words) ((wordcount_t)((S62_LEN_RAW(num_words) < 2) ? 2 : S62_LEN_RAW(num_words)))
#endif

/* Opaque arithmetic sign mask (-1 if x < 0, else 0) preventing secret-sign tbz/tbnz branches. */
static int64_t arm64_s62_sign_mask(int64_t x) {
    int64_t m;
    __asm__ volatile (
        "asr    %[m], %[x], #63\n\t"
        : [m] "=r"(m)
        : [x] "r"(x)
    );
    return m;
}

#if uECC_SAFEGCD_CT
/* Freestanding volatile stack wipe for secret inversion buffers. */
static void arm64_s62_wipe(int64_t *buf, unsigned count) {
    volatile int64_t *p = buf;
    unsigned i;
    for (i = 0; i < count; ++i) {
        p[i] = 0;
    }
}
#define ARM64_S62_WIPE(arr) arm64_s62_wipe((arr), (unsigned)(sizeof(arr) / sizeof((arr)[0])))

#if !uECC_SAFEGCD_OPT
/* Exact batch count of 62 half-delta divsteps guaranteeing g == 0 for <= 64*num_words bits:
   ceil(floor((45907 * B + 26313) / 19929) / 62).
   num_words=1 -> 3, 2 -> 5, 3 -> 8, 4 -> 10 (620 >= 591), 5 -> 12 (744 >= 738), 6 -> 15 (930 >= 885). */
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
   Strictly branchless via ccmp / csel / csneg / csinv (only loop counter branches). */
uECC_CT_NOINLINE static int64_t s62_divsteps(int64_t zeta, uint64_t f, uint64_t g, s62_trans *t) {
    uint64_t u = 1u, v = 0u, q = 0u, r = 1u;
    uint64_t cnt = 62u;
    uint64_t t0, t1, t2;
    __asm__ volatile (
        "1:\n\t"
        /* lt is TRUE iff (g & 1) && (zeta < 0); ge is its complement. */
        "tst    %[g], #1\n\t"
        "ccmp   %[zeta], #0, #0, ne\n\t"
        "mov    %[t0], %[f]\n\t"
        "mov    %[t1], %[u]\n\t"
        "mov    %[t2], %[v]\n\t"
        "csel   %[f], %[g], %[f], lt\n\t"
        "csneg  %[g], %[g], %[t0], ge\n\t"
        "csel   %[u], %[q], %[u], lt\n\t"
        "csneg  %[q], %[q], %[t1], ge\n\t"
        "csel   %[v], %[r], %[v], lt\n\t"
        "csneg  %[r], %[r], %[t2], ge\n\t"
        "csinv  %[zeta], %[zeta], %[zeta], ge\n\t"

        /* If g is odd: g += f, q += u, r += v. */
        "tst    %[g], #1\n\t"
        "add    %[t0], %[g], %[f]\n\t"
        "add    %[t1], %[q], %[u]\n\t"
        "add    %[t2], %[r], %[v]\n\t"
        "csel   %[g], %[t0], %[g], ne\n\t"
        "csel   %[q], %[t1], %[q], ne\n\t"
        "csel   %[r], %[t2], %[r], ne\n\t"

        "sub    %[zeta], %[zeta], #1\n\t"
        "lsr    %[g], %[g], #1\n\t"
        "lsl    %[u], %[u], #1\n\t"
        "lsl    %[v], %[v], #1\n\t"
        "subs   %[cnt], %[cnt], #1\n\t"
        "b.ne   1b\n\t"
        : [zeta] "+&r"(zeta), [f] "+&r"(f), [g] "+&r"(g),
          [u] "+&r"(u), [v] "+&r"(v), [q] "+&r"(q), [r] "+&r"(r),
          [cnt] "+&r"(cnt),
          [t0] "=&r"(t0), [t1] "=&r"(t1), [t2] "=&r"(t2)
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
static int arm64_s62_ctz64(uint64_t x) {
    uint64_t n;
    __asm__ (
        "rbit   %[n], %[x]\n\t"
        "clz    %[n], %[n]\n\t"
        : [n] "=r"(n)
        : [x] "r"(x)
    );
    return (int)n;
}

/* Variable-time 62 divsteps (libsecp256k1 modinv64_divsteps_62_var):
   skips runs of zero bits of g via rbit+clz and cancels up to 6 low bits per step. */
uECC_CT_NOINLINE static int64_t s62_divsteps_var(int64_t eta, uint64_t f, uint64_t g, s62_trans *t) {
    uint64_t u = 1u, v = 0u, q = 0u, r = 1u;
    int i = 62;
    for (;;) {
        int zeros = arm64_s62_ctz64(g | ((~(uint64_t)0) << i));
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

/* (d, e) = t * (d, e) / 2^62 mod modulus, keeping d and e in (-2 * modulus, modulus).
   Full 128-bit signed accumulators (cdh:cdl, ceh:cel) handle intermediate |cd| >> 62 > 2^63. */
uECC_CT_NOINLINE static void s62_update_de(int64_t *d,
                          int64_t *e,
                          const s62_trans *t,
                          const int64_t *mod,
                          uint64_t mod_inv62,
                          wordcount_t len) {
    const int64_t u = t->u, v = t->v, q = t->q, r = t->r;
    int64_t sd = arm64_s62_sign_mask(d[len - 1]);
    int64_t se = arm64_s62_sign_mask(e[len - 1]);
    int64_t md = (u & sd) + (v & se);
    int64_t me = (q & sd) + (r & se);
    int64_t *pd = d;
    int64_t *pe = e;
    const int64_t *pm = mod;
    uint64_t cnt = (uint64_t)(len - 1);
    uint64_t cdl, cdh, cel, ceh, di, ei, mi, lo, hi;
    __asm__ volatile (
        "ldr    %[di], [%[pd]]\n\t"
        "ldr    %[ei], [%[pe]]\n\t"
        "ldr    %[mi], [%[pm]]\n\t"

        "mul    %[cdl], %[u], %[di]\n\t"
        "smulh  %[cdh], %[u], %[di]\n\t"
        "mul    %[lo],  %[v], %[ei]\n\t"
        "smulh  %[hi],  %[v], %[ei]\n\t"
        "adds   %[cdl], %[cdl], %[lo]\n\t"
        "adc    %[cdh], %[cdh], %[hi]\n\t"

        "mul    %[cel], %[q], %[di]\n\t"
        "smulh  %[ceh], %[q], %[di]\n\t"
        "mul    %[lo],  %[r], %[ei]\n\t"
        "smulh  %[hi],  %[r], %[ei]\n\t"
        "adds   %[cel], %[cel], %[lo]\n\t"
        "adc    %[ceh], %[ceh], %[hi]\n\t"

        "madd   %[lo], %[inv], %[cdl], %[md]\n\t"
        "and    %[lo], %[lo], #0x3FFFFFFFFFFFFFFF\n\t"
        "sub    %[md], %[md], %[lo]\n\t"
        "madd   %[lo], %[inv], %[cel], %[me]\n\t"
        "and    %[lo], %[lo], #0x3FFFFFFFFFFFFFFF\n\t"
        "sub    %[me], %[me], %[lo]\n\t"

        "mul    %[lo], %[mi], %[md]\n\t"
        "smulh  %[hi], %[mi], %[md]\n\t"
        "adds   %[cdl], %[cdl], %[lo]\n\t"
        "adc    %[cdh], %[cdh], %[hi]\n\t"
        "mul    %[lo], %[mi], %[me]\n\t"
        "smulh  %[hi], %[mi], %[me]\n\t"
        "adds   %[cel], %[cel], %[lo]\n\t"
        "adc    %[ceh], %[ceh], %[hi]\n\t"

        "extr   %[cdl], %[cdh], %[cdl], #62\n\t"
        "asr    %[cdh], %[cdh], #62\n\t"
        "extr   %[cel], %[ceh], %[cel], #62\n\t"
        "asr    %[ceh], %[ceh], #62\n\t"

        "1:\n\t"
        "ldr    %[di], [%[pd], #8]\n\t"
        "ldr    %[ei], [%[pe], #8]\n\t"
        "ldr    %[mi], [%[pm], #8]!\n\t"

        "mul    %[lo], %[u], %[di]\n\t"
        "smulh  %[hi], %[u], %[di]\n\t"
        "adds   %[cdl], %[cdl], %[lo]\n\t"
        "adc    %[cdh], %[cdh], %[hi]\n\t"
        "mul    %[lo], %[v], %[ei]\n\t"
        "smulh  %[hi], %[v], %[ei]\n\t"
        "adds   %[cdl], %[cdl], %[lo]\n\t"
        "adc    %[cdh], %[cdh], %[hi]\n\t"
        "mul    %[lo], %[mi], %[md]\n\t"
        "smulh  %[hi], %[mi], %[md]\n\t"
        "adds   %[cdl], %[cdl], %[lo]\n\t"
        "adc    %[cdh], %[cdh], %[hi]\n\t"
        "and    %[lo], %[cdl], #0x3FFFFFFFFFFFFFFF\n\t"
        "str    %[lo], [%[pd]], #8\n\t"
        "extr   %[cdl], %[cdh], %[cdl], #62\n\t"
        "asr    %[cdh], %[cdh], #62\n\t"

        "mul    %[lo], %[q], %[di]\n\t"
        "smulh  %[hi], %[q], %[di]\n\t"
        "adds   %[cel], %[cel], %[lo]\n\t"
        "adc    %[ceh], %[ceh], %[hi]\n\t"
        "mul    %[lo], %[r], %[ei]\n\t"
        "smulh  %[hi], %[r], %[ei]\n\t"
        "adds   %[cel], %[cel], %[lo]\n\t"
        "adc    %[ceh], %[ceh], %[hi]\n\t"
        "mul    %[lo], %[mi], %[me]\n\t"
        "smulh  %[hi], %[mi], %[me]\n\t"
        "adds   %[cel], %[cel], %[lo]\n\t"
        "adc    %[ceh], %[ceh], %[hi]\n\t"
        "and    %[lo], %[cel], #0x3FFFFFFFFFFFFFFF\n\t"
        "str    %[lo], [%[pe]], #8\n\t"
        "extr   %[cel], %[ceh], %[cel], #62\n\t"
        "asr    %[ceh], %[ceh], #62\n\t"

        "subs   %[cnt], %[cnt], #1\n\t"
        "b.ne   1b\n\t"

        "str    %[cdl], [%[pd]]\n\t"
        "str    %[cel], [%[pe]]\n\t"
        : [pd] "+&r"(pd), [pe] "+&r"(pe), [pm] "+&r"(pm), [cnt] "+&r"(cnt),
          [md] "+&r"(md), [me] "+&r"(me),
          [cdl] "=&r"(cdl), [cdh] "=&r"(cdh), [cel] "=&r"(cel), [ceh] "=&r"(ceh),
          [di] "=&r"(di), [ei] "=&r"(ei), [mi] "=&r"(mi),
          [lo] "=&r"(lo), [hi] "=&r"(hi)
        : [u] "r"(u), [v] "r"(v), [q] "r"(q), [r] "r"(r), [inv] "r"(mod_inv62)
        : "cc", "memory"
    );
}

/* (f, g) = t * (f, g) / 2^62 (exact). */
uECC_CT_NOINLINE static void s62_update_fg(int64_t *f, int64_t *g, const s62_trans *t, wordcount_t len) {
    const int64_t u = t->u, v = t->v, q = t->q, r = t->r;
    int64_t *pf = f;
    int64_t *pg = g;
    uint64_t cnt = (uint64_t)(len - 1);
    uint64_t cfl, cfh, cgl, cgh, fi, gi, lo, hi;
    __asm__ volatile (
        "ldr    %[fi], [%[pf]]\n\t"
        "ldr    %[gi], [%[pg]]\n\t"

        "mul    %[cfl], %[u], %[fi]\n\t"
        "smulh  %[cfh], %[u], %[fi]\n\t"
        "mul    %[lo],  %[v], %[gi]\n\t"
        "smulh  %[hi],  %[v], %[gi]\n\t"
        "adds   %[cfl], %[cfl], %[lo]\n\t"
        "adc    %[cfh], %[cfh], %[hi]\n\t"

        "mul    %[cgl], %[q], %[fi]\n\t"
        "smulh  %[cgh], %[q], %[fi]\n\t"
        "mul    %[lo],  %[r], %[gi]\n\t"
        "smulh  %[hi],  %[r], %[gi]\n\t"
        "adds   %[cgl], %[cgl], %[lo]\n\t"
        "adc    %[cgh], %[cgh], %[hi]\n\t"

        "extr   %[cfl], %[cfh], %[cfl], #62\n\t"
        "asr    %[cfh], %[cfh], #62\n\t"
        "extr   %[cgl], %[cgh], %[cgl], #62\n\t"
        "asr    %[cgh], %[cgh], #62\n\t"

        "1:\n\t"
        "ldr    %[fi], [%[pf], #8]\n\t"
        "ldr    %[gi], [%[pg], #8]\n\t"

        "mul    %[lo], %[u], %[fi]\n\t"
        "smulh  %[hi], %[u], %[fi]\n\t"
        "adds   %[cfl], %[cfl], %[lo]\n\t"
        "adc    %[cfh], %[cfh], %[hi]\n\t"
        "mul    %[lo], %[v], %[gi]\n\t"
        "smulh  %[hi], %[v], %[gi]\n\t"
        "adds   %[cfl], %[cfl], %[lo]\n\t"
        "adc    %[cfh], %[cfh], %[hi]\n\t"
        "and    %[lo], %[cfl], #0x3FFFFFFFFFFFFFFF\n\t"
        "str    %[lo], [%[pf]], #8\n\t"
        "extr   %[cfl], %[cfh], %[cfl], #62\n\t"
        "asr    %[cfh], %[cfh], #62\n\t"

        "mul    %[lo], %[q], %[fi]\n\t"
        "smulh  %[hi], %[q], %[fi]\n\t"
        "adds   %[cgl], %[cgl], %[lo]\n\t"
        "adc    %[cgh], %[cgh], %[hi]\n\t"
        "mul    %[lo], %[r], %[gi]\n\t"
        "smulh  %[hi], %[r], %[gi]\n\t"
        "adds   %[cgl], %[cgl], %[lo]\n\t"
        "adc    %[cgh], %[cgh], %[hi]\n\t"
        "and    %[lo], %[cgl], #0x3FFFFFFFFFFFFFFF\n\t"
        "str    %[lo], [%[pg]], #8\n\t"
        "extr   %[cgl], %[cgh], %[cgl], #62\n\t"
        "asr    %[cgh], %[cgh], #62\n\t"

        "subs   %[cnt], %[cnt], #1\n\t"
        "b.ne   1b\n\t"

        "str    %[cfl], [%[pf]]\n\t"
        "str    %[cgl], [%[pg]]\n\t"
        : [pf] "+&r"(pf), [pg] "+&r"(pg), [cnt] "+&r"(cnt),
          [cfl] "=&r"(cfl), [cfh] "=&r"(cfh), [cgl] "=&r"(cgl), [cgh] "=&r"(cgh),
          [fi] "=&r"(fi), [gi] "=&r"(gi), [lo] "=&r"(lo), [hi] "=&r"(hi)
        : [u] "r"(u), [v] "r"(v), [q] "r"(q), [r] "r"(r)
        : "cc", "memory"
    );
}

/* Brings r from (-2 * modulus, modulus) to [0, modulus), negating first if sign < 0.
   Uses arm64_s62_sign_mask() so LLVM never emits secret-sign tbz/tbnz branches. */
uECC_CT_NOINLINE static void s62_normalize(int64_t *r, int64_t sign, const int64_t *mod, wordcount_t len) {
    int64_t cond;
    wordcount_t i;
    int pass;
    cond = arm64_s62_sign_mask(r[len - 1]);
    for (i = 0; i < len; ++i) {
        r[i] += mod[i] & cond;
    }
    cond = arm64_s62_sign_mask(sign);
    for (i = 0; i < len; ++i) {
        r[i] = (int64_t)(((uint64_t)r[i] ^ (uint64_t)cond) - (uint64_t)cond);
    }
    for (pass = 0; pass < 2; ++pass) {
        for (i = 0; i < len - 1; ++i) {
            r[i + 1] += r[i] >> 62;
            r[i] = (int64_t)((uint64_t)r[i] & S62_MASK);
        }
        if (pass == 0) {
            cond = arm64_s62_sign_mask(r[len - 1]);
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
            uint64_t sf = (uint64_t)arm64_s62_sign_mask(f[len_fg - 1]);
            uint64_t sg = (uint64_t)arm64_s62_sign_mask(g[len_fg - 1]);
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
        ARM64_S62_WIPE(de);
        ARM64_S62_WIPE(fg);
    }
#elif !uECC_SAFEGCD_VT
    ARM64_S62_WIPE(de);
    ARM64_S62_WIPE(fg);
#endif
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
        ARM64_S62_WIPE(de);
        ARM64_S62_WIPE(fg);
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
    ARM64_S62_WIPE(de);
    ARM64_S62_WIPE(fg);
#endif
}
#endif

#endif /* _UECC_ASM_ARM64_SAFEGCD_H_ */
