/* Copyright 2015, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Thumb-2 / ARM matrix updates for the safegcd modular inversion (see
   uECC_vli_modInv in modinv.inc). Naked functions so that every register (including
   r7 / r11) can be used without disturbing a frame pointer.

   Layout: de = { d[N], e[N], mod[N] } and fg = { f[N], g[N] } (signed 30-bit
   limbs, N = S30_LIMBS_MAX = 9 or 13 with 384-bit curves); t = { u, v, q, r }. */

#ifndef _UECC_ASM_ARM_SAFEGCD_H_
#define _UECC_ASM_ARM_SAFEGCD_H_

#if (uECC_PLATFORM == uECC_arm_thumb)

/* Strict ARMv6-M Thumb-1 (Cortex-M0 / M0+) SafeGCD 14-bit-limb kernels
   (uECC_SAFEGCD == 2 && uECC_USE_EMBEDDED_INV_OPT). Strictly 16-bit Thumb-1
   instructions (zero Thumb-2 encodings, zero secret-dependent branches). */

#if uECC_SUPPORTS_384
    #define ARM_T1_S14_E0  "#112"   /* 4 * 28 (<= 124) */
    #define ARM_T1_S14_E4  "#116"   /* 4 * 29 (<= 124) */
    #define ARM_T1_S14_E8  "#120"   /* 4 * 30 (<= 124) */
    #define ARM_T1_S14_M0  "#224"   /* 8 * 28 (<= 255) */
#else
    #define ARM_T1_S14_E0  "#76"    /* 4 * 19 (<= 124) */
    #define ARM_T1_S14_E4  "#80"    /* 4 * 20 (<= 124) */
    #define ARM_T1_S14_E8  "#84"    /* 4 * 21 (<= 124) */
    #define ARM_T1_S14_M0  "#152"   /* 8 * 19 (<= 255) */
#endif

#if uECC_CONSTANT_TIME || !uECC_SAFEGCD_VT || (uECC_SUPPORTS_CURVE25519 && uECC_X25519_USE_SAFEGCD)
/* Linear SWAR packing: UV = u*2^16 + v (r3), QR = q*2^16 + r (r4).
   Since |u|+|v| <= 2^14 and |q|+|r| <= 2^14, neither lane ever overflows [-32768, 32767],
   and linear ops (QR += k*UV, UV += QR & c12, UV <<= 1) are exact with zero high-reg moves. */
#define ARM_T1_S14_STEP \
    "movs  r6, #1 \n\t" \
    "ands  r6, r2 \n\t" \
    "asrs  r5, r0, #31 \n\t" \
    "muls  r5, r6, r5 \n\t" \
    "orrs  r6, r5 \n\t" \
    "movs  r7, r1 \n\t" \
    "muls  r7, r6, r7 \n\t" \
    "adds  r2, r2, r7 \n\t" \
    "movs  r7, r3 \n\t" \
    "muls  r7, r6, r7 \n\t" \
    "adds  r4, r4, r7 \n\t" \
    "eors  r0, r5 \n\t" \
    "subs  r0, #1 \n\t" \
    "movs  r7, r2 \n\t" \
    "ands  r7, r5 \n\t" \
    "adds  r1, r1, r7 \n\t" \
    "movs  r7, r4 \n\t" \
    "ands  r7, r5 \n\t" \
    "adds  r3, r3, r7 \n\t" \
    "lsrs  r2, r2, #1 \n\t" \
    "lsls  r3, r3, #1 \n\t"

