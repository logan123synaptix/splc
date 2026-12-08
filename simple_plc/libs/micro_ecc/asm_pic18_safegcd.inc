/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* PIC18 hardware-multiplier (mulwf) matrix updates for the 14-bit safegcd
   modular inversion (uECC_SAFEGCD == 2; see uECC_vli_modInv in modinv.inc).
   Both functions are strictly constant-time (zero data-dependent branches or
   skips) and use scratch bytes in uECC_pic18_g (overlaying mm_r at L2+, or
   s14_s at L1).

   Layout: de = { d[N], e[N], mod[N] } and fg = { f[N], g[N] } (signed
   14-bit limbs, N = S14_LIMBS_MAX = 19 or 28 with 384-bit curves, stride 38 or
   56 bytes); t = { u, v, q, r }. */

#ifndef _UECC_ASM_PIC18_SAFEGCD_H_
#define _UECC_ASM_PIC18_SAFEGCD_H_

#if uECC_SUPPORTS_384
    #define PIC18_S14_E0 "56"   /* 2 * 28 */
    #define PIC18_S14_M0 "112"  /* 4 * 28 */
#else
    #define PIC18_S14_E0 "38"   /* 2 * 19 */
    #define PIC18_S14_M0 "76"   /* 4 * 19 */
#endif

/* Scratch offsets in uECC_pic18_g (single bank, banked addressing ",b").
   Offsets 8..13 (SAVE0..SAVE2) and 24 (SAVEBSR) are reserved by asm_pic18.inc. */
#define uECC_PIC18_S14_TMP  uECC_PIC18_G(7)
#define uECC_PIC18_S14_CD0  uECC_PIC18_G(14)
#define uECC_PIC18_S14_CD1  uECC_PIC18_G(15)
#define uECC_PIC18_S14_CD2  uECC_PIC18_G(16)
#define uECC_PIC18_S14_CD3  uECC_PIC18_G(17)
#define uECC_PIC18_S14_CE0  uECC_PIC18_G(18)
#define uECC_PIC18_S14_CE1  uECC_PIC18_G(19)
#define uECC_PIC18_S14_CE2  uECC_PIC18_G(20)
#define uECC_PIC18_S14_CE3  uECC_PIC18_G(21)
#define uECC_PIC18_S14_X0   uECC_PIC18_G(22)
#define uECC_PIC18_S14_X1   uECC_PIC18_G(23)
#define uECC_PIC18_S14_Y0   uECC_PIC18_G(25)
#define uECC_PIC18_S14_Y1   uECC_PIC18_G(26)
#define uECC_PIC18_S14_U0   uECC_PIC18_G(27)
#define uECC_PIC18_S14_U1   uECC_PIC18_G(28)
#define uECC_PIC18_S14_V0   uECC_PIC18_G(29)
#define uECC_PIC18_S14_V1   uECC_PIC18_G(30)
#define uECC_PIC18_S14_Q0   uECC_PIC18_G(31)
#define uECC_PIC18_S14_Q1   uECC_PIC18_G(32)
#define uECC_PIC18_S14_R0   uECC_PIC18_G(33)
#define uECC_PIC18_S14_R1   uECC_PIC18_G(34)
#define uECC_PIC18_S14_MD0  uECC_PIC18_G(35)
#define uECC_PIC18_S14_MD1  uECC_PIC18_G(36)
#define uECC_PIC18_S14_ME0  uECC_PIC18_G(37)
#define uECC_PIC18_S14_ME1  uECC_PIC18_G(38)
#define uECC_PIC18_S14_SD   uECC_PIC18_G(39)
#define uECC_PIC18_S14_SE   uECC_PIC18_G(40)

/* Copy a 16-bit banked value (lo:hi) into S14_X0:S14_X1. */
#define uECC_PIC18_S14_SETX(lo, hi) \
    "movf " lo ",w,b \n" \
    "movwf " uECC_PIC18_S14_X0 ",b \n" \
    "movf " hi ",w,b \n" \
    "movwf " uECC_PIC18_S14_X1 ",b \n"


/* 3-cycle PIC18 sign mask: W = (f < 0) ? 0xFF : 0x00.
   rlcf sets C = bit 7; subwfb wreg,w,c computes -(1 - C) = (C ? 0x00 : 0xFF);
   comf inverts to (C ? 0xFF : 0x00). */
#define uECC_PIC18_S14_SIGNMASK(f) \
    "rlcf " f ",w,b \n" \
    "subwfb wreg,w,c \n" \
    "comf wreg,w,c \n"

