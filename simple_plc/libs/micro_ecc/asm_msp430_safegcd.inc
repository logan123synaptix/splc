/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* MSP430 / MSP430X hardware-multiplier (MPY16 / MPY32) matrix updates for the 14-bit safegcd
   modular inversion (uECC_SAFEGCD == 2; see uECC_vli_modInv in modinv.inc). Uses the signed
   multiply-accumulate (MACS) register and disables interrupts once per matrix update instead
   of per limb product.

   Layout: de = { d[N], e[N], mod[N] } and fg = { f[N], g[N] } (signed 14-bit limbs,
   N = S14_LIMBS_MAX = 19 or 28 with 384-bit curves, 38 or 56 bytes per array); t = { u, v, q, r }. Works on classic MSP430 and MSP430X, in both
   small and large memory models. */

#ifndef _UECC_ASM_MSP430_SAFEGCD_H_
#define _UECC_ASM_MSP430_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define MSP_S14_E0 "56"   /* 2 * 28 */
    #define MSP_S14_E2 "58"   /* 2 * 28 + 2 */
    #define MSP_S14_M0 "112"  /* 4 * 28 */
    #define MSP_S14_M2 "114"  /* 4 * 28 + 2 */
#else
    #define MSP_S14_E0 "38"   /* 2 * 19 */
    #define MSP_S14_E2 "40"   /* 2 * 19 + 2 */
    #define MSP_S14_M0 "76"   /* 4 * 19 */
    #define MSP_S14_M2 "78"   /* 4 * 19 + 2 */
#endif

/* Arithmetic shift right by 14 of signed 32-bit (hi:lo) using scratch s:
   (sign:hi:lo) << 2, then (hi:lo) = (s:hi). 10 cycles. */

/* 10-cycle arithmetic shift right by 14 of signed 32-bit (hi:lo) when |acc| < 2^30
   (proven for all s14 accumulators: |cd|,|ce|,|cf|,|cg| < 3 * 2^28 < 2^30, so bits 31..30
   equal sign(hi) and s does not need the two rlc shifts). */
#define uECC_MSP430_S14_SHR_FAST_A(hi, s) \
    "mov " hi ", " s " \n\t" \
    "rla " s " \n\t" \
    "subc " s ", " s " \n\t" \
    "inv " s " \n\t"
#define uECC_MSP430_S14_SHR_FAST_B(lo, hi, s) \
    "rla " lo " \n\t" \
    "rlc " hi " \n\t" \
    "rla " lo " \n\t" \
    "rlc " hi " \n\t" \
    "mov " hi ", " lo " \n\t" \
    "mov " s ", " hi " \n\t"
#define uECC_MSP430_S14_SHR_FAST(lo, hi, s) \
    uECC_MSP430_S14_SHR_FAST_A(hi, s) \
    uECC_MSP430_S14_SHR_FAST_B(lo, hi, s)

#if uECC_CONSTANT_TIME || !uECC_SAFEGCD_VT || (uECC_SUPPORTS_CURVE25519 && uECC_X25519_USE_SAFEGCD)
/* 14 constant-time half-delta divsteps on MSP430/MSP430X (small & -mlarge safe,
   works for MPY32, MPY16, and SW). Keeps all 7 16-bit state variables in r4..r10
   with zero stack spills and zero multiplier operations. */
