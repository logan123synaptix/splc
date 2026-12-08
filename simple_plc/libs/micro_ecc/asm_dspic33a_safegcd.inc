/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Native 32-bit integer SafeGCD (s30) assembly for dsPIC33A (XC-DSC).
   Strictly standard integer ALU + integer multiply (mulss.d / muluu.l) — ZERO DSP
   instructions and ZERO DSP accumulators! Included from modinv.inc inside the
   uECC_SAFEGCD == 1 block when uECC_MCU_SAFEGCD_ASM == 1. */

#ifndef _UECC_ASM_DSPIC33A_SAFEGCD_H_
#define _UECC_ASM_DSPIC33A_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define uECC_33A_S30_E0  "52"
    #define uECC_33A_S30_E1  "56"
    #define uECC_33A_S30_M0  "104"
    #define uECC_33A_S30_M1  "108"
#else
    #define uECC_33A_S30_E0  "36"
    #define uECC_33A_S30_E1  "40"
    #define uECC_33A_S30_M0  "72"
    #define uECC_33A_S30_M1  "76"
#endif

#if uECC_SAFEGCD_CT
/* 30 constant-time branchless half-delta divsteps on dsPIC33A (pure integer, ZERO DSP).
   Uses k = (g&1) | ((zeta>>31) & -(g&1)) in {-1, 0, +1} with single-cycle muluu.l,
   unrolled 3x (10 dtb iterations). Returns updated zeta and stores [u, v, q, r] into t. */
uECC_NOINLINE static int32_t s30_divsteps(int32_t zeta,
                                          uint32_t f,
                                          uint32_t g,
                                          s30_trans *t) {
    register int32_t w0 __asm__("w0") = zeta;
    register uint32_t w1 __asm__("w1") = f;
    register uint32_t w2 __asm__("w2") = g;
    register s30_trans *w3 __asm__("w3") = t;
    __asm__ volatile (
        "movs.l #1, w4 \n\t"
        "clr.l w5 \n\t"
        "clr.l w6 \n\t"
        "movs.l #1, w7 \n\t"
        "movs.l #10, w11 \n\t"
        "1: \n\t"
        "asr.l w0, #31, w8 \n\t"
        "and.l w2, #1, w9 \n\t"
        "subr.l w9, #0, w10 \n\t"
        "and.l w8, w10, w8 \n\t"
        "ior.l w9, w8, w9 \n\t"
        "muluu.l w1, w9, w10 \n\t"
        "add.l w2, w10, w2 \n\t"
        "muluu.l w4, w9, w10 \n\t"
        "add.l w6, w10, w6 \n\t"
        "muluu.l w5, w9, w10 \n\t"
        "add.l w7, w10, w7 \n\t"
        "xor.l w0, w8, w0 \n\t"
        "dec.l w0, w0 \n\t"
        "and.l w2, w8, w10 \n\t"
        "add.l w1, w10, w1 \n\t"
        "and.l w6, w8, w10 \n\t"
        "add.l w4, w10, w4 \n\t"
        "and.l w7, w8, w10 \n\t"
        "add.l w5, w10, w5 \n\t"
        "lsr.l w2, #1, w2 \n\t"
        "add.l w4, w4, w4 \n\t"
        "add.l w5, w5, w5 \n\t"
        "asr.l w0, #31, w8 \n\t"
        "and.l w2, #1, w9 \n\t"
        "subr.l w9, #0, w10 \n\t"
        "and.l w8, w10, w8 \n\t"
        "ior.l w9, w8, w9 \n\t"
        "muluu.l w1, w9, w10 \n\t"
        "add.l w2, w10, w2 \n\t"
        "muluu.l w4, w9, w10 \n\t"
        "add.l w6, w10, w6 \n\t"
        "muluu.l w5, w9, w10 \n\t"
        "add.l w7, w10, w7 \n\t"
        "xor.l w0, w8, w0 \n\t"
        "dec.l w0, w0 \n\t"
        "and.l w2, w8, w10 \n\t"
        "add.l w1, w10, w1 \n\t"
        "and.l w6, w8, w10 \n\t"
        "add.l w4, w10, w4 \n\t"
        "and.l w7, w8, w10 \n\t"
        "add.l w5, w10, w5 \n\t"
        "lsr.l w2, #1, w2 \n\t"
        "add.l w4, w4, w4 \n\t"
        "add.l w5, w5, w5 \n\t"
        "asr.l w0, #31, w8 \n\t"
        "and.l w2, #1, w9 \n\t"
        "subr.l w9, #0, w10 \n\t"
        "and.l w8, w10, w8 \n\t"
        "ior.l w9, w8, w9 \n\t"
        "muluu.l w1, w9, w10 \n\t"
        "add.l w2, w10, w2 \n\t"
        "muluu.l w4, w9, w10 \n\t"
        "add.l w6, w10, w6 \n\t"
        "muluu.l w5, w9, w10 \n\t"
        "add.l w7, w10, w7 \n\t"
        "xor.l w0, w8, w0 \n\t"
        "dec.l w0, w0 \n\t"
        "and.l w2, w8, w10 \n\t"
        "add.l w1, w10, w1 \n\t"
        "and.l w6, w8, w10 \n\t"
        "add.l w4, w10, w4 \n\t"
        "and.l w7, w8, w10 \n\t"
        "add.l w5, w10, w5 \n\t"
        "lsr.l w2, #1, w2 \n\t"
        "add.l w4, w4, w4 \n\t"
        "add.l w5, w5, w5 \n\t"
        "dtb w11, 1b \n\t"
        "mov.l w4, [w3++] \n\t"
        "mov.l w5, [w3++] \n\t"
        "mov.l w6, [w3++] \n\t"
        "mov.l w7, [w3] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "cc", "memory"
    );
    return w0;
}
#define asm_s30_divsteps 1
#endif /* uECC_SAFEGCD_CT */

