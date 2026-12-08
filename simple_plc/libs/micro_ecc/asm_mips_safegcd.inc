/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* 32-bit MIPS (uECC_mips) matrix updates for the safegcd modular inversion with 30-bit limbs
   (uECC_SAFEGCD == 1; see uECC_vli_modInv in modinv.inc), for MIPS32 and microMIPS.

   Layout: de = { d[N], e[N], mod[N] } and fg = { f[N], g[N] } (signed 30-bit limbs,
   N = S30_LIMBS_MAX = 9 or 13 with 384-bit curves); t = { u, v, q, r }.

   Constant time: the loops run len - 1 times (len depends only on the curve size) and there are
   no other branches. The products are accumulated in HI:LO with MULT / MADD; the multiply unit
   of some cores finishes sooner when the rt operand fits in 16 bits, so every MULT / MADD / MUL
   is followed by at least two other instructions before the next access to the multiply unit
   (MFLO / MFHI / MTLO / MTHI or another multiplication), which hides that difference. The one
   MUL (the low word of mod_inv30 * c) has the public mod_inv30 as its rt operand. The two
   accumulators (cd and ce, or cf and cg) take turns in HI:LO. */

#ifndef _UECC_ASM_MIPS_SAFEGCD_H_
#define _UECC_ASM_MIPS_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define MIPS_S30_EM2 "44"    /* 4 * (13 - 2) */
    #define MIPS_S30_EM1 "48"    /* 4 * (13 - 1) */
    #define MIPS_S30_E0  "52"    /* 4 * 13 */
    #define MIPS_S30_M0  "104"   /* 8 * 13 */
#else
    #define MIPS_S30_EM2 "28"    /* 4 * (9 - 2) */
    #define MIPS_S30_EM1 "32"    /* 4 * (9 - 1) */
    #define MIPS_S30_E0  "36"    /* 4 * 9 */
    #define MIPS_S30_M0  "72"    /* 8 * 9 */
#endif

/* lo:hi = signed 64-bit value hi:lo >> 30 (t is a temporary). */
#define uECC_MIPS_S30_SHR30(lo, hi, t) \
    "srl " lo ", " lo ", 30 \n\t" \
    "sll " t ", " hi ", 2 \n\t" \
    "or " lo ", " lo ", " t " \n\t" \
    "sra " hi ", " hi ", 30 \n\t"


#if uECC_CONSTANT_TIME || !uECC_SAFEGCD_VT || (uECC_SUPPORTS_CURVE25519 && uECC_X25519_USE_SAFEGCD)
/* 30 constant-time half-delta divsteps on MIPS32 / microMIPS (strictly ALU-only,
   zero MDU operations, zero secret-dependent branches, zero stack spills). */
#define uECC_MIPS_S30_DIV_STEP \
    "sra   %[c1], %[zeta], 31 \n\t" \
    "andi  %[c2], %[g], 1 \n\t" \
    "subu  %[c2], $0, %[c2] \n\t" \
    "xor   %[x], %[f], %[c1] \n\t" \
    "subu  %[x], %[x], %[c1] \n\t" \
    "and   %[x], %[x], %[c2] \n\t" \
    "addu  %[g], %[g], %[x] \n\t" \
    "xor   %[x], %[u], %[c1] \n\t" \
    "subu  %[x], %[x], %[c1] \n\t" \
    "and   %[x], %[x], %[c2] \n\t" \
    "addu  %[q], %[q], %[x] \n\t" \
    "xor   %[x], %[v], %[c1] \n\t" \
    "subu  %[x], %[x], %[c1] \n\t" \
    "and   %[x], %[x], %[c2] \n\t" \
    "addu  %[r], %[r], %[x] \n\t" \
    "and   %[c1], %[c1], %[c2] \n\t" \
    "xor   %[zeta], %[zeta], %[c1] \n\t" \
    "addiu %[zeta], %[zeta], -1 \n\t" \
    "and   %[x], %[g], %[c1] \n\t" \
    "addu  %[f], %[f], %[x] \n\t" \
    "and   %[x], %[q], %[c1] \n\t" \
    "addu  %[u], %[u], %[x] \n\t" \
    "and   %[x], %[r], %[c1] \n\t" \
    "addu  %[v], %[v], %[x] \n\t" \
    "srl   %[g], %[g], 1 \n\t" \
    "sll   %[u], %[u], 1 \n\t" \
    "sll   %[v], %[v], 1 \n\t"