/* 14 constant-time half-delta divsteps on Thumb-1 (r0=zeta, r1=f, r2=g, r3=&t->u). */
uECC_MAYBE_UNUSED __attribute__((naked, noinline))
static int32_t s14_divsteps_asm(int32_t zeta uECC_MAYBE_UNUSED,
                                uint32_t f uECC_MAYBE_UNUSED,
                                uint32_t g uECC_MAYBE_UNUSED,
                                int32_t *t uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r7, lr} \n\t"
        "mov   r12, r3 \n\t"            /* r12 = t (caller-saved) */
        /* Step 0 (u=1, v=0, q=0, r=1 -> UV=2^16, QR=1). */
        "movs  r6, #1 \n\t"
        "ands  r6, r2 \n\t"             /* g0 = g & 1 */
        "asrs  r5, r0, #31 \n\t"        /* c1 = zeta >> 31 */
        "muls  r5, r6, r5 \n\t"         /* c12 = c1 * g0 in {-1, 0} */
        "orrs  r6, r5 \n\t"             /* k = g0 | c12 in {-1, 0, +1} */
        "movs  r7, r1 \n\t"
        "muls  r7, r6, r7 \n\t"
        "adds  r2, r2, r7 \n\t"         /* g += k * f */
        "lsls  r4, r6, #16 \n\t"
        "adds  r4, #1 \n\t"             /* QR = k*2^16 + 1 */
        "eors  r0, r5 \n\t"
        "subs  r0, #1 \n\t"             /* zeta = (zeta ^ c12) - 1 */
        "movs  r7, r2 \n\t"
        "ands  r7, r5 \n\t"
        "adds  r1, r1, r7 \n\t"         /* f += g & c12 */
        "adds  r3, r5, #1 \n\t"
        "lsls  r3, r3, #17 \n\t"        /* (1 + c12) * 2^17 */
        "rsbs  r7, r5, #0 \n\t"
        "lsls  r7, r7, #1 \n\t"         /* (-c12) * 2 */
        "adds  r3, r3, r7 \n\t"         /* UV = ((1+c12)*2^16 - c12) << 1 */
        "lsrs  r2, r2, #1 \n\t"         /* g >>= 1 */
        /* Steps 1..12: 4 iterations x 3 divsteps (lr holds loop counter). */
        "movs  r7, #4 \n\t"
        "mov   lr, r7 \n\t"
        "1: \n\t"
        ARM_T1_S14_STEP
        ARM_T1_S14_STEP
        ARM_T1_S14_STEP
        "mov   r7, lr \n\t"
        "subs  r7, #1 \n\t"
        "mov   lr, r7 \n\t"
        "bne   1b \n\t"
        /* Step 13 (f and g are dead after computing k and c12). */
        "movs  r6, #1 \n\t"
        "ands  r6, r2 \n\t"
        "asrs  r5, r0, #31 \n\t"
        "muls  r5, r6, r5 \n\t"
        "orrs  r6, r5 \n\t"
        "movs  r7, r3 \n\t"
        "muls  r7, r6, r7 \n\t"
        "adds  r4, r4, r7 \n\t"
        "eors  r0, r5 \n\t"
        "subs  r0, #1 \n\t"
        "movs  r7, r4 \n\t"
        "ands  r7, r5 \n\t"
        "adds  r3, r3, r7 \n\t"
        "lsls  r3, r3, #1 \n\t"
        /* Unpack UV -> (u=r3, v=r4) and QR -> (q=r5, r=r6) and store to t[0..3]. */
        "sxth  r6, r4 \n\t"             /* r = (int16_t)QR */
        "subs  r5, r4, r6 \n\t"
        "asrs  r5, r5, #16 \n\t"        /* q = (QR - r) >> 16 */
        "sxth  r4, r3 \n\t"             /* v = (int16_t)UV */
        "subs  r3, r3, r4 \n\t"
        "asrs  r3, r3, #16 \n\t"        /* u = (UV - v) >> 16 */
        "mov   r7, r12 \n\t"
        "stmia r7!, {r3, r4, r5, r6} \n\t"
        "pop   {r4-r7, pc} \n\t"
        RESUME_SYNTAX
    );
}
#undef ARM_T1_S14_STEP
#define asm_s14_divsteps_asm 1
#endif /* CT divsteps needed */