#if uECC_SAFEGCD_VT
/* Variable-time 30 divsteps on dsPIC33A using single-cycle ff1r.l + 6-bit cancellation (ZERO DSP). */
uECC_NOINLINE static int32_t s30_divsteps_var(int32_t eta,
                                              uint32_t f,
                                              uint32_t g,
                                              s30_trans *t) {
    register int32_t w0 __asm__("w0") = eta;
    register uint32_t w1 __asm__("w1") = f;
    register uint32_t w2 __asm__("w2") = g;
    register s30_trans *w3 __asm__("w3") = t;
    __asm__ volatile (
        /* w0=eta, w1=f, w2=g, w3=t, w4=u(1), w5=v(0), w6=q(0), w7=r(1),
           w8=i(30), w9=zeros/limit, w10=tmp, w11=m/w, w12=-1 */
        "movs.l #1, w4 \n\t"
        "clr.l w5 \n\t"
        "clr.l w6 \n\t"
        "movs.l #1, w7 \n\t"
        "movs.l #30, w8 \n\t"
        "movs.l #-1, w12 \n\t"
        "1: \n\t"
        /* zeros = ctz(g | (-1 << i)) = ff1r.l(...) - 1 */
        "sl.l w12, w8, w10 \n\t"
        "ior.l w2, w10, w10 \n\t"
        "ff1r.l w10, w9 \n\t"
        "dec.l w9, w9 \n\t"
        "lsr.l w2, w9, w2 \n\t"
        "sl.l w4, w9, w4 \n\t"
        "sl.l w5, w9, w5 \n\t"
        "sub.l w0, w9, w0 \n\t"
        "sub.l w8, w9, w8 \n\t"
        "bra z, 3f \n\t"
        /* If eta < 0: eta = -eta; (f,g)=(g,-f); (u,q)=(q,-u); (v,r)=(r,-v) */
        "cp0.l w0 \n\t"
        "bra ge, 2f \n\t"
        "subr.l w0, #0, w0 \n\t"
        "subr.l w1, #0, w10 \n\t" "mov.l w2, w1 \n\t" "mov.l w10, w2 \n\t"
        "subr.l w4, #0, w10 \n\t" "mov.l w6, w4 \n\t" "mov.l w10, w6 \n\t"
        "subr.l w5, #0, w10 \n\t" "mov.l w7, w5 \n\t" "mov.l w10, w7 \n\t"
        "2: \n\t"
        /* limit = min(eta + 1, i), m = (-1 >> (32 - limit)) & 63 */
        "inc.l w0, w9 \n\t"
        "cp.l w9, w8 \n\t"
        "bra le, 4f \n\t"
        "mov.l w8, w9 \n\t"
        "4: \n\t"
        "subr.l w9, #32, w9 \n\t"
        "lsr.l w12, w9, w11 \n\t"
        "and.l w11, #63, w11 \n\t"
        /* w = (f * g * (f * f - 2)) & m */
        "muluu.l w1, w1, w10 \n\t"
        "sub.l w10, #2, w10 \n\t"
        "muluu.l w1, w2, w9 \n\t"
        "muluu.l w9, w10, w10 \n\t"
        "and.l w10, w11, w11 \n\t"
        /* g += f*w; q += u*w; r += v*w */
        "muluu.l w1, w11, w10 \n\t"
        "add.l w2, w10, w2 \n\t"
        "muluu.l w4, w11, w10 \n\t"
        "add.l w6, w10, w6 \n\t"
        "muluu.l w5, w11, w10 \n\t"
        "add.l w7, w10, w7 \n\t"
        "bra 1b \n\t"
        "3: \n\t"
        "mov.l w4, [w3++] \n\t"
        "mov.l w5, [w3++] \n\t"
        "mov.l w6, [w3++] \n\t"
        "mov.l w7, [w3] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "cc", "memory"
    );
    return w0;
}
#define asm_s30_divsteps_var 1
#endif /* uECC_SAFEGCD_VT */