#define uECC_MSP430_S14_DIV_STEP \
    "mov  r8, r12 \n\t" \
    "rla  r12 \n\t" \
    "subc r12, r12 \n\t" \
    "inv  r12 \n\t"                     /* r12 = c1 = zeta >> 15 */ \
    "bit  #1, r10 \n\t" \
    "subc r13, r13 \n\t" \
    "inv  r13 \n\t"                     /* r13 = c2 = -(g & 1) */ \
    "mov  r9, r14 \n\t" \
    "xor  r12, r14 \n\t" \
    "sub  r12, r14 \n\t" \
    "and  r13, r14 \n\t" \
    "add  r14, r10 \n\t"                /* g += ((f ^ c1) - c1) & c2 */ \
    "mov  r4, r14 \n\t" \
    "xor  r12, r14 \n\t" \
    "sub  r12, r14 \n\t" \
    "and  r13, r14 \n\t" \
    "add  r14, r6 \n\t"                 /* q += ((u ^ c1) - c1) & c2 */ \
    "mov  r5, r14 \n\t" \
    "xor  r12, r14 \n\t" \
    "sub  r12, r14 \n\t" \
    "and  r13, r14 \n\t" \
    "add  r14, r7 \n\t"                 /* r += ((v ^ c1) - c1) & c2 */ \
    "and  r13, r12 \n\t"                /* r12 = c12 = c1 & c2 */ \
    "xor  r12, r8 \n\t" \
    "dec  r8 \n\t"                      /* zeta = (zeta ^ c12) - 1 */ \
    "mov  r10, r14 \n\t" \
    "and  r12, r14 \n\t" \
    "add  r14, r9 \n\t"                 /* f += g & c12 */ \
    "mov  r6, r14 \n\t" \
    "and  r12, r14 \n\t" \
    "add  r14, r4 \n\t"                 /* u += q & c12 */ \
    "mov  r7, r14 \n\t" \
    "and  r12, r14 \n\t" \
    "add  r14, r5 \n\t"                 /* v += r & c12 */ \
    "clrc \n\t" \
    "rrc  r10 \n\t"                     /* g >>= 1 */ \
    "rla  r4 \n\t"                      /* u <<= 1 */ \
    "rla  r5 \n\t"                      /* v <<= 1 */

uECC_MAYBE_UNUSED __attribute__((noinline))
static int16_t s14_divsteps_asm(int16_t zeta, uint16_t f, uint16_t g, int16_t *t) {
    register uint16_t r12 __asm__("r12") = (uint16_t)zeta;
    register uint16_t r13 __asm__("r13") = f;
    register uint16_t r14 __asm__("r14") = g;
    register int16_t *r15 __asm__("r15") = t;
    __asm__ volatile (
        uECC_MSP430_PUSH("r4")
        "mov  r12, r8 \n\t"             /* zeta */
        "mov  r13, r9 \n\t"             /* f */
        "mov  r14, r10 \n\t"            /* g */
        "mov  #1, r4 \n\t"              /* u = 1 */
        "clr  r5 \n\t"                  /* v = 0 */
        "clr  r6 \n\t"                  /* q = 0 */
        "mov  #1, r7 \n\t"              /* r = 1 */
        "mov  #7, r11 \n\t"             /* 7 x 2 = 14 divsteps */
        "1: \n\t"
        uECC_MSP430_S14_DIV_STEP
        uECC_MSP430_S14_DIV_STEP
        "dec  r11 \n\t"
        "jnz  1b \n\t"
        "mov  r4, 0(r15) \n\t"
        "mov  r5, 2(r15) \n\t"
        "mov  r6, 4(r15) \n\t"
        "mov  r7, 6(r15) \n\t"
        "mov  r8, r12 \n\t"
        uECC_MSP430_POP("r4")
        : "+r" (r12), "+r" (r13), "+r" (r14), "+r" (r15)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "cc", "memory"
    );
    return (int16_t)r12;
}
#undef uECC_MSP430_S14_DIV_STEP
#define asm_s14_divsteps_asm 1
#endif /* CT divsteps needed */

#if (uECC_MSP430_HWMULT != 0)
/* Zero-NOP MPY32/MPY16 wait-state-scheduled s14_update_de_asm (passes msp430sim --mpy-check
   with 0 early reads and 0 early writes on both small and -mlarge). */