/* (d, e) = t * (d, e) / 2^14 mod modulus on Thumb-1 (len >= 1). */
__attribute__((naked, noinline))
static void s14_update_de_asm(int32_t *de uECC_MAYBE_UNUSED,
                              const int32_t *t uECC_MAYBE_UNUSED,
                              uint16_t mod_inv14 uECC_MAYBE_UNUSED,
                              uint16_t len uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r7, lr} \n\t"
        "mov   r4, r8 \n\t"
        "mov   r5, r9 \n\t"
        "mov   r6, r10 \n\t"
        "mov   r7, r11 \n\t"
        "push  {r4-r7} \n\t"
        /* r8 = &d[len - 1]; compute sd = d[len-1] >> 31, se = e[len-1] >> 31. */
        "subs  r3, #1 \n\t"
        "lsls  r3, r3, #2 \n\t"
        "adds  r3, r0, r3 \n\t"
        "mov   r8, r3 \n\t"
        "ldr   r4, [r3, #0] \n\t"
        "asrs  r4, r4, #31 \n\t"
        "ldr   r5, [r3, " ARM_T1_S14_E0 "] \n\t"
        "asrs  r5, r5, #31 \n\t"
        /* Load u->r3, v->r9, q->r7, r->r10; md->r11, me->r12. */
        "ldr   r6, [r1, #0] \n\t"
        "movs  r3, r6 \n\t"
        "ands  r6, r4 \n\t"
        "ldr   r7, [r1, #4] \n\t"
        "mov   r9, r7 \n\t"
        "ands  r7, r5 \n\t"
        "adds  r6, r6, r7 \n\t"
        "mov   r11, r6 \n\t"
        "ldr   r6, [r1, #8] \n\t"
        "movs  r7, r6 \n\t"
        "ands  r6, r4 \n\t"
        "ldr   r1, [r1, #12] \n\t"
        "mov   r10, r1 \n\t"
        "ands  r1, r5 \n\t"
        "adds  r6, r6, r1 \n\t"
        "mov   r12, r6 \n\t"
        /* Limb 0: cd (r1) = u*d0 + v*e0, ce (r5) = q*d0 + r*e0. */
        "ldr   r4, [r0, #0] \n\t"
        "movs  r1, r4 \n\t"
        "muls  r1, r3, r1 \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r7, r5 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E0 "] \n\t"
        "mov   r6, r9 \n\t"
        "muls  r6, r4, r6 \n\t"
        "adds  r1, r1, r6 \n\t"
        "mov   r6, r10 \n\t"
        "muls  r6, r4, r6 \n\t"
        "adds  r5, r5, r6 \n\t"
        /* md -= (mod_inv14 * cd + md) & 0x3FFF; me -= (mod_inv14 * ce + me) & 0x3FFF. */
        "movs  r4, r1 \n\t"
        "muls  r4, r2, r4 \n\t"
        "mov   r6, r11 \n\t"
        "adds  r4, r4, r6 \n\t"
        "lsls  r4, r4, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "subs  r6, r6, r4 \n\t"
        "mov   r11, r6 \n\t"
        "movs  r4, r5 \n\t"
        "muls  r4, r2, r4 \n\t"
        "mov   r6, r12 \n\t"
        "adds  r4, r4, r6 \n\t"
        "lsls  r4, r4, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "subs  r6, r6, r4 \n\t"
        "mov   r12, r6 \n\t"
        /* ce -> r2; r6 = &mod[0]; cd += md*mod[0]; ce += me*mod[0]; shift >> 14. */
        "movs  r2, r5 \n\t"
        "movs  r6, r0 \n\t"
        "adds  r6, " ARM_T1_S14_M0 " \n\t"
        "ldmia r6!, {r4} \n\t"
        "mov   r5, r11 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r12 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
#if (uECC_OPTIMIZATION_LEVEL >= 2)
        /* Process odd leading limb so the main loop always runs exact 2-limb pairs. */
        "mov   r4, r8 \n\t"
        "subs  r4, r4, r0 \n\t"
        "beq   2f \n\t"
        "lsls  r4, r4, #29 \n\t"         /* bit 2 of (r8 - r0) -> N flag iff (len-1) is odd */
        "bpl   1f \n\t"
        "ldr   r4, [r0, #4] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "muls  r4, r7, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E4 "] \n\t"
        "mov   r5, r9 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r10 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "ldmia r6!, {r4} \n\t"
        "mov   r5, r11 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r12 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "lsls  r4, r1, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, #0] \n\t"
        "lsls  r4, r2, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, " ARM_T1_S14_E0 "] \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
        "adds  r0, #4 \n\t"
        "cmp   r0, r8 \n\t"
        "beq   2f \n\t"
        /* Main 2x-unrolled loop over remaining even count of limbs. */
        "1: \n\t"
        "ldr   r4, [r0, #4] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "muls  r4, r7, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E4 "] \n\t"
        "mov   r5, r9 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r10 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "ldmia r6!, {r4} \n\t"
        "mov   r5, r11 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r12 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "lsls  r4, r1, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, #0] \n\t"
        "lsls  r4, r2, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, " ARM_T1_S14_E0 "] \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
        "ldr   r4, [r0, #8] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "muls  r4, r7, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E8 "] \n\t"
        "mov   r5, r9 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r10 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "ldmia r6!, {r4} \n\t"
        "mov   r5, r11 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r12 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "lsls  r4, r1, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, #4] \n\t"
        "lsls  r4, r2, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, " ARM_T1_S14_E4 "] \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
        "adds  r0, #8 \n\t"
        "cmp   r0, r8 \n\t"
        "bne   1b \n\t"