uECC_MAYBE_UNUSED __attribute__((noinline))
static int32_t s30_divsteps_asm(int32_t zeta, uint32_t f, uint32_t g, int32_t *t) {
    uint32_t u, v, q, r, c1, c2, x, cnt;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        /* Step 0 (u=1, v=0, q=0, r=1). */
        "sra   %[c1], %[zeta], 31 \n\t"
        "andi  %[c2], %[g], 1 \n\t"
        "subu  %[c2], $0, %[c2] \n\t"
        "xor   %[x], %[f], %[c1] \n\t"
        "subu  %[x], %[x], %[c1] \n\t"
        "and   %[x], %[x], %[c2] \n\t"
        "addu  %[g], %[g], %[x] \n\t"
        "li    %[u], 1 \n\t"
        "xor   %[q], %[u], %[c1] \n\t"
        "subu  %[q], %[q], %[c1] \n\t"
        "and   %[q], %[q], %[c2] \n\t"          /* q = k in {-1, 0, +1} */
        "li    %[r], 1 \n\t"
        "and   %[c1], %[c1], %[c2] \n\t"        /* c12 */
        "xor   %[zeta], %[zeta], %[c1] \n\t"
        "addiu %[zeta], %[zeta], -1 \n\t"
        "and   %[x], %[g], %[c1] \n\t"
        "addu  %[f], %[f], %[x] \n\t"
        "addiu %[u], %[c1], 1 \n\t"
        "sll   %[u], %[u], 1 \n\t"              /* u = (1 + c12) << 1 */
        "subu  %[v], $0, %[c1] \n\t"
        "sll   %[v], %[v], 1 \n\t"              /* v = (-c12) << 1 */
        "srl   %[g], %[g], 1 \n\t"
        /* Steps 1..28: 14 iterations x 2 divsteps. */
        "li    %[cnt], 14 \n\t"
        "1: \n\t"
        uECC_MIPS_S30_DIV_STEP
        "sra   %[c1], %[zeta], 31 \n\t"
        "andi  %[c2], %[g], 1 \n\t"
        "subu  %[c2], $0, %[c2] \n\t"
        "xor   %[x], %[f], %[c1] \n\t"
        "subu  %[x], %[x], %[c1] \n\t"
        "and   %[x], %[x], %[c2] \n\t"
        "addu  %[g], %[g], %[x] \n\t"
        "xor   %[x], %[u], %[c1] \n\t"
        "subu  %[x], %[x], %[c1] \n\t"
        "and   %[x], %[x], %[c2] \n\t"
        "addu  %[q], %[q], %[x] \n\t"
        "xor   %[x], %[v], %[c1] \n\t"
        "subu  %[x], %[x], %[c1] \n\t"
        "and   %[x], %[x], %[c2] \n\t"
        "addu  %[r], %[r], %[x] \n\t"
        "and   %[c1], %[c1], %[c2] \n\t"
        "xor   %[zeta], %[zeta], %[c1] \n\t"
        "addiu %[zeta], %[zeta], -1 \n\t"
        "and   %[x], %[g], %[c1] \n\t"
        "addu  %[f], %[f], %[x] \n\t"
        "and   %[x], %[q], %[c1] \n\t"
        "addu  %[u], %[u], %[x] \n\t"
        "and   %[x], %[r], %[c1] \n\t"
        "addu  %[v], %[v], %[x] \n\t"
        "srl   %[g], %[g], 1 \n\t"
        "sll   %[u], %[u], 1 \n\t"
        "addiu %[cnt], %[cnt], -1 \n\t"
        "bne   %[cnt], $0, 1b \n\t"
        "sll   %[v], %[v], 1 \n\t"              /* branch delay slot */
        /* Step 29 (f and g are dead after computing c1 and c2). */
        "sra   %[c1], %[zeta], 31 \n\t"
        "andi  %[c2], %[g], 1 \n\t"
        "subu  %[c2], $0, %[c2] \n\t"
        "xor   %[x], %[u], %[c1] \n\t"
        "subu  %[x], %[x], %[c1] \n\t"
        "and   %[x], %[x], %[c2] \n\t"
        "addu  %[q], %[q], %[x] \n\t"
        "xor   %[x], %[v], %[c1] \n\t"
        "subu  %[x], %[x], %[c1] \n\t"
        "and   %[x], %[x], %[c2] \n\t"
        "addu  %[r], %[r], %[x] \n\t"
        "and   %[c1], %[c1], %[c2] \n\t"
        "xor   %[zeta], %[zeta], %[c1] \n\t"
        "addiu %[zeta], %[zeta], -1 \n\t"
        "and   %[x], %[q], %[c1] \n\t"
        "addu  %[u], %[u], %[x] \n\t"
        "and   %[x], %[r], %[c1] \n\t"
        "addu  %[v], %[v], %[x] \n\t"
        "sll   %[u], %[u], 1 \n\t"
        "sll   %[v], %[v], 1 \n\t"
        "sw    %[u], 0(%[t]) \n\t"
        "sw    %[v], 4(%[t]) \n\t"
        "sw    %[q], 8(%[t]) \n\t"
        "sw    %[r], 12(%[t]) \n\t"
        ".set pop \n\t"
        : [zeta] "+&r" (zeta), [f] "+&r" (f), [g] "+&r" (g),
          [u] "=&r" (u), [v] "=&r" (v), [q] "=&r" (q), [r] "=&r" (r),
          [c1] "=&r" (c1), [c2] "=&r" (c2), [x] "=&r" (x), [cnt] "=&r" (cnt)
        : [t] "r" (t)
        : "memory"
    );
    return zeta;
}
#undef uECC_MIPS_S30_DIV_STEP
#define asm_s30_divsteps_asm 1
#endif /* CT divsteps needed */