__attribute__((noinline))
static void s14_update_de_asm(int16_t *de, const int16_t *t, uint16_t mod_inv14, uint16_t len) {
    register int16_t *r12 __asm__("r12") = de;
    register const int16_t *r13 __asm__("r13") = t;
    register uint16_t r14 __asm__("r14") = mod_inv14;
    register uint16_t r15 __asm__("r15") = len;
    __asm__ volatile (
        uECC_MSP430_PUSH("r4")
        uECC_MSP430_DINT
        "mov 0(r13), r4 \n\t"               /* u */
        "mov 2(r13), r5 \n\t"               /* v */
        "mov 4(r13), r6 \n\t"               /* q */
        "mov 6(r13), r7 \n\t"               /* r */
        "dec r15 \n\t"                      /* len - 1 */
        "push r15 \n\t"                     /* 0(r1) = loop count (len - 1) */
        /* sd = d[len - 1] >> 15, se = e[len - 1] >> 15. */
        "rla r15 \n\t"
        uECC_MSP430_MOVA " r12, r13 \n\t"
        uECC_MSP430_ADDA " r15, r13 \n\t"   /* r13 = &d[len - 1] */
        "mov 0(r13), r8 \n\t"
        "rla r8 \n\t"
        "subc r8, r8 \n\t"
        "inv r8 \n\t"                       /* r8 = sd */
        "mov " MSP_S14_E0 "(r13), r9 \n\t"
        "rla r9 \n\t"
        "subc r9, r9 \n\t"
        "inv r9 \n\t"                       /* r9 = se */
        /* md in r13; me in r14; save mod_inv14 in r11. */
        "mov r4, r13 \n\t"
        "and r8, r13 \n\t"
        "mov r5, r10 \n\t"
        "and r9, r10 \n\t"
        "add r10, r13 \n\t"                 /* r13 = md */
        "mov r6, r15 \n\t"
        "and r8, r15 \n\t"
        "mov r7, r10 \n\t"
        "and r9, r10 \n\t"
        "add r10, r15 \n\t"                 /* r15 = me */
        "mov r14, r11 \n\t"                 /* r11 = mod_inv14 */
        "mov r15, r14 \n\t"                 /* r14 = me */
        /* Limb 0: cd = u * d[0] + v * e[0]; cache e[0] in r10 to fill OP2->MACS gap. */
        "mov r4, " uECC_MSP430_MPYS " \n\t"
        "mov 0(r12), " uECC_MSP430_OP2 " \n\t"
        "mov " MSP_S14_E0 "(r12), r10 \n\t" /* fills MPY32 wait slot (3 cyc >= 1) */
        "mov r5, " uECC_MSP430_MACS " \n\t"
        "mov r10, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r8 \n\t"
        "mov " uECC_MSP430_RESHI ", r9 \n\t"
        /* md -= (mod_inv14 * cd + md) & 0x3FFF; cd += m[0] * md. */
        "mov r11, " uECC_MSP430_MPY " \n\t"
        "mov r8, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r15 \n\t"
        "add r13, r15 \n\t"
        "and #0x3FFF, r15 \n\t"
        "sub r15, r13 \n\t"
        "mov r8, " uECC_MSP430_RESLO " \n\t"
        "mov r9, " uECC_MSP430_RESHI " \n\t"
        "mov r13, " uECC_MSP430_MACS " \n\t"
        "mov " MSP_S14_M0 "(r12), " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r8 \n\t"
        "mov " uECC_MSP430_RESHI ", r9 \n\t"
        /* Limb 0: ce = q * d[0] + r * e[0]; schedule SHR_FAST(cd) in OP2->MACS gap! */
        "mov r6, " uECC_MSP430_MPYS " \n\t"
        "mov 0(r12), " uECC_MSP430_OP2 " \n\t"
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r15")
        "mov r7, " uECC_MSP430_MACS " \n\t"
        "mov r10, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r10 \n\t"
        "mov " uECC_MSP430_RESHI ", r15 \n\t"
        "mov r11, " uECC_MSP430_MPY " \n\t"
        "mov r10, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r11 \n\t"
        "add r14, r11 \n\t"
        "and #0x3FFF, r11 \n\t"
        "sub r11, r14 \n\t"
        "mov r10, " uECC_MSP430_RESLO " \n\t"
        "mov r15, " uECC_MSP430_RESHI " \n\t"
        "mov r14, " uECC_MSP430_MACS " \n\t"
        "mov " MSP_S14_M0 "(r12), " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r10 \n\t"
        "mov " uECC_MSP430_RESHI ", r11 \n\t"
        /* r8:r9 (cd) is already shifted; r10:r11 (ce) shifts inside next iteration's gaps or at 2:. */
        "tst 0(r1) \n\t"
        "jz 2f \n\t"
        /* Limbs 1..len-1: ZERO nops! All 4 MPY32 OP2->MACS gaps hold useful ALU/shift/store work. */
        "1: \n\t"
        "mov r8, " uECC_MSP430_RESLO " \n\t"
        "mov r9, " uECC_MSP430_RESHI " \n\t"
        "mov r4, " uECC_MSP430_MACS " \n\t"
        "mov 2(r12), " uECC_MSP430_OP2 " \n\t"
        uECC_MSP430_S14_SHR_FAST_A("r11", "r15")        /* GAP 1: sign(ce) */
        "mov r5, " uECC_MSP430_MACS " \n\t"
        "mov " MSP_S14_E2 "(r12), " uECC_MSP430_OP2 " \n\t"
        uECC_MSP430_S14_SHR_FAST_B("r10", "r11", "r15") /* GAP 2: ce >>= 14 */
        "mov r13, " uECC_MSP430_MACS " \n\t"
        "mov " MSP_S14_M2 "(r12), " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r8 \n\t"
        "mov " uECC_MSP430_RESHI ", r9 \n\t"
        "mov r10, " uECC_MSP430_RESLO " \n\t"
        "mov r11, " uECC_MSP430_RESHI " \n\t"
        "mov r6, " uECC_MSP430_MACS " \n\t"
        "mov 2(r12), " uECC_MSP430_OP2 " \n\t"
        "mov r8, r15 \n\t"                              /* GAP 3: store d[i-1] = cd & 0x3FFF */
        "and #0x3FFF, r15 \n\t"
        "mov r15, 0(r12) \n\t"
        "mov r7, " uECC_MSP430_MACS " \n\t"
        "mov " MSP_S14_E2 "(r12), " uECC_MSP430_OP2 " \n\t"
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r15")     /* GAP 4: cd >>= 14 */
        "mov r14, " uECC_MSP430_MACS " \n\t"
        "mov " MSP_S14_M2 "(r12), " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r10 \n\t"
        "mov " uECC_MSP430_RESHI ", r11 \n\t"
        "mov r10, r15 \n\t"
        "and #0x3FFF, r15 \n\t"
        "mov r15, " MSP_S14_E0 "(r12) \n\t"
        uECC_MSP430_ADDA " #2, r12 \n\t"
        "dec 0(r1) \n\t"
        "jnz 1b \n\t"
        "2: \n\t"
        uECC_MSP430_S14_SHR_FAST("r10", "r11", "r15")
        "mov r8, 0(r12) \n\t"
        "mov r10, " MSP_S14_E0 "(r12) \n\t"
        uECC_MSP430_ADDA " #2, r1 \n\t"
        uECC_MSP430_RINT
        uECC_MSP430_POP("r4")
        : "+r" (r12), "+r" (r13), "+r" (r14), "+r" (r15)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "cc", "memory"
    );
}