#else
        "cmp   r0, r8 \n\t"
        "beq   2f \n\t"
        /* Limbs 1..len-1. */
        "1: \n\t"
        "ldr   r4, [r0, #4] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "muls  r4, r7, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E4 "] \n\t"
        "mov   r5, r9 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r10 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "ldmia r6!, {r4} \n\t"
        "mov   r5, r11 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r12 \n\t"
        "muls  r5, r4, r5 \n\t"
        "adds  r2, r2, r5 \n\t"
        "lsls  r4, r1, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, #0] \n\t"
        "lsls  r4, r2, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, " ARM_T1_S14_E0 "] \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
        "adds  r0, #4 \n\t"
        "cmp   r0, r8 \n\t"
        "bne   1b \n\t"
#endif
        "2: \n\t"
        "str   r1, [r0, #0] \n\t"
        "str   r2, [r0, " ARM_T1_S14_E0 "] \n\t"
        "pop   {r4-r7} \n\t"
        "mov   r8, r4 \n\t"
        "mov   r9, r5 \n\t"
        "mov   r10, r6 \n\t"
        "mov   r11, r7 \n\t"
        "pop   {r4-r7, pc} \n\t"
        RESUME_SYNTAX
    );
}

/* (f, g) = t * (f, g) / 2^14 on Thumb-1 (len >= 1). */
__attribute__((naked, noinline))
static void s14_update_fg_asm(int32_t *fg uECC_MAYBE_UNUSED,
                              const int32_t *t uECC_MAYBE_UNUSED,
                              uint16_t len uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r7, lr} \n\t"
        "mov   r4, r8 \n\t"
        "mov   r5, r9 \n\t"
        "push  {r4-r5} \n\t"
        /* r8 = &f[len - 1]; u->r3, v->r6, q->r7, r->r9. */
        "subs  r2, #1 \n\t"
        "lsls  r2, r2, #2 \n\t"
        "adds  r2, r0, r2 \n\t"
        "mov   r8, r2 \n\t"
        "ldmia r1!, {r3, r6, r7} \n\t"
        "ldr   r4, [r1, #0] \n\t"
        "mov   r9, r4 \n\t"
        /* Limb 0. */
        "ldr   r4, [r0, #0] \n\t"
        "movs  r1, r4 \n\t"
        "muls  r1, r3, r1 \n\t"
        "movs  r2, r4 \n\t"
        "muls  r2, r7, r2 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E0 "] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r6, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r9 \n\t"
        "muls  r4, r5, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
        "cmp   r0, r8 \n\t"
        "beq   2f \n\t"
        /* Limbs 1..len-1. */
        "1: \n\t"
        "ldr   r4, [r0, #4] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r3, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "muls  r4, r7, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "ldr   r4, [r0, " ARM_T1_S14_E4 "] \n\t"
        "movs  r5, r4 \n\t"
        "muls  r5, r6, r5 \n\t"
        "adds  r1, r1, r5 \n\t"
        "mov   r5, r9 \n\t"
        "muls  r4, r5, r4 \n\t"
        "adds  r2, r2, r4 \n\t"
        "lsls  r4, r1, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, #0] \n\t"
        "lsls  r4, r2, #18 \n\t"
        "lsrs  r4, r4, #18 \n\t"
        "str   r4, [r0, " ARM_T1_S14_E0 "] \n\t"
        "asrs  r1, r1, #14 \n\t"
        "asrs  r2, r2, #14 \n\t"
        "adds  r0, #4 \n\t"
        "cmp   r0, r8 \n\t"
        "bne   1b \n\t"
        "2: \n\t"
        "str   r1, [r0, #0] \n\t"
        "str   r2, [r0, " ARM_T1_S14_E0 "] \n\t"
        "pop   {r4-r5} \n\t"
        "mov   r8, r4 \n\t"
        "mov   r9, r5 \n\t"
        "pop   {r4-r7, pc} \n\t"
        RESUME_SYNTAX
    );
}

#undef ARM_T1_S14_E0
#undef ARM_T1_S14_E4
#undef ARM_T1_S14_E8
#undef ARM_T1_S14_M0
#define asm_s14_update 1