#if uECC_CONSTANT_TIME || !uECC_SAFEGCD_VT || (uECC_SUPPORTS_CURVE25519 && uECC_X25519_USE_SAFEGCD)
/* 14 constant-time half-delta divsteps on PIC18 (single bank uECC_pic18_g, 0 B extra RAM).
   Reuses: LEFT(2..3)=f, RIGHT(4..5)=g, RESULT(0..1)=t, NUM(6)=cnt, CD0..1(14..15)=zeta,
   U/V/Q/R(27..34), MD0(35)=C1, MD1(36)=C2, ME0(37)=C12. */
#define uECC_PIC18_S14_DIV_ADDSUB(dst0, dst1, src0, src1) \
    "rrcf " uECC_PIC18_S14_ME0 ",w,b \n" \
    "movf " src0 ",w,b \n" \
    "andwf " uECC_PIC18_S14_MD1 ",w,b \n" \
    "xorwf " uECC_PIC18_S14_ME0 ",w,b \n" \
    "addwfc " dst0 ",f,b \n" \
    "movf " src1 ",w,b \n" \
    "andwf " uECC_PIC18_S14_MD1 ",w,b \n" \
    "xorwf " uECC_PIC18_S14_ME0 ",w,b \n" \
    "addwfc " dst1 ",f,b \n"

#define uECC_PIC18_S14_DIV_CADD(dst0, dst1, src0, src1) \
    "movf " src0 ",w,b \n" \
    "andwf " uECC_PIC18_S14_ME0 ",w,b \n" \
    "addwf " dst0 ",f,b \n" \
    "movf " src1 ",w,b \n" \
    "andwf " uECC_PIC18_S14_ME0 ",w,b \n" \
    "addwfc " dst1 ",f,b \n"

uECC_MAYBE_UNUSED static int16_t s14_divsteps_asm(int16_t zeta, uint16_t f, uint16_t g, int16_t *t) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)t;
    uECC_pic18_g.left = f;
    uECC_pic18_g.right = g;
    uECC_pic18_g.scratch[6] = (uint8_t)(uint16_t)zeta;
    uECC_pic18_g.scratch[7] = (uint8_t)((uint16_t)zeta >> 8);
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        "movlw 1 \n"
        "movwf " uECC_PIC18_S14_U0 ",b \n"
        "clrf " uECC_PIC18_S14_U1 ",b \n"
        "clrf " uECC_PIC18_S14_V0 ",b \n"
        "clrf " uECC_PIC18_S14_V1 ",b \n"
        "clrf " uECC_PIC18_S14_Q0 ",b \n"
        "clrf " uECC_PIC18_S14_Q1 ",b \n"
        "movwf " uECC_PIC18_S14_R0 ",b \n"
        "clrf " uECC_PIC18_S14_R1 ",b \n"
        "movlw 14 \n"
        "movwf " uECC_PIC18_NUM ",b \n"
        "uecc_pic18_s14_div_loop: \n"
        /* C1 (MD0) = sign(zeta); C2 (MD1) = -(g & 1); C12 (ME0) = C1 & C2. */
        uECC_PIC18_S14_SIGNMASK(uECC_PIC18_S14_CD1)
        "movwf " uECC_PIC18_S14_MD0 ",b \n"
        "rrcf " uECC_PIC18_RIGHT ",w,b \n"
        "subwfb wreg,w,c \n"
        "comf wreg,w,c \n"
        "movwf " uECC_PIC18_S14_MD1 ",b \n"
        "andwf " uECC_PIC18_S14_MD0 ",w,b \n"
        "movwf " uECC_PIC18_S14_ME0 ",b \n"
        /* g += ((f & C2) ^ C12) + bit0(C12); same for q (from u) and r (from v). */
        uECC_PIC18_S14_DIV_ADDSUB(uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_S14_DIV_ADDSUB(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1, uECC_PIC18_S14_U0, uECC_PIC18_S14_U1)
        uECC_PIC18_S14_DIV_ADDSUB(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1, uECC_PIC18_S14_V0, uECC_PIC18_S14_V1)
        /* zeta = (zeta ^ C12) - 1. */
        "movf " uECC_PIC18_S14_ME0 ",w,b \n"
        "xorwf " uECC_PIC18_S14_CD0 ",f,b \n"
        "xorwf " uECC_PIC18_S14_CD1 ",f,b \n"
        "movlw 1 \n"
        "subwf " uECC_PIC18_S14_CD0 ",f,b \n"
        "movlw 0 \n"
        "subwfb " uECC_PIC18_S14_CD1 ",f,b \n"
        /* f += g & C12; u += q & C12; v += r & C12. */
        uECC_PIC18_S14_DIV_CADD(uECC_PIC18_LEFT, uECC_PIC18_LEFT1, uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1)
        uECC_PIC18_S14_DIV_CADD(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1, uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1)
        uECC_PIC18_S14_DIV_CADD(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1, uECC_PIC18_S14_R0, uECC_PIC18_S14_R1)
        /* g >>= 1; u <<= 1; v <<= 1. */
        "bcf status,0,c \n"
        "rrcf " uECC_PIC18_RIGHT1 ",f,b \n"
        "rrcf " uECC_PIC18_RIGHT ",f,b \n"
        "bcf status,0,c \n"
        "rlcf " uECC_PIC18_S14_U0 ",f,b \n"
        "rlcf " uECC_PIC18_S14_U1 ",f,b \n"
        "bcf status,0,c \n"
        "rlcf " uECC_PIC18_S14_V0 ",f,b \n"
        "rlcf " uECC_PIC18_S14_V1 ",f,b \n"
        "decfsz " uECC_PIC18_NUM ",f,b \n"
        "bra uecc_pic18_s14_div_loop \n"
        /* Store t = { u, v, q, r } and return zeta via uECC_PIC18_LEFT. */
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf " uECC_PIC18_S14_U0 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_U1 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_V0 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_V1 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_Q0 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_Q1 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_R0 ",w,b \n" "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_R1 ",w,b \n" "movwf indf0,c \n"
        "movf " uECC_PIC18_S14_CD0 ",w,b \n" "movwf prodl,c \n"
        "movf " uECC_PIC18_S14_CD1 ",w,b \n" "movwf prodh,c \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_LEAVE
    );
    return (int16_t)(((uint16_t)PRODH << 8) | PRODL);
}
#undef uECC_PIC18_S14_DIV_ADDSUB
#undef uECC_PIC18_S14_DIV_CADD
#define asm_s14_divsteps_asm 1
#endif /* CT divsteps needed */

