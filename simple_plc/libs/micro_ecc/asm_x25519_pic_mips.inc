/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

#ifndef _UECC_ASM_X25519_PIC_MIPS_H_
#define _UECC_ASM_X25519_PIC_MIPS_H_

/* ============================================================================
   PIC18 (XC8) constant-time F_{2^255-19} assembly helpers
   ============================================================================ */
#if (uECC_PLATFORM == uECC_pic18) && (uECC_OPTIMIZATION_LEVEL >= 1) && \
    (uECC_X25519_ASM_FE || uECC_MCU_X25519_COMB_ASM)

#if uECC_X25519_ASM_FE

#define uECC_PIC18_X25519_ADD_STEP \
    "movf postinc0,w,c \n" \
    "addwfc postinc1,w,c \n" \
    "movwf postinc2,c \n"

#define uECC_PIC18_X25519_SUB_STEP \
    "movf postinc1,w,c \n" \
    "subwfb postinc0,w,c \n" \
    "movwf postinc2,c \n"

#define uECC_PIC18_X25519_ADDC_4 \
    "addwfc postinc2,f,c \n" \
    "addwfc postinc2,f,c \n" \
    "addwfc postinc2,f,c \n" \
    "addwfc postinc2,f,c \n"

#define uECC_PIC18_X25519_SUBB_4 \
    "subwfb postinc2,f,c \n" \
    "subwfb postinc2,f,c \n" \
    "subwfb postinc2,f,c \n" \
    "subwfb postinc2,f,c \n"

#define uECC_PIC18_X25519_FOLD_ADD(lo, hi) \
    "movlw 0 \n" \
    "addwfc wreg,w,c \n" \
    "mullw 38 \n" \
    uECC_PIC18_LOAD_FSR(2, lo, hi) \
    "movf prodl,w,c \n" \
    "addwf postinc2,f,c \n" \
    "movlw 0 \n" \
    "addwfc postinc2,f,c \n" \
    "addwfc postinc2,f,c \n" \
    "addwfc postinc2,f,c \n" \
    uECC_PIC18_X25519_ADDC_4 \
    uECC_PIC18_X25519_ADDC_4 \
    uECC_PIC18_X25519_ADDC_4 \
    uECC_PIC18_X25519_ADDC_4 \
    uECC_PIC18_X25519_ADDC_4 \
    uECC_PIC18_X25519_ADDC_4 \
    uECC_PIC18_X25519_ADDC_4 \
    "movlw 0 \n" \
    "addwfc wreg,w,c \n" \
    "mullw 38 \n" \
    uECC_PIC18_LOAD_FSR(2, lo, hi) \
    "movf prodl,w,c \n" \
    "addwf indf2,f,c \n"

#define uECC_PIC18_X25519_FOLD_SUB(lo, hi) \
    "movlw 0 \n" \
    "addwfc wreg,w,c \n" \
    "xorlw 1 \n" \
    "mullw 38 \n" \
    uECC_PIC18_LOAD_FSR(2, lo, hi) \
    "movf prodl,w,c \n" \
    "subwf postinc2,f,c \n" \
    "movlw 0 \n" \
    "subwfb postinc2,f,c \n" \
    "subwfb postinc2,f,c \n" \
    "subwfb postinc2,f,c \n" \
    uECC_PIC18_X25519_SUBB_4 \
    uECC_PIC18_X25519_SUBB_4 \
    uECC_PIC18_X25519_SUBB_4 \
    uECC_PIC18_X25519_SUBB_4 \
    uECC_PIC18_X25519_SUBB_4 \
    uECC_PIC18_X25519_SUBB_4 \
    uECC_PIC18_X25519_SUBB_4 \
    "movlw 0 \n" \
    "addwfc wreg,w,c \n" \
    "xorlw 1 \n" \
    "mullw 38 \n" \
    uECC_PIC18_LOAD_FSR(2, lo, hi) \
    "movf prodl,w,c \n" \
    "subwf indf2,f,c \n"

#if uECC_X25519_ASM_HELPERS

#define uECC_PIC18_X25519_M121_STEP \
    "movf postinc0,w,c \n" \
    "movwf " uECC_PIC18_T0 ",b \n" \
    "mullw 041h \n" \
    "movf " uECC_PIC18_C0 ",w,b \n" \
    "addwf prodl,w,c \n" \
    "movwf postinc2,c \n" \
    "movlw 0 \n" \
    "addwfc prodh,w,c \n" \
    "addwf " uECC_PIC18_C1 ",w,b \n" \
    "movwf " uECC_PIC18_C0 ",b \n" \
    "movlw 0 \n" \
    "addwfc " uECC_PIC18_C2 ",f,b \n" \
    "movf " uECC_PIC18_T0 ",w,b \n" \
    "mullw 0DBh \n" \
    "movf " uECC_PIC18_C0 ",w,b \n" \
    "addwf prodl,w,c \n" \
    "movwf " uECC_PIC18_C0 ",b \n" \
    "movlw 0 \n" \
    "addwfc prodh,w,c \n" \
    "addwf " uECC_PIC18_C2 ",w,b \n" \
    "addwf " uECC_PIC18_T0 ",w,b \n" \
    "movwf " uECC_PIC18_C1 ",b \n" \
    "clrf " uECC_PIC18_C2 ",b \n" \
    "rlcf " uECC_PIC18_C2 ",f,b \n"

#define uECC_PIC18_X25519_M9_STEP \
    "movf postinc0,w,c \n" \
    "mullw 9 \n" \
    "movf " uECC_PIC18_C0 ",w,b \n" \
    "addwf prodl,w,c \n" \
    "movwf postinc2,c \n" \
    "movlw 0 \n" \
    "addwfc prodh,w,c \n" \
    "movwf " uECC_PIC18_C0 ",b \n"

#define uECC_PIC18_X25519_CSWAP_STEP \
    "movf indf0,w,c \n" \
    "xorwf indf1,w,c \n" \
    "andwf " uECC_PIC18_C0 ",w,b \n" \
    "xorwf postinc0,f,c \n" \
    "xorwf postinc1,f,c \n"

uECC_NOINLINE static void fe25519_add(uECC_word_t *r,
                                      const uECC_word_t *a,
                                      const uECC_word_t *b) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)r;
    uECC_pic18_g.left = (uint16_t)a;
    uECC_pic18_g.right = (uint16_t)b;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        uECC_PIC18_SAVE_FSR(2)
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(1, uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1)
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movlw 8 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "bcf status,0,c \n"
        "uecc_p18_x25519_add_l1: \n"
        uECC_PIC18_X25519_ADD_STEP
        uECC_PIC18_X25519_ADD_STEP
        uECC_PIC18_X25519_ADD_STEP
        uECC_PIC18_X25519_ADD_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_add_l1 \n"
        uECC_PIC18_X25519_FOLD_ADD(uECC_PIC18_RES, uECC_PIC18_RES1)
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_RESTORE_FSR(2)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_add 1

uECC_NOINLINE static void fe25519_sub(uECC_word_t *r,
                                      const uECC_word_t *a,
                                      const uECC_word_t *b) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)r;
    uECC_pic18_g.left = (uint16_t)a;
    uECC_pic18_g.right = (uint16_t)b;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        uECC_PIC18_SAVE_FSR(2)
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(1, uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1)
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movlw 8 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "bsf status,0,c \n"                /* C = 1: no borrow */
        "uecc_p18_x25519_sub_l1: \n"
        uECC_PIC18_X25519_SUB_STEP
        uECC_PIC18_X25519_SUB_STEP
        uECC_PIC18_X25519_SUB_STEP
        uECC_PIC18_X25519_SUB_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_sub_l1 \n"
        uECC_PIC18_X25519_FOLD_SUB(uECC_PIC18_RES, uECC_PIC18_RES1)
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_RESTORE_FSR(2)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_sub 1

#if uECC_SUPPORTS_x25519
uECC_NOINLINE static void fe25519_mul121665(uECC_word_t *r, const uECC_word_t *a) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)r;
    uECC_pic18_g.left = (uint16_t)a;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(2)
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        /* 121665 = 0x01DB41; carry bytes in C0:C1:C2 (<= 0x01DB40). */
        "clrf " uECC_PIC18_C0 ",b \n"
        "clrf " uECC_PIC18_C1 ",b \n"
        "clrf " uECC_PIC18_C2 ",b \n"
        "movlw 16 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_x25519_m121_l1: \n"
        uECC_PIC18_X25519_M121_STEP
        uECC_PIC18_X25519_M121_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_m121_l1 \n"
        /* Fold (C0, C1, C2) * 38 (< 4,623,270) into r[0..31]. */
        "movf " uECC_PIC18_C0 ",w,b \n"
        "mullw 38 \n"
        "movf prodl,w,c \n"
        "movwf " uECC_PIC18_T0 ",b \n"
        "movf prodh,w,c \n"
        "movwf " uECC_PIC18_T1 ",b \n"
        "movf " uECC_PIC18_C1 ",w,b \n"
        "mullw 38 \n"
        "movf " uECC_PIC18_T1 ",w,b \n"
        "addwf prodl,w,c \n"
        "movwf " uECC_PIC18_T1 ",b \n"
        "movlw 0 \n"
        "addwfc prodh,w,c \n"
        "movwf " uECC_PIC18_T2 ",b \n"
        "movf " uECC_PIC18_C2 ",w,b \n"
        "mullw 38 \n"
        "movf " uECC_PIC18_T2 ",w,b \n"
        "addwf prodl,w,c \n"
        "movwf " uECC_PIC18_T2 ",b \n"
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf " uECC_PIC18_T0 ",w,b \n"
        "addwf postinc2,f,c \n"
        "movf " uECC_PIC18_T1 ",w,b \n"
        "addwfc postinc2,f,c \n"
        "movf " uECC_PIC18_T2 ",w,b \n"
        "addwfc postinc2,f,c \n"
        "movlw 0 \n"
        "addwfc postinc2,f,c \n"
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        /* Fold second carry * 38 into r[0..2] (cannot carry past r[2]). */
        "movlw 0 \n"
        "addwfc wreg,w,c \n"
        "mullw 38 \n"
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf prodl,w,c \n"
        "addwf postinc2,f,c \n"
        "movlw 0 \n"
        "addwfc postinc2,f,c \n"
        "addwfc indf2,f,c \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(2)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_mul121665 1

#if !uECC_X25519_COMB
uECC_NOINLINE static void fe25519_mul9(uECC_word_t *r, const uECC_word_t *a) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)r;
    uECC_pic18_g.left = (uint16_t)a;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(2)
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "clrf " uECC_PIC18_C0 ",b \n"
        "movlw 8 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_x25519_m9_l1: \n"
        uECC_PIC18_X25519_M9_STEP
        uECC_PIC18_X25519_M9_STEP
        uECC_PIC18_X25519_M9_STEP
        uECC_PIC18_X25519_M9_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_m9_l1 \n"
        /* Fold carry * 38 (<= 304) into r[0..31]. */
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf " uECC_PIC18_C0 ",w,b \n"
        "mullw 38 \n"
        "movf prodl,w,c \n"
        "addwf postinc2,f,c \n"
        "movf prodh,w,c \n"
        "addwfc postinc2,f,c \n"
        "movlw 0 \n"
        "addwfc postinc2,f,c \n"
        "addwfc postinc2,f,c \n"
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        uECC_PIC18_X25519_ADDC_4
        /* Fold second carry * 38 into r[0..1] (cannot carry past r[1]). */
        "movlw 0 \n"
        "addwfc wreg,w,c \n"
        "mullw 38 \n"
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movf prodl,w,c \n"
        "addwf postinc2,f,c \n"
        "movlw 0 \n"
        "addwfc indf2,f,c \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(2)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_mul9 1
#endif /* !uECC_X25519_COMB */
#endif /* uECC_SUPPORTS_x25519 */

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || \
    (uECC_X25519_COMB && !(uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1))) || \
    (uECC_SUPPORTS_ed25519 && !uECC_X25519_COMB)
uECC_NOINLINE static void fe25519_cswap(uECC_word_t *a,
                                        uECC_word_t *b,
                                        uECC_word_t swap) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.left = (uint16_t)a;
    uECC_pic18_g.right = (uint16_t)b;
    uECC_pic18_g.num = swap;
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(1, uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1)
        "movf " uECC_PIC18_NUM ",w,b \n"
        "sublw 0 \n"
        "movwf " uECC_PIC18_C0 ",b \n"
        "movlw 8 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_x25519_cswap_l: \n"
        uECC_PIC18_X25519_CSWAP_STEP
        uECC_PIC18_X25519_CSWAP_STEP
        uECC_PIC18_X25519_CSWAP_STEP
        uECC_PIC18_X25519_CSWAP_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_cswap_l \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_cswap 1
#endif /* (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || uECC_X25519_COMB || uECC_SUPPORTS_ed25519 */

#undef uECC_PIC18_X25519_M121_STEP
#undef uECC_PIC18_X25519_M9_STEP
#undef uECC_PIC18_X25519_CSWAP_STEP

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_ASM_ADDSUB
/* Fused sum = a + b, diff = a - b (mod 2^256 - 38) sharing one ENTER/LEAVE and FSR save/restore.
   Stores diff pointer in uECC_PIC18_C0:C1 (scratch[6..7]); sum != diff and neither aliases a or b. */
uECC_NOINLINE static void fe25519_addsub(uECC_word_t *sum,
                                         uECC_word_t *diff,
                                         const uECC_word_t *a,
                                         const uECC_word_t *b) {
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)sum;
    uECC_pic18_g.left = (uint16_t)a;
    uECC_pic18_g.right = (uint16_t)b;
    uECC_pic18_g.scratch[6] = (uint8_t)(uint16_t)diff;
    uECC_pic18_g.scratch[7] = (uint8_t)((uint16_t)diff >> 8);
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        uECC_PIC18_SAVE_FSR(2)
        /* Pass 1: sum = a + b. */
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(1, uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1)
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movlw 8 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "bcf status,0,c \n"
        "uecc_p18_x25519_as_l1: \n"
        uECC_PIC18_X25519_ADD_STEP
        uECC_PIC18_X25519_ADD_STEP
        uECC_PIC18_X25519_ADD_STEP
        uECC_PIC18_X25519_ADD_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_as_l1 \n"
        uECC_PIC18_X25519_FOLD_ADD(uECC_PIC18_RES, uECC_PIC18_RES1)
        /* Pass 2: diff = a - b. */
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_LEFT, uECC_PIC18_LEFT1)
        uECC_PIC18_LOAD_FSR(1, uECC_PIC18_RIGHT, uECC_PIC18_RIGHT1)
        uECC_PIC18_LOAD_FSR(2, uECC_PIC18_C0, uECC_PIC18_C1)
        "movlw 8 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "bsf status,0,c \n"
        "uecc_p18_x25519_as_l2: \n"
        uECC_PIC18_X25519_SUB_STEP
        uECC_PIC18_X25519_SUB_STEP
        uECC_PIC18_X25519_SUB_STEP
        uECC_PIC18_X25519_SUB_STEP
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_x25519_as_l2 \n"
        uECC_PIC18_X25519_FOLD_SUB(uECC_PIC18_C0, uECC_PIC18_C1)
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_RESTORE_FSR(2)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_addsub 1
#endif /* uECC_X25519_ASM_ADDSUB */