#else /* uECC_PLATFORM != uECC_arm_thumb */

#if uECC_SUPPORTS_384
    #define ARM_S30_EM1  "#48"   /* 4 * (13 - 1) */
    #define ARM_S30_E0   "#52"   /* 4 * 13 */
    #define ARM_S30_E1   "#56"   /* 4 * (13 + 1) */
    #define ARM_S30_M0   "#104"  /* 8 * 13 */
    #define ARM_S30_M1   "#108"  /* 8 * 13 + 4 */
#else
    #define ARM_S30_EM1  "#32"   /* 4 * (9 - 1) */
    #define ARM_S30_E0   "#36"   /* 4 * 9 */
    #define ARM_S30_E1   "#40"   /* 4 * (9 + 1) */
    #define ARM_S30_M0   "#72"   /* 8 * 9 */
    #define ARM_S30_M1   "#76"   /* 8 * 9 + 4 */
#endif

#if (__ARM_ARCH >= 5) || (uECC_PLATFORM == uECC_arm_thumb2)
#define ARM_S30_RET_DE "pop {r4-r11, pc} \n\t"
#define ARM_S30_RET_FG "pop {r4-r9, pc} \n\t"
#define ARM_S30_RET_DIV "pop {r4-r10, pc} \n\t"
#else
#define ARM_S30_RET_DE "pop {r4-r11, lr} \n\t" "bx lr \n\t"
#define ARM_S30_RET_FG "pop {r4-r9, lr} \n\t" "bx lr \n\t"
#define ARM_S30_RET_DIV "pop {r4-r10, lr} \n\t" "bx lr \n\t"
#endif

#if uECC_USE_EMBEDDED_INV_OPT && (uECC_CONSTANT_TIME || !uECC_SAFEGCD_VT || (uECC_SUPPORTS_CURVE25519 && uECC_X25519_USE_SAFEGCD))
/* 30 constant-time half-delta divsteps on Thumb-2 / ARM32 (r0=zeta, r1=f, r2=g, r3=&t->u).
   Strictly branchless mask arithmetic: ZERO secret-dependent IT blocks, ZERO conditional
   execution on secrets, ZERO DSP instructions. */
#if (uECC_PLATFORM == uECC_arm_thumb2) || (defined(__ARM_ARCH) && (__ARM_ARCH >= 7))
#define ARM_S30_DIV_STEP \
    "and   r12, r2, #1 \n\t" \
    "asr   r8,  r0, #31 \n\t" \
    "mul   r8,  r8, r12 \n\t" \
    "orr   r12, r12, r8 \n\t" \
    "mla   r2,  r1, r12, r2 \n\t" \
    "mla   r5,  r3, r12, r5 \n\t" \
    "mla   r6,  r4, r12, r6 \n\t" \
    "eor   r0,  r0, r8 \n\t" \
    "sub   r0,  r0, #1 \n\t" \
    "mls   r1,  r2, r8, r1 \n\t" \
    "mls   r3,  r5, r8, r3 \n\t" \
    "mls   r4,  r6, r8, r4 \n\t" \
    "lsr   r2,  r2, #1 \n\t" \
    "lsl   r3,  r3, #1 \n\t" \
    "lsl   r4,  r4, #1 \n\t"