/* Zero-NOP MPY32/MPY16 wait-state-scheduled s14_update_fg_asm. */
__attribute__((noinline))
static void s14_update_fg_asm(int16_t *fg, const int16_t *t, uint16_t len) {
    register int16_t *r12 __asm__("r12") = fg;
    register const int16_t *r13 __asm__("r13") = t;
    register uint16_t r14 __asm__("r14") = len;
    __asm__ volatile (
        uECC_MSP430_PUSH("r4")
        uECC_MSP430_DINT
        "mov 0(r13), r4 \n\t"               /* u */
        "mov 2(r13), r5 \n\t"               /* v */
        "mov 4(r13), r6 \n\t"               /* q */
        "mov 6(r13), r7 \n\t"               /* r */
        /* Limb 0: cf = u * f[0] + v * g[0], cg = q * f[0] + r * g[0]. */
        "mov 0(r12), r13 \n\t"
        "mov r4, " uECC_MSP430_MPYS " \n\t"
        "mov r13, " uECC_MSP430_OP2 " \n\t"
        "mov " MSP_S14_E0 "(r12), r15 \n\t"
        "mov r5, " uECC_MSP430_MACS " \n\t"
        "mov r15, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r8 \n\t"
        "mov " uECC_MSP430_RESHI ", r9 \n\t"
        "mov r6, " uECC_MSP430_MPYS " \n\t"
        "mov r13, " uECC_MSP430_OP2 " \n\t"
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r13")     /* fills MPY32 OP2->MACS gap */
        "mov r7, " uECC_MSP430_MACS " \n\t"
        "mov r15, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r10 \n\t"
        "mov " uECC_MSP430_RESHI ", r11 \n\t"
        uECC_MSP430_S14_SHR_FAST("r10", "r11", "r13")
        "dec r14 \n\t"
        "jz 2f \n\t"
        /* Limbs 1..len-1: zero nops. */
        "1: \n\t"
        "mov 2(r12), r13 \n\t"
        "mov r8, " uECC_MSP430_RESLO " \n\t"
        "mov r9, " uECC_MSP430_RESHI " \n\t"
        "mov r4, " uECC_MSP430_MACS " \n\t"
        "mov r13, " uECC_MSP430_OP2 " \n\t"
        "mov " MSP_S14_E2 "(r12), r15 \n\t"             /* fills MPY32 OP2->MACS gap */
        "mov r5, " uECC_MSP430_MACS " \n\t"
        "mov r15, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r8 \n\t"
        "mov " uECC_MSP430_RESHI ", r9 \n\t"
        "mov r10, " uECC_MSP430_RESLO " \n\t"
        "mov r11, " uECC_MSP430_RESHI " \n\t"
        "mov r6, " uECC_MSP430_MACS " \n\t"
        "mov r13, " uECC_MSP430_OP2 " \n\t"
        "mov r8, r13 \n\t"                              /* fills MPY32 OP2->MACS gap */
        "and #0x3FFF, r13 \n\t"
        "mov r13, 0(r12) \n\t"
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r13")
        "mov r7, " uECC_MSP430_MACS " \n\t"
        "mov r15, " uECC_MSP430_OP2 " \n\t"
        "mov " uECC_MSP430_RESLO ", r10 \n\t"
        "mov " uECC_MSP430_RESHI ", r11 \n\t"
        "mov r10, r15 \n\t"
        "and #0x3FFF, r15 \n\t"
        "mov r15, " MSP_S14_E0 "(r12) \n\t"
        uECC_MSP430_S14_SHR_FAST("r10", "r11", "r13")
        uECC_MSP430_ADDA " #2, r12 \n\t"
        "dec r14 \n\t"
        "jnz 1b \n\t"
        "2: \n\t"
        "mov r8, 0(r12) \n\t"
        "mov r10, " MSP_S14_E0 "(r12) \n\t"
        uECC_MSP430_RINT
        uECC_MSP430_POP("r4")
        : "+r" (r12), "+r" (r13), "+r" (r14)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r15", "cc", "memory"
    );
}