/* Signed 16x16->32 MAC subroutine body with 3-cycle sign mask. */
#define uECC_PIC18_S14_MAC_SUB(lbl, lbl_posy, c0, c1, c2, c3) \
    lbl ": \n" \
    uECC_PIC18_S14_SIGNMASK(uECC_PIC18_S14_Y1) \
    "movwf " uECC_PIC18_S14_TMP ",b \n" \
    "andwf " uECC_PIC18_S14_X0 ",w,b \n" \
    "subwf " c2 ",f,b \n" \
    "movf " uECC_PIC18_S14_TMP ",w,b \n" \
    "andwf " uECC_PIC18_S14_X1 ",w,b \n" \
    "subwfb " c3 ",f,b \n" \
    lbl_posy ": \n" \
    "movf " uECC_PIC18_S14_X0 ",w,b \n" \
    "mulwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movf prodl,w,c \n" \
    "addwf " c0 ",f,b \n" \
    "movf prodh,w,c \n" \
    "addwfc " c1 ",f,b \n" \
    "movlw 0 \n" \
    "addwfc " c2 ",f,b \n" \
    "addwfc " c3 ",f,b \n" \
    "movf " uECC_PIC18_S14_X1 ",w,b \n" \
    "mulwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movf prodl,w,c \n" \
    "addwf " c1 ",f,b \n" \
    "movf prodh,w,c \n" \
    "addwfc " c2 ",f,b \n" \
    "movlw 0 \n" \
    "addwfc " c3 ",f,b \n" \
    "movf " uECC_PIC18_S14_X0 ",w,b \n" \
    "mulwf " uECC_PIC18_S14_Y1 ",b \n" \
    "movf prodl,w,c \n" \
    "addwf " c1 ",f,b \n" \
    "movf prodh,w,c \n" \
    "addwfc " c2 ",f,b \n" \
    "movlw 0 \n" \
    "addwfc " c3 ",f,b \n" \
    "movf " uECC_PIC18_S14_X1 ",w,b \n" \
    "mulwf " uECC_PIC18_S14_Y1 ",b \n" \
    "movf prodl,w,c \n" \
    "addwf " c2 ",f,b \n" \
    "movf prodh,w,c \n" \
    "addwfc " c3 ",f,b \n" \
    uECC_PIC18_S14_SIGNMASK(uECC_PIC18_S14_X1) \
    "movwf " uECC_PIC18_S14_TMP ",b \n" \
    "andwf " uECC_PIC18_S14_Y0 ",w,b \n" \
    "subwf " c2 ",f,b \n" \
    "movf " uECC_PIC18_S14_TMP ",w,b \n" \
    "andwf " uECC_PIC18_S14_Y1 ",w,b \n" \
    "subwfb " c3 ",f,b \n" \
    uECC_PIC18_RETURN