uECC_MAYBE_UNUSED __attribute__((naked, noinline))
static int32_t s30_divsteps_asm(int32_t zeta uECC_MAYBE_UNUSED,
                                uint32_t f uECC_MAYBE_UNUSED,
                                uint32_t g uECC_MAYBE_UNUSED,
                                int32_t *t uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r9, lr} \n\t"
        "mov   r9,  r3 \n\t"             /* r9 = &t->u */
        /* Step 0 (u=1, v=0, q=0, r=1). */
        "and   r12, r2, #1 \n\t"
        "asr   r8,  r0, #31 \n\t"
        "mul   r8,  r8, r12 \n\t"
        "orr   r12, r12, r8 \n\t"
        "mla   r2,  r1, r12, r2 \n\t"
        "mov   r5,  r12 \n\t"            /* q = k */
        "mov   r6,  #1 \n\t"             /* r = 1 */
        "eor   r0,  r0, r8 \n\t"
        "sub   r0,  r0, #1 \n\t"
        "mls   r1,  r2, r8, r1 \n\t"
        "add   r3,  r8, #1 \n\t"
        "lsl   r3,  r3, #1 \n\t"         /* u = (1 + c12) << 1 */
        "rsb   r4,  r8, #0 \n\t"
        "lsl   r4,  r4, #1 \n\t"         /* v = (-c12) << 1 */
        "lsr   r2,  r2, #1 \n\t"
        /* Steps 1..28: 7 iterations x 4 divsteps. */
        "mov   r7,  #7 \n\t"
        "1: \n\t"
        ARM_S30_DIV_STEP
        ARM_S30_DIV_STEP
        ARM_S30_DIV_STEP
        ARM_S30_DIV_STEP
        "subs  r7,  r7, #1 \n\t"
        "bne   1b \n\t"
        /* Step 29 (f and g are dead after computing k and c12). */
        "and   r12, r2, #1 \n\t"
        "asr   r8,  r0, #31 \n\t"
        "mul   r8,  r8, r12 \n\t"
        "orr   r12, r12, r8 \n\t"
        "mla   r5,  r3, r12, r5 \n\t"
        "mla   r6,  r4, r12, r6 \n\t"
        "eor   r0,  r0, r8 \n\t"
        "sub   r0,  r0, #1 \n\t"
        "mls   r3,  r5, r8, r3 \n\t"
        "mls   r4,  r6, r8, r4 \n\t"
        "lsl   r3,  r3, #1 \n\t"
        "lsl   r4,  r4, #1 \n\t"
        "stmia r9,  {r3, r4, r5, r6} \n\t"
        ARM_S30_RET_FG
        RESUME_SYNTAX
    );
}
#undef ARM_S30_DIV_STEP
#else /* Pre-ARMv7 ARM32: pure bitwise (no mul/mla/mls, avoids legacy multiplier early-out). */
#define ARM_S30_DIV_STEP \
    "asr   r8,  r0, #31 \n\t" \
    "and   r10, r2, #1 \n\t" \
    "rsb   r10, r10, #0 \n\t" \
    "eor   r12, r1, r8 \n\t" \
    "sub   r12, r12, r8 \n\t" \
    "and   r12, r12, r10 \n\t" \
    "add   r2,  r2, r12 \n\t" \
    "eor   r12, r3, r8 \n\t" \
    "sub   r12, r12, r8 \n\t" \
    "and   r12, r12, r10 \n\t" \
    "add   r5,  r5, r12 \n\t" \
    "eor   r12, r4, r8 \n\t" \
    "sub   r12, r12, r8 \n\t" \
    "and   r12, r12, r10 \n\t" \
    "add   r6,  r6, r12 \n\t" \
    "and   r8,  r8, r10 \n\t" \
    "eor   r0,  r0, r8 \n\t" \
    "sub   r0,  r0, #1 \n\t" \
    "and   r12, r2, r8 \n\t" \
    "add   r1,  r1, r12 \n\t" \
    "and   r12, r5, r8 \n\t" \
    "add   r3,  r3, r12 \n\t" \
    "and   r12, r6, r8 \n\t" \
    "add   r4,  r4, r12 \n\t" \
    "lsr   r2,  r2, #1 \n\t" \
    "lsl   r3,  r3, #1 \n\t" \
    "lsl   r4,  r4, #1 \n\t"

uECC_MAYBE_UNUSED __attribute__((naked, noinline))
static int32_t s30_divsteps_asm(int32_t zeta uECC_MAYBE_UNUSED,
                                uint32_t f uECC_MAYBE_UNUSED,
                                uint32_t g uECC_MAYBE_UNUSED,
                                int32_t *t uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r4-r10, lr} \n\t"
        "mov   r9,  r3 \n\t"
        "mov   r3,  #1 \n\t"
        "mov   r4,  #0 \n\t"
        "mov   r5,  #0 \n\t"
        "mov   r6,  #1 \n\t"
        "mov   r7,  #15 \n\t"
        "1: \n\t"
        ARM_S30_DIV_STEP
        ARM_S30_DIV_STEP
        "subs  r7,  r7, #1 \n\t"
        "bne   1b \n\t"
        "stmia r9,  {r3, r4, r5, r6} \n\t"
        ARM_S30_RET_DIV
        RESUME_SYNTAX
    );
}
#undef ARM_S30_DIV_STEP
#endif
#define asm_s30_divsteps_asm 1
#endif /* uECC_USE_EMBEDDED_INV_OPT && CT divsteps needed */