#undef uECC_PIC18_X25519_ADD_STEP
#undef uECC_PIC18_X25519_SUB_STEP
#undef uECC_PIC18_X25519_ADDC_4
#undef uECC_PIC18_X25519_SUBB_4
#undef uECC_PIC18_X25519_FOLD_ADD
#undef uECC_PIC18_X25519_FOLD_SUB
#endif /* uECC_X25519_ASM_FE */

#if uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1)
#if (uECC_X25519_COMB_PTS == 16)
    #define uECC_PIC18_FE_SC_PTS "16"
#else
    #define uECC_PIC18_FE_SC_PTS "8"
#endif
#define uECC_PIC18_FE_SC_MASK  uECC_PIC18_G(14)
#define uECC_PIC18_FE_SC_M     uECC_PIC18_G(15)
#define uECC_PIC18_FE_SC_NEG   uECC_PIC18_G(16)
#define uECC_PIC18_FE_SC_NMASK uECC_PIC18_G(17)
#define uECC_PIC18_FE_SC_IDX   uECC_PIC18_G(18)
#define uECC_PIC18_FE_SC_BYTE \
    "tblrd*+ \n" \
    "movf tablat,w,c \n" \
    "andwf " uECC_PIC18_FE_SC_MASK ",w,b \n" \
    "iorwf postinc0,f,c \n"

/* Constant-time PIC18 assembly fe25519_comb_select: scans all uECC_X25519_COMB_PTS
   96-byte Niels entries via ROM TBLRD*+, swaps yp <-> ym if neg == 1, and negates
   d2xy mod (2^256 - 38) via (x ^ nmask) - (37 & nmask). Zero new bank RAM bytes! */
uECC_NOINLINE static void fe25519_comb_select(uECC_word_t *niels_out,
                                              uECC_word_t *tmp,
                                              const uECC_word_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    typedef char uECC_pic18_fe_constptr_check[(sizeof(tbl) == 2) ? 1 : -1];
    (void)sizeof(uECC_pic18_fe_constptr_check);
    (void)tmp;
    __asm(uECC_PIC18_ENTER);
    uECC_pic18_g.result = (uint16_t)niels_out;
    uECC_pic18_g.left = (uint16_t)tbl;
    uECC_pic18_g.scratch[8] = neg;
    uECC_pic18_g.scratch[10] = idx;
    uECC_pic18_g.scratch[13] = tbl[0]; /* inform XC8 of TBLPTR/TABLAT use */
    uECC_PIC18_USES_REGS();
    __asm(
        uECC_PIC18_BANKSEL
        uECC_PIC18_SAVE_FSR(0)
        uECC_PIC18_SAVE_FSR(1)
        "global __mediumconst \n"
        "movf " uECC_PIC18_LEFT ",w,b \n"
        "movwf tblptrl,c \n"
        "movf " uECC_PIC18_LEFT1 ",w,b \n"
        "movwf tblptrh,c \n"
        "movlw low highword(__mediumconst) \n"
        "movwf tblptru,c \n"
        /* Zero niels_out[0..95] */
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movlw 96 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_fesc_clr: \n"
        "clrf postinc0,c \n"
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_fesc_clr \n"
        /* Scan all PTS entries (96 bytes = 24 * 4 bytes each). */
        "clrf " uECC_PIC18_FE_SC_M ",b \n"
        "uecc_p18_fesc_entry: \n"
        "movf " uECC_PIC18_FE_SC_M ",w,b \n"
        "xorwf " uECC_PIC18_FE_SC_IDX ",w,b \n"
        "addlw 0FFh \n"                          /* C = (M != IDX) */
        "clrf " uECC_PIC18_FE_SC_MASK ",b \n"
        "rlcf " uECC_PIC18_FE_SC_MASK ",f,b \n"
        "decf " uECC_PIC18_FE_SC_MASK ",f,b \n"  /* 0xFF if M == IDX else 0x00 */
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movlw 24 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_fesc_grp: \n"
        uECC_PIC18_FE_SC_BYTE uECC_PIC18_FE_SC_BYTE uECC_PIC18_FE_SC_BYTE uECC_PIC18_FE_SC_BYTE
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_fesc_grp \n"
        "incf " uECC_PIC18_FE_SC_M ",f,b \n"
        "movlw " uECC_PIC18_FE_SC_PTS " \n"
        "cpfseq " uECC_PIC18_FE_SC_M ",b \n"
        "bra uecc_p18_fesc_entry \n"
        /* NMASK = 0 - neg (0xFF if neg == 1 else 0x00) */
        "movf " uECC_PIC18_FE_SC_NEG ",w,b \n"
        "sublw 0 \n"
        "movwf " uECC_PIC18_FE_SC_NMASK ",b \n"
        /* Conditional swap yp[0..31] <-> ym[0..31]: FSR0 = niels_out, FSR1 = niels_out + 32 */
        uECC_PIC18_LOAD_FSR(0, uECC_PIC18_RES, uECC_PIC18_RES1)
        "movlw 32 \n"
        "addwf " uECC_PIC18_RES ",w,b \n"
        "movwf fsr1l,c \n"
        "movlw 0 \n"
        "addwfc " uECC_PIC18_RES1 ",w,b \n"
        "movwf fsr1h,c \n"
        "movlw 32 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_fesc_swap: \n"
        "movf indf0,w,c \n"
        "xorwf indf1,w,c \n"
        "andwf " uECC_PIC18_FE_SC_NMASK ",w,b \n"
        "xorwf postinc0,f,c \n"
        "xorwf postinc1,f,c \n"
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_fesc_swap \n"
        /* FSR1 now points at d2xy[0] = niels_out + 64!
           Save FSR1 in FSR0, XOR d2xy[0..31] with NMASK, then subtract (37 & NMASK). */
        "movf fsr1l,w,c \n"
        "movwf fsr0l,c \n"
        "movf fsr1h,w,c \n"
        "movwf fsr0h,c \n"
        "movlw 32 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_fesc_xor: \n"
        "movf " uECC_PIC18_FE_SC_NMASK ",w,b \n"
        "xorwf postinc1,f,c \n"
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_fesc_xor \n"
        /* Byte 0: d2xy[0] -= (37 & NMASK); bytes 1..31: subwfb 0 (decfsz preserves C!). */
        "movlw 37 \n"
        "andwf " uECC_PIC18_FE_SC_NMASK ",w,b \n"
        "subwf postinc0,f,c \n"
        "movlw 31 \n"
        "movwf " uECC_PIC18_CNT ",b \n"
        "uecc_p18_fesc_sub: \n"
        "movlw 0 \n"
        "subwfb postinc0,f,c \n"
        "decfsz " uECC_PIC18_CNT ",f,b \n"
        "bra uecc_p18_fesc_sub \n"
        uECC_PIC18_RESTORE_FSR(0)
        uECC_PIC18_RESTORE_FSR(1)
        uECC_PIC18_LEAVE
    );
}
#define asm_fe25519_comb_select 1
#undef uECC_PIC18_FE_SC_PTS
#undef uECC_PIC18_FE_SC_MASK
#undef uECC_PIC18_FE_SC_M
#undef uECC_PIC18_FE_SC_NEG
#undef uECC_PIC18_FE_SC_NMASK
#undef uECC_PIC18_FE_SC_IDX
#undef uECC_PIC18_FE_SC_BYTE
#endif /* uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM */


/* ============================================================================
   PIC24 / dsPIC (XC16 / XC-DSC) constant-time F_{2^255-19} assembly helpers
   ============================================================================ */
#elif (uECC_PLATFORM == uECC_pic24) && \
      (uECC_X25519_ASM_FE || ((uECC_OPTIMIZATION_LEVEL >= 1) && (uECC_MCU_X25519_FUSED || uECC_MCU_X25519_COMB_ASM)))

#if uECC_X25519_ASM_FE

#define uECC_PIC24_X25519_ADD16(dst, pa, pb) \
    "mov [" pa "++], w4 \n\t" \
    "add w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "addc w4, [" pb "++], [" dst "++] \n\t"

#define uECC_PIC24_X25519_SUB16(dst, pa, pb) \
    "mov [" pa "++], w4 \n\t" \
    "sub w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t" \
    "mov [" pa "++], w4 \n\t" \
    "subb w4, [" pb "++], [" dst "++] \n\t"

/* Fold C (in SR.C) * 38 into dst[0..15] (dst = &r[16] on entry; w5 = 0, w7 = 38; w5 stays 0). */
#define uECC_PIC24_X25519_FOLD_ADD(dst) \
    "addc w5, #0, w4 \n\t" \
    "mul.uu w7, w4, w4 \n\t" \
    "sub #32, " dst " \n\t" \
    "add w4, [" dst "], [" dst "++] \n\t" \
    "repeat #14 \n\t" \
    "addc w5, [" dst "], [" dst "++] \n\t" \
    "addc w5, #0, w4 \n\t" \
    "mul.uu w7, w4, w4 \n\t" \
    "sub #32, " dst " \n\t" \
    "add w4, [" dst "], [" dst "] \n\t"

/* Fold -(!C) * 38 into dst[0..15] (dst = &r[16] on entry; w5 = 0, w7 = 38). */
#define uECC_PIC24_X25519_FOLD_SUB(dst) \
    "subb w5, #0, w4 \n\t" \
    "and w4, w7, w4 \n\t" \
    "sub #32, " dst " \n\t" \
    "subr w4, [" dst "], [" dst "++] \n\t" \
    "repeat #14 \n\t" \
    "subbr w5, [" dst "], [" dst "++] \n\t" \
    "subb w5, #0, w4 \n\t" \
    "and w4, w7, w4 \n\t" \
    "sub #32, " dst " \n\t" \
    "subr w4, [" dst "], [" dst "] \n\t"

#if uECC_X25519_ASM_HELPERS