/* 17-cycle arithmetic right shift by 14 when |acc| < 2^30 (proven for all s14 accumulators). */
#define uECC_PIC18_S14_SHR14_SUB(lbl, c0, c1, c2, c3) \
    lbl ": \n" \
    uECC_PIC18_S14_SIGNMASK(c3) \
    "movwf " uECC_PIC18_S14_TMP ",b \n" \
    "rlcf " c1 ",f,b \n" \
    "rlcf " c2 ",f,b \n" \
    "rlcf " c3 ",f,b \n" \
    "rlcf " c1 ",f,b \n" \
    "rlcf " c2 ",f,b \n" \
    "rlcf " c3 ",f,b \n" \
    "movf " c2 ",w,b \n" \
    "movwf " c0 ",b \n" \
    "movf " c3 ",w,b \n" \
    "movwf " c1 ",b \n" \
    "movf " uECC_PIC18_S14_TMP ",w,b \n" \
    "movwf " c2 ",b \n" \
    "movwf " c3 ",b \n" \
    uECC_PIC18_RETURN

/* Load t = { u, v, q, r } (8 bytes) from uECC_PIC18_LEFT into banked scratch. */
#define uECC_PIC18_S14_LOAD_T \
    uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1) \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_U0 ",b \n" \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_U1 ",b \n" \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_V0 ",b \n" \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_V1 ",b \n" \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_Q0 ",b \n" \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_Q1 ",b \n" \
    "movf postinc0,w,c \n" "movwf " uECC_PIC18_S14_R0 ",b \n" \
    "movf indf0,w,c \n"    "movwf " uECC_PIC18_S14_R1 ",b \n"

#define uECC_PIC18_S14_CLEAR_ACC \
    "clrf " uECC_PIC18_S14_CD0 ",b \n" \
    "clrf " uECC_PIC18_S14_CD1 ",b \n" \
    "clrf " uECC_PIC18_S14_CD2 ",b \n" \
    "clrf " uECC_PIC18_S14_CD3 ",b \n" \
    "clrf " uECC_PIC18_S14_CE0 ",b \n" \
    "clrf " uECC_PIC18_S14_CE1 ",b \n" \
    "clrf " uECC_PIC18_S14_CE2 ",b \n" \
    "clrf " uECC_PIC18_S14_CE3 ",b \n"

/* Helper macro for one de limb body (mac_cd/mac_ce = posy for i < len-1, signed for i == len-1). */
#define uECC_PIC18_S14_DE_LIMB(cd_lbl, ce_lbl) \
    "movlw 2 \n" \
    "movf plusw0,w,c \n" \
    "movwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movlw 3 \n" \
    "movf plusw0,w,c \n" \
    "movwf " uECC_PIC18_S14_Y1 ",b \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1) \
    "call " cd_lbl " \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1) \
    "call " ce_lbl " \n" \
    "movlw 2 \n" \
    "movf plusw1,w,c \n" \
    "movwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movlw 3 \n" \
    "movf plusw1,w,c \n" \
    "movwf " uECC_PIC18_S14_Y1 ",b \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1) \
    "call " cd_lbl " \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1) \
    "call " ce_lbl " \n" \
    "movf postinc2,w,c \n" \
    "movwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movf postinc2,w,c \n" \
    "movwf " uECC_PIC18_S14_Y1 ",b \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_MD0, uECC_PIC18_S14_MD1) \
    "call uecc_pic18_s14_mac_cd_posy \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_ME0, uECC_PIC18_S14_ME1) \
    "call uecc_pic18_s14_mac_ce_posy \n" \
    "movf " uECC_PIC18_S14_CD0 ",w,b \n" \
    "movwf postinc0,c \n" \
    "movf " uECC_PIC18_S14_CD1 ",w,b \n" \
    "andlw 3fh \n" \
    "movwf postinc0,c \n" \
    "movf " uECC_PIC18_S14_CE0 ",w,b \n" \
    "movwf postinc1,c \n" \
    "movf " uECC_PIC18_S14_CE1 ",w,b \n" \
    "andlw 3fh \n" \
    "movwf postinc1,c \n" \
    "call uecc_pic18_s14_shr14_cd \n" \
    "call uecc_pic18_s14_shr14_ce \n"