/* Arithmetic shift of the signed 64-bit value hi:lo right by 30. */
#define S30_SHR30(lo, hi) \
    "lsr " lo ", " lo ", #30 \n\t" \
    "orr " lo ", " lo ", " hi ", lsl #2 \n\t" \
    "asr " hi ", " hi ", #30 \n\t"

/* (d, e) = t * (d, e) / 2^30 mod modulus (see s30_update_de). */
__attribute__((naked, noinline))
static void s30_update_de_asm(int32_t *de uECC_MAYBE_UNUSED, const int32_t *t uECC_MAYBE_UNUSED,
                              uint32_t mod_inv30 uECC_MAYBE_UNUSED, uint32_t len uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push {r4-r11, lr} \n\t"
        /* Compute md / me from the signs of d and e. */
        "ldm r1, {r4-r7} \n\t"                 /* u, v, q, r */
        "add r3, r0, r3, lsl #2 \n\t"          /* r3 = &d[len] */
        "ldr r8, [r3, #-4] \n\t"               /* d[len - 1] */
        "ldr r9, [r3, " ARM_S30_EM1 "] \n\t"               /* e[len - 1] */
        "asr r8, r8, #31 \n\t"                 /* sd */
        "asr r9, r9, #31 \n\t"                 /* se */
        "and r10, r4, r8 \n\t"
        "and r11, r5, r9 \n\t"
        "add r10, r10, r11 \n\t"               /* md = (u & sd) + (v & se) */
        "and r8, r6, r8 \n\t"
        "and r9, r7, r9 \n\t"
        "add r11, r8, r9 \n\t"                 /* me = (q & sd) + (r & se) */
        /* Limb 0: cd / ce, then adjust md / me so that the low 30 bits of
           cd + md * mod0 and ce + me * mod0 are zero. */
        "ldr r12, [r0] \n\t"                   /* d0 */
        "smull r8, r9, r4, r12 \n\t"           /* cd = u * d0 */
        "smull r1, lr, r6, r12 \n\t"           /* ce = q * d0 */
        "ldr r12, [r0, " ARM_S30_E0 "] \n\t"              /* e0 */
        "smlal r8, r9, r5, r12 \n\t"           /* cd += v * e0 */
        "smlal r1, lr, r7, r12 \n\t"           /* ce += r * e0 */
        "mla r12, r2, r8, r10 \n\t"
        "bic r12, r12, #0xC0000000 \n\t"
        "sub r10, r10, r12 \n\t"               /* md -= (inv * cd + md) & M30 */
        "mla r12, r2, r1, r11 \n\t"
        "bic r12, r12, #0xC0000000 \n\t"
        "sub r11, r11, r12 \n\t"               /* me -= (inv * ce + me) & M30 */
        "ldr r12, [r0, " ARM_S30_M0 "] \n\t"              /* mod0 */
        "smlal r8, r9, r10, r12 \n\t"          /* cd += md * mod0 */
        "smlal r1, lr, r11, r12 \n\t"          /* ce += me * mod0 */
        S30_SHR30("r8", "r9")
        S30_SHR30("r1", "lr")
        "sub r2, r3, #4 \n\t"                  /* r2 = &d[len - 1] */
        /* Limbs 1..len-1: accumulate, store the low 30 bits one limb down,
           and shift the carries. r0 points at d[i - 1]. */
        "1: \n\t"
        "ldr r12, [r0, #4] \n\t"               /* d[i] */
        "smlal r8, r9, r4, r12 \n\t"
        "smlal r1, lr, r6, r12 \n\t"
        "ldr r12, [r0, " ARM_S30_E1 "] \n\t"              /* e[i] */
        "smlal r8, r9, r5, r12 \n\t"
        "smlal r1, lr, r7, r12 \n\t"
        "ldr r12, [r0, " ARM_S30_M1 "] \n\t"              /* mod[i] */
        "smlal r8, r9, r10, r12 \n\t"
        "smlal r1, lr, r11, r12 \n\t"
#if uECC_USE_EMBEDDED_INV_OPT
        "bic r12, r1, #0xC0000000 \n\t"
        "str r12, [r0, " ARM_S30_E0 "] \n\t"              /* e[i - 1] */
        "bic r12, r8, #0xC0000000 \n\t"
        "str r12, [r0], #4 \n\t"               /* d[i - 1], r0 += 4 */
        S30_SHR30("r8", "r9")
        S30_SHR30("r1", "lr")
#else
        "bic r12, r8, #0xC0000000 \n\t"
        "str r12, [r0] \n\t"                   /* d[i - 1] */
        "bic r12, r1, #0xC0000000 \n\t"
        "str r12, [r0, " ARM_S30_E0 "] \n\t"              /* e[i - 1] */
        S30_SHR30("r8", "r9")
        S30_SHR30("r1", "lr")
        "add r0, r0, #4 \n\t"
#endif
        "cmp r0, r2 \n\t"
        "bne 1b \n\t"
        /* Top limbs get the remaining signed carries. */
        "str r8, [r0] \n\t"                    /* d[len - 1] */
        "str r1, [r0, " ARM_S30_E0 "] \n\t"               /* e[len - 1] */
        ARM_S30_RET_DE
        RESUME_SYNTAX
    );
}