/* (d, e) = t * (d, e) / 2^30 mod modulus on dsPIC33A (pure integer mulss.d/muluu.l, ZERO DSP).
   de layout: d[0..S30_LIMBS_MAX-1], e[...], mod[...]. Handles len >= 1. */
uECC_NOINLINE static void s30_update_de_asm(int32_t *de,
                                            const int32_t *t,
                                            uint32_t mod_inv30,
                                            uint32_t len) {
    register int32_t *w0 __asm__("w0") = de;
    register const int32_t *w1 __asm__("w1") = t;
    register uint32_t w2 __asm__("w2") = mod_inv30;
    register uint32_t w3 __asm__("w3") = len;
    __asm__ volatile (
        /* Save mod_inv30 in w13, cnt = len - 1 in w12; load u,v,q,r -> w2,w3,w4,w5. */
        "mov.l w2, w13 \n\t"
        "sub.l w3, #1, w12 \n\t"            /* w12 = len - 1 */
        "mov.l [w1++], w2 \n\t"         /* u */
        "mov.l [w1++], w3 \n\t"         /* v */
        "mov.l [w1++], w4 \n\t"         /* q */
        "mov.l [w1], w5 \n\t"           /* r */
        /* sd = d[len - 1] >> 31, se = e[len - 1] >> 31 */
        "sl.l w12, #2, w6 \n\t"
        "add.l w0, w6, w6 \n\t"         /* &d[len - 1] */
        "mov.l [w6], w7 \n\t"
        "asr.l w7, #31, w7 \n\t"        /* sd */
        "mov.l [w6+" uECC_33A_S30_E0 "], w8 \n\t"
        "asr.l w8, #31, w8 \n\t"        /* se */
        /* md = (u & sd) + (v & se) -> w1; me = (q & sd) + (r & se) -> w9 */
        "and.l w2, w7, w1 \n\t"
        "and.l w3, w8, w10 \n\t"
        "add.l w1, w10, w1 \n\t"
        "and.l w4, w7, w9 \n\t"
        "and.l w5, w8, w10 \n\t"
        "add.l w9, w10, w9 \n\t"
        /* Limb 0: cd = u*d[0] + v*e[0] -> w7:w6; ce = q*d[0] + r*e[0] -> w9_hi:w8?
           Save me on stack ([w15-4]) temporarily after computing me! First push me -> [w15-4]?
           Wait: compute cd (w7:w6) and ce (w9:w8) while saving me in [w15-4]! */
        "push.l w9 \n\t"                /* [w15-4] = initial me */
        "mov.l [w0], w10 \n\t"          /* di = d[0] */
        "mulss.d w2, w10, w6 \n\t"      /* cd = u * di */
        "mulss.d w4, w10, w8 \n\t"      /* ce = q * di */
        "mov.l [w0+" uECC_33A_S30_E0 "], w10 \n\t"  /* ei = e[0] */
        "mulss.d w3, w10, w10 \n\t"     /* v * ei -> w11:w10 */
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mov.l [w0+" uECC_33A_S30_E0 "], w10 \n\t"  /* reload ei */
        "mulss.d w5, w10, w10 \n\t"     /* r * ei -> w11:w10 */
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        /* md -= (mod_inv30 * cd_lo + md) & 0x3FFFFFFF */
        "muluu.l w13, w6, w10 \n\t"
        "add.l w10, w1, w10 \n\t"
        "sl.l w10, #2, w10 \n\t"
        "lsr.l w10, #2, w10 \n\t"
        "sub.l w1, w10, w1 \n\t"        /* final md in w1 */
        /* me -= (mod_inv30 * ce_lo + me) & 0x3FFFFFFF */
        "mov.l [w15-4], w11 \n\t"       /* load initial me */
        "muluu.l w13, w8, w10 \n\t"
        "add.l w10, w11, w10 \n\t"
        "sl.l w10, #2, w10 \n\t"
        "lsr.l w10, #2, w10 \n\t"
        "sub.l w11, w10, w11 \n\t"      /* final me in w11 */
        "mov.l w11, [w15-4] \n\t"       /* store final me at [w15-4] */
        /* cd += mod[0] * md; ce += mod[0] * me */
        "mov.l [w0+" uECC_33A_S30_M0 "], w13 \n\t"  /* mod[0] */
        "mulss.d w13, w1, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mov.l [w15-4], w10 \n\t"       /* me */
        "mulss.d w13, w10, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        /* cd >>= 30; ce >>= 30 */
        "lsr.l w6, #30, w6 \n\t"
        "sl.l w7, #2, w13 \n\t"
        "ior.l w6, w13, w6 \n\t"
        "asr.l w7, #30, w7 \n\t"
        "lsr.l w8, #30, w8 \n\t"
        "sl.l w9, #2, w13 \n\t"
        "ior.l w8, w13, w8 \n\t"
        "asr.l w9, #30, w9 \n\t"
        /* Loop i = 1 .. len - 1 (skip if w12 == 0). */
        "cp0.l w12 \n\t"
        "bra z, 2f \n\t"
        "1: \n\t"
        /* di = d[i] = [w0 + 4] */
        "mov.l [w0+4], w13 \n\t"
        "mulss.d w2, w13, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mulss.d w4, w13, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        /* ei = e[i] = [w0 + E1] */
        "mov.l [w0+" uECC_33A_S30_E1 "], w13 \n\t"
        "mulss.d w3, w13, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mulss.d w5, w13, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        /* mi = mod[i] = [w0 + M1] */
        "mov.l [w0+" uECC_33A_S30_M1 "], w13 \n\t"
        "mulss.d w1, w13, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mov.l [w15-4], w10 \n\t"
        "mulss.d w10, w13, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        /* d[i-1] = cd & 0x3FFFFFFF; e[i-1] = ce & 0x3FFFFFFF */
        "sl.l w6, #2, w13 \n\t"
        "lsr.l w13, #2, w13 \n\t"
        "mov.l w13, [w0] \n\t"
        "sl.l w8, #2, w13 \n\t"
        "lsr.l w13, #2, w13 \n\t"
        "mov.l w13, [w0+" uECC_33A_S30_E0 "] \n\t"
        "add.l w0, #4, w0 \n\t"
        /* cd >>= 30; ce >>= 30 */
        "lsr.l w6, #30, w6 \n\t"
        "sl.l w7, #2, w13 \n\t"
        "ior.l w6, w13, w6 \n\t"
        "asr.l w7, #30, w7 \n\t"
        "lsr.l w8, #30, w8 \n\t"
        "sl.l w9, #2, w13 \n\t"
        "ior.l w8, w13, w8 \n\t"
        "asr.l w9, #30, w9 \n\t"
        "dtb w12, 1b \n\t"
        "2: \n\t"
        /* d[len - 1] = (int32_t)cd; e[len - 1] = (int32_t)ce */
        "mov.l w6, [w0] \n\t"
        "mov.l w8, [w0+" uECC_33A_S30_E0 "] \n\t"
        "sub.l w15, #4, w15 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}

/* (f, g) = t * (f, g) / 2^30 on dsPIC33A (pure integer mulss.d, ZERO DSP).
   fg layout: f[0..S30_LIMBS_MAX-1], g[...]. Handles len >= 1. */
uECC_NOINLINE static void s30_update_fg_asm(int32_t *fg,
                                            const int32_t *t,
                                            uint32_t len) {
    register int32_t *w0 __asm__("w0") = fg;
    register const int32_t *w1 __asm__("w1") = t;
    register uint32_t w2 __asm__("w2") = len;
    __asm__ volatile (
        "sub.l w2, #1, w12 \n\t"            /* w12 = len - 1 */
        "mov.l [w1++], w2 \n\t"         /* u */
        "mov.l [w1++], w3 \n\t"         /* v */
        "mov.l [w1++], w4 \n\t"         /* q */
        "mov.l [w1], w5 \n\t"           /* r */
        "add.l w0, #" uECC_33A_S30_E0 ", w1 \n\t"  /* w1 = &g[0] */
        /* Limb 0: cf = u*f[0] + v*g[0]; cg = q*f[0] + r*g[0] */
        "mov.l [w0], w13 \n\t"
        "mulss.d w2, w13, w6 \n\t"
        "mulss.d w4, w13, w8 \n\t"
        "mov.l [w1], w13 \n\t"
        "mulss.d w3, w13, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mulss.d w5, w13, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        /* cf >>= 30; cg >>= 30 */
        "lsr.l w6, #30, w6 \n\t"
        "sl.l w7, #2, w13 \n\t"
        "ior.l w6, w13, w6 \n\t"
        "asr.l w7, #30, w7 \n\t"
        "lsr.l w8, #30, w8 \n\t"
        "sl.l w9, #2, w13 \n\t"
        "ior.l w8, w13, w8 \n\t"
        "asr.l w9, #30, w9 \n\t"
        "cp0.l w12 \n\t"
        "bra z, 2f \n\t"
        "1: \n\t"
        "mov.l [w0+4], w13 \n\t"
        "mulss.d w2, w13, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mulss.d w4, w13, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        "mov.l [w1+4], w13 \n\t"
        "mulss.d w3, w13, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "mulss.d w5, w13, w10 \n\t"
        "add.l w10, w8, w8 \n\t"
        "addc.l w11, w9, w9 \n\t"
        "sl.l w6, #2, w13 \n\t"
        "lsr.l w13, #2, w13 \n\t"
        "mov.l w13, [w0++] \n\t"
        "sl.l w8, #2, w13 \n\t"
        "lsr.l w13, #2, w13 \n\t"
        "mov.l w13, [w1++] \n\t"
        "lsr.l w6, #30, w6 \n\t"
        "sl.l w7, #2, w13 \n\t"
        "ior.l w6, w13, w6 \n\t"
        "asr.l w7, #30, w7 \n\t"
        "lsr.l w8, #30, w8 \n\t"
        "sl.l w9, #2, w13 \n\t"
        "ior.l w8, w13, w8 \n\t"
        "asr.l w9, #30, w9 \n\t"
        "dtb w12, 1b \n\t"
        "2: \n\t"
        "mov.l w6, [w0] \n\t"
        "mov.l w8, [w1] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}

#undef asm_s30_update
#define asm_s30_update 1

#undef uECC_33A_S30_E0
#undef uECC_33A_S30_E1
#undef uECC_33A_S30_M0
#undef uECC_33A_S30_M1

#endif /* _UECC_ASM_DSPIC33A_SAFEGCD_H_ */