#define uECC_PIC18_S14_FG_LIMB(cd_lbl, ce_lbl) \
    "movlw 2 \n" \
    "movf plusw0,w,c \n" \
    "movwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movlw 3 \n" \
    "movf plusw0,w,c \n" \
    "movwf " uECC_PIC18_S14_Y1 ",b \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1) \
    "call " cd_lbl " \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1) \
    "call " ce_lbl " \n" \
    "movlw 2 \n" \
    "movf plusw1,w,c \n" \
    "movwf " uECC_PIC18_S14_Y0 ",b \n" \
    "movlw 3 \n" \
    "movf plusw1,w,c \n" \
    "movwf " uECC_PIC18_S14_Y1 ",b \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1) \
    "call " cd_lbl " \n" \
    uECC_PIC18_S14_SETX(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1) \
    "call " ce_lbl " \n" \
    "movf " uECC_PIC18_S14_CD0 ",w,b \n" \
    "movwf postinc0,c \n" \
    "movf " uECC_PIC18_S14_CD1 ",w,b \n" \
    "andlw 3fh \n" \
    "movwf postinc0,c \n" \
    "movf " uECC_PIC18_S14_CE0 ",w,b \n" \
    "movwf postinc1,c \n" \
    "movf " uECC_PIC18_S14_CE1 ",w,b \n" \
    "andlw 3fh \n" \
    "movwf postinc1,c \n" \
    "call uecc_pic18_s14_shr14_cd \n" \
    "call uecc_pic18_s14_shr14_ce \n"