/* (f, g) = t * (f, g) / 2^30 (see s30_update_fg). */
__attribute__((naked, noinline))
static void s30_update_fg_asm(int32_t *fg uECC_MAYBE_UNUSED, const int32_t *t uECC_MAYBE_UNUSED,
                              uint32_t len uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push {r4-r9, lr} \n\t"
        "ldm r1, {r4-r7} \n\t"                 /* u, v, q, r */
        "add r2, r0, r2, lsl #2 \n\t"
        "sub r2, r2, #4 \n\t"                  /* r2 = &f[len - 1] */
        "ldr r12, [r0] \n\t"                   /* f0 */
        "smull r8, r9, r4, r12 \n\t"           /* cf = u * f0 */
        "smull r1, r3, r6, r12 \n\t"           /* cg = q * f0 */
        "ldr r12, [r0, " ARM_S30_E0 "] \n\t"              /* g0 */
        "smlal r8, r9, r5, r12 \n\t"           /* cf += v * g0 */
        "smlal r1, r3, r7, r12 \n\t"           /* cg += r * g0 */
        S30_SHR30("r8", "r9")                  /* Low 30 bits are zero. */
        S30_SHR30("r1", "r3")
        /* Limbs 1..len-1, as in s30_update_de_asm (without the modulus). */
        "1: \n\t"
        "ldr r12, [r0, #4] \n\t"               /* f[i] */
        "smlal r8, r9, r4, r12 \n\t"
        "smlal r1, r3, r6, r12 \n\t"
        "ldr r12, [r0, " ARM_S30_E1 "] \n\t"              /* g[i] */
        "smlal r8, r9, r5, r12 \n\t"
        "smlal r1, r3, r7, r12 \n\t"
#if uECC_USE_EMBEDDED_INV_OPT
        "bic r12, r1, #0xC0000000 \n\t"
        "str r12, [r0, " ARM_S30_E0 "] \n\t"              /* g[i - 1] */
        "bic r12, r8, #0xC0000000 \n\t"
        "str r12, [r0], #4 \n\t"               /* f[i - 1], r0 += 4 */
        S30_SHR30("r8", "r9")
        S30_SHR30("r1", "r3")
#else
        "bic r12, r8, #0xC0000000 \n\t"
        "str r12, [r0] \n\t"                   /* f[i - 1] */
        "bic r12, r1, #0xC0000000 \n\t"
        "str r12, [r0, " ARM_S30_E0 "] \n\t"              /* g[i - 1] */
        S30_SHR30("r8", "r9")
        S30_SHR30("r1", "r3")
        "add r0, r0, #4 \n\t"
#endif
        "cmp r0, r2 \n\t"
        "bne 1b \n\t"
        "str r8, [r0] \n\t"                    /* f[len - 1] */
        "str r1, [r0, " ARM_S30_E0 "] \n\t"               /* g[len - 1] */
        ARM_S30_RET_FG
        RESUME_SYNTAX
    );
}

#undef S30_SHR30
#undef ARM_S30_EM1
#undef ARM_S30_E0
#undef ARM_S30_E1
#undef ARM_S30_M0
#undef ARM_S30_M1
#undef ARM_S30_RET_DE
#undef ARM_S30_RET_FG
#undef ARM_S30_RET_DIV

#define asm_s30_update 1

#endif /* uECC_PLATFORM == uECC_arm_thumb */

#endif /* _UECC_ASM_ARM_SAFEGCD_H_ */