#else /* uECC_MSP430_HWMULT == 0 && uECC_USE_EMBEDDED_INV_OPT (MCU-13) */

/* Constant-time right-shift 14-step signed(16) x unsigned(14) multiply helper.
   Entry: r12 = a_u (= a ^ 0x8000), r13 = b in [0, 16383].
   Exit:  r15:r14 = exact signed 32-bit ((int16_t)a * b). Preserves r4..r10, r12, r13.
   Derivation: a = a_u - 2^15 => a*b = a_u*b - 2^15*b. After 14 right-shift steps,
   (hi * 2^14 + (lo >> 2)) = a_u * b, so subtracting 2*b from hi yields exact signed
   (a*b) shifted left by 2, restored by two arithmetic right shifts (80 cyc body). */
static __attribute__((naked, noinline, used))
void uECC_msp430_s14_su14(void) __asm__("uECC_msp430_s14_su14");
static __attribute__((naked, noinline, used))
void uECC_msp430_s14_su14(void) {
    __asm__ volatile (
        "mov  r13, r14 \n\t"
        "inv  r14 \n\t"
        "rra  r14 \n\t"
        "clr  r15 \n\t"
        uECC_MSP430_SW_STEP4("r11", "r12", "r15", "r14")
        uECC_MSP430_SW_STEP4("r11", "r12", "r15", "r14")
        uECC_MSP430_SW_STEP4("r11", "r12", "r15", "r14")
        uECC_MSP430_SW_STEP("r11", "r12", "r15", "r14")
        uECC_MSP430_SW_STEP("r11", "r12", "r15", "r14")
        "sub  r13, r15 \n\t"
        "sub  r13, r15 \n\t"
        "rra  r15 \n\t"
        "rrc  r14 \n\t"
        "rra  r15 \n\t"
        "rrc  r14 \n\t"
        uECC_MSP430_RET " \n\t"
    );
}