/* Zero-NOP software-pipelined s30_update_de_asm: strictly preserves >= 2 non-MDU
   instructions after every MULT / MADD / MUL before any MDU access (MFLO/MFHI/MTLO/MTHI
   or next multiply), hiding operand-dependent MDU latency completely. */
__attribute__((noinline))
static void s30_update_de_asm(int32_t *de, const int32_t *t, uint32_t mod_inv30, uint32_t len) {
    uint32_t p, u, v, q, r, md, me, msk, cdl, cdh, cel, ceh, di, ei, mi, x;
    uint32_t end = len;
    uintptr_t y = (uintptr_t)t;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        "lw    %[u], 0(%[y]) \n\t"
        "lw    %[v], 4(%[y]) \n\t"
        "lw    %[q], 8(%[y]) \n\t"
        "lw    %[r], 12(%[y]) \n\t"
        "lw    %[di], 0(%[de]) \n\t"
        "lw    %[ei], " MIPS_S30_E0 "(%[de]) \n\t"
        /* Limb 0: overlap end-pointer & sd/se/md/me setup into MULT/MADD 2-op MDU slots. */
        "mult  %[u], %[di] \n\t"
        "sll   %[end], %[end], 2 \n\t"
        "addu  %[end], %[end], %[de] \n\t"          /* end = &d[len] */
        "madd  %[v], %[ei] \n\t"
        "lw    %[x], -4(%[end]) \n\t"               /* d[len - 1] */
        "lw    %[y], " MIPS_S30_EM1 "(%[end]) \n\t" /* e[len - 1] */
        "mflo  %[cdl] \n\t"
        "mfhi  %[cdh] \n\t"
        "mult  %[q], %[di] \n\t"
        "sra   %[x], %[x], 31 \n\t"                 /* sd */
        "sra   %[y], %[y], 31 \n\t"                 /* se */
        "madd  %[r], %[ei] \n\t"
        "and   %[md], %[u], %[x] \n\t"
        "and   %[me], %[q], %[x] \n\t"
        "mflo  %[cel] \n\t"
        "mfhi  %[ceh] \n\t"
        "and   %[x], %[v], %[y] \n\t"
        "and   %[y], %[r], %[y] \n\t"
        "addu  %[md], %[md], %[x] \n\t"
        "addu  %[me], %[me], %[y] \n\t"
        /* md -= (inv * cd + md) & M30; me -= (inv * ce + me) & M30 (rt = inv, public). */
        "mul   %[x], %[cdl], %[inv] \n\t"
        "lw    %[mi], " MIPS_S30_M0 "(%[de]) \n\t"
        "li    %[msk], 0x3FFFFFFF \n\t"
        "mul   %[y], %[cel], %[inv] \n\t"
        "addu  %[x], %[x], %[md] \n\t"
        "and   %[x], %[x], %[msk] \n\t"
        "subu  %[md], %[md], %[x] \n\t"
        "addu  %[y], %[y], %[me] \n\t"
        "mtlo  %[cdl] \n\t"
        "mthi  %[cdh] \n\t"
        "madd  %[md], %[mi] \n\t"
        "and   %[y], %[y], %[msk] \n\t"
        "subu  %[me], %[me], %[y] \n\t"
        "mflo  %[cdl] \n\t"
        "mfhi  %[cdh] \n\t"
        "mtlo  %[cel] \n\t"
        "mthi  %[ceh] \n\t"
        "madd  %[me], %[mi] \n\t"
        uECC_MIPS_S30_SHR30("%[cdl]", "%[cdh]", "%[x]")
        "addiu %[p], %[de], 4 \n\t"                 /* p = &d[1] */
        "mflo  %[cel] \n\t"
        "mfhi  %[ceh] \n\t"
        "srl   %[cel], %[cel], 30 \n\t"             /* pipeline ce >> 30 into loop */
        /* Limbs 1..len-1: ZERO nops; every MADD followed by exactly 2 non-MDU ops. */
        "1: \n\t"
        "lw    %[di], 0(%[p]) \n\t"
        "mtlo  %[cdl] \n\t"
        "mthi  %[cdh] \n\t"
        "madd  %[u], %[di] \n\t"
        "lw    %[ei], " MIPS_S30_E0 "(%[p]) \n\t"
        "lw    %[mi], " MIPS_S30_M0 "(%[p]) \n\t"
        "madd  %[v], %[ei] \n\t"
        "sll   %[x], %[ceh], 2 \n\t"
        "or    %[cel], %[cel], %[x] \n\t"
        "madd  %[md], %[mi] \n\t"
        "sra   %[ceh], %[ceh], 30 \n\t"
        "addiu %[p], %[p], 4 \n\t"
        "mflo  %[cdl] \n\t"
        "mfhi  %[cdh] \n\t"
        "mtlo  %[cel] \n\t"
        "mthi  %[ceh] \n\t"
        "madd  %[q], %[di] \n\t"
        "and   %[x], %[cdl], %[msk] \n\t"
        "sw    %[x], -8(%[p]) \n\t"                 /* d[i - 1] */
        "madd  %[r], %[ei] \n\t"
        "srl   %[cdl], %[cdl], 30 \n\t"
        "sll   %[x], %[cdh], 2 \n\t"
        "madd  %[me], %[mi] \n\t"
        "or    %[cdl], %[cdl], %[x] \n\t"
        "sra   %[cdh], %[cdh], 30 \n\t"
        "mflo  %[cel] \n\t"
        "mfhi  %[ceh] \n\t"
        "and   %[x], %[cel], %[msk] \n\t"
        "sw    %[x], " MIPS_S30_EM2 "(%[p]) \n\t"   /* e[i - 1] */
        "bne   %[p], %[end], 1b \n\t"
        "srl   %[cel], %[cel], 30 \n\t"             /* branch delay slot */
        /* Finish final ce >> 30 and store top limbs. */
        "sll   %[x], %[ceh], 2 \n\t"
        "or    %[cel], %[cel], %[x] \n\t"
        "sw    %[cdl], -4(%[p]) \n\t"               /* d[len - 1] */
        "sw    %[cel], " MIPS_S30_EM1 "(%[p]) \n\t" /* e[len - 1] */
        ".set pop \n\t"
        : [p] "=&r" (p), [end] "+&r" (end), [u] "=&r" (u), [v] "=&r" (v), [q] "=&r" (q),
          [r] "=&r" (r), [md] "=&r" (md), [me] "=&r" (me), [msk] "=&r" (msk), [cdl] "=&r" (cdl),
          [cdh] "=&r" (cdh), [cel] "=&r" (cel), [ceh] "=&r" (ceh), [di] "=&r" (di),
          [ei] "=&r" (ei), [mi] "=&r" (mi), [x] "=&r" (x), [y] "+&r" (y)
        : [de] "r" (de), [inv] "r" (mod_inv30)
        : "hi", "lo", "memory"
    );
}

