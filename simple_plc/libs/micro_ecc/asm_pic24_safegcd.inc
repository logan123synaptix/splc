/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Native 16-bit integer SafeGCD (s14) assembly for PIC24 / dsPIC (XC16 / XC-DSC).
   Strictly standard integer ALU + integer multiply (mul.ss / mul.uu) — ZERO DO
   instructions and ZERO DSP instructions! Included from modinv.inc inside the
   uECC_SAFEGCD == 2 block when uECC_MCU_SAFEGCD_ASM == 1. */

#ifndef _UECC_ASM_PIC24_SAFEGCD_H_
#define _UECC_ASM_PIC24_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define uECC_PIC24_S14_E0  "56"
    #define uECC_PIC24_S14_E1  "58"
    #define uECC_PIC24_S14_M0  "112"
    #define uECC_PIC24_S14_M1  "114"
#else
    #define uECC_PIC24_S14_E0  "38"
    #define uECC_PIC24_S14_E1  "40"
    #define uECC_PIC24_S14_M0  "76"
    #define uECC_PIC24_S14_M1  "78"
#endif

#if uECC_SAFEGCD_CT
/* 14 constant-time branchless half-delta divsteps on PIC24 (pure integer, ZERO DO/DSP).
   Uses k = (g&1) | ((zeta>>15) & -(g&1)) in {-1, 0, +1} with single-cycle mul.ss,
   unrolled 2x (7 iterations). Returns updated zeta and stores [u, v, q, r] into t. */
uECC_NOINLINE static s14_t s14_divsteps(s14_t zeta,
                                        s14_ut f,
                                        s14_ut g,
                                        s14_trans *t) {
    register s14_t w0 __asm__("w0") = zeta;
    register s14_ut w1 __asm__("w1") = f;
    register s14_ut w2 __asm__("w2") = g;
    register s14_trans *w3 __asm__("w3") = t;
    __asm__ volatile (
        "mov #1, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "mov #1, w7 \n\t"
        "mov #7, w12 \n\t"
        "1: \n\t"
        "asr w0, #15, w8 \n\t"
        "and w2, #1, w9 \n\t"
        "neg w9, w10 \n\t"
        "and w8, w10, w8 \n\t"
        "ior w9, w8, w9 \n\t"
        "mul.ss w1, w9, w10 \n\t"
        "add w2, w10, w2 \n\t"
        "mul.ss w4, w9, w10 \n\t"
        "add w6, w10, w6 \n\t"
        "mul.ss w5, w9, w10 \n\t"
        "add w7, w10, w7 \n\t"
        "xor w0, w8, w0 \n\t"
        "dec w0, w0 \n\t"
        "and w2, w8, w10 \n\t"
        "add w1, w10, w1 \n\t"
        "and w6, w8, w10 \n\t"
        "add w4, w10, w4 \n\t"
        "and w7, w8, w10 \n\t"
        "add w5, w10, w5 \n\t"
        "lsr w2, #1, w2 \n\t"
        "add w4, w4, w4 \n\t"
        "add w5, w5, w5 \n\t"
        "asr w0, #15, w8 \n\t"
        "and w2, #1, w9 \n\t"
        "neg w9, w10 \n\t"
        "and w8, w10, w8 \n\t"
        "ior w9, w8, w9 \n\t"
        "mul.ss w1, w9, w10 \n\t"
        "add w2, w10, w2 \n\t"
        "mul.ss w4, w9, w10 \n\t"
        "add w6, w10, w6 \n\t"
        "mul.ss w5, w9, w10 \n\t"
        "add w7, w10, w7 \n\t"
        "xor w0, w8, w0 \n\t"
        "dec w0, w0 \n\t"
        "and w2, w8, w10 \n\t"
        "add w1, w10, w1 \n\t"
        "and w6, w8, w10 \n\t"
        "add w4, w10, w4 \n\t"
        "and w7, w8, w10 \n\t"
        "add w5, w10, w5 \n\t"
        "lsr w2, #1, w2 \n\t"
        "add w4, w4, w4 \n\t"
        "add w5, w5, w5 \n\t"
        "dec w12, w12 \n\t"
        "bra nz, 1b \n\t"
        "mov w4, [w3++] \n\t"
        "mov w5, [w3++] \n\t"
        "mov w6, [w3++] \n\t"
        "mov w7, [w3] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "cc", "memory"
    );
    return w0;
}
#define asm_s14_divsteps 1
#endif /* uECC_SAFEGCD_CT */