uECC_NOINLINE static void fe25519_add(uint16_t *r, const uint16_t *a, const uint16_t *b) {
    register uint16_t *w0 __asm__("w0") = r;
    register const uint16_t *w1 __asm__("w1") = a;
    register const uint16_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        "mov #0, w5 \n\t"
        "mov #38, w7 \n\t"
        uECC_PIC24_X25519_ADD16("w0", "w1", "w2")
        uECC_PIC24_X25519_FOLD_ADD("w0")
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w4", "w5", "w7", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_add 1

uECC_NOINLINE static void fe25519_sub(uint16_t *r, const uint16_t *a, const uint16_t *b) {
    register uint16_t *w0 __asm__("w0") = r;
    register const uint16_t *w1 __asm__("w1") = a;
    register const uint16_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        "mov #0, w5 \n\t"
        "mov #38, w7 \n\t"
        uECC_PIC24_X25519_SUB16("w0", "w1", "w2")
        uECC_PIC24_X25519_FOLD_SUB("w0")
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w4", "w5", "w7", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_sub 1

#define uECC_PIC24_X25519_M121_STEP \
    "mov [w1++], w6 \n\t" \
    "mul.uu w7, w6, w2 \n\t" \
    "add w2, w4, [w0++] \n\t" \
    "addc w3, w5, w4 \n\t" \
    "add w4, w6, w4 \n\t" \
    "addc w8, #0, w5 \n\t"

#if uECC_SUPPORTS_x25519
uECC_NOINLINE static void fe25519_mul121665(uint16_t *r, const uint16_t *a) {
    register uint16_t *w0 __asm__("w0") = r;
    register const uint16_t *w1 __asm__("w1") = a;
    __asm__ volatile (
        "mov #0xDB41, w7 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w8 \n\t"
        "mov #2, w9 \n\t"
        "1: \n\t"
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        uECC_PIC24_X25519_M121_STEP
        "dec w9, w9 \n\t"
        "bra nz, 1b \n\t"
        /* Fold carry = (w5:w4) * 38 (<= 4,623,232 = 0x00468B80) into r[0..15]. */
        "mov #38, w7 \n\t"
        "mul.uu w7, w4, w2 \n\t"        /* w3:w2 = c_lo * 38 */
        "neg w5, w5 \n\t"               /* w5 = 0xFFFF if c_hi == 1 else 0 */
        "and w5, w7, w5 \n\t"           /* w5 = c_hi * 38 */
        "add w3, w5, w3 \n\t"           /* w3:w2 = fold (no carry) */
        "sub #32, w0 \n\t"
        "add w2, [w0], [w0++] \n\t"
        "addc w3, [w0], [w0++] \n\t"
        "repeat #13 \n\t"
        "addc w8, [w0], [w0++] \n\t"
        /* Fold second carry * 38 into r[0..1] (cannot carry past r[1]). */
        "addc w8, #0, w4 \n\t"
        "mul.uu w7, w4, w4 \n\t"
        "sub #32, w0 \n\t"
        "add w4, [w0], [w0++] \n\t"
        "addc w8, [w0], [w0] \n\t"
        : "+r" (w0), "+r" (w1)
        :
        : "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_mul121665 1
#undef uECC_PIC24_X25519_M121_STEP

#if !uECC_X25519_COMB
#define uECC_PIC24_X25519_M9_STEP \
    "mov [w1++], w2 \n\t" \
    "mul.uu w7, w2, w4 \n\t" \
    "add w4, w3, [w0++] \n\t" \
    "addc w5, #0, w3 \n\t"

uECC_NOINLINE static void fe25519_mul9(uint16_t *r, const uint16_t *a) {
    register uint16_t *w0 __asm__("w0") = r;
    register const uint16_t *w1 __asm__("w1") = a;
    __asm__ volatile (
        "mov #9, w7 \n\t"
        "mov #0, w3 \n\t"
        "mov #2, w6 \n\t"
        "1: \n\t"
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        uECC_PIC24_X25519_M9_STEP
        "dec w6, w6 \n\t"
        "bra nz, 1b \n\t"
        /* Fold carry * 38 (<= 304) into r[0..15] (w5 = 0 from mul.uu). */
        "mov #38, w7 \n\t"
        "mul.uu w7, w3, w4 \n\t"
        "sub #32, w0 \n\t"
        "add w4, [w0], [w0++] \n\t"
        "repeat #14 \n\t"
        "addc w5, [w0], [w0++] \n\t"
        "addc w5, #0, w4 \n\t"
        "mul.uu w7, w4, w4 \n\t"
        "sub #32, w0 \n\t"
        "add w4, [w0], [w0] \n\t"
        : "+r" (w0), "+r" (w1)
        :
        : "w2", "w3", "w4", "w5", "w6", "w7", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_mul9 1
#undef uECC_PIC24_X25519_M9_STEP
#endif /* !uECC_X25519_COMB */
#endif /* uECC_SUPPORTS_x25519 */

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || \
    (uECC_X25519_COMB && !(uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1))) || \
    (uECC_SUPPORTS_ed25519 && !uECC_X25519_COMB)
#define uECC_PIC24_X25519_CSWAP_STEP \
    "mov [w0], w4 \n\t" \
    "xor w4, [w1], w5 \n\t" \
    "and w5, w2, w5 \n\t" \
    "xor w5, [w0], [w0++] \n\t" \
    "xor w5, [w1], [w1++] \n\t"

uECC_NOINLINE static void fe25519_cswap(uint16_t *a, uint16_t *b, uint16_t swap) {
    register uint16_t *w0 __asm__("w0") = a;
    register uint16_t *w1 __asm__("w1") = b;
    register uint16_t w2 __asm__("w2") = swap;
    __asm__ volatile (
        "neg w2, w2 \n\t"
        "mov #2, w3 \n\t"
        "1: \n\t"
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        uECC_PIC24_X25519_CSWAP_STEP
        "dec w3, w3 \n\t"
        "bra nz, 1b \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "cc", "memory"
    );
}
#define asm_fe25519_cswap 1
#undef uECC_PIC24_X25519_CSWAP_STEP
#endif /* (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || uECC_X25519_COMB || uECC_SUPPORTS_ed25519 */

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_ASM_ADDSUB
/* Fused sum = a + b, diff = a - b (mod 2^256 - 38); sum != diff and neither aliases a or b.
   Uses only caller-saved w0..w7 (0 pushes). */
uECC_NOINLINE static void fe25519_addsub(uint16_t *sum,
                                         uint16_t *diff,
                                         const uint16_t *a,
                                         const uint16_t *b) {
    register uint16_t *w0 __asm__("w0") = sum;
    register uint16_t *w1 __asm__("w1") = diff;
    register const uint16_t *w2 __asm__("w2") = a;
    register const uint16_t *w3 __asm__("w3") = b;
    __asm__ volatile (
        "mov #0, w5 \n\t"
        "mov #38, w7 \n\t"
        uECC_PIC24_X25519_ADD16("w0", "w2", "w3")
        uECC_PIC24_X25519_FOLD_ADD("w0")
        "sub #32, w2 \n\t"
        "sub #32, w3 \n\t"
        uECC_PIC24_X25519_SUB16("w1", "w2", "w3")
        uECC_PIC24_X25519_FOLD_SUB("w1")
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w7", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_addsub 1
#endif /* uECC_X25519_ASM_ADDSUB */

#undef uECC_PIC24_X25519_ADD16
#undef uECC_PIC24_X25519_SUB16
#undef uECC_PIC24_X25519_FOLD_ADD
#undef uECC_PIC24_X25519_FOLD_SUB
#endif /* uECC_X25519_ASM_FE */

#if uECC_MCU_X25519_FUSED && (uECC_OPTIMIZATION_LEVEL >= 1)

#if uECC_ASM_MULT_UNROLL

/* Fused 2-phase 16x16 fe25519_mul for PIC24 (pure integer mul.uu, ZERO DO, ZERO DSP).
   Uses 36B stack buffer t[18] (saves 28B vs 64B product), 100% alias-safe, 4 cyc/product. */
uECC_NOINLINE static void fe25519_mul(uint16_t *r, const uint16_t *a, const uint16_t *b) {
    uint16_t t[18];
    register uint16_t *w0 __asm__("w0") = t;
    register const uint16_t *w1 __asm__("w1") = a;
    register const uint16_t *w2 __asm__("w2") = b;
    register uint16_t *w3 __asm__("w3") = r;
    __asm__ volatile (
        "push w0 \n\t"
        "push w1 \n\t"
        "push w2 \n\t"
        "push w3 \n\t"
        /* Phase 1: H[0..15] = sum_{i+j >= 16} a[i]*b[j] (120 products) */
        "mov [w15-6], w2 \n\t"
        "mov [w2+2], w7 \n\t"
        "mov [w2+4], w8 \n\t"
        "mov [w2+6], w9 \n\t"
        "mov [w2+8], w10 \n\t"
        "mov [w2+10], w11 \n\t"
        "mov [w2+12], w12 \n\t"
        "mov [w2+14], w13 \n\t"
        "mov [w15-8], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add #30, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov w6, [w0++] \n\t"
        "mov [w15-6], w2 \n\t"
        "mov [w2+16], w7 \n\t"
        "mov [w2+18], w8 \n\t"
        "mov [w2+20], w9 \n\t"
        "mov [w2+22], w10 \n\t"
        "mov [w2+24], w11 \n\t"
        "mov [w2+26], w12 \n\t"
        "mov [w2+28], w13 \n\t"
        "mov [w15-8], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #16, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov w4, [w0++] \n\t"
        "mov [w15-6], w2 \n\t"
        "mov [w2+30], w7 \n\t"
        "mov [w15-8], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], [w0++] \n\t"
        "addc w5, #0, w5 \n\t"
        /* Phase 2: t[0..16] = 38 * H[0..15], t[17] = 0 */
        "mov [w15-8], w0 \n\t"
        "mov #38, w7 \n\t"
        "mov #0, w4 \n\t"
        "mov #16, w6 \n\t"
        "1: \n\t"
        "mul.uu w7, [w0], w2 \n\t"
        "add w2, w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "addc w3, w4, w4 \n\t"
        "dec w6, w6 \n\t"
        "bra nz, 1b \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "mov w4, [w0] \n\t"
        /* Phase 3: t[0..17] += sum_{i+j <= 15} a[i]*b[j] (136 products) */
        "mov [w15-6], w2 \n\t"
        "mov [w2], w7 \n\t"
        "mov [w2+2], w8 \n\t"
        "mov [w2+4], w9 \n\t"
        "mov [w2+6], w10 \n\t"
        "mov [w2+8], w11 \n\t"
        "mov [w2+10], w12 \n\t"
        "mov [w2+12], w13 \n\t"
        "mov [w15-8], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], [w0++] \n\t"
        "addc w6, #0, w6 \n\t"
        "add w6, [w0], [w0++] \n\t"
        "mov [w15-6], w2 \n\t"
        "mov [w2+14], w7 \n\t"
        "mov [w2+16], w8 \n\t"
        "mov [w2+18], w9 \n\t"
        "mov [w2+20], w10 \n\t"
        "mov [w2+22], w11 \n\t"
        "mov [w2+24], w12 \n\t"
        "mov [w2+26], w13 \n\t"
        "mov [w15-8], w0 \n\t"
        "add #14, w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], [w0++] \n\t"
        "addc w5, #0, w5 \n\t"
        "add w5, [w0], [w0++] \n\t"
        "mov [w15-6], w2 \n\t"
        "mov [w2+28], w7 \n\t"
        "mov [w2+30], w8 \n\t"
        "mov [w15-8], w0 \n\t"
        "add #28, w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], [w0++] \n\t"
        "addc w4, #0, w4 \n\t"
        "add w4, [w0], [w0++] \n\t"
        /* Phase 4: Bit-255 fold 19 * Q into r[0..15] */
        "mov [w15-8], w1 \n\t"
        "mov [w15-2], w0 \n\t"
        "mov [w1+30], w6 \n\t"
        "mov [w1+32], w4 \n\t"
        "mov [w1+34], w5 \n\t"
        "lsr w6, #15, w7 \n\t"
        "bclr w6, #15 \n\t"
        "add w4, w4, w4 \n\t"
        "addc w5, w5, w5 \n\t"
        "ior w4, w7, w4 \n\t"
        "mul.uu w4, #19, w2 \n\t"
        "mul.uu w5, #19, w4 \n\t"
        "add w3, w4, w3 \n\t"
        "mov #0, w7 \n\t"
        "add w2, [w1++], [w0++] \n\t"
        "addc w3, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w6, w7, [w0] \n\t"
        "sub #8, w15 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Fused 2-phase 16x16 fe25519_sq for PIC24 (pure integer mul.uu, ZERO DO, ZERO DSP).
   Uses 2*(19*H + L_off) + L_diag identity: 136 products total, 36B stack, 100% alias-safe. */
uECC_NOINLINE static void fe25519_sq(uint16_t *r, const uint16_t *a) {
    uint16_t t[18];
    register uint16_t *w0 __asm__("w0") = t;
    register const uint16_t *w1 __asm__("w1") = a;
    register uint16_t *w2 __asm__("w2") = r;
    __asm__ volatile (
        "push w0 \n\t"
        "push w1 \n\t"
        "push w2 \n\t"
        /* Phase 1: H_off[0..15] = sum_{i<j, i+j>=16} a[i]*a[j] (56 products) */
        "mov [w15-4], w2 \n\t"
        "mov [w2+2], w7 \n\t"
        "mov [w2+4], w8 \n\t"
        "mov [w2+6], w9 \n\t"
        "mov [w2+8], w10 \n\t"
        "mov [w2+10], w11 \n\t"
        "mov [w2+12], w12 \n\t"
        "mov [w2+14], w13 \n\t"
        "mov [w15-6], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add #30, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov w6, [w0++] \n\t"
        "mov [w15-4], w2 \n\t"
        "mov [w2+16], w7 \n\t"
        "mov [w2+18], w8 \n\t"
        "mov [w2+20], w9 \n\t"
        "mov [w2+22], w10 \n\t"
        "mov [w2+24], w11 \n\t"
        "mov [w2+26], w12 \n\t"
        "mov [w2+28], w13 \n\t"
        "mov [w15-6], w0 \n\t"
        "add #2, w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #18, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w12, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov w6, [w0++] \n\t"
        /* Phase 1b: H[0..15] = 2*H_off + sum_{d=8..15} a[d]^2 */
        "mov [w15-6], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "add #16, w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #8, w6 \n\t"
        "1: \n\t"
        "mov [w1++], w7 \n\t"
        "mul.uu w7, w7, w2 \n\t"
        "mov [w0], w5 \n\t"
        "add w5, w5, w5 \n\t"
        "mov #0, w8 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w5, w4, w5 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w5, w2, [w0++] \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w0], w5 \n\t"
        "add w5, w5, w5 \n\t"
        "mov #0, w4 \n\t"
        "addc w4, #0, w4 \n\t"
        "add w5, w8, w5 \n\t"
        "addc w4, #0, w4 \n\t"
        "add w5, w3, [w0++] \n\t"
        "addc w4, #0, w4 \n\t"
        "dec w6, w6 \n\t"
        "bra nz, 1b \n\t"
        /* Phase 2: t[0..16] = 19 * H[0..15], t[17] = 0 (for 2*(19*H + L_off) + L_diag) */
        "mov [w15-6], w0 \n\t"
        "mov #0, w4 \n\t"
        "mov #16, w6 \n\t"
        "2: \n\t"
        "mov [w0], w7 \n\t"
        "mul.uu w7, #19, w2 \n\t"
        "add w2, w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "addc w3, w4, w4 \n\t"
        "dec w6, w6 \n\t"
        "bra nz, 2b \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "mov w4, [w0] \n\t"
        /* Phase 3: t[0..17] += L_off (i in 0..6, 64 products in ONE block!) */
        "mov [w15-4], w2 \n\t"
        "mov [w2], w7 \n\t"
        "mov [w2+2], w8 \n\t"
        "mov [w2+4], w9 \n\t"
        "mov [w2+6], w10 \n\t"
        "mov [w2+8], w11 \n\t"
        "mov [w2+10], w12 \n\t"
        "mov [w2+12], w13 \n\t"
        "mov [w15-6], w0 \n\t"
        "add #2, w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #2, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #4, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #6, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #8, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #10, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #12, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w5, w2, w5 \n\t"
        "addc w6, w3, w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "mov w5, [w0++] \n\t"
        "mov #0, w5 \n\t"
        "add w6, [w0], w6 \n\t"
        "addc w4, #0, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "add #14, w1 \n\t"
        "mul.uu w7, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w8, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w9, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w10, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w11, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w12, [w1--], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mul.uu w13, [w1], w2 \n\t"
        "add w6, w2, w6 \n\t"
        "addc w4, w3, w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "mov w6, [w0++] \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], [w0++] \n\t"
        "addc w5, #0, w5 \n\t"
        "add w5, [w0], [w0++] \n\t"
        "mov [w15-4], w2 \n\t"
        "mov [w2+14], w7 \n\t"
        "mov [w15-6], w0 \n\t"
        "add #30, w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "mov #0, w6 \n\t"
        "add w4, [w0], w4 \n\t"
        "addc w5, #0, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "add #16, w1 \n\t"
        "mul.uu w7, [w1], w2 \n\t"
        "add w4, w2, w4 \n\t"
        "addc w5, w3, w5 \n\t"
        "addc w6, #0, w6 \n\t"
        "mov w4, [w0++] \n\t"
        "mov #0, w4 \n\t"
        "add w5, [w0], [w0++] \n\t"
        "addc w6, #0, w6 \n\t"
        "add w6, [w0], [w0++] \n\t"
        /* Phase 3b: t[0..17] = 2*t[0..17] + sum_{d=0..7} a[d]^2 */
        "mov [w15-6], w0 \n\t"
        "mov [w15-4], w1 \n\t"
        "mov #0, w4 \n\t"
        "mov #8, w6 \n\t"
        "3: \n\t"
        "mov [w1++], w7 \n\t"
        "mul.uu w7, w7, w2 \n\t"
        "mov [w0], w5 \n\t"
        "add w5, w5, w5 \n\t"
        "mov #0, w8 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w5, w4, w5 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w5, w2, [w0++] \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w0], w5 \n\t"
        "add w5, w5, w5 \n\t"
        "mov #0, w4 \n\t"
        "addc w4, #0, w4 \n\t"
        "add w5, w8, w5 \n\t"
        "addc w4, #0, w4 \n\t"
        "add w5, w3, [w0++] \n\t"
        "addc w4, #0, w4 \n\t"
        "dec w6, w6 \n\t"
        "bra nz, 3b \n\t"
        "mov [w0], w5 \n\t"
        "add w5, w5, w5 \n\t"
        "mov #0, w8 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w5, w4, [w0++] \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w0], w5 \n\t"
        "add w5, w5, w5 \n\t"
        "add w5, w8, [w0] \n\t"
        /* Phase 4: Bit-255 fold 19 * Q into r[0..15] */
        "mov [w15-6], w1 \n\t"
        "mov [w15-2], w0 \n\t"
        "mov [w1+30], w6 \n\t"
        "mov [w1+32], w4 \n\t"
        "mov [w1+34], w5 \n\t"
        "lsr w6, #15, w7 \n\t"
        "bclr w6, #15 \n\t"
        "add w4, w4, w4 \n\t"
        "addc w5, w5, w5 \n\t"
        "ior w4, w7, w4 \n\t"
        "mul.uu w4, #19, w2 \n\t"
        "mul.uu w5, #19, w4 \n\t"
        "add w3, w4, w3 \n\t"
        "mov #0, w7 \n\t"
        "add w2, [w1++], [w0++] \n\t"
        "addc w3, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w7, [w1++], [w0++] \n\t"
        "addc w6, w7, [w0] \n\t"
        "sub #6, w15 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#else /* !uECC_ASM_MULT_UNROLL: compact bra-Wn fused fe25519_mul / fe25519_sq */

/* Compact column-wise 16x16 fe25519_mul for PIC24 using bra Wn into a 16-step
   straight-line chain (pure integer mul.uu, ZERO DO, ZERO DSP, 30B stack, alias-safe). */
uECC_NOINLINE static void fe25519_mul(uint16_t *r, const uint16_t *a, const uint16_t *b) {
    register uint16_t *w0 __asm__("w0") = r;
    register const uint16_t *w1 __asm__("w1") = a;
    register const uint16_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        /* w0=r, w1=a, w11=b, w10=k_byte (0,2..30), w4:w5=carry(c0:c1),
           w6:w7:w8=acc, w9=pa, w12=pb, w13=skip/tmp, w2:w3=prod */
        "mov w2, w11 \n\t"
        "mov #0, w10 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "1: \n\t"
        /* H_k: 15 - k terms (skip if k_byte == 30). */
        "mov #30, w13 \n\t"
        "sub w13, w10, w13 \n\t"
        "bra z, 3f \n\t"
        /* skip = 16 - (15 - k) = k + 1 -> skip*5 = (k_byte>>1 + 1)*5 */
        "mov #0, w6 \n\t"
        "mov #0, w7 \n\t"
        "mov #0, w8 \n\t"
        "add w1, w10, w9 \n\t"
        "add #2, w9 \n\t"             /* pa = &a[k+1] */
        "add w11, #30, w12 \n\t"      /* pb = &b[15] */
        "lsr w10, #1, w13 \n\t"
        "inc w13, w13 \n\t"           /* skip = k + 1 in 1..15 */
        "sl w13, #2, w2 \n\t"
        "add w13, w2, w13 \n\t"       /* 5 * skip */
        "rcall 8f \n\t"
        /* (w8, w7, w6) = 38 * H_k + (w5:w4) */
        "mov #38, w13 \n\t"
        "mul.uu w8, w13, w2 \n\t"
        "mov w2, w8 \n\t"             /* w8 = 38 * h2 <= 532 */
        "mul.uu w7, w13, w2 \n\t"
        "add w3, w8, w8 \n\t"
        "mov w2, w7 \n\t"
        "mul.uu w6, w13, w2 \n\t"
        "mov w2, w6 \n\t"
        "add w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w4, w6, w6 \n\t"
        "addc w5, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "bra 4f \n\t"
        "3: \n\t"
        "mov w4, w6 \n\t"
        "mov w5, w7 \n\t"
        "mov #0, w8 \n\t"
        "4: \n\t"
        /* L_k: k + 1 terms -> skip = 15 - k = (30 - k_byte) >> 1. */
        "mov w1, w9 \n\t"             /* pa = &a[0] */
        "add w11, w10, w12 \n\t"      /* pb = &b[k] */
        "mov #30, w13 \n\t"
        "sub w13, w10, w13 \n\t"
        "lsr w13, #1, w13 \n\t"       /* skip = 15 - k in 0..15 */
        "sl w13, #2, w2 \n\t"
        "add w13, w2, w13 \n\t"       /* 5 * skip */
        "rcall 8f \n\t"
        /* If k_byte < 30: push t[k], carry = (w7, w8), loop. */
        "mov #30, w2 \n\t"
        "cp w10, w2 \n\t"
        "bra z, 6f \n\t"
        "push w6 \n\t"
        "mov w7, w4 \n\t"
        "mov w8, w5 \n\t"
        "add #2, w10 \n\t"
        "bra 1b \n\t"
        /* Subroutine 8: execute 16 - (w13/5) MAC steps via bra w13! */
        "8: \n\t"
        "bra w13 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "return \n\t"
        "6: \n\t"
        /* Bit-255 fold: t15=w6, c0=w7, c1=w8 (<= 16), t[0..14] at [w15-30..w15-2]. */
        "lsr w6, #15, w9 \n\t"
        "bclr w6, #15 \n\t"
        "add w7, w7, w7 \n\t"
        "addc w8, w8, w8 \n\t"
        "ior w7, w9, w7 \n\t"
        "mul.uu w7, #19, w2 \n\t"
        "mul.uu w8, #19, w4 \n\t"
        "add w3, w4, w3 \n\t"
        "sub w15, #30, w9 \n\t"
        "mov #0, w12 \n\t"
        "add w2, [w9++], [w0++] \n\t"
        "addc w3, [w9++], [w0++] \n\t"
        "repeat #12 \n\t"
        "addc w12, [w9++], [w0++] \n\t"
        "addc w6, w12, [w0] \n\t"
        "sub #30, w15 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Compact column-wise 16x16 fe25519_sq for PIC24 using bra Wn into an 8-step
   straight-line chain (pure integer mul.uu, ZERO DO, ZERO DSP, 30B stack, alias-safe). */
uECC_NOINLINE static void fe25519_sq(uint16_t *r, const uint16_t *a) {
    register uint16_t *w0 __asm__("w0") = r;
    register const uint16_t *w1 __asm__("w1") = a;
    __asm__ volatile (
        /* w0=r, w1=a, w10=k (0..15), w4:w5=carry(c0:c1),
           w6:w7:w8=acc, w9=pa, w12=pb, w13=skip/tmp, w2:w3=prod, w11=saved_acc */
        "mov #0, w10 \n\t"
        "mov #0, w4 \n\t"
        "mov #0, w5 \n\t"
        "1: \n\t"
        /* H_k for k < 15: off-diag cnt = (15 - k) >> 1 (0..7); diag if (k & 1) == 0. */
        "mov #15, w13 \n\t"
        "sub w13, w10, w13 \n\t"      /* w13 = 15 - k */
        "bra z, 3f \n\t"              /* k == 15: H_15 empty */
        "mov #0, w6 \n\t"
        "mov #0, w7 \n\t"
        "mov #0, w8 \n\t"
        "lsr w13, #1, w13 \n\t"       /* cnt = (15 - k) >> 1 in 0..7 */
        "bra z, 22f \n\t"
        "sl w10, #1, w9 \n\t"
        "add w1, w9, w9 \n\t"
        "add #2, w9 \n\t"             /* pa = &a[k+1] */
        "add w1, #30, w12 \n\t"       /* pb = &a[15] */
        "mov #8, w2 \n\t"
        "sub w2, w13, w13 \n\t"       /* skip = 8 - cnt in 1..7 */
        "sl w13, #2, w2 \n\t"
        "add w13, w2, w13 \n\t"       /* 5 * skip */
        "rcall 8f \n\t"
        /* Double off-diag sum */
        "add w6, w6, w6 \n\t"
        "addc w7, w7, w7 \n\t"
        "addc w8, w8, w8 \n\t"
        "22: \n\t"
        /* Even k -> add diag a[(k+16)/2]^2 */
        "btst w10, #0 \n\t"
        "bra nz, 23f \n\t"
        "add w10, #16, w9 \n\t"       /* 2 * ((k+16)/2) = k+16 (since k even!) */
        "add w1, w9, w9 \n\t"
        "mov [w9], w2 \n\t"
        "mul.uu w2, w2, w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "23: \n\t"
        /* (w8, w7, w6) = 38 * H_k + (w5:w4) */
        "mov #38, w13 \n\t"
        "mul.uu w8, w13, w2 \n\t"
        "mov w2, w8 \n\t"
        "mul.uu w7, w13, w2 \n\t"
        "add w3, w8, w8 \n\t"
        "mov w2, w7 \n\t"
        "mul.uu w6, w13, w2 \n\t"
        "mov w2, w6 \n\t"
        "add w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "add w4, w6, w6 \n\t"
        "addc w5, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "bra 4f \n\t"
        "3: \n\t"
        "mov w4, w6 \n\t"
        "mov w5, w7 \n\t"
        "mov #0, w8 \n\t"
        "4: \n\t"
        /* Save (w6, w7, w8) in (w4, w5, w11) while computing L_off_k! */
        "mov w6, w4 \n\t"
        "mov w7, w5 \n\t"
        "mov w8, w11 \n\t"
        "mov #0, w6 \n\t"
        "mov #0, w7 \n\t"
        "mov #0, w8 \n\t"
        /* L_off_k: cnt = (k + 1) >> 1 in 0..8 */
        "add w10, #1, w13 \n\t"
        "lsr w13, #1, w13 \n\t"
        "bra z, 52f \n\t"
        "mov w1, w9 \n\t"             /* pa = &a[0] */
        "sl w10, #1, w12 \n\t"
        "add w1, w12, w12 \n\t"       /* pb = &a[k] */
        "mov #8, w2 \n\t"
        "sub w2, w13, w13 \n\t"       /* skip = 8 - cnt in 0..7 */
        "sl w13, #2, w2 \n\t"
        "add w13, w2, w13 \n\t"       /* 5 * skip */
        "rcall 8f \n\t"
        "add w6, w6, w6 \n\t"
        "addc w7, w7, w7 \n\t"
        "addc w8, w8, w8 \n\t"
        "52: \n\t"
        /* Add saved (w11, w5, w4) into (w8, w7, w6) */
        "add w4, w6, w6 \n\t"
        "addc w5, w7, w7 \n\t"
        "addc w11, w8, w8 \n\t"
        /* Even k -> add diag a[k/2]^2 */
        "btst w10, #0 \n\t"
        "bra nz, 53f \n\t"
        "add w1, w10, w9 \n\t"        /* 2 * (k/2) = k (since k even!) */
        "mov [w9], w2 \n\t"
        "mul.uu w2, w2, w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "53: \n\t"
        "mov #15, w2 \n\t"
        "cp w10, w2 \n\t"
        "bra z, 6f \n\t"
        "push w6 \n\t"
        "mov w7, w4 \n\t"
        "mov w8, w5 \n\t"
        "inc w10, w10 \n\t"
        "bra 1b \n\t"
        /* Subroutine 8: execute 8 - (w13/5) MAC steps via bra w13! */
        "8: \n\t"
        "bra w13 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "mov [w9++], w2 \n\t"
        "mul.uu w2, [w12--], w2 \n\t"
        "add w2, w6, w6 \n\t"
        "addc w3, w7, w7 \n\t"
        "addc w8, #0, w8 \n\t"
        "return \n\t"
        "6: \n\t"
        /* Bit-255 fold: t15=w6, c0=w7, c1=w8 (<= 16), t[0..14] at [w15-30..w15-2]. */
        "lsr w6, #15, w9 \n\t"
        "bclr w6, #15 \n\t"
        "add w7, w7, w7 \n\t"
        "addc w8, w8, w8 \n\t"
        "ior w7, w9, w7 \n\t"
        "mul.uu w7, #19, w2 \n\t"
        "mul.uu w8, #19, w4 \n\t"
        "add w3, w4, w3 \n\t"
        "sub w15, #30, w9 \n\t"
        "mov #0, w12 \n\t"
        "add w2, [w9++], [w0++] \n\t"
        "addc w3, [w9++], [w0++] \n\t"
        "repeat #12 \n\t"
        "addc w12, [w9++], [w0++] \n\t"
        "addc w6, w12, [w0] \n\t"
        "sub #30, w15 \n\t"
        : "+r" (w0), "+r" (w1)
        :
        : "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "RCOUNT", "cc", "memory"
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#endif /* uECC_ASM_MULT_UNROLL */
#endif /* uECC_MCU_X25519_FUSED */

#if uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1)
#if (uECC_X25519_COMB_PTS == 16)
    #define uECC_PIC24_FE_SC_PTS "#16"
#else
    #define uECC_PIC24_FE_SC_PTS "#8"
#endif

/* Constant-time PIC24 assembly fe25519_comb_select (ZERO DO, ZERO DSP).
   Scans all PTS 96-byte Niels entries in 6 x 8-word register chunks using 1-cycle
   and w3, [w0++], w12 (zero RMW of RAM), conditionally swaps yp <-> ym, and negates
   d2xy mod (2^256 - 38) via (x ^ nmask) - (37 & nmask). */
uECC_NOINLINE static void fe25519_comb_select(uint16_t *niels_out,
                                              uint16_t *tmp,
                                              const uint16_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    register uint16_t *w0 __asm__("w0") = niels_out;
    register const uint16_t *w1 __asm__("w1") = tbl;
    register uint16_t w2 __asm__("w2") = (uint16_t)idx;
    register uint16_t w3 __asm__("w3") = (uint16_t)neg;
    (void)tmp;
    __asm__ volatile (
        /* Save neg ([w15-6]), pass_cnt=6 ([w15-4]), tbl_chunk ([w15-2]).
           w13 = out, w2 = PTS - idx (matched against descending m = PTS..1). */
        "mov w0, w13 \n\t"
        "push w3 \n\t"
        "mov #6, w3 \n\t"
        "push w3 \n\t"
        "push w1 \n\t"
        "mov " uECC_PIC24_FE_SC_PTS ", w3 \n\t"
        "sub w3, w2, w2 \n\t"
        "1: \n\t"
        "clr w4 \n\t" "clr w5 \n\t" "clr w6 \n\t" "clr w7 \n\t"
        "clr w8 \n\t" "clr w9 \n\t" "clr w10 \n\t" "clr w11 \n\t"
        "mov [w15-2], w0 \n\t"
        "mov " uECC_PIC24_FE_SC_PTS ", w1 \n\t"
        "2: \n\t"
        /* w3 = (m == PTS - idx) ? 0xFFFF : 0x0000 */
        "xor w1, w2, w12 \n\t"
        "subr w12, #0, w12 \n\t"       /* C = 1 iff w12 == 0 */
        "subb w3, w3, w3 \n\t"         /* 0 if eq, 0xFFFF if ne */
        "com w3, w3 \n\t"              /* 0xFFFF if eq, 0 if ne */
        "and w3, [w0++], w12 \n\t" "ior w4, w12, w4 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w5, w12, w5 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w6, w12, w6 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w7, w12, w7 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w8, w12, w8 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w9, w12, w9 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w10, w12, w10 \n\t"
        "and w3, [w0++], w12 \n\t" "ior w11, w12, w11 \n\t"
        "add #80, w0 \n\t"             /* stride 96 - 16 = 80 bytes */
        "dec w1, w1 \n\t"
        "bra nz, 2b \n\t"
        "mov w4, [w13++] \n\t"
        "mov w5, [w13++] \n\t"
        "mov w6, [w13++] \n\t"
        "mov w7, [w13++] \n\t"
        "mov w8, [w13++] \n\t"
        "mov w9, [w13++] \n\t"
        "mov w10, [w13++] \n\t"
        "mov w11, [w13++] \n\t"
        "mov [w15-2], w0 \n\t"
        "add #16, w0 \n\t"
        "mov w0, [w15-2] \n\t"
        "mov [w15-4], w0 \n\t"
        "dec w0, w0 \n\t"
        "mov w0, [w15-4] \n\t"
        "bra nz, 1b \n\t"
        /* Pop tbl_chunk, pass_cnt, neg -> w3. w13 is at out + 96! */
        "sub #4, w15 \n\t"
        "pop w3 \n\t"
        "neg w3, w3 \n\t"              /* w3 = nmask (0xFFFF or 0x0000) */
        "mov w13, w0 \n\t"
        "sub #96, w0 \n\t"             /* w0 = yp */
        "add w0, #16, w1 \n\t"
        "add #16, w1 \n\t"             /* w1 = ym */
        "mov #16, w8 \n\t"
        "3: \n\t"
        "mov [w0], w4 \n\t"
        "xor w4, [w1], w5 \n\t"
        "and w5, w3, w5 \n\t"
        "xor w5, [w0], [w0++] \n\t"
        "xor w5, [w1], [w1++] \n\t"
        "dec w8, w8 \n\t"
        "bra nz, 3b \n\t"
        /* Conditional negate d2xy[0..15] (w1 is at out + 64 = d2xy[0]!). */
        "mov w1, w0 \n\t"
        "clr w11 \n\t"
        "mov #37, w5 \n\t"
        "and w5, w3, w5 \n\t"
        "mov [w0], w4 \n\t"
        "xor w4, w3, w4 \n\t"
        "sub w4, w5, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        "mov [w0], w4 \n\t" "xor w4, w3, w4 \n\t" "subb w4, w11, [w0++] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_comb_select 1
#undef uECC_PIC24_FE_SC_PTS
#endif /* uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM */

/* ============================================================================
   dsPIC33A (XC-DSC, 32-bit) constant-time F_{2^255-19} assembly helpers
   ============================================================================ */
#elif (uECC_PLATFORM == uECC_dspic33a) && \
      (uECC_X25519_ASM_FE || ((uECC_OPTIMIZATION_LEVEL >= 1) && (uECC_MCU_X25519_FUSED || uECC_MCU_X25519_COMB_ASM)))

#if uECC_X25519_ASM_FE

#define uECC_33A_X25519_ADD8(dst, pa, pb) \
    "mov.l [" pa "+0], w4 \n\t" \
    "add.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+4], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+8], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+12], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+16], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+20], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+24], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+28], w4 \n\t" \
    "addc.l w4, [" pb "++], [" dst "++] \n\t"

#define uECC_33A_X25519_SUB8(dst, pa, pb) \
    "mov.l [" pa "+0], w4 \n\t" \
    "sub.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+4], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+8], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+12], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+16], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+20], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+24], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t" \
    "mov.l [" pa "+28], w4 \n\t" \
    "subb.l w4, [" pb "++], [" dst "++] \n\t"

/* Fold C * 38 into dst[0..7] (dst = &r[8] on entry; w6 = 0, w7 = 38; scratch w4:w5). */
#define uECC_33A_X25519_FOLD_ADD(dst) \
    "addc.l w6, #0, w4 \n\t" \
    "sub.l " dst ", #32, " dst " \n\t" \
    "muluu.d w4, w7, w4 \n\t" \
    "add.l w4, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, [" dst "], [" dst "++] \n\t" \
    "addc.l w6, #0, w4 \n\t" \
    "sub.l " dst ", #32, " dst " \n\t" \
    "muluu.d w4, w7, w4 \n\t" \
    "add.l w4, [" dst "], [" dst "] \n\t"

/* Fold -(!C) * 38 into dst[0..7] (dst = &r[8] on entry; w6 = 0, w7 = 38; scratch w4). */
#define uECC_33A_X25519_FOLD_SUB(dst) \
    "subb.l w4, w4, w4 \n\t" \
    "sub.l " dst ", #32, " dst " \n\t" \
    "and.l w4, w7, w4 \n\t" \
    "subr.l w4, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subbr.l w6, [" dst "], [" dst "++] \n\t" \
    "subb.l w4, w4, w4 \n\t" \
    "sub.l " dst ", #32, " dst " \n\t" \
    "and.l w4, w7, w4 \n\t" \
    "subr.l w4, [" dst "], [" dst "] \n\t"

#if uECC_X25519_ASM_HELPERS

uECC_NOINLINE static void fe25519_add(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    register const uint32_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        "clr.l w6 \n\t"
        "movs.l #38, w7 \n\t"
        uECC_33A_X25519_ADD8("w0", "w1", "w2")
        uECC_33A_X25519_FOLD_ADD("w0")
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w4", "w5", "w6", "w7", "cc", "memory"
    );
}
#define asm_fe25519_add 1

uECC_NOINLINE static void fe25519_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    register const uint32_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        "clr.l w6 \n\t"
        "movs.l #38, w7 \n\t"
        uECC_33A_X25519_SUB8("w0", "w1", "w2")
        uECC_33A_X25519_FOLD_SUB("w0")
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w4", "w6", "w7", "cc", "memory"
    );
}
#define asm_fe25519_sub 1

#define uECC_33A_X25519_MS_STEP(off) \
    "mov.l [w1+" #off "], w6 \n\t" \
    "muluu.d w6, w2, w4 \n\t" \
    "add.l w4, w3, [w0++] \n\t" \
    "addc.l w5, #0, w3 \n\t"

#if uECC_SUPPORTS_x25519
uECC_NOINLINE static void fe25519_mul_small_33a(uint32_t *r, const uint32_t *a, uint32_t k) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    register uint32_t w2 __asm__("w2") = k;
    __asm__ volatile (
        "clr.l w3 \n\t"
        uECC_33A_X25519_MS_STEP(0)
        uECC_33A_X25519_MS_STEP(4)
        uECC_33A_X25519_MS_STEP(8)
        uECC_33A_X25519_MS_STEP(12)
        uECC_33A_X25519_MS_STEP(16)
        uECC_33A_X25519_MS_STEP(20)
        uECC_33A_X25519_MS_STEP(24)
        uECC_33A_X25519_MS_STEP(28)
        /* Fold carry * 38 (< 4,623,270) into r[0..7]. */
        "movs.l #38, w7 \n\t"
        "sub.l w0, #32, w0 \n\t"
        "muluu.d w3, w7, w4 \n\t"       /* w4 = carry * 38, w5 = 0 */
        "add.l w4, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w5, #0, w3 \n\t"
        "sub.l w0, #32, w0 \n\t"
        "muluu.d w3, w7, w4 \n\t"
        "add.l w4, [w0], [w0] \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "cc", "memory"
    );
}
#define fe25519_mul121665(r, a) fe25519_mul_small_33a((r), (a), 121665u)
#define fe25519_mul9(r, a)      fe25519_mul_small_33a((r), (a), 9u)
#define asm_fe25519_mul121665 1
#define asm_fe25519_mul9 1
#endif /* uECC_SUPPORTS_x25519 */
#undef uECC_33A_X25519_MS_STEP

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || \
    (uECC_X25519_COMB && !(uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1))) || \
    (uECC_SUPPORTS_ed25519 && !uECC_X25519_COMB)
#define uECC_33A_X25519_CSWAP_STEP \
    "mov.l [w0], w3 \n\t" \
    "xor.l w3, [w1], w5 \n\t" \
    "and.l w5, w2, w5 \n\t" \
    "xor.l w5, [w0], [w0++] \n\t" \
    "xor.l w5, [w1], [w1++] \n\t"

uECC_NOINLINE static void fe25519_cswap(uint32_t *a, uint32_t *b, uint32_t swap) {
    register uint32_t *w0 __asm__("w0") = a;
    register uint32_t *w1 __asm__("w1") = b;
    register uint32_t w2 __asm__("w2") = swap;
    __asm__ volatile (
        "subr.l w2, #0, w2 \n\t"
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        uECC_33A_X25519_CSWAP_STEP
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w5", "cc", "memory"
    );
}
#define asm_fe25519_cswap 1
#undef uECC_33A_X25519_CSWAP_STEP
#endif /* (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || uECC_X25519_COMB || uECC_SUPPORTS_ed25519 */

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_ASM_ADDSUB
/* Fused sum = a + b, diff = a - b (mod 2^256 - 38); uses only caller-saved w0..w7. */
uECC_NOINLINE static void fe25519_addsub(uint32_t *sum,
                                         uint32_t *diff,
                                         const uint32_t *a,
                                         const uint32_t *b) {
    register uint32_t *w0 __asm__("w0") = sum;
    register uint32_t *w1 __asm__("w1") = diff;
    register const uint32_t *w2 __asm__("w2") = a;
    register const uint32_t *w3 __asm__("w3") = b;
    __asm__ volatile (
        "clr.l w6 \n\t"
        "movs.l #38, w7 \n\t"
        uECC_33A_X25519_ADD8("w0", "w2", "w3")
        uECC_33A_X25519_FOLD_ADD("w0")
        "sub.l w3, #32, w3 \n\t"
        uECC_33A_X25519_SUB8("w1", "w2", "w3")
        uECC_33A_X25519_FOLD_SUB("w1")
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "cc", "memory"
    );
}
#define asm_fe25519_addsub 1
#endif /* uECC_X25519_ASM_ADDSUB */

#undef uECC_33A_X25519_ADD8
#undef uECC_33A_X25519_SUB8
#undef uECC_33A_X25519_FOLD_ADD
#undef uECC_33A_X25519_FOLD_SUB
#endif /* uECC_X25519_ASM_FE */

#if uECC_MCU_X25519_FUSED && (uECC_OPTIMIZATION_LEVEL >= 1)

#if uECC_ASM_MULT_UNROLL

/* Fused column-wise 8x32 fe25519_mul for dsPIC33A (pure integer, zero DSP, alias-safe).
   Eliminates 64-byte product buffer (32B stack frame for [r, t0..t6] + 8B transient carry). */
uECC_NOINLINE static void fe25519_mul(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    register const uint32_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        "push.l w0 \n\t"
        "mov.l [w1++], w6 \n\t"
        "mov.l [w1++], w7 \n\t"
        "mov.l [w1++], w8 \n\t"
        "mov.l [w1++], w9 \n\t"
        "mov.l [w1++], w10 \n\t"
        "mov.l [w1++], w11 \n\t"
        "mov.l [w1++], w12 \n\t"
        "mov.l [w1], w13 \n\t"
        "mov.l w2, w0 \n\t"
        /* Column 0 */
        "add.l w0, #28, w0 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 1 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 2 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 3 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 4 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 5 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w11, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 6 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "mov.l w5, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "sub.l w0, #4, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w12, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "push.l w1 \n\t"
        /* Column 7 */
        "mov.l w2, w1 \n\t"
        "mov.l w3, w2 \n\t"
        "clr.l w3 \n\t"
        "add.l w0, #28, w0 \n\t"
        "muluu.d w6, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w11, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w12, [w0--], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w13, [w0], w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        /* Bit-255 fold 19 * Q into t[0..6], t7 -> r[0..7] */
        "lsr.l w1, #31, w6 \n\t"
        "sl.l w1, #1, w1 \n\t"
        "lsr.l w1, #1, w1 \n\t"
        "add.l w2, w2, w2 \n\t"
        "addc.l w3, w3, w3 \n\t"
        "ior.l w2, w6, w2 \n\t"
        "muluu.d w2, #19, w4 \n\t"
        "muluu.l w3, #19, w3 \n\t"
        "add.l w3, w5, w5 \n\t"
        "sub.l w15, #32, w6 \n\t"
        "mov.l [w6++], w0 \n\t"
        "clr.l w7 \n\t"
        "add.l w4, [w6++], [w0++] \n\t"
        "addc.l w5, [w6++], [w0++] \n\t"
        "addc.l w7, [w6++], [w0++] \n\t"
        "addc.l w7, [w6++], [w0++] \n\t"
        "addc.l w7, [w6++], [w0++] \n\t"
        "addc.l w7, [w6++], [w0++] \n\t"
        "addc.l w7, [w6++], [w0++] \n\t"
        "addc.l w1, w7, [w0] \n\t"
        "sub.l w15, #32, w15 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Fused column-wise 8x32 fe25519_sq for dsPIC33A (pure integer, zero DSP, alias-safe).
   Holds all 8 words of a in w6..w13; only 8B transient stack (zero 64B product buffer). */
uECC_NOINLINE static void fe25519_sq(uint32_t *r, const uint32_t *a) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    __asm__ volatile (
        "mov.l [w1++], w6 \n\t"
        "mov.l [w1++], w7 \n\t"
        "mov.l [w1++], w8 \n\t"
        "mov.l [w1++], w9 \n\t"
        "mov.l [w1++], w10 \n\t"
        "mov.l [w1++], w11 \n\t"
        "mov.l [w1++], w12 \n\t"
        "mov.l [w1], w13 \n\t"
        /* Column 0 */
        "muluu.d w7, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w8, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, w11, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w1, w1, w1 \n\t"
        "addc.l w2, w2, w2 \n\t"
        "addc.l w3, w3, w3 \n\t"
        "muluu.d w10, w10, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w6, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 1 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w8, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w9, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w10, w11, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #76, w3 \n\t"
        "muluu.d w2, #76, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #76, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w7, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 2 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w9, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w10, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w1, w1, w1 \n\t"
        "addc.l w2, w2, w2 \n\t"
        "addc.l w3, w3, w3 \n\t"
        "muluu.d w11, w11, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w8, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, w7, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 3 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w10, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w11, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #76, w3 \n\t"
        "muluu.d w2, #76, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #76, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w9, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, w8, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 4 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w11, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "add.l w1, w1, w1 \n\t"
        "addc.l w2, w2, w2 \n\t"
        "addc.l w3, w3, w3 \n\t"
        "muluu.d w12, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.l w3, #38, w3 \n\t"
        "muluu.d w2, #38, w4 \n\t"
        "add.l w5, w3, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w10, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, w9, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, w8, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 5 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w12, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w2, #76, w4 \n\t"
        "mov.l w5, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #76, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w11, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, w10, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, w9, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 6 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w13, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "muluu.d w5, #38, w4 \n\t"
        "mov.l w5, w3 \n\t"
        "mov.l w4, w2 \n\t"
        "muluu.d w1, #38, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "add.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w6, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w7, w11, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, w10, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, w9, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "mov.l w1, [w0++] \n\t"
        /* Column 7 */
        "push.l w2 \n\t"
        "push.l w3 \n\t"
        "muluu.d w6, w13, w4 \n\t"
        "mov.l w4, w1 \n\t"
        "mov.l w5, w2 \n\t"
        "clr.l w3 \n\t"
        "muluu.d w7, w12, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w8, w11, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "muluu.d w9, w10, w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        "add.l w1, w1, w1 \n\t"
        "addc.l w2, w2, w2 \n\t"
        "addc.l w3, w3, w3 \n\t"
        "pop.l w5 \n\t"
        "pop.l w4 \n\t"
        "add.l w4, w1, w1 \n\t"
        "addc.l w5, w2, w2 \n\t"
        "addc.l w3, #0, w3 \n\t"
        /* Bit-255 fold 19 * Q into r[0..6], t7 -> r[0..7] */
        "lsr.l w1, #31, w6 \n\t"
        "sl.l w1, #1, w1 \n\t"
        "lsr.l w1, #1, w1 \n\t"
        "add.l w2, w2, w2 \n\t"
        "addc.l w3, w3, w3 \n\t"
        "ior.l w2, w6, w2 \n\t"
        "muluu.d w2, #19, w4 \n\t"
        "muluu.l w3, #19, w3 \n\t"
        "add.l w3, w5, w5 \n\t"
        "sub.l w0, #28, w0 \n\t"
        "clr.l w7 \n\t"
        "add.l w4, [w0], [w0++] \n\t"
        "addc.l w5, [w0], [w0++] \n\t"
        "addc.l w7, [w0], [w0++] \n\t"
        "addc.l w7, [w0], [w0++] \n\t"
        "addc.l w7, [w0], [w0++] \n\t"
        "addc.l w7, [w0], [w0++] \n\t"
        "addc.l w7, [w0], [w0++] \n\t"
        "addc.l w1, w7, [w0] \n\t"
        : "+r" (w0), "+r" (w1)
        :
        : "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#else /* !uECC_ASM_MULT_UNROLL: compact looped fused fe25519_mul / fe25519_sq */

/* Compact looped column-wise 8x32 fe25519_mul for dsPIC33A (pure integer, zero DSP).
   28B stack for t[0..6] (eliminates 64B product buffer), alias-safe for r==a, r==b, a==b. */
uECC_NOINLINE static void fe25519_mul(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    register const uint32_t *w2 __asm__("w2") = b;
    __asm__ volatile (
        /* w0=r, w1=a, w2=b, w3=k_byte (0,4..28), w4:w5=carry(c0:c1),
           w6:w7:w8=acc, w9=pa, w10:w11=prod, w12=pb, w13=cnt */
        "clr.l w3 \n\t"
        "clr.l w4 \n\t"
        "clr.l w5 \n\t"
        "1: \n\t"
        /* High terms: i = k+1..7, j = k+8-i (7-k terms; skip if k == 7 i.e. k_byte == 28). */
        "movs.l #28, w13 \n\t"
        "sub.l w13, w3, w13 \n\t"
        "lsr.l w13, #2, w13 \n\t"
        "bra z, 3f \n\t"
        "clr.l w6 \n\t"
        "clr.l w7 \n\t"
        "clr.l w8 \n\t"
        "add.l w1, w3, w9 \n\t"
        "add.l w9, #4, w9 \n\t"       /* pa = &a[k+1] */
        "add.l w2, #28, w12 \n\t"     /* pb = &b[7] */
        "2: \n\t"
        "mov.l [w9++], w10 \n\t"
        "muluu.d w10, [w12--], w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "dtb w13, 2b \n\t"
        /* (w8, w7, w6) = 38 * H_k + (w5:w4) */
        "muluu.l w8, #38, w8 \n\t"
        "muluu.d w7, #38, w10 \n\t"
        "add.l w11, w8, w8 \n\t"
        "mov.l w10, w7 \n\t"
        "muluu.d w6, #38, w10 \n\t"
        "mov.l w10, w6 \n\t"
        "add.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "add.l w4, w6, w6 \n\t"
        "addc.l w5, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "bra 4f \n\t"
        "3: \n\t"
        "mov.l w4, w6 \n\t"
        "mov.l w5, w7 \n\t"
        "clr.l w8 \n\t"
        "4: \n\t"
        /* Low terms: i = 0..k, j = k-i (k+1 terms). */
        "mov.l w1, w9 \n\t"           /* pa = &a[0] */
        "add.l w2, w3, w12 \n\t"      /* pb = &b[k] */
        "lsr.l w3, #2, w13 \n\t"
        "inc.l w13, w13 \n\t"         /* cnt = k + 1 */
        "5: \n\t"
        "mov.l [w9++], w10 \n\t"
        "muluu.d w10, [w12--], w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "dtb w13, 5b \n\t"
        /* If k < 7: push t[k], carry = (w7, w8), loop. */
        "cp.l w3, #28 \n\t"
        "bra z, 6f \n\t"
        "push.l w6 \n\t"
        "mov.l w7, w4 \n\t"
        "mov.l w8, w5 \n\t"
        "add.l w3, #4, w3 \n\t"
        "bra 1b \n\t"
        "6: \n\t"
        /* Bit-255 fold: t7=w6, c0=w7, c1=w8 (<= 8). */
        "lsr.l w6, #31, w9 \n\t"
        "sl.l w6, #1, w6 \n\t"
        "lsr.l w6, #1, w6 \n\t"
        "add.l w7, w7, w7 \n\t"
        "addc.l w8, w8, w8 \n\t"
        "ior.l w7, w9, w7 \n\t"
        "muluu.d w7, #19, w10 \n\t"
        "muluu.l w8, #19, w8 \n\t"
        "add.l w8, w11, w11 \n\t"
        "sub.l w15, #28, w9 \n\t"
        "clr.l w12 \n\t"
        "add.l w10, [w9++], [w0++] \n\t"
        "addc.l w11, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w6, w12, [w0] \n\t"
        "sub.l w15, #28, w15 \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2)
        :
        : "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Compact looped column-wise 8x32 fe25519_sq for dsPIC33A (pure integer, zero DSP).
   28B stack for t[0..6], alias-safe for r==a. */
uECC_NOINLINE static void fe25519_sq(uint32_t *r, const uint32_t *a) {
    register uint32_t *w0 __asm__("w0") = r;
    register const uint32_t *w1 __asm__("w1") = a;
    __asm__ volatile (
        /* w0=r, w1=a, w2=k (0..7), w4:w5=carry(c0:c1), w6:w7:w8=acc,
           w9=pa, w10:w11=prod, w12=pb, w13=cnt */
        "clr.l w2 \n\t"
        "clr.l w4 \n\t"
        "clr.l w5 \n\t"
        "1: \n\t"
        /* High terms for k < 7: off-diag i < j, i+j = k+8 -> i = k+1..floor((k+7)/2),
           cnt = (7 - k) >> 1. */
        "movs.l #7, w3 \n\t"
        "sub.l w3, w2, w3 \n\t"       /* w3 = 7 - k */
        "bra z, 3f \n\t"              /* k == 7: no high terms */
        "clr.l w6 \n\t"
        "clr.l w7 \n\t"
        "clr.l w8 \n\t"
        "lsr.l w3, #1, w13 \n\t"      /* cnt = (7 - k) >> 1 */
        "bra z, 25f \n\t"             /* k == 6: 0 off-diag, only diag (7,7) */
        "sl.l w2, #2, w9 \n\t"
        "add.l w1, w9, w9 \n\t"
        "add.l w9, #4, w9 \n\t"       /* pa = &a[k+1] */
        "add.l w1, #28, w12 \n\t"     /* pb = &a[7] */
        "2: \n\t"
        "mov.l [w9++], w10 \n\t"
        "muluu.d w10, [w12--], w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "dtb w13, 2b \n\t"
        /* Double off-diag sum */
        "add.l w6, w6, w6 \n\t"
        "addc.l w7, w7, w7 \n\t"
        "addc.l w8, w8, w8 \n\t"
        "25: \n\t"
        /* If k is even (bit 0 == 0): add diag a[(k+8)/2]^2. */
        "btst w2, #0 \n\t"
        "bra nz, 26f \n\t"
        "add.l w2, #8, w9 \n\t"
        "sl.l w9, #1, w9 \n\t"        /* ((k+8)/2) * 4 */
        "add.l w1, w9, w9 \n\t"
        "mov.l [w9], w10 \n\t"
        "muluu.d w10, w10, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "26: \n\t"
        /* Multiply H_k by 38 and add carry (w5:w4). */
        "muluu.l w8, #38, w8 \n\t"
        "muluu.d w7, #38, w10 \n\t"
        "add.l w11, w8, w8 \n\t"
        "mov.l w10, w7 \n\t"
        "muluu.d w6, #38, w10 \n\t"
        "mov.l w10, w6 \n\t"
        "add.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "add.l w4, w6, w6 \n\t"
        "addc.l w5, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "bra 4f \n\t"
        "3: \n\t"
        "mov.l w4, w6 \n\t"
        "mov.l w5, w7 \n\t"
        "clr.l w8 \n\t"
        "4: \n\t"
        /* Low off-diag: i = 0..floor((k-1)/2), j = k-i -> cnt = (k + 1) >> 1. */
        "add.l w2, #1, w13 \n\t"
        "lsr.l w13, #1, w13 \n\t"
        "bra z, 55f \n\t"             /* k == 0: 0 off-diag */
        "mov.l w1, w9 \n\t"           /* pa = &a[0] */
        "sl.l w2, #2, w12 \n\t"
        "add.l w1, w12, w12 \n\t"     /* pb = &a[k] */
        "5: \n\t"
        "mov.l [w9++], w10 \n\t"
        "muluu.d w10, [w12--], w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "dtb w13, 5b \n\t"
        "55: \n\t"
        /* If k is even: add diag a[k/2]^2. */
        "btst w2, #0 \n\t"
        "bra nz, 56f \n\t"
        "sl.l w2, #1, w9 \n\t"        /* (k/2) * 4 */
        "add.l w1, w9, w9 \n\t"
        "mov.l [w9], w10 \n\t"
        "muluu.d w10, w10, w10 \n\t"
        "add.l w10, w6, w6 \n\t"
        "addc.l w11, w7, w7 \n\t"
        "addc.l w8, #0, w8 \n\t"
        "56: \n\t"
        "cp.l w2, #7 \n\t"
        "bra z, 6f \n\t"
        "push.l w6 \n\t"
        "mov.l w7, w4 \n\t"
        "mov.l w8, w5 \n\t"
        "inc.l w2, w2 \n\t"
        "bra 1b \n\t"
        "6: \n\t"
        /* Bit-255 fold: t7=w6, c0=w7, c1=w8. */
        "lsr.l w6, #31, w9 \n\t"
        "sl.l w6, #1, w6 \n\t"
        "lsr.l w6, #1, w6 \n\t"
        "add.l w7, w7, w7 \n\t"
        "addc.l w8, w8, w8 \n\t"
        "ior.l w7, w9, w7 \n\t"
        "muluu.d w7, #19, w10 \n\t"
        "muluu.l w8, #19, w8 \n\t"
        "add.l w8, w11, w11 \n\t"
        "sub.l w15, #28, w9 \n\t"
        "clr.l w12 \n\t"
        "add.l w10, [w9++], [w0++] \n\t"
        "addc.l w11, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w12, [w9++], [w0++] \n\t"
        "addc.l w6, w12, [w0] \n\t"
        "sub.l w15, #28, w15 \n\t"
        : "+r" (w0), "+r" (w1)
        :
        : "w2", "w3", "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#endif /* uECC_ASM_MULT_UNROLL */
#endif /* uECC_MCU_X25519_FUSED */

#if uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1)
#if (uECC_X25519_COMB_PTS == 16)
    #define uECC_33A_FE_SC_PTS "#16"
#else
    #define uECC_33A_FE_SC_PTS "#8"
#endif

/* Constant-time dsPIC33A assembly fe25519_comb_select (pure integer, ZERO DSP).
   Scans all PTS 96-byte Niels entries in 3 x 8-word register sweeps using 1-cycle
   and.l w3, [w0++], w12 + dtb, fuses d2xy negation directly in registers before store,
   and conditionally swaps yp <-> ym. */
uECC_NOINLINE static void fe25519_comb_select(uint32_t *niels_out,
                                              uint32_t *tmp,
                                              const uint32_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    register uint32_t *w0 __asm__("w0") = niels_out;
    register const uint32_t *w1 __asm__("w1") = tbl;
    register uint32_t w2 __asm__("w2") = (uint32_t)idx;
    register uint32_t w3 __asm__("w3") = (uint32_t)neg;
    (void)tmp;
    __asm__ volatile (
        /* Save neg ([w15-12]), pass_cnt=3 ([w15-8]), tbl_chunk ([w15-4]).
           w13 = out, w2 = PTS - idx (matched against descending m = PTS..1). */
        "mov.l w0, w13 \n\t"
        "push.l w3 \n\t"
        "movs.l #3, w3 \n\t"
        "push.l w3 \n\t"
        "push.l w1 \n\t"
        "movs.l " uECC_33A_FE_SC_PTS ", w3 \n\t"
        "sub.l w3, w2, w2 \n\t"
        "1: \n\t"
        "clr.l w4 \n\t" "clr.l w5 \n\t" "clr.l w6 \n\t" "clr.l w7 \n\t"
        "clr.l w8 \n\t" "clr.l w9 \n\t" "clr.l w10 \n\t" "clr.l w11 \n\t"
        "mov.l [w15-4], w0 \n\t"
        "movs.l " uECC_33A_FE_SC_PTS ", w1 \n\t"
        "2: \n\t"
        /* w3 = (m == PTS - idx) ? 0xFFFFFFFF : 0 */
        "xor.l w1, w2, w12 \n\t"
        "subr.l w12, #0, w12 \n\t"     /* C = 1 iff w12 == 0 */
        "subb.l w3, w3, w3 \n\t"       /* 0 if eq, -1 if ne */
        "com.l w3, w3 \n\t"            /* -1 if eq, 0 if ne */
        "and.l w3, [w0++], w12 \n\t" "ior.l w4, w12, w4 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w5, w12, w5 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w6, w12, w6 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w7, w12, w7 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w8, w12, w8 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w9, w12, w9 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w10, w12, w10 \n\t"
        "and.l w3, [w0++], w12 \n\t" "ior.l w11, w12, w11 \n\t"
        "add.l w0, #64, w0 \n\t"       /* stride 96 - 32 = 64 bytes */
        "dtb w1, 2b \n\t"
        "mov.l [w15-8], w12 \n\t"
        "dec.l w12, w12 \n\t"
        "mov.l w12, [w15-8] \n\t"
        "bra z, 3f \n\t"               /* pass 3 = d2xy: negate directly in w4..w11! */
        "mov.l w4, [w13++] \n\t"
        "mov.l w5, [w13++] \n\t"
        "mov.l w6, [w13++] \n\t"
        "mov.l w7, [w13++] \n\t"
        "mov.l w8, [w13++] \n\t"
        "mov.l w9, [w13++] \n\t"
        "mov.l w10, [w13++] \n\t"
        "mov.l w11, [w13++] \n\t"
        "mov.l [w15-4], w0 \n\t"
        "add.l w0, #32, w0 \n\t"
        "mov.l w0, [w15-4] \n\t"
        "bra 1b \n\t"
        /* Pass 3 (d2xy in w4..w11): fuse negation mod (2^256 - 38) directly before storing! */
        "3: \n\t"
        "sub.l w15, #8, w15 \n\t"
        "pop.l w3 \n\t"                /* neg */
        "subr.l w3, #0, w3 \n\t"       /* w3 = nmask */
        "and.l w3, #37, w12 \n\t"      /* 37 & nmask */
        "clr.l w1 \n\t"
        "xor.l w4, w3, w4 \n\t" "sub.l w4, w12, [w13++] \n\t"
        "xor.l w5, w3, w5 \n\t" "subb.l w5, w1, [w13++] \n\t"
        "xor.l w6, w3, w6 \n\t" "subb.l w6, w1, [w13++] \n\t"
        "xor.l w7, w3, w7 \n\t" "subb.l w7, w1, [w13++] \n\t"
        "xor.l w8, w3, w8 \n\t" "subb.l w8, w1, [w13++] \n\t"
        "xor.l w9, w3, w9 \n\t" "subb.l w9, w1, [w13++] \n\t"
        "xor.l w10, w3, w10 \n\t" "subb.l w10, w1, [w13++] \n\t"
        "xor.l w11, w3, w11 \n\t" "subb.l w11, w1, [w13++] \n\t"
        /* Conditional swap yp[0..7] <-> ym[0..7]: w13 is at out + 96! */
        "sub.l w13, #96, w0 \n\t"      /* w0 = yp */
        "add.l w0, #32, w1 \n\t"       /* w1 = ym */
        "movs.l #8, w8 \n\t"
        "4: \n\t"
        "mov.l [w0], w4 \n\t"
        "xor.l w4, [w1], w5 \n\t"
        "and.l w5, w3, w5 \n\t"
        "xor.l w5, [w0], [w0++] \n\t"
        "xor.l w5, [w1], [w1++] \n\t"
        "dtb w8, 4b \n\t"
        : "+r" (w0), "+r" (w1), "+r" (w2), "+r" (w3)
        :
        : "w4", "w5", "w6", "w7", "w8", "w9", "w10", "w11", "w12", "w13", "cc", "memory"
    );
}
#define asm_fe25519_comb_select 1
#undef uECC_33A_FE_SC_PTS
#endif /* uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM */

/* ============================================================================
   MIPS32 / microMIPS (XC32) constant-time F_{2^255-19} assembly helpers
   ============================================================================ */
#elif (uECC_PLATFORM == uECC_mips) && \
      (uECC_X25519_ASM_FE || ((uECC_OPTIMIZATION_LEVEL >= 1) && uECC_MCU_X25519_COMB_ASM))

#if uECC_X25519_ASM_FE

#define uECC_MIPS_X25519_ADD_STEP(ri, off) \
    "lw %[" #ri "], " #off "(%[pa]) \n\t" \
    "lw %[b], " #off "(%[pb]) \n\t" \
    "addu %[" #ri "], %[" #ri "], %[c] \n\t" \
    "sltu %[c], %[" #ri "], %[c] \n\t" \
    "addu %[" #ri "], %[" #ri "], %[b] \n\t" \
    "sltu %[t], %[" #ri "], %[b] \n\t" \
    "or %[c], %[c], %[t] \n\t"

#define uECC_MIPS_X25519_SUB_STEP(ri, off) \
    "lw %[" #ri "], " #off "(%[pa]) \n\t" \
    "lw %[b], " #off "(%[pb]) \n\t" \
    "sltu %[t], %[" #ri "], %[b] \n\t" \
    "subu %[" #ri "], %[" #ri "], %[b] \n\t" \
    "sltu %[b], %[" #ri "], %[c] \n\t" \
    "subu %[" #ri "], %[" #ri "], %[c] \n\t" \
    "or %[c], %[t], %[b] \n\t"

#define uECC_MIPS_X25519_FOLD_ADD_REGS(dst) \
    "subu %[c], $0, %[c] \n\t" \
    "andi %[c], %[c], 38 \n\t" \
    "addu %[r0], %[r0], %[c] \n\t" \
    "sltu %[c], %[r0], %[c] \n\t" \
    "addu %[r1], %[r1], %[c] \n\t" \
    "sltu %[c], %[r1], %[c] \n\t" \
    "addu %[r2], %[r2], %[c] \n\t" \
    "sltu %[c], %[r2], %[c] \n\t" \
    "addu %[r3], %[r3], %[c] \n\t" \
    "sltu %[c], %[r3], %[c] \n\t" \
    "addu %[r4], %[r4], %[c] \n\t" \
    "sltu %[c], %[r4], %[c] \n\t" \
    "addu %[r5], %[r5], %[c] \n\t" \
    "sltu %[c], %[r5], %[c] \n\t" \
    "addu %[r6], %[r6], %[c] \n\t" \
    "sltu %[c], %[r6], %[c] \n\t" \
    "addu %[r7], %[r7], %[c] \n\t" \
    "sltu %[c], %[r7], %[c] \n\t" \
    "subu %[c], $0, %[c] \n\t" \
    "andi %[c], %[c], 38 \n\t" \
    "addu %[r0], %[r0], %[c] \n\t" \
    "sw %[r0], 0(%[" dst "]) \n\t" \
    "sw %[r1], 4(%[" dst "]) \n\t" \
    "sw %[r2], 8(%[" dst "]) \n\t" \
    "sw %[r3], 12(%[" dst "]) \n\t" \
    "sw %[r4], 16(%[" dst "]) \n\t" \
    "sw %[r5], 20(%[" dst "]) \n\t" \
    "sw %[r6], 24(%[" dst "]) \n\t" \
    "sw %[r7], 28(%[" dst "]) \n\t"

#define uECC_MIPS_X25519_FOLD_SUB_REGS(dst) \
    "subu %[c], $0, %[c] \n\t" \
    "andi %[c], %[c], 38 \n\t" \
    "sltu %[t], %[r0], %[c] \n\t" \
    "subu %[r0], %[r0], %[c] \n\t" \
    "sltu %[b], %[r1], %[t] \n\t" \
    "subu %[r1], %[r1], %[t] \n\t" \
    "sltu %[t], %[r2], %[b] \n\t" \
    "subu %[r2], %[r2], %[b] \n\t" \
    "sltu %[b], %[r3], %[t] \n\t" \
    "subu %[r3], %[r3], %[t] \n\t" \
    "sltu %[t], %[r4], %[b] \n\t" \
    "subu %[r4], %[r4], %[b] \n\t" \
    "sltu %[b], %[r5], %[t] \n\t" \
    "subu %[r5], %[r5], %[t] \n\t" \
    "sltu %[t], %[r6], %[b] \n\t" \
    "subu %[r6], %[r6], %[b] \n\t" \
    "sltu %[b], %[r7], %[t] \n\t" \
    "subu %[r7], %[r7], %[t] \n\t" \
    "subu %[b], $0, %[b] \n\t" \
    "andi %[b], %[b], 38 \n\t" \
    "subu %[r0], %[r0], %[b] \n\t" \
    "sw %[r0], 0(%[" dst "]) \n\t" \
    "sw %[r1], 4(%[" dst "]) \n\t" \
    "sw %[r2], 8(%[" dst "]) \n\t" \
    "sw %[r3], 12(%[" dst "]) \n\t" \
    "sw %[r4], 16(%[" dst "]) \n\t" \
    "sw %[r5], 20(%[" dst "]) \n\t" \
    "sw %[r6], 24(%[" dst "]) \n\t" \
    "sw %[r7], 28(%[" dst "]) \n\t"

#if uECC_X25519_ASM_HELPERS

uECC_NOINLINE static void fe25519_add(uint32_t *r, const uint32_t *a, const uint32_t *b_in) {
    uint32_t r0, r1, r2, r3, r4, r5, r6, r7, b, c, t;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        "lw %[r0], 0(%[pa]) \n\t"
        "lw %[b], 0(%[pb]) \n\t"
        "addu %[r0], %[r0], %[b] \n\t"
        "sltu %[c], %[r0], %[b] \n\t"
        uECC_MIPS_X25519_ADD_STEP(r1, 4)
        uECC_MIPS_X25519_ADD_STEP(r2, 8)
        uECC_MIPS_X25519_ADD_STEP(r3, 12)
        uECC_MIPS_X25519_ADD_STEP(r4, 16)
        uECC_MIPS_X25519_ADD_STEP(r5, 20)
        uECC_MIPS_X25519_ADD_STEP(r6, 24)
        uECC_MIPS_X25519_ADD_STEP(r7, 28)
        uECC_MIPS_X25519_FOLD_ADD_REGS("res")
        ".set pop \n\t"
        : [r0] "=&r" (r0), [r1] "=&r" (r1), [r2] "=&r" (r2), [r3] "=&r" (r3),
          [r4] "=&r" (r4), [r5] "=&r" (r5), [r6] "=&r" (r6), [r7] "=&r" (r7),
          [b] "=&r" (b), [c] "=&r" (c), [t] "=&r" (t)
        : [res] "r" (r), [pa] "r" (a), [pb] "r" (b_in)
        : "memory"
    );
}
#define asm_fe25519_add 1

uECC_NOINLINE static void fe25519_sub(uint32_t *r, const uint32_t *a, const uint32_t *b_in) {
    uint32_t r0, r1, r2, r3, r4, r5, r6, r7, b, c, t;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        "lw %[r0], 0(%[pa]) \n\t"
        "lw %[b], 0(%[pb]) \n\t"
        "sltu %[c], %[r0], %[b] \n\t"
        "subu %[r0], %[r0], %[b] \n\t"
        uECC_MIPS_X25519_SUB_STEP(r1, 4)
        uECC_MIPS_X25519_SUB_STEP(r2, 8)
        uECC_MIPS_X25519_SUB_STEP(r3, 12)
        uECC_MIPS_X25519_SUB_STEP(r4, 16)
        uECC_MIPS_X25519_SUB_STEP(r5, 20)
        uECC_MIPS_X25519_SUB_STEP(r6, 24)
        uECC_MIPS_X25519_SUB_STEP(r7, 28)
        uECC_MIPS_X25519_FOLD_SUB_REGS("res")
        ".set pop \n\t"
        : [r0] "=&r" (r0), [r1] "=&r" (r1), [r2] "=&r" (r2), [r3] "=&r" (r3),
          [r4] "=&r" (r4), [r5] "=&r" (r5), [r6] "=&r" (r6), [r7] "=&r" (r7),
          [b] "=&r" (b), [c] "=&r" (c), [t] "=&r" (t)
        : [res] "r" (r), [pa] "r" (a), [pb] "r" (b_in)
        : "memory"
    );
}
#define asm_fe25519_sub 1

/* Constant-time r = (a * k) mod (2^256 - 38) for public k <= 121665.
   Schedules >= 2 non-MDU instructions after every multu before mflo/mfhi (0 nops) and puts
   public k (and 38) in rt so MDU timing never depends on secret operands. */
#if uECC_SUPPORTS_x25519
uECC_NOINLINE static void fe25519_mul_small_mips(uint32_t *r, const uint32_t *a, uint32_t k) {
    uint32_t r0, r1, r2, r3, r4, r5, r6, r7, u, c, h, t, c38;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        "lw %[u], 0(%[pa]) \n\t"
        "multu %[u], %[k] \n\t"
        "lw %[u], 4(%[pa]) \n\t"
        "li %[c38], 38 \n\t"
        "mflo %[r0] \n\t"
        "mfhi %[c] \n\t"

        "multu %[u], %[k] \n\t"
        "lw %[u], 8(%[pa]) \n\t"
        "lw %[t], 12(%[pa]) \n\t"
        "mflo %[r1] \n\t"
        "mfhi %[h] \n\t"

        "multu %[u], %[k] \n\t"
        "addu %[r1], %[r1], %[c] \n\t"
        "sltu %[u], %[r1], %[c] \n\t"
        "addu %[c], %[h], %[u] \n\t"
        "mflo %[r2] \n\t"
        "mfhi %[h] \n\t"

        "multu %[t], %[k] \n\t"
        "addu %[r2], %[r2], %[c] \n\t"
        "sltu %[t], %[r2], %[c] \n\t"
        "addu %[c], %[h], %[t] \n\t"
        "lw %[u], 16(%[pa]) \n\t"
        "mflo %[r3] \n\t"
        "mfhi %[h] \n\t"

        "multu %[u], %[k] \n\t"
        "addu %[r3], %[r3], %[c] \n\t"
        "sltu %[t], %[r3], %[c] \n\t"
        "addu %[c], %[h], %[t] \n\t"
        "lw %[u], 20(%[pa]) \n\t"
        "mflo %[r4] \n\t"
        "mfhi %[h] \n\t"

        "multu %[u], %[k] \n\t"
        "addu %[r4], %[r4], %[c] \n\t"
        "sltu %[t], %[r4], %[c] \n\t"
        "addu %[c], %[h], %[t] \n\t"
        "lw %[u], 24(%[pa]) \n\t"
        "mflo %[r5] \n\t"
        "mfhi %[h] \n\t"

        "multu %[u], %[k] \n\t"
        "addu %[r5], %[r5], %[c] \n\t"
        "sltu %[t], %[r5], %[c] \n\t"
        "addu %[c], %[h], %[t] \n\t"
        "lw %[u], 28(%[pa]) \n\t"
        "mflo %[r6] \n\t"
        "mfhi %[h] \n\t"

        "multu %[u], %[k] \n\t"
        "addu %[r6], %[r6], %[c] \n\t"
        "sltu %[t], %[r6], %[c] \n\t"
        "addu %[c], %[h], %[t] \n\t"
        "mflo %[r7] \n\t"
        "mfhi %[h] \n\t"

        "addu %[r7], %[r7], %[c] \n\t"
        "sltu %[t], %[r7], %[c] \n\t"
        "addu %[c], %[h], %[t] \n\t"

        /* Fold carry * 38 (< 4,623,270) into r0..r7 (public 38 in rt). */
        "mul %[c], %[c], %[c38] \n\t"
        "addu %[r0], %[r0], %[c] \n\t"
        "sltu %[c], %[r0], %[c] \n\t"
        "addu %[r1], %[r1], %[c] \n\t"
        "sltu %[c], %[r1], %[c] \n\t"
        "addu %[r2], %[r2], %[c] \n\t"
        "sltu %[c], %[r2], %[c] \n\t"
        "addu %[r3], %[r3], %[c] \n\t"
        "sltu %[c], %[r3], %[c] \n\t"
        "addu %[r4], %[r4], %[c] \n\t"
        "sltu %[c], %[r4], %[c] \n\t"
        "addu %[r5], %[r5], %[c] \n\t"
        "sltu %[c], %[r5], %[c] \n\t"
        "addu %[r6], %[r6], %[c] \n\t"
        "sltu %[c], %[r6], %[c] \n\t"
        "addu %[r7], %[r7], %[c] \n\t"
        "sltu %[c], %[r7], %[c] \n\t"
        "subu %[c], $0, %[c] \n\t"
        "andi %[c], %[c], 38 \n\t"
        "addu %[r0], %[r0], %[c] \n\t"
        "sw %[r0], 0(%[res]) \n\t"
        "sw %[r1], 4(%[res]) \n\t"
        "sw %[r2], 8(%[res]) \n\t"
        "sw %[r3], 12(%[res]) \n\t"
        "sw %[r4], 16(%[res]) \n\t"
        "sw %[r5], 20(%[res]) \n\t"
        "sw %[r6], 24(%[res]) \n\t"
        "sw %[r7], 28(%[res]) \n\t"
        ".set pop \n\t"
        : [r0] "=&r" (r0), [r1] "=&r" (r1), [r2] "=&r" (r2), [r3] "=&r" (r3),
          [r4] "=&r" (r4), [r5] "=&r" (r5), [r6] "=&r" (r6), [r7] "=&r" (r7),
          [u] "=&r" (u), [c] "=&r" (c), [h] "=&r" (h), [t] "=&r" (t), [c38] "=&r" (c38)
        : [res] "r" (r), [pa] "r" (a), [k] "r" (k)
        : "hi", "lo", "memory"
    );
}
#define fe25519_mul121665(r, a) fe25519_mul_small_mips((r), (a), 121665u)
#define fe25519_mul9(r, a)      fe25519_mul_small_mips((r), (a), 9u)
#define asm_fe25519_mul121665 1
#define asm_fe25519_mul9 1
#endif /* uECC_SUPPORTS_x25519 */

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || \
    (uECC_X25519_COMB && !(uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1))) || \
    (uECC_SUPPORTS_ed25519 && !uECC_X25519_COMB)
#define uECC_MIPS_X25519_CSWAP_STEP(off) \
    "lw %[a0], " #off "(%[pa]) \n\t" \
    "lw %[b0], " #off "(%[pb]) \n\t" \
    "move %[t0], %[a0] \n\t" \
    "movn %[a0], %[b0], %[sw] \n\t" \
    "movn %[b0], %[t0], %[sw] \n\t" \
    "sw %[a0], " #off "(%[pa]) \n\t" \
    "sw %[b0], " #off "(%[pb]) \n\t"

uECC_NOINLINE static void fe25519_cswap(uint32_t *a, uint32_t *b, uint32_t swap) {
    uint32_t a0, b0, t0;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        uECC_MIPS_X25519_CSWAP_STEP(0)
        uECC_MIPS_X25519_CSWAP_STEP(4)
        uECC_MIPS_X25519_CSWAP_STEP(8)
        uECC_MIPS_X25519_CSWAP_STEP(12)
        uECC_MIPS_X25519_CSWAP_STEP(16)
        uECC_MIPS_X25519_CSWAP_STEP(20)
        uECC_MIPS_X25519_CSWAP_STEP(24)
        uECC_MIPS_X25519_CSWAP_STEP(28)
        ".set pop \n\t"
        : [a0] "=&r" (a0), [b0] "=&r" (b0), [t0] "=&r" (t0)
        : [pa] "r" (a), [pb] "r" (b), [sw] "r" (swap)
        : "memory"
    );
}
#define asm_fe25519_cswap 1
#undef uECC_MIPS_X25519_CSWAP_STEP
#endif /* (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || uECC_X25519_COMB || uECC_SUPPORTS_ed25519 */

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_ASM_ADDSUB
/* Fused sum = a + b, diff = a - b (mod 2^256 - 38): loads a[0..7] and b[0..7] once into
   registers with zero callee-saved stack frame (16 total registers: reuses r7 as temp during
   words 1..6, clobbers pa as temp on word 7, and keeps diff[7] in pb across sum fold). */
#define uECC_MIPS_X25519_AS_STEP(si, off, tmp) \
    "lw %[d], " #off "(%[pa]) \n\t" \
    "lw %[vb], " #off "(%[pb]) \n\t" \
    "addu %[" #si "], %[d], %[c] \n\t" \
    "sltu %[c], %[" #si "], %[c] \n\t" \
    "addu %[" #si "], %[" #si "], %[vb] \n\t" \
    "sltu %[" #tmp "], %[" #si "], %[vb] \n\t" \
    "or %[c], %[c], %[" #tmp "] \n\t" \
    "sltu %[" #tmp "], %[d], %[vb] \n\t" \
    "subu %[d], %[d], %[vb] \n\t" \
    "sltu %[vb], %[d], %[cb] \n\t" \
    "subu %[d], %[d], %[cb] \n\t" \
    "or %[cb], %[" #tmp "], %[vb] \n\t" \
    "sw %[d], " #off "(%[diff]) \n\t"

#define uECC_MIPS_X25519_DIFF_FOLD(off, bw_in, bw_out) \
    "lw %[d], " #off "(%[diff]) \n\t" \
    "sltu %[" #bw_out "], %[d], %[" #bw_in "] \n\t" \
    "subu %[d], %[d], %[" #bw_in "] \n\t" \
    "sw %[d], " #off "(%[diff]) \n\t"

uECC_NOINLINE static void fe25519_addsub(uint32_t *sum,
                                         uint32_t *diff,
                                         const uint32_t *a,
                                         const uint32_t *b_in) {
    uint32_t r0, r1, r2, r3, r4, r5, r6, r7, c, cb, d, vb;
    const uint32_t *pa = a;
    const uint32_t *pb = b_in;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        /* Word 0: single load of a[0], b[0]. */
        "lw %[d], 0(%[pa]) \n\t"
        "lw %[vb], 0(%[pb]) \n\t"
        "addu %[r0], %[d], %[vb] \n\t"
        "sltu %[c], %[r0], %[vb] \n\t"
        "sltu %[cb], %[d], %[vb] \n\t"
        "subu %[d], %[d], %[vb] \n\t"
        "sw %[d], 0(%[diff]) \n\t"
        uECC_MIPS_X25519_AS_STEP(r1, 4, r7)
        uECC_MIPS_X25519_AS_STEP(r2, 8, r7)
        uECC_MIPS_X25519_AS_STEP(r3, 12, r7)
        uECC_MIPS_X25519_AS_STEP(r4, 16, r7)
        uECC_MIPS_X25519_AS_STEP(r5, 20, r7)
        uECC_MIPS_X25519_AS_STEP(r6, 24, r7)
        /* Word 7: pa and pb are dead after lw; keep diff[7] in pb across sum fold. */
        "lw %[d], 28(%[pa]) \n\t"
        "lw %[vb], 28(%[pb]) \n\t"
        "addu %[r7], %[d], %[c] \n\t"
        "sltu %[c], %[r7], %[c] \n\t"
        "addu %[r7], %[r7], %[vb] \n\t"
        "sltu %[pa], %[r7], %[vb] \n\t"
        "or %[c], %[c], %[pa] \n\t"
        "sltu %[pa], %[d], %[vb] \n\t"
        "subu %[d], %[d], %[vb] \n\t"
        "sltu %[vb], %[d], %[cb] \n\t"
        "subu %[pb], %[d], %[cb] \n\t"
        "or %[cb], %[pa], %[vb] \n\t"
        /* Fold sum (in r0..r7) and store to sum. */
        uECC_MIPS_X25519_FOLD_ADD_REGS("sum")
        /* Fold diff (-38 * cb) in place (keep diff[0] in r0 for second fold, diff[7] in pb). */
        "subu %[cb], $0, %[cb] \n\t"
        "andi %[cb], %[cb], 38 \n\t"
        "lw %[r0], 0(%[diff]) \n\t"
        "sltu %[c], %[r0], %[cb] \n\t"
        "subu %[r0], %[r0], %[cb] \n\t"
        uECC_MIPS_X25519_DIFF_FOLD(4, c, vb)
        uECC_MIPS_X25519_DIFF_FOLD(8, vb, c)
        uECC_MIPS_X25519_DIFF_FOLD(12, c, vb)
        uECC_MIPS_X25519_DIFF_FOLD(16, vb, c)
        uECC_MIPS_X25519_DIFF_FOLD(20, c, vb)
        uECC_MIPS_X25519_DIFF_FOLD(24, vb, c)
        "sltu %[vb], %[pb], %[c] \n\t"
        "subu %[pb], %[pb], %[c] \n\t"
        "sw %[pb], 28(%[diff]) \n\t"
        "subu %[vb], $0, %[vb] \n\t"
        "andi %[vb], %[vb], 38 \n\t"
        "subu %[r0], %[r0], %[vb] \n\t"
        "sw %[r0], 0(%[diff]) \n\t"
        ".set pop \n\t"
        : [r0] "=&r" (r0), [r1] "=&r" (r1), [r2] "=&r" (r2), [r3] "=&r" (r3),
          [r4] "=&r" (r4), [r5] "=&r" (r5), [r6] "=&r" (r6), [r7] "=&r" (r7),
          [c] "=&r" (c), [cb] "=&r" (cb), [d] "=&r" (d), [vb] "=&r" (vb),
          [pa] "+&r" (pa), [pb] "+&r" (pb)
        : [sum] "r" (sum), [diff] "r" (diff)
        : "memory"
    );
}
#define asm_fe25519_addsub 1
#undef uECC_MIPS_X25519_AS_STEP
#undef uECC_MIPS_X25519_DIFF_FOLD
#endif /* uECC_X25519_ASM_ADDSUB */

#undef uECC_MIPS_X25519_ADD_STEP
#undef uECC_MIPS_X25519_SUB_STEP
#undef uECC_MIPS_X25519_FOLD_ADD_REGS
#undef uECC_MIPS_X25519_FOLD_SUB_REGS
#endif /* uECC_X25519_ASM_FE */


#if uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM && (uECC_OPTIMIZATION_LEVEL >= 1)

/* Constant-time MIPS32/microMIPS assembly fe25519_comb_select.
   Scans all PTS 96-byte Niels entries in 3 x 8-word register sweeps using branchless movz,
   conditionally swaps yp <-> ym with movn, and negates d2xy in registers mod (2^256 - 38). */
uECC_NOINLINE static void fe25519_comb_select(uint32_t *niels_out,
                                              uint32_t *tmp,
                                              const uint32_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    uint32_t a0, a1, a2, a3, a4, a5, a6, a7;
    uint32_t p, m, t, v, c, b, nmask;
    uint32_t idx_w = (uint32_t)idx;
    uint32_t neg_w = (uint32_t)neg;
    const uint32_t *ptbl = tbl;
    uint32_t *pout = niels_out;
    (void)tmp;
    __asm__ volatile (
        ".set push \n\t"
        ".set noreorder \n\t"
        /* Scan 3 field elements (yp, ym, d2xy): c = 3, 2, 1. */
        "addiu %[c], $0, 3 \n\t"
        "1: \n\t"
        "move %[a0], $0 \n\t" "move %[a1], $0 \n\t" "move %[a2], $0 \n\t" "move %[a3], $0 \n\t"
        "move %[a4], $0 \n\t" "move %[a5], $0 \n\t" "move %[a6], $0 \n\t" "move %[a7], $0 \n\t"
        "move %[p], %[ptbl] \n\t"
        "move %[m], $0 \n\t"
        "2: \n\t"
        "xor %[t], %[m], %[idx] \n\t"
        "lw %[v], 0(%[p]) \n\t"   "movz %[a0], %[v], %[t] \n\t"
        "lw %[v], 4(%[p]) \n\t"   "movz %[a1], %[v], %[t] \n\t"
        "lw %[v], 8(%[p]) \n\t"   "movz %[a2], %[v], %[t] \n\t"
        "lw %[v], 12(%[p]) \n\t"  "movz %[a3], %[v], %[t] \n\t"
        "lw %[v], 16(%[p]) \n\t"  "movz %[a4], %[v], %[t] \n\t"
        "lw %[v], 20(%[p]) \n\t"  "movz %[a5], %[v], %[t] \n\t"
        "lw %[v], 24(%[p]) \n\t"  "movz %[a6], %[v], %[t] \n\t"
        "lw %[v], 28(%[p]) \n\t"  "movz %[a7], %[v], %[t] \n\t"
        "addiu %[m], %[m], 1 \n\t"
        "addiu %[t], $0, "
#if (uECC_X25519_COMB_PTS == 16)
        "16"
#else
        "8"
#endif
        " \n\t"
        "bne %[m], %[t], 2b \n\t"
        "addiu %[p], %[p], 96 \n\t"
        /* If c == 1 (d2xy): keep a0..a7 in registers for fused conditional negation! */
        "addiu %[c], %[c], -1 \n\t"
        "beq %[c], $0, 3f \n\t"
        "addiu %[ptbl], %[ptbl], 32 \n\t"
        "sw %[a0], 0(%[pout]) \n\t"  "sw %[a1], 4(%[pout]) \n\t"
        "sw %[a2], 8(%[pout]) \n\t"  "sw %[a3], 12(%[pout]) \n\t"
        "sw %[a4], 16(%[pout]) \n\t" "sw %[a5], 20(%[pout]) \n\t"
        "sw %[a6], 24(%[pout]) \n\t" "sw %[a7], 28(%[pout]) \n\t"
        "b 1b \n\t"
        "addiu %[pout], %[pout], 32 \n\t"
        /* Fused conditional negate of d2xy in registers a0..a7: (x ^ nmask) - (37 & nmask). */
        "3: \n\t"
        "subu %[nmask], $0, %[neg] \n\t"
        "andi %[t], %[nmask], 37 \n\t"
        "xor %[a0], %[a0], %[nmask] \n\t"
        "sltu %[b], %[a0], %[t] \n\t"
        "subu %[a0], %[a0], %[t] \n\t"
        "sw %[a0], 0(%[pout]) \n\t"
        "xor %[a1], %[a1], %[nmask] \n\t" "sltu %[t], %[a1], %[b] \n\t" "subu %[a1], %[a1], %[b] \n\t" "move %[b], %[t] \n\t" "sw %[a1], 4(%[pout]) \n\t"
        "xor %[a2], %[a2], %[nmask] \n\t" "sltu %[t], %[a2], %[b] \n\t" "subu %[a2], %[a2], %[b] \n\t" "move %[b], %[t] \n\t" "sw %[a2], 8(%[pout]) \n\t"
        "xor %[a3], %[a3], %[nmask] \n\t" "sltu %[t], %[a3], %[b] \n\t" "subu %[a3], %[a3], %[b] \n\t" "move %[b], %[t] \n\t" "sw %[a3], 12(%[pout]) \n\t"
        "xor %[a4], %[a4], %[nmask] \n\t" "sltu %[t], %[a4], %[b] \n\t" "subu %[a4], %[a4], %[b] \n\t" "move %[b], %[t] \n\t" "sw %[a4], 16(%[pout]) \n\t"
        "xor %[a5], %[a5], %[nmask] \n\t" "sltu %[t], %[a5], %[b] \n\t" "subu %[a5], %[a5], %[b] \n\t" "move %[b], %[t] \n\t" "sw %[a5], 20(%[pout]) \n\t"
        "xor %[a6], %[a6], %[nmask] \n\t" "sltu %[t], %[a6], %[b] \n\t" "subu %[a6], %[a6], %[b] \n\t" "move %[b], %[t] \n\t" "sw %[a6], 24(%[pout]) \n\t"
        "xor %[a7], %[a7], %[nmask] \n\t" "subu %[a7], %[a7], %[b] \n\t" "sw %[a7], 28(%[pout]) \n\t"
        /* Conditional swap yp <-> ym (pout is at niels_out + 64 -> yp = pout-64, ym = pout-32). */
        "addiu %[p], %[pout], -64 \n\t"
        "addiu %[m], %[pout], -32 \n\t"
        "addiu %[c], $0, 8 \n\t"
        "4: \n\t"
        "lw %[a0], 0(%[p]) \n\t"
        "lw %[a1], 0(%[m]) \n\t"
        "move %[t], %[a0] \n\t"
        "movn %[a0], %[a1], %[neg] \n\t"
        "movn %[a1], %[t], %[neg] \n\t"
        "sw %[a0], 0(%[p]) \n\t"
        "sw %[a1], 0(%[m]) \n\t"
        "addiu %[p], %[p], 4 \n\t"
        "addiu %[c], %[c], -1 \n\t"
        "bne %[c], $0, 4b \n\t"
        "addiu %[m], %[m], 4 \n\t"
        ".set pop \n\t"
        : [a0] "=&r" (a0), [a1] "=&r" (a1), [a2] "=&r" (a2), [a3] "=&r" (a3),
          [a4] "=&r" (a4), [a5] "=&r" (a5), [a6] "=&r" (a6), [a7] "=&r" (a7),
          [p] "=&r" (p), [m] "=&r" (m), [t] "=&r" (t), [v] "=&r" (v),
          [c] "=&r" (c), [b] "=&r" (b), [nmask] "=&r" (nmask),
          [ptbl] "+&r" (ptbl), [pout] "+&r" (pout)
        : [idx] "r" (idx_w), [neg] "r" (neg_w)
        : "memory"
    );
}
#define asm_fe25519_comb_select 1
#endif /* uECC_X25519_COMB && uECC_MCU_X25519_COMB_ASM */

#endif /* platform dispatch */

#endif /* _UECC_ASM_X25519_PIC_MIPS_H_ */