static void s14_update_de_asm(int16_t *de, const int16_t *t, uint16_t mod_inv14, uint16_t len) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)de;
    uECC_pic18_g.left = (uint16_t)t;
    uECC_pic18_g.right = mod_inv14;
    uECC_pic18_g.num = (uint8_t)len;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        uECC_PIC18_SAVE_FSR(2)
        uECC_PIC18_S14_LOAD_T
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf " uECC_PIC18_RES ",w,b \n"
        "addlw " PIC18_S14_E0 " \n"
        "movwf fsr1l,c \n"
        "movlw 0 \n"
        "addwfc " uECC_PIC18_RES1 ",w,b \n"
        "movwf fsr1h,c \n"
        "movf " uECC_PIC18_RES ",w,b \n"
        "addlw " PIC18_S14_M0 " \n"
        "movwf fsr2l,c \n"
        "movlw 0 \n"
        "addwfc " uECC_PIC18_RES1 ",w,b \n"
        "movwf fsr2h,c \n"
        /* sd / se with 3-cycle sign mask. */
        "rlncf " uECC_PIC18_NUM ",w,b \n"
        "decf wreg,w,c \n"
        "movwf " uECC_PIC18_S14_TMP ",b \n"
        "movf plusw0,w,c \n"
        "rlcf wreg,w,c \n"
        "subwfb wreg,w,c \n"
        "comf wreg,w,c \n"
        "movwf " uECC_PIC18_S14_SD ",b \n"
        "movf " uECC_PIC18_S14_TMP ",w,b \n"
        "movf plusw1,w,c \n"
        "rlcf wreg,w,c \n"
        "subwfb wreg,w,c \n"
        "comf wreg,w,c \n"
        "movwf " uECC_PIC18_S14_SE ",b \n"
        "movf " uECC_PIC18_S14_U0 ",w,b \n"
        "andwf " uECC_PIC18_S14_SD ",w,b \n"
        "movwf " uECC_PIC18_S14_MD0 ",b \n"
        "movf " uECC_PIC18_S14_U1 ",w,b \n"
        "andwf " uECC_PIC18_S14_SD ",w,b \n"
        "movwf " uECC_PIC18_S14_MD1 ",b \n"
        "movf " uECC_PIC18_S14_V0 ",w,b \n"
        "andwf " uECC_PIC18_S14_SE ",w,b \n"
        "addwf " uECC_PIC18_S14_MD0 ",f,b \n"
        "movf " uECC_PIC18_S14_V1 ",w,b \n"
        "andwf " uECC_PIC18_S14_SE ",w,b \n"
        "addwfc " uECC_PIC18_S14_MD1 ",f,b \n"
        "movf " uECC_PIC18_S14_Q0 ",w,b \n"
        "andwf " uECC_PIC18_S14_SD ",w,b \n"
        "movwf " uECC_PIC18_S14_ME0 ",b \n"
        "movf " uECC_PIC18_S14_Q1 ",w,b \n"
        "andwf " uECC_PIC18_S14_SD ",w,b \n"
        "movwf " uECC_PIC18_S14_ME1 ",b \n"
        "movf " uECC_PIC18_S14_R0 ",w,b \n"
        "andwf " uECC_PIC18_S14_SE ",w,b \n"
        "addwf " uECC_PIC18_S14_ME0 ",f,b \n"
        "movf " uECC_PIC18_S14_R1 ",w,b \n"
        "andwf " uECC_PIC18_S14_SE ",w,b \n"
        "addwfc " uECC_PIC18_S14_ME1 ",f,b \n"
        uECC_PIC18_S14_CLEAR_ACC
        /* Limb 0: posy when len >= 2, signed when len == 1. */
        "movf " uECC_PIC18_NUM ",w,b \n"
        "xorlw 1 \n"
        "bnz uecc_pic18_s14_de_l0p \n"
        "bra uecc_pic18_s14_de_l0s \n"
        "uecc_pic18_s14_de_l0p: \n"
        "movf indf0,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw0,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1)
        "call uecc_pic18_s14_mac_cd_posy \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1)
        "call uecc_pic18_s14_mac_ce_posy \n"
        "movf indf1,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1)
        "call uecc_pic18_s14_mac_cd_posy \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1)
        "call uecc_pic18_s14_mac_ce_posy \n"
        "bra uecc_pic18_s14_de_l0m \n"
        "uecc_pic18_s14_de_l0s: \n"
        "movf indf0,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw0,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1)
        "call uecc_pic18_s14_mac_cd \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1)
        "call uecc_pic18_s14_mac_ce \n"
        "movf indf1,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1)
        "call uecc_pic18_s14_mac_cd \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1)
        "call uecc_pic18_s14_mac_ce \n"
        "uecc_pic18_s14_de_l0m: \n"
        /* md -= (mod_inv14 * (uint16_t)cd + md) & 0x3FFF. */
        "movf " uECC_PIC18_RIGHT ",w,b \n"
        "mulwf " uECC_PIC18_S14_CD0 ",b \n"
        "movf prodl,w,c \n"
        "movwf " uECC_PIC18_S14_X0 ",b \n"
        "movf prodh,w,c \n"
        "movwf " uECC_PIC18_S14_X1 ",b \n"
        "movf " uECC_PIC18_RIGHT1 ",w,b \n"
        "mulwf " uECC_PIC18_S14_CD0 ",b \n"
        "movf prodl,w,c \n"
        "addwf " uECC_PIC18_S14_X1 ",f,b \n"
        "movf " uECC_PIC18_RIGHT ",w,b \n"
        "mulwf " uECC_PIC18_S14_CD1 ",b \n"
        "movf prodl,w,c \n"
        "addwf " uECC_PIC18_S14_X1 ",f,b \n"
        "movf " uECC_PIC18_S14_MD0 ",w,b \n"
        "addwf " uECC_PIC18_S14_X0 ",f,b \n"
        "movf " uECC_PIC18_S14_MD1 ",w,b \n"
        "addwfc " uECC_PIC18_S14_X1 ",f,b \n"
        "movlw 3fh \n"
        "andwf " uECC_PIC18_S14_X1 ",f,b \n"
        "movf " uECC_PIC18_S14_X0 ",w,b \n"
        "subwf " uECC_PIC18_S14_MD0 ",f,b \n"
        "movf " uECC_PIC18_S14_X1 ",w,b \n"
        "subwfb " uECC_PIC18_S14_MD1 ",f,b \n"
        /* me -= (mod_inv14 * (uint16_t)ce + me) & 0x3FFF. */
        "movf " uECC_PIC18_RIGHT ",w,b \n"
        "mulwf " uECC_PIC18_S14_CE0 ",b \n"
        "movf prodl,w,c \n"
        "movwf " uECC_PIC18_S14_X0 ",b \n"
        "movf prodh,w,c \n"
        "movwf " uECC_PIC18_S14_X1 ",b \n"
        "movf " uECC_PIC18_RIGHT1 ",w,b \n"
        "mulwf " uECC_PIC18_S14_CE0 ",b \n"
        "movf prodl,w,c \n"
        "addwf " uECC_PIC18_S14_X1 ",f,b \n"
        "movf " uECC_PIC18_RIGHT ",w,b \n"
        "mulwf " uECC_PIC18_S14_CE1 ",b \n"
        "movf prodl,w,c \n"
        "addwf " uECC_PIC18_S14_X1 ",f,b \n"
        "movf " uECC_PIC18_S14_ME0 ",w,b \n"
        "addwf " uECC_PIC18_S14_X0 ",f,b \n"
        "movf " uECC_PIC18_S14_ME1 ",w,b \n"
        "addwfc " uECC_PIC18_S14_X1 ",f,b \n"
        "movlw 3fh \n"
        "andwf " uECC_PIC18_S14_X1 ",f,b \n"
        "movf " uECC_PIC18_S14_X0 ",w,b \n"
        "subwf " uECC_PIC18_S14_ME0 ",f,b \n"
        "movf " uECC_PIC18_S14_X1 ",w,b \n"
        "subwfb " uECC_PIC18_S14_ME1 ",f,b \n"
        /* cd += mod[0] * md; ce += mod[0] * me. */
        "movf postinc2,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movf postinc2,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_MD0, uECC_PIC18_S14_MD1)
        "call uecc_pic18_s14_mac_cd_posy \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_ME0, uECC_PIC18_S14_ME1)
        "call uecc_pic18_s14_mac_ce_posy \n"
        "call uecc_pic18_s14_shr14_cd \n"
        "call uecc_pic18_s14_shr14_ce \n"
        "decf " uECC_PIC18_NUM ",f,b \n"
        "bnz uecc_pic18_s14_de_ge2 \n"
        "bra uecc_pic18_s14_de_store \n"
        "uecc_pic18_s14_de_ge2: \n"
        "decf " uECC_PIC18_NUM ",f,b \n"
        "bnz uecc_pic18_s14_de_loop \n"
        "bra uecc_pic18_s14_de_top \n"
        /* Middle limbs 1..len-2: all non-negative -> posy MAC! */
        "uecc_pic18_s14_de_loop: \n"
        uECC_PIC18_S14_DE_LIMB("uecc_pic18_s14_mac_cd_posy", "uecc_pic18_s14_mac_ce_posy")
        "decfsz " uECC_PIC18_NUM ",f,b \n"
        "bra uecc_pic18_s14_de_loop \n"
        /* Top limb len - 1: d, e signed -> signed MAC. */
        "uecc_pic18_s14_de_top: \n"
        uECC_PIC18_S14_DE_LIMB("uecc_pic18_s14_mac_cd", "uecc_pic18_s14_mac_ce")
        "uecc_pic18_s14_de_store: \n"
        "movf " uECC_PIC18_S14_CD0 ",w,b \n"
        "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_CD1 ",w,b \n"
        "movwf indf0,c \n"
        "movf " uECC_PIC18_S14_CE0 ",w,b \n"
        "movwf postinc1,c \n"
        "movf " uECC_PIC18_S14_CE1 ",w,b \n"
        "movwf indf1,c \n"
        "bra uecc_pic18_s14_de_exit \n"
        uECC_PIC18_S14_MAC_SUB("uecc_pic18_s14_mac_cd", "uecc_pic18_s14_mac_cd_posy",
            uECC_PIC18_S14_CD0, uECC_PIC18_S14_CD1, uECC_PIC18_S14_CD2, uECC_PIC18_S14_CD3)
        uECC_PIC18_S14_MAC_SUB("uecc_pic18_s14_mac_ce", "uecc_pic18_s14_mac_ce_posy",
            uECC_PIC18_S14_CE0, uECC_PIC18_S14_CE1, uECC_PIC18_S14_CE2, uECC_PIC18_S14_CE3)
        uECC_PIC18_S14_SHR14_SUB("uecc_pic18_s14_shr14_cd",
            uECC_PIC18_S14_CD0, uECC_PIC18_S14_CD1, uECC_PIC18_S14_CD2, uECC_PIC18_S14_CD3)
        uECC_PIC18_S14_SHR14_SUB("uecc_pic18_s14_shr14_ce",
            uECC_PIC18_S14_CE0, uECC_PIC18_S14_CE1, uECC_PIC18_S14_CE2, uECC_PIC18_S14_CE3)
        "uecc_pic18_s14_de_exit: \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_RESTORE_FSR(2)
        uECC_PIC18_LEAVE
    );
}