/* Zero-NOP software-pipelined s30_update_fg_asm (>= 2 non-MDU ops after every MULT/MADD). */
__attribute__((noinline))
static void s30_update_fg_asm(int32_t *fg, const int32_t *t, uint32_t len) {
    uint32_t p, u, v, q, r, msk, cfl, cfh, cgl, cgh, fi, gi, x;
    uint32_t end = len;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        "lw    %[u], 0(%[t]) \n\t"
        "lw    %[v], 4(%[t]) \n\t"
        "lw    %[fi], 0(%[fg]) \n\t"
        "lw    %[gi], " MIPS_S30_E0 "(%[fg]) \n\t"
        "mult  %[u], %[fi] \n\t"
        "addiu %[p], %[fg], 4 \n\t"                 /* p = &f[1] */
        "li    %[msk], 0x3FFFFFFF \n\t"
        "madd  %[v], %[gi] \n\t"
        "lw    %[q], 8(%[t]) \n\t"
        "lw    %[r], 12(%[t]) \n\t"
        "mflo  %[cfl] \n\t"
        "mfhi  %[cfh] \n\t"
        "mult  %[q], %[fi] \n\t"
        uECC_MIPS_S30_SHR30("%[cfl]", "%[cfh]", "%[x]")
        "madd  %[r], %[gi] \n\t"
        "sll   %[end], %[end], 2 \n\t"
        "addu  %[end], %[end], %[fg] \n\t"          /* end = &f[len] */
        "mflo  %[cgl] \n\t"
        "mfhi  %[cgh] \n\t"
        "srl   %[cgl], %[cgl], 30 \n\t"             /* pipeline cg >> 30 into loop */
        /* Limbs 1..len-1: ZERO nops; every MADD followed by >= 2 non-MDU ops. */
        "1: \n\t"
        "lw    %[fi], 0(%[p]) \n\t"
        "mtlo  %[cfl] \n\t"
        "mthi  %[cfh] \n\t"
        "madd  %[u], %[fi] \n\t"
        "lw    %[gi], " MIPS_S30_E0 "(%[p]) \n\t"
        "sll   %[x], %[cgh], 2 \n\t"
        "madd  %[v], %[gi] \n\t"
        "or    %[cgl], %[cgl], %[x] \n\t"
        "sra   %[cgh], %[cgh], 30 \n\t"
        "mflo  %[cfl] \n\t"
        "mfhi  %[cfh] \n\t"
        "mtlo  %[cgl] \n\t"
        "mthi  %[cgh] \n\t"
        "madd  %[q], %[fi] \n\t"
        "and   %[x], %[cfl], %[msk] \n\t"
        "sw    %[x], -4(%[p]) \n\t"                 /* f[i - 1] */
        "madd  %[r], %[gi] \n\t"
        uECC_MIPS_S30_SHR30("%[cfl]", "%[cfh]", "%[x]")
        "mflo  %[cgl] \n\t"
        "mfhi  %[cgh] \n\t"
        "and   %[x], %[cgl], %[msk] \n\t"
        "sw    %[x], " MIPS_S30_EM1 "(%[p]) \n\t"   /* g[i - 1] */
        "addiu %[p], %[p], 4 \n\t"
        "bne   %[p], %[end], 1b \n\t"
        "srl   %[cgl], %[cgl], 30 \n\t"             /* branch delay slot */
        "sll   %[x], %[cgh], 2 \n\t"
        "or    %[cgl], %[cgl], %[x] \n\t"
        "sw    %[cfl], -4(%[p]) \n\t"               /* f[len - 1] */
        "sw    %[cgl], " MIPS_S30_EM1 "(%[p]) \n\t" /* g[len - 1] */
        ".set pop \n\t"
        : [p] "=&r" (p), [end] "+&r" (end), [u] "=&r" (u), [v] "=&r" (v), [q] "=&r" (q),
          [r] "=&r" (r), [msk] "=&r" (msk), [cfl] "=&r" (cfl), [cfh] "=&r" (cfh),
          [cgl] "=&r" (cgl), [cgh] "=&r" (cgh), [fi] "=&r" (fi), [gi] "=&r" (gi), [x] "=&r" (x)
        : [fg] "r" (fg), [t] "r" (t)
        : "hi", "lo", "memory"
    );
}


#undef uECC_MIPS_S30_SHR30
#undef MIPS_S30_EM2
#undef MIPS_S30_EM1
#undef MIPS_S30_E0
#undef MIPS_S30_M0

#define asm_s30_update 1

#endif /* _UECC_ASM_MIPS_SAFEGCD_H_ */