/* Constant-time right-shift 16-step signed(16) x signed(16) multiply helper (for top limb).
   Entry: r12 = a (signed), r13 = b (signed).
   Exit:  r15:r14 = exact signed 32-bit (a * b). Preserves r4..r10, r12, r13. */
static __attribute__((naked, noinline, used))
void uECC_msp430_s14_ss16(void) __asm__("uECC_msp430_s14_ss16");
static __attribute__((naked, noinline, used))
void uECC_msp430_s14_ss16(void) {
    __asm__ volatile (
        "mov  r13, r14 \n\t"
        "clr  r15 \n\t"
        uECC_MSP430_SW_MUL16("r11", "r12", "r15", "r14")
        "mov  r12, r11 \n\t"
        "rla  r11 \n\t"
        "subc r11, r11 \n\t"
        "inv  r11 \n\t"
        "and  r13, r11 \n\t"
        "sub  r11, r15 \n\t"
        "mov  r13, r11 \n\t"
        "rla  r11 \n\t"
        "subc r11, r11 \n\t"
        "inv  r11 \n\t"
        "and  r12, r11 \n\t"
        "sub  r11, r15 \n\t"
        uECC_MSP430_RET " \n\t"
    );
}

/* MSP430-SW specialized 14-bit s14_update_de_asm (small & -mlarge safe, strictly CT). */
__attribute__((noinline))
static void s14_update_de_asm(int16_t *de, const int16_t *t, uint16_t mod_inv14, uint16_t len) {
    register int16_t *r12 __asm__("r12") = de;
    register const int16_t *r13 __asm__("r13") = t;
    register uint16_t r14 __asm__("r14") = mod_inv14;
    register uint16_t r15 __asm__("r15") = len;
    __asm__ volatile (
        uECC_MSP430_PUSH("r4")
        uECC_MSP430_SUBA " #12, r1 \n\t"    /* 0..10(r1) = u_u, v_u, q_u, r_u, md_u, me_u */
        uECC_MSP430_MOVA " r12, r4 \n\t"    /* r4 = de (20-bit safe) */
        "mov  r15, r5 \n\t"                 /* r5 = len */
        "mov  r14, r10 \n\t"
        "xor  #0x8000, r10 \n\t"            /* r10 = mod_inv14 ^ 0x8000 */
        /* Load u, v, q, r into r6..r9 and store bias-shifted u_u..r_u on stack. */
        "mov  0(r13), r6 \n\t"
        "mov  2(r13), r7 \n\t"
        "mov  4(r13), r8 \n\t"
        "mov  6(r13), r9 \n\t"
        "mov  r6, 0(r1) \n\t"
        "xor  #0x8000, 0(r1) \n\t"
        "mov  r7, 2(r1) \n\t"
        "xor  #0x8000, 2(r1) \n\t"
        "mov  r8, 4(r1) \n\t"
        "xor  #0x8000, 4(r1) \n\t"
        "mov  r9, 6(r1) \n\t"
        "xor  #0x8000, 6(r1) \n\t"
        /* sd = d[len - 1] >> 15 (r11), se = e[len - 1] >> 15 (r12). */
        "mov  r5, r11 \n\t"
        "dec  r11 \n\t"
        "rla  r11 \n\t"
        uECC_MSP430_MOVA " r4, r13 \n\t"
        uECC_MSP430_ADDA " r11, r13 \n\t"
        "mov  0(r13), r11 \n\t"
        "rla  r11 \n\t"
        "subc r11, r11 \n\t"
        "inv  r11 \n\t"                     /* r11 = sd */
        "mov  " MSP_S14_E0 "(r13), r12 \n\t"
        "rla  r12 \n\t"
        "subc r12, r12 \n\t"
        "inv  r12 \n\t"                     /* r12 = se */
        /* md = (u & sd) + (v & se) -> 8(r1); me = (q & sd) + (r & se) -> 10(r1). */
        "and  r11, r6 \n\t"
        "and  r12, r7 \n\t"
        "add  r7, r6 \n\t"
        "mov  r6, 8(r1) \n\t"
        "and  r11, r8 \n\t"
        "and  r12, r9 \n\t"
        "add  r9, r8 \n\t"
        "mov  r8, 10(r1) \n\t"
        /* Limb 0: signed ss16 if len == 1, unsigned su14 if len >= 2. */
        "cmp  #1, r5 \n\t"
        "jeq  3f \n\t"
        "mov  0(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "mov  r14, r6 \n\t"
        "mov  r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "mov  r14, r8 \n\t"
        "mov  r15, r9 \n\t"
        "mov  " MSP_S14_E0 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "jmp  4f \n\t"
        "3: \n\t"
        "mov  0(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "mov  r14, r6 \n\t"
        "mov  r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "mov  r14, r8 \n\t"
        "mov  r15, r9 \n\t"
        "mov  " MSP_S14_E0 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "4: \n\t"
        /* md -= (mod_inv14 * cd + md) & 0x3FFF; store md_u = md ^ 0x8000 in 8(r1). */
        "mov  r10, r12 \n\t"
        "mov  r6, r13 \n\t"
        "and  #0x3FFF, r13 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  8(r1), r14 \n\t"
        "and  #0x3FFF, r14 \n\t"
        "sub  r14, 8(r1) \n\t"
        "xor  #0x8000, 8(r1) \n\t"
        /* me -= (mod_inv14 * ce + me) & 0x3FFF; store me_u = me ^ 0x8000 in 10(r1). */
        "mov  r10, r12 \n\t"
        "mov  r8, r13 \n\t"
        "and  #0x3FFF, r13 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  10(r1), r14 \n\t"
        "and  #0x3FFF, r14 \n\t"
        "sub  r14, 10(r1) \n\t"
        "xor  #0x8000, 10(r1) \n\t"
        /* cd += md * m[0]; ce += me * m[0]; shift >> 14. */
        "mov  " MSP_S14_M0 "(r4), r13 \n\t"
        "mov  8(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  10(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        "dec  r5 \n\t"
        "jz   2f \n\t"                      /* len == 1 done */
        "dec  r5 \n\t"
        "jz   5f \n\t"                      /* len == 2 -> skip middle loop to top limb */
        /* Middle limbs 1..len-2: d[i], e[i], m[i] are all unsigned 14-bit -> su14! */
        "1: \n\t"
        "mov  2(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  " MSP_S14_E2 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  " MSP_S14_M2 "(r4), r13 \n\t"
        "mov  8(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  10(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  r6, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, 0(r4) \n\t"
        "mov  r8, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, " MSP_S14_E0 "(r4) \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        uECC_MSP430_ADDA " #2, r4 \n\t"
        "dec  r5 \n\t"
        "jnz  1b \n\t"
        /* Top limb len - 1: d and e are signed (ss16), m is unsigned 14-bit (su14). */
        "5: \n\t"
        "mov  2(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  " MSP_S14_E2 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  " MSP_S14_M2 "(r4), r13 \n\t"
        "mov  8(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  10(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  r6, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, 0(r4) \n\t"
        "mov  r8, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, " MSP_S14_E0 "(r4) \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        uECC_MSP430_ADDA " #2, r4 \n\t"
        "2: \n\t"
        "mov  r6, 0(r4) \n\t"
        "mov  r8, " MSP_S14_E0 "(r4) \n\t"
        uECC_MSP430_ADDA " #12, r1 \n\t"
        uECC_MSP430_POP("r4")
        : "+r" (r12), "+r" (r13), "+r" (r14), "+r" (r15)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "cc", "memory"
    );
}