static void s14_update_fg_asm(int16_t *fg, const int16_t *t, uint16_t len) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)fg;
    uECC_pic18_g.left = (uint16_t)t;
    uECC_pic18_g.num = (uint8_t)len;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        uECC_PIC18_S14_LOAD_T
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf " uECC_PIC18_RES ",w,b \n"
        "addlw " PIC18_S14_E0 " \n"
        "movwf fsr1l,c \n"
        "movlw 0 \n"
        "addwfc " uECC_PIC18_RES1 ",w,b \n"
        "movwf fsr1h,c \n"
        uECC_PIC18_S14_CLEAR_ACC
        /* Limb 0: posy when len >= 2, signed when len == 1. */
        "movf " uECC_PIC18_NUM ",w,b \n"
        "xorlw 1 \n"
        "bnz uecc_pic18_s14_fg_ge2 \n"
        "bra uecc_pic18_s14_fg_l0s \n"
        "uecc_pic18_s14_fg_ge2: \n"
        "movf indf0,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw0,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1)
        "call uecc_pic18_s14_mac_cd_posy \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1)
        "call uecc_pic18_s14_mac_ce_posy \n"
        "movf indf1,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1)
        "call uecc_pic18_s14_mac_cd_posy \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1)
        "call uecc_pic18_s14_mac_ce_posy \n"
        "call uecc_pic18_s14_shr14_cd \n"
        "call uecc_pic18_s14_shr14_ce \n"
        "decf " uECC_PIC18_NUM ",f,b \n"
        "decf " uECC_PIC18_NUM ",f,b \n"
        "bnz uecc_pic18_s14_fg_loop \n"
        "bra uecc_pic18_s14_fg_top \n"
        /* Middle limbs 1..len-2: posy MAC! */
        "uecc_pic18_s14_fg_loop: \n"
        uECC_PIC18_S14_FG_LIMB("uecc_pic18_s14_mac_cd_posy", "uecc_pic18_s14_mac_ce_posy")
        "decfsz " uECC_PIC18_NUM ",f,b \n"
        "bra uecc_pic18_s14_fg_loop \n"
        /* Top limb len - 1: signed MAC. */
        "uecc_pic18_s14_fg_top: \n"
        uECC_PIC18_S14_FG_LIMB("uecc_pic18_s14_mac_cd", "uecc_pic18_s14_mac_ce")
        "bra uecc_pic18_s14_fg_store \n"
        /* len == 1 path: limb 0 is the signed top limb. */
        "uecc_pic18_s14_fg_l0s: \n"
        "movf indf0,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw0,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_U0, uECC_PIC18_S14_U1)
        "call uecc_pic18_s14_mac_cd \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_Q0, uECC_PIC18_S14_Q1)
        "call uecc_pic18_s14_mac_ce \n"
        "movf indf1,w,c \n"
        "movwf " uECC_PIC18_S14_Y0 ",b \n"
        "movlw 1 \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_PIC18_S14_Y1 ",b \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_V0, uECC_PIC18_S14_V1)
        "call uecc_pic18_s14_mac_cd \n"
        uECC_PIC18_S14_SETX(uECC_PIC18_S14_R0, uECC_PIC18_S14_R1)
        "call uecc_pic18_s14_mac_ce \n"
        "call uecc_pic18_s14_shr14_cd \n"
        "call uecc_pic18_s14_shr14_ce \n"
        "uecc_pic18_s14_fg_store: \n"
        "movf " uECC_PIC18_S14_CD0 ",w,b \n"
        "movwf postinc0,c \n"
        "movf " uECC_PIC18_S14_CD1 ",w,b \n"
        "movwf indf0,c \n"
        "movf " uECC_PIC18_S14_CE0 ",w,b \n"
        "movwf postinc1,c \n"
        "movf " uECC_PIC18_S14_CE1 ",w,b \n"
        "movwf indf1,c \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_LEAVE
    );
}
#undef uECC_PIC18_S14_SIGNMASK
#undef uECC_PIC18_S14_DE_LIMB
#undef uECC_PIC18_S14_FG_LIMB