#if uECC_SAFEGCD_VT
/* Variable-time 14 divsteps on PIC24 using single-cycle ff1r + 4-bit cancellation (ZERO DO/DSP). */
uECC_NOINLINE static s14_t s14_divsteps_var(s14_t eta,
                                            s14_ut f,
                                            s14_ut g,
                                            s14_trans *t) {
    register s14_t w0 __asm__("w0") = eta;
    register s14_ut w1 __asm__("w1") = f;
    register s14_ut w2 __asm__("w2") = g;
    register s14_trans *w3 __asm__("w3") = t;
    __asm__ volatile (
        /* w0=eta, w1=f, w2=g, w3=t, w4=u(1), w5=v(0), w6=q(0), w7=r(1),
           w8=i(14), w9=zeros/limit, w10:w11=mul prod/tmp, w12=m/w, w13=-1 */
        "mov #1, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "mov #1, w7 \n\t"
        "mov #14, w8 \n\t"
        "setm w13 \n\t"
        "1: \n\t"
        /* zeros = ctz(g | (0xFFFF << i)) = ff1r(...) - 1 */
        "sl w13, w8, w10 \n\t"
        "ior w2, w10, w10 \n\t"
        "ff1r w10, w9 \n\t"
        "dec w9, w9 \n\t"
        "lsr w2, w9, w2 \n\t"
        "sl w4, w9, w4 \n\t"
        "sl w5, w9, w5 \n\t"
        "sub w0, w9, w0 \n\t"
        "sub w8, w9, w8 \n\t"
        "bra z, 3f \n\t"
        /* If eta < 0: eta = -eta; (f,g)=(g,-f); (u,q)=(q,-u); (v,r)=(r,-v) */
        "cp0 w0 \n\t"
        "bra ge, 2f \n\t"
        "neg w0, w0 \n\t"
        "neg w1, w10 \n\t" "mov w2, w1 \n\t" "mov w10, w2 \n\t"
        "neg w4, w10 \n\t" "mov w6, w4 \n\t" "mov w10, w6 \n\t"
        "neg w5, w10 \n\t" "mov w7, w5 \n\t" "mov w10, w7 \n\t"
        "2: \n\t"
        /* limit = min(eta + 1, i), m = (0xFFFF >> (16 - limit)) & 15 */
        "inc w0, w9 \n\t"
        "cp w9, w8 \n\t"
        "bra le, 4f \n\t"
        "mov w8, w9 \n\t"
        "4: \n\t"
        "subr w9, #16, w9 \n\t"
        "lsr w13, w9, w12 \n\t"
        "and w12, #15, w12 \n\t"
        /* w = (f * g * (f * f - 2)) & m */
        "mul.uu w1, w1, w10 \n\t"
        "sub w10, #2, w9 \n\t"
        "mul.uu w1, w2, w10 \n\t"
        "mul.uu w10, w9, w10 \n\t"
        "and w10, w12, w12 \n\t"
        /* g += f*w; q += u*w; r += v*w */
        "mul.uu w1, w12, w10 \n\t"
        "add w2, w10, w2 \n\t"
        "mul.uu w4, w12, w10 \n\t"
        "add w6, w10, w6 \n\t"
        "mul.uu w5, w12, w10 \n\t"
        "add w7, w10, w7 \n\t"
        "bra 1b \n\t"
        "3: \n\t"
        "mov w4, [w3++] \n\t"
        "mov w5, [w3++] \n\t"
        "mov w6, [w3++] \n\t"
        "mov w7, [w3] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
    return w0;
}
#define asm_s14_divsteps_var 1
#endif /* uECC_SAFEGCD_VT */

/* (d, e) = t * (d, e) / 2^14 mod modulus on PIC24 (pure integer mul.ss/mul.uu, ZERO DO/DSP).
   de layout: d[0..S14_LIMBS_MAX-1], e[...], mod[...]. Handles len >= 1. */
uECC_NOINLINE static void s14_update_de_asm(s14_t *de,
                                            const s14_t *t,
                                            uint16_t mod_inv14,
                                            uint16_t len) {
    register s14_t *w0 __asm__("w0") = de;
    register const s14_t *w1 __asm__("w1") = t;
    register uint16_t w2 __asm__("w2") = mod_inv14;
    register uint16_t w3 __asm__("w3") = len;
    __asm__ volatile (
        /* Save mod_inv14 in w13, cnt = len - 1 in w12; load u,v,q,r -> w2,w3,w4,w5. */
        "push w14 \n\t"
        "mov #0x3FFF, w14 \n\t"
        "mov w2, w13 \n\t"
        "dec w3, w12 \n\t"              /* w12 = len - 1 */
        "mov [w1++], w2 \n\t"           /* u */
        "mov [w1++], w3 \n\t"           /* v */
        "mov [w1++], w4 \n\t"           /* q */
        "mov [w1], w5 \n\t"             /* r */
        /* sd = d[len - 1] >> 15, se = e[len - 1] >> 15 */
        "sl w12, #1, w6 \n\t"
        "add w0, w6, w6 \n\t"           /* &d[len - 1] */
        "mov [w6], w7 \n\t"
        "asr w7, #15, w7 \n\t"          /* sd */
        "mov [w6+" uECC_PIC24_S14_E0 "], w8 \n\t"
        "asr w8, #15, w8 \n\t"          /* se */
        /* md = (u & sd) + (v & se) -> w1; me = (q & sd) + (r & se) -> [w15-2] */
        "and w2, w7, w1 \n\t"
        "and w3, w8, w10 \n\t"
        "add w1, w10, w1 \n\t"
        "and w4, w7, w9 \n\t"
        "and w5, w8, w10 \n\t"
        "add w9, w10, w9 \n\t"
        "push w9 \n\t"                  /* [w15-2] = initial me */
        /* Limb 0: cd = u*d[0] + v*e[0] -> w7:w6; ce = q*d[0] + r*e[0] -> w9:w8 */
        "mov [w0], w10 \n\t"            /* di = d[0] */
        "mul.ss w2, w10, w6 \n\t"       /* cd = u * di */
        "mul.ss w4, w10, w8 \n\t"       /* ce = q * di */
        "mov [w0+" uECC_PIC24_S14_E0 "], w10 \n\t"  /* ei = e[0] */
        "mul.ss w3, w10, w10 \n\t"      /* v * ei -> w11:w10 */
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mov [w0+" uECC_PIC24_S14_E0 "], w10 \n\t"
        "mul.ss w5, w10, w10 \n\t"      /* r * ei -> w11:w10 */
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        /* md -= (mod_inv14 * cd_lo + md) & 0x3FFF */
        "mul.uu w13, w6, w10 \n\t"
        "add w10, w1, w10 \n\t"
        "sl w10, #2, w10 \n\t"
        "lsr w10, #2, w10 \n\t"
        "sub w1, w10, w1 \n\t"          /* final md in w1 */
        /* me -= (mod_inv14 * ce_lo + me) & 0x3FFF */
        "mul.uu w13, w8, w10 \n\t"
        "mov [w15-2], w11 \n\t"         /* initial me */
        "add w10, w11, w10 \n\t"
        "sl w10, #2, w10 \n\t"
        "lsr w10, #2, w10 \n\t"
        "sub w11, w10, w11 \n\t"        /* final me */
        "mov w11, [w15-2] \n\t"
        /* cd += mod[0] * md; ce += mod[0] * me */
        "mov [w0+" uECC_PIC24_S14_M0 "], w13 \n\t"  /* mod[0] */
        "mul.ss w13, w1, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mov [w15-2], w10 \n\t"
        "mul.ss w13, w10, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        /* cd >>= 14; ce >>= 14 */
        "lsr w6, #14, w6 \n\t"
        "sl w7, #2, w13 \n\t"
        "ior w6, w13, w6 \n\t"
        "asr w7, #14, w7 \n\t"
        "lsr w8, #14, w8 \n\t"
        "sl w9, #2, w13 \n\t"
        "ior w8, w13, w8 \n\t"
        "asr w9, #14, w9 \n\t"
        /* Loop i = 1 .. len - 1 (skip if w12 == 0). */
        "cp0 w12 \n\t"
        "bra z, 2f \n\t"
        "1: \n\t"
        /* di = d[i] = [w0 + 2] */
        "mov [w0+2], w13 \n\t"
        "mul.ss w2, w13, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mul.ss w4, w13, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        /* ei = e[i] = [w0 + E1] */
        "mov [w0+" uECC_PIC24_S14_E1 "], w13 \n\t"
        "mul.ss w3, w13, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mul.ss w5, w13, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        /* mi = mod[i] = [w0 + M1] */
        "mov [w0+" uECC_PIC24_S14_M1 "], w13 \n\t"
        "mul.ss w1, w13, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mov [w15-2], w10 \n\t"
        "mul.ss w10, w13, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        /* d[i-1] = cd & 0x3FFF; e[i-1] = ce & 0x3FFF */
        "and w6, w14, [w0] \n\t"
        "and w8, w14, w13 \n\t"
        "mov w13, [w0+" uECC_PIC24_S14_E0 "] \n\t"
        "add #2, w0 \n\t"
        /* cd >>= 14; ce >>= 14 */
        "lsr w6, #14, w6 \n\t"
        "sl w7, #2, w13 \n\t"
        "ior w6, w13, w6 \n\t"
        "asr w7, #14, w7 \n\t"
        "lsr w8, #14, w8 \n\t"
        "sl w9, #2, w13 \n\t"
        "ior w8, w13, w8 \n\t"
        "asr w9, #14, w9 \n\t"
        "dec w12, w12 \n\t"
        "bra nz, 1b \n\t"
        "2: \n\t"
        "mov w6, [w0] \n\t"
        "mov w8, [w0+" uECC_PIC24_S14_E0 "] \n\t"
        "sub #2, w15 \n\t"
        "pop w14 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}

/* (f, g) = t * (f, g) / 2^14 on PIC24 (pure integer mul.ss, ZERO DO/DSP).
   fg layout: f[0..S14_LIMBS_MAX-1], g[...]. Handles len >= 1. */
uECC_NOINLINE static void s14_update_fg_asm(s14_t *fg,
                                            const s14_t *t,
                                            uint16_t len) {
    register s14_t *w0 __asm__("w0") = fg;
    register const s14_t *w1 __asm__("w1") = t;
    register uint16_t w2 __asm__("w2") = len;
    __asm__ volatile (
        "push w14 \n\t"
        "mov #0x3FFF, w14 \n\t"
        "dec w2, w12 \n\t"              /* w12 = len - 1 */
        "mov [w1++], w2 \n\t"           /* u */
        "mov [w1++], w3 \n\t"           /* v */
        "mov [w1++], w4 \n\t"           /* q */
        "mov [w1], w5 \n\t"             /* r */
        "mov #" uECC_PIC24_S14_E0 ", w1 \n\t"
        "add w0, w1, w1 \n\t"           /* w1 = &g[0] */
        /* Limb 0: cf = u*f[0] + v*g[0]; cg = q*f[0] + r*g[0] */
        "mov [w0], w13 \n\t"
        "mul.ss w2, w13, w6 \n\t"
        "mul.ss w4, w13, w8 \n\t"
        "mov [w1], w13 \n\t"
        "mul.ss w3, w13, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mul.ss w5, w13, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        /* cf >>= 14; cg >>= 14 */
        "lsr w6, #14, w6 \n\t"
        "sl w7, #2, w13 \n\t"
        "ior w6, w13, w6 \n\t"
        "asr w7, #14, w7 \n\t"
        "lsr w8, #14, w8 \n\t"
        "sl w9, #2, w13 \n\t"
        "ior w8, w13, w8 \n\t"
        "asr w9, #14, w9 \n\t"
        "cp0 w12 \n\t"
        "bra z, 2f \n\t"
        "1: \n\t"
        "mov [w0+2], w13 \n\t"
        "mul.ss w2, w13, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mul.ss w4, w13, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        "mov [w1+2], w13 \n\t"
        "mul.ss w3, w13, w10 \n\t"
        "add w10, w6, w6 \n\t"
        "addc w11, w7, w7 \n\t"
        "mul.ss w5, w13, w10 \n\t"
        "add w10, w8, w8 \n\t"
        "addc w11, w9, w9 \n\t"
        "and w6, w14, [w0++] \n\t"
        "and w8, w14, [w1++] \n\t"
        "lsr w6, #14, w6 \n\t"
        "sl w7, #2, w13 \n\t"
        "ior w6, w13, w6 \n\t"
        "asr w7, #14, w7 \n\t"
        "lsr w8, #14, w8 \n\t"
        "sl w9, #2, w13 \n\t"
        "ior w8, w13, w8 \n\t"
        "asr w9, #14, w9 \n\t"
        "dec w12, w12 \n\t"
        "bra nz, 1b \n\t"
        "2: \n\t"
        "mov w6, [w0] \n\t"
        "mov w8, [w1] \n\t"
        "pop w14 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}

#undef asm_s14_update
#define asm_s14_update 1

#undef uECC_PIC24_S14_E0
#undef uECC_PIC24_S14_E1
#undef uECC_PIC24_S14_M0
#undef uECC_PIC24_S14_M1

#endif /* _UECC_ASM_PIC24_SAFEGCD_H_ */