/* MSP430-SW specialized 14-bit s14_update_fg_asm (small & -mlarge safe, strictly CT). */
__attribute__((noinline))
static void s14_update_fg_asm(int16_t *fg, const int16_t *t, uint16_t len) {
    register int16_t *r12 __asm__("r12") = fg;
    register const int16_t *r13 __asm__("r13") = t;
    register uint16_t r14 __asm__("r14") = len;
    __asm__ volatile (
        uECC_MSP430_PUSH("r4")
        uECC_MSP430_SUBA " #8, r1 \n\t"     /* 0..6(r1) = u_u, v_u, q_u, r_u */
        uECC_MSP430_MOVA " r12, r4 \n\t"    /* r4 = fg (20-bit safe) */
        "mov  r14, r5 \n\t"                 /* r5 = len */
        "mov  0(r13), r11 \n\t"
        "xor  #0x8000, r11 \n\t"
        "mov  r11, 0(r1) \n\t"
        "mov  2(r13), r11 \n\t"
        "xor  #0x8000, r11 \n\t"
        "mov  r11, 2(r1) \n\t"
        "mov  4(r13), r11 \n\t"
        "xor  #0x8000, r11 \n\t"
        "mov  r11, 4(r1) \n\t"
        "mov  6(r13), r11 \n\t"
        "xor  #0x8000, r11 \n\t"
        "mov  r11, 6(r1) \n\t"
        /* Limb 0: signed ss16 if len == 1, unsigned su14 if len >= 2. */
        "cmp  #1, r5 \n\t"
        "jeq  3f \n\t"
        "mov  0(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "mov  r14, r6 \n\t"
        "mov  r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "mov  r14, r8 \n\t"
        "mov  r15, r9 \n\t"
        "mov  " MSP_S14_E0 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        "sub  #2, r5 \n\t"
        "jz   5f \n\t"                      /* len == 2 -> straight to top limb */
        /* Middle limbs 1..len-2: unsigned 14-bit su14. */
        "1: \n\t"
        "mov  2(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  " MSP_S14_E2 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_su14 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  r6, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, 0(r4) \n\t"
        "mov  r8, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, " MSP_S14_E0 "(r4) \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        uECC_MSP430_ADDA " #2, r4 \n\t"
        "dec  r5 \n\t"
        "jnz  1b \n\t"
        /* Top limb len - 1: signed ss16. */
        "5: \n\t"
        "mov  2(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  " MSP_S14_E2 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        "mov  r6, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, 0(r4) \n\t"
        "mov  r8, r11 \n\t"
        "and  #0x3FFF, r11 \n\t"
        "mov  r11, " MSP_S14_E0 "(r4) \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        uECC_MSP430_ADDA " #2, r4 \n\t"
        "jmp  2f \n\t"
        /* len == 1 path: limb 0 is the signed top limb. */
        "3: \n\t"
        "mov  0(r4), r13 \n\t"
        "mov  0(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "mov  r14, r6 \n\t"
        "mov  r15, r7 \n\t"
        "mov  4(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "mov  r14, r8 \n\t"
        "mov  r15, r9 \n\t"
        "mov  " MSP_S14_E0 "(r4), r13 \n\t"
        "mov  2(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r6 \n\t"
        "addc r15, r7 \n\t"
        "mov  6(r1), r12 \n\t"
        "xor  #0x8000, r12 \n\t"
        uECC_MSP430_CALL " #uECC_msp430_s14_ss16 \n\t"
        "add  r14, r8 \n\t"
        "addc r15, r9 \n\t"
        uECC_MSP430_S14_SHR_FAST("r6", "r7", "r11")
        uECC_MSP430_S14_SHR_FAST("r8", "r9", "r11")
        "2: \n\t"
        "mov  r6, 0(r4) \n\t"
        "mov  r8, " MSP_S14_E0 "(r4) \n\t"
        uECC_MSP430_ADDA " #8, r1 \n\t"
        uECC_MSP430_POP("r4")
        : "+r" (r12), "+r" (r13), "+r" (r14)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r15", "cc", "memory"
    );
}

#endif /* uECC_MSP430_HWMULT != 0 vs 0 */

#undef uECC_MSP430_S14_SHR_FAST_A
#undef uECC_MSP430_S14_SHR_FAST_B
#undef uECC_MSP430_S14_SHR_FAST


#undef MSP_S14_E0
#undef MSP_S14_E2
#undef MSP_S14_M0
#undef MSP_S14_M2

#define asm_s14_update 1

#endif /* _UECC_ASM_MSP430_SAFEGCD_H_ */