#undef uECC_PIC18_S14_TMP
#undef uECC_PIC18_S14_CD0
#undef uECC_PIC18_S14_CD1
#undef uECC_PIC18_S14_CD2
#undef uECC_PIC18_S14_CD3
#undef uECC_PIC18_S14_CE0
#undef uECC_PIC18_S14_CE1
#undef uECC_PIC18_S14_CE2
#undef uECC_PIC18_S14_CE3
#undef uECC_PIC18_S14_X0
#undef uECC_PIC18_S14_X1
#undef uECC_PIC18_S14_Y0
#undef uECC_PIC18_S14_Y1
#undef uECC_PIC18_S14_U0
#undef uECC_PIC18_S14_U1
#undef uECC_PIC18_S14_V0
#undef uECC_PIC18_S14_V1
#undef uECC_PIC18_S14_Q0
#undef uECC_PIC18_S14_Q1
#undef uECC_PIC18_S14_R0
#undef uECC_PIC18_S14_R1
#undef uECC_PIC18_S14_MD0
#undef uECC_PIC18_S14_MD1
#undef uECC_PIC18_S14_ME0
#undef uECC_PIC18_S14_ME1
#undef uECC_PIC18_S14_SD
#undef uECC_PIC18_S14_SE
#undef uECC_PIC18_S14_SETX
#undef uECC_PIC18_S14_MAC_SUB
#undef uECC_PIC18_S14_SHR14_SUB
#undef uECC_PIC18_S14_LOAD_T
#undef uECC_PIC18_S14_CLEAR_ACC
#undef PIC18_S14_E0
#undef PIC18_S14_M0
#define asm_s14_update 1

#endif /* _UECC_ASM_PIC18_SAFEGCD_H_ */
