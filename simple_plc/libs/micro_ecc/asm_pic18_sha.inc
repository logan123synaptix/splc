/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Embedded PIC18 (Microchip XC8) single-bank constant-time SHA-256 & SHA-512
   compression kernels.
   - Fits strictly inside one 256-byte RAM bank: static footprint is 216 B when
     SHA-512 is enabled (116 B for SHA-256-only), verified at compile time via
     sizeof check and at link time via uECC_PIC18_CHECK_BANK.
   - Uses circular working-state indexing (zero 8-word shift copy per round),
     1-cycle swapf for ROTR(28), minimal 1..3-bit shift chains, and inline
     Ch/Maj accumulate into fixed banked t1 bytes (zero extra 8-byte temp array).
   - Zero movff (14-bit RAM safe for K42/Q84), saves/restores BSR and FSR0..2,
     reads const K tables via __mediumconst TBLRD*+, and wipes all secret
     working state (W, v, t1, scratch) before returning.
   - 100% constant-time (zero data-dependent branches). */

#ifndef _UECC_ASM_PIC18_SHA_H_
#define _UECC_ASM_PIC18_SHA_H_

#if (uECC_PLATFORM == uECC_pic18) && uECC_EMBEDDED_SHA_ASM && (uECC_OPTIMIZATION_LEVEL >= 1) && \
    (uECC_SUPPORTS_SHA256 || uECC_NEED_BUILTIN_SHA512)

#if uECC_NEED_BUILTIN_SHA512
    #define uECC_P18_SHA_W_SZ   128
    #define uECC_P18_SHA_V_SZ   64
    #define uECC_P18_SHA_T1_SZ  8
    #define uECC_P18_SHA_TOT_SZ 216
    #define uECC_P18_SHA_TOT_STR "216"
#else
    #define uECC_P18_SHA_W_SZ   64
    #define uECC_P18_SHA_V_SZ   32
    #define uECC_P18_SHA_T1_SZ  4
    #define uECC_P18_SHA_TOT_SZ 116
    #define uECC_P18_SHA_TOT_STR "116"
#endif

static volatile struct {
    uint8_t w[uECC_P18_SHA_W_SZ];    /* 0..127 (or 0..63) */
    uint8_t v[uECC_P18_SHA_V_SZ];    /* 128..191 (or 64..95) */
    uint8_t t1[uECC_P18_SHA_T1_SZ];  /* 192..199 (or 96..99) */
    uint16_t st;                     /* +0..1: state RAM pointer */
    uint16_t blk;                    /* +2..3: block RAM ptr (reused as tmp0, tmp1 during rounds) */
    uint16_t ktbl;                   /* +4..5: K table ROM ptr (reused as tmp2, tmp3 during rounds) */
    uint8_t save_bsr;                /* +6 */
    uint8_t save_fsr0l;              /* +7 */
    uint8_t save_fsr0h;              /* +8 */
    uint8_t save_fsr1l;              /* +9 */
    uint8_t save_fsr1h;              /* +10 */
    uint8_t save_fsr2l;              /* +11 */
    uint8_t save_fsr2h;              /* +12 */
    uint8_t rnd;                     /* +13: round index 0..79 / 0..63 */
    uint8_t head;                    /* +14: circular byte offset of 'a' in v[] */
    uint8_t cnt;                     /* +15: loop/shift counter */
} uECC_pic18_sha_s;

typedef char uECC_pic18_sha_s_check[(sizeof(uECC_pic18_sha_s) == uECC_P18_SHA_TOT_SZ) ? 1 : -1];

#define uECC_P18_S(off) "(_uECC_pic18_sha_s+" #off ")&0ffh"

#if uECC_NEED_BUILTIN_SHA512
    #define uECC_P18_S_T1_0  uECC_P18_S(192)
    #define uECC_P18_S_T1_1  uECC_P18_S(193)
    #define uECC_P18_S_T1_2  uECC_P18_S(194)
    #define uECC_P18_S_T1_3  uECC_P18_S(195)
    #define uECC_P18_S_T1_4  uECC_P18_S(196)
    #define uECC_P18_S_T1_5  uECC_P18_S(197)
    #define uECC_P18_S_T1_6  uECC_P18_S(198)
    #define uECC_P18_S_T1_7  uECC_P18_S(199)
    #define uECC_P18_S_STL   uECC_P18_S(200)
    #define uECC_P18_S_STH   uECC_P18_S(201)
    #define uECC_P18_S_BLKL  uECC_P18_S(202)
    #define uECC_P18_S_BLKH  uECC_P18_S(203)
    #define uECC_P18_S_TMP0  uECC_P18_S(202)
    #define uECC_P18_S_TMP1  uECC_P18_S(203)
    #define uECC_P18_S_KL    uECC_P18_S(204)
    #define uECC_P18_S_KH    uECC_P18_S(205)
    #define uECC_P18_S_TMP2  uECC_P18_S(204)
    #define uECC_P18_S_TMP3  uECC_P18_S(205)
    #define uECC_P18_S_BSR   uECC_P18_S(206)
    #define uECC_P18_S_F0L   uECC_P18_S(207)
    #define uECC_P18_S_F0H   uECC_P18_S(208)
    #define uECC_P18_S_F1L   uECC_P18_S(209)
    #define uECC_P18_S_F1H   uECC_P18_S(210)
    #define uECC_P18_S_F2L   uECC_P18_S(211)
    #define uECC_P18_S_F2H   uECC_P18_S(212)
    #define uECC_P18_S_RND   uECC_P18_S(213)
    #define uECC_P18_S_HEAD  uECC_P18_S(214)
    #define uECC_P18_S_CNT   uECC_P18_S(215)
    #define uECC_P18_S_V_BASE  "128"
    #define uECC_P18_S_T1_BASE "192"
#else
    #define uECC_P18_S_T1_0  uECC_P18_S(96)
    #define uECC_P18_S_T1_1  uECC_P18_S(97)
    #define uECC_P18_S_T1_2  uECC_P18_S(98)
    #define uECC_P18_S_T1_3  uECC_P18_S(99)
    #define uECC_P18_S_STL   uECC_P18_S(100)
    #define uECC_P18_S_STH   uECC_P18_S(101)
    #define uECC_P18_S_BLKL  uECC_P18_S(102)
    #define uECC_P18_S_BLKH  uECC_P18_S(103)
    #define uECC_P18_S_TMP0  uECC_P18_S(102)
    #define uECC_P18_S_TMP1  uECC_P18_S(103)
    #define uECC_P18_S_KL    uECC_P18_S(104)
    #define uECC_P18_S_KH    uECC_P18_S(105)
    #define uECC_P18_S_TMP2  uECC_P18_S(104)
    #define uECC_P18_S_TMP3  uECC_P18_S(105)
    #define uECC_P18_S_BSR   uECC_P18_S(106)
    #define uECC_P18_S_F0L   uECC_P18_S(107)
    #define uECC_P18_S_F0H   uECC_P18_S(108)
    #define uECC_P18_S_F1L   uECC_P18_S(109)
    #define uECC_P18_S_F1H   uECC_P18_S(110)
    #define uECC_P18_S_F2L   uECC_P18_S(111)
    #define uECC_P18_S_F2H   uECC_P18_S(112)
    #define uECC_P18_S_RND   uECC_P18_S(113)
    #define uECC_P18_S_HEAD  uECC_P18_S(114)
    #define uECC_P18_S_CNT   uECC_P18_S(115)
    #define uECC_P18_S_V_BASE  "64"
    #define uECC_P18_S_T1_BASE "96"
#endif

#define uECC_P18_SHA_BANKSEL "banksel _uECC_pic18_sha_s \n"
#define uECC_P18_SHA_ENTER \
    uECC_PIC18_CHECK_BANK("_uECC_pic18_sha_s", uECC_P18_SHA_TOT_STR) \
    "movf bsr,w,c \n" \
    "banksel _uECC_pic18_sha_s \n" \
    "movwf " uECC_P18_S_BSR ",b \n"
#define uECC_P18_SHA_LEAVE \
    "movf " uECC_P18_S_BSR ",w,b \n" \
    "movwf bsr,c \n"
#define uECC_P18_SHA_USES_REGS() \
    (uECC_pic18_sha_s.cnt = (uint8_t)(uECC_pic18_sha_s.rnd * uECC_pic18_sha_s.head))

#define uECC_P18_SHA_SAVE_FSRS \
    "movf fsr0l,w,c \n" "movwf " uECC_P18_S_F0L ",b \n" \
    "movf fsr0h,w,c \n" "movwf " uECC_P18_S_F0H ",b \n" \
    "movf fsr1l,w,c \n" "movwf " uECC_P18_S_F1L ",b \n" \
    "movf fsr1h,w,c \n" "movwf " uECC_P18_S_F1H ",b \n" \
    "movf fsr2l,w,c \n" "movwf " uECC_P18_S_F2L ",b \n" \
    "movf fsr2h,w,c \n" "movwf " uECC_P18_S_F2H ",b \n"

#define uECC_P18_SHA_RESTORE_FSRS \
    "movf " uECC_P18_S_F0L ",w,b \n" "movwf fsr0l,c \n" \
    "movf " uECC_P18_S_F0H ",w,b \n" "movwf fsr0h,c \n" \
    "movf " uECC_P18_S_F1L ",w,b \n" "movwf fsr1l,c \n" \
    "movf " uECC_P18_S_F1H ",w,b \n" "movwf fsr1h,c \n" \
    "movf " uECC_P18_S_F2L ",w,b \n" "movwf fsr2l,c \n" \
    "movf " uECC_P18_S_F2H ",w,b \n" "movwf fsr2h,c \n"

/* Point FSRn at byte offset (in W) within uECC_pic18_sha_s (assumes FSRnH already set). */
#define uECC_P18_SET_F(n) \
    "addlw low(_uECC_pic18_sha_s) \n" \
    "movwf fsr" #n "l,c \n"

/* Point FSRn at fixed offset off within uECC_pic18_sha_s (assumes FSRnH already set). */
#define uECC_P18_SET_F_IMM(n, off) \
    "movlw low(_uECC_pic18_sha_s+" off ") \n" \
    "movwf fsr" #n "l,c \n"

/* Point FSRn at v[(head + delta) & mask] where V_BASE and mask are strings. */
#define uECC_P18_SET_V(n, delta, mask) \
    "movf " uECC_P18_S_HEAD ",w,b \n" \
    "addlw " delta " \n" \
    "andlw " mask " \n" \
    "addlw low(_uECC_pic18_sha_s+" uECC_P18_S_V_BASE ") \n" \
    "movwf fsr" #n "l,c \n"

/* ============================================================================
   PIC18 SHA-512 Compression (single 216-byte bank, 100% CT, full scratch wipe)
   ============================================================================ */

#if uECC_NEED_BUILTIN_SHA512

#define uECC_P18_S512_SET_W(n, rnd_delta) \
    "movf " uECC_P18_S_RND ",w,b \n" \
    "addlw " rnd_delta " \n" \
    "andlw 15 \n" \
    "rlncf wreg,w,c \n" \
    "rlncf wreg,w,c \n" \
    "rlncf wreg,w,c \n" \
    uECC_P18_SET_F(n)

#define uECC_P18_S512_CH_BYTE(t1b) \
    "movf postinc1,w,c \n" \
    "xorwf indf2,w,c \n" \
    "andwf postinc0,w,c \n" \
    "xorwf postinc2,w,c \n" \
    "addwfc " t1b ",f,b \n"

#define uECC_P18_S512_MAJ_BYTE(t1b) \
    "movf indf1,w,c \n" \
    "xorwf postinc2,w,c \n" \
    "movwf " uECC_P18_S_TMP0 ",b \n" \
    "movf indf1,w,c \n" \
    "xorwf postinc0,w,c \n" \
    "andwf " uECC_P18_S_TMP0 ",w,b \n" \
    "xorwf postinc1,w,c \n" \
    "addwfc " t1b ",f,b \n"

static void pic18_sha512_compress(void *state_ptr,
                                  const uint8_t block[128],
                                  const void *k_tbl_ptr) {
    const uint8_t *k_rom = (const uint8_t *)k_tbl_ptr;
    typedef char uECC_p18_s512_kptr_chk[(sizeof(k_rom) == 2) ? 1 : -1];
    (void)sizeof(uECC_p18_s512_kptr_chk);
    __asm(uECC_P18_SHA_ENTER);
    uECC_pic18_sha_s.st = (uint16_t)state_ptr;
    uECC_pic18_sha_s.blk = (uint16_t)block;
    uECC_pic18_sha_s.ktbl = (uint16_t)k_rom;
    uECC_pic18_sha_s.rnd = k_rom[0]; /* inform XC8 of TBLPTR/TABLAT use */
    uECC_P18_SHA_USES_REGS();
    __asm(
        uECC_P18_SHA_BANKSEL
        uECC_P18_SHA_SAVE_FSRS

        /* Load TBLPTR = k_tbl (__mediumconst). */
        "global __mediumconst \n"
        "movf " uECC_P18_S_KL ",w,b \n"
        "movwf tblptrl,c \n"
        "movf " uECC_P18_S_KH ",w,b \n"
        "movwf tblptrh,c \n"
        "movlw low highword(__mediumconst) \n"
        "movwf tblptru,c \n"

        /* Load 16 big-endian 64-bit words from block[128] into w[0..127] (little-endian). */
        "movf " uECC_P18_S_BLKL ",w,b \n" "movwf fsr1l,c \n"
        "movf " uECC_P18_S_BLKH ",w,b \n" "movwf fsr1h,c \n"
        "movlw high(_uECC_pic18_sha_s) \n" "movwf fsr0h,c \n"
        "movlw low(_uECC_pic18_sha_s) \n"  "movwf fsr0l,c \n"
        "movlw 16 \n" "movwf " uECC_P18_S_RND ",b \n"
        "uecc_p18_s512_ldw: \n"
        "movlw 7 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_ldw_b: \n"
        "movf " uECC_P18_S_CNT ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf postinc0,c \n"
        "decf " uECC_P18_S_CNT ",f,b \n"
        "bnn uecc_p18_s512_ldw_b \n"
        "movlw 8 \n"
        "addwf fsr1l,f,c \n"
        "movlw 0 \n"
        "addwfc fsr1h,f,c \n"
        "decfsz " uECC_P18_S_RND ",f,b \n"
        "bra uecc_p18_s512_ldw \n"

        /* Copy state[0..63] -> v[0..63]. */
        "movf " uECC_P18_S_STL ",w,b \n" "movwf fsr1l,c \n"
        "movf " uECC_P18_S_STH ",w,b \n" "movwf fsr1h,c \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_V_BASE)
        "movlw 64 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_cpv: \n"
        "movf postinc1,w,c \n"
        "movwf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_cpv \n"

        /* Pin FSR0H, FSR1H, FSR2H to _uECC_pic18_sha_s bank for all 80 rounds. */
        "movlw high(_uECC_pic18_sha_s) \n"
        "movwf fsr0h,c \n"
        "movwf fsr1h,c \n"
        "movwf fsr2h,c \n"
        "clrf " uECC_P18_S_RND ",b \n"
        "clrf " uECC_P18_S_HEAD ",b \n"

        /* ==================== Main 80-round loop ==================== */
        "uecc_p18_s512_round: \n"
        "movlw 16 \n"
        "subwf " uECC_P18_S_RND ",w,b \n"
        "bnc uecc_p18_s512_nosched \n"

        /* Message schedule: w[i&15] += s0(w[(i-15)&15]) + w[(i-7)&15] + s1(w[(i-2)&15]) */
        /* t1 = s0(w[(i-15)&15]) = ROTR(1) ^ ROTR(8) ^ SHR(7) */
        "rcall uecc_p18_s512_clrt1 \n"
        uECC_P18_S512_SET_W(1, "1")               /* (i + 1) & 15 == (i - 15) & 15 */
        "movlw 0 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 1 \n" "rcall uecc_p18_s512_rotr \n" /* ROTR(1) */
        "movlw 1 \n" "rcall uecc_p18_s512_rot8 \n" /* ROTR(8) */
        "movlw 1 \n" "rcall uecc_p18_s512_shrl \n" /* SHR(7): lsh=1 */
        uECC_P18_S512_SET_W(0, "0")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s512_add64 \n"             /* w[idx] += s0 */

        uECC_P18_S512_SET_W(0, "0")
        uECC_P18_S512_SET_W(1, "9")                /* (i + 9) & 15 == (i - 7) & 15 */
        "rcall uecc_p18_s512_add64 \n"             /* w[idx] += w[(i-7)&15] */

        /* t1 = s1(w[(i-2)&15]) = ROTR(19) ^ ROTR(61) ^ SHR(6) */
        "rcall uecc_p18_s512_clrt1 \n"
        uECC_P18_S512_SET_W(1, "14")               /* (i + 14) & 15 == (i - 2) & 15 */
        "movlw 2 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 3 \n" "rcall uecc_p18_s512_rotr \n" /* ROTR(19): by=2, rsh=3 */
        "movlw 7 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 3 \n" "rcall uecc_p18_s512_rotl \n" /* ROTR(61): by=7, lsh=3 */
        "movlw 2 \n" "rcall uecc_p18_s512_shrl \n" /* SHR(6): lsh=2 */
        uECC_P18_S512_SET_W(0, "0")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s512_add64 \n"             /* w[idx] += s1 */

        "uecc_p18_s512_nosched: \n"

        /* t1 = S1(e) = ROTR(14) ^ ROTR(18) ^ ROTR(41) */
        "rcall uecc_p18_s512_clrt1 \n"
        uECC_P18_SET_V(1, "32", "56")              /* FSR1 = &v[e] */
        "movlw 1 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s512_rotl \n" /* ROTR(14): by=1, lsh=2 */
        "movlw 2 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s512_rotr \n" /* ROTR(18): by=2, rsh=2 */
        "movlw 5 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 1 \n" "rcall uecc_p18_s512_rotr \n" /* ROTR(41): by=5, rsh=1 */

        /* t1 += v[h] */
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        uECC_P18_SET_V(1, "56", "56")
        "rcall uecc_p18_s512_add64 \n"

        /* t1 += Ch(e, f, g) (inlined 8-byte carry chain into fixed t1[0..7]). */
        uECC_P18_SET_V(0, "32", "56")              /* e */
        uECC_P18_SET_V(1, "40", "56")              /* f */
        uECC_P18_SET_V(2, "48", "56")              /* g */
        "bcf status,0,c \n"
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_0)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_1)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_2)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_3)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_4)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_5)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_6)
        uECC_P18_S512_CH_BYTE(uECC_P18_S_T1_7)

        /* t1 += K[i] (via TBLRD*+, auto-advances TBLPTR by 8 bytes). */
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "bcf status,0,c \n"
        "uecc_p18_s512_addk: \n"
        "tblrd*+ \n"
        "movf tablat,w,c \n"
        "addwfc postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_addk \n"

        /* t1 += w[idx] */
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        uECC_P18_S512_SET_W(1, "0")
        "rcall uecc_p18_s512_add64 \n"

        /* v[d] += t1; v[h] = t1 */
        uECC_P18_SET_V(0, "24", "56")              /* d */
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s512_add64 \n"

        uECC_P18_SET_V(0, "56", "56")              /* h (now holds t1) */
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_cph: \n"
        "movf postinc1,w,c \n"
        "movwf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_cph \n"

        /* t1 = S0(a) = ROTR(28) ^ ROTR(34) ^ ROTR(39) */
        "rcall uecc_p18_s512_clrt1 \n"
        uECC_P18_SET_V(1, "0", "56")               /* a */
        "rcall uecc_p18_s512_rot28 \n"             /* ROTR(28) via 1-cycle swapf */
        "movlw 4 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s512_rotr \n" /* ROTR(34): by=4, rsh=2 */
        "movlw 4 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 1 \n" "rcall uecc_p18_s512_rotl \n" /* ROTR(39): by=4, lsh=1 */

        /* t1 += Maj(a, b, c) */
        uECC_P18_SET_V(0, "0", "56")               /* a */
        uECC_P18_SET_V(1, "8", "56")               /* b */
        uECC_P18_SET_V(2, "16", "56")              /* c */
        "bcf status,0,c \n"
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_0)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_1)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_2)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_3)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_4)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_5)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_6)
        uECC_P18_S512_MAJ_BYTE(uECC_P18_S_T1_7)

        /* v[h] += t1 (new a = t1_old + t2), then head = (head - 8) & 56. */
        uECC_P18_SET_V(0, "56", "56")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s512_add64 \n"

        "movf " uECC_P18_S_HEAD ",w,b \n"
        "addlw 56 \n"
        "andlw 56 \n"
        "movwf " uECC_P18_S_HEAD ",b \n"

        "incf " uECC_P18_S_RND ",f,b \n"
        "movlw 80 \n"
        "cpfseq " uECC_P18_S_RND ",b \n"
        "bra uecc_p18_s512_round \n"

        /* Add v[0..63] into state[0..63] (8 x 64-bit adds; head == 0 after 80 rounds). */
        "movf " uECC_P18_S_STL ",w,b \n" "movwf fsr0l,c \n"
        "movf " uECC_P18_S_STH ",w,b \n" "movwf fsr0h,c \n"
        uECC_P18_SET_F_IMM(1, uECC_P18_S_V_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_RND ",b \n"
        "uecc_p18_s512_fin: \n"
        "rcall uecc_p18_s512_add64 \n"
        "decfsz " uECC_P18_S_RND ",f,b \n"
        "bra uecc_p18_s512_fin \n"

        /* Wipe W[128], v[64], t1[8], and tmp0..3 (206 bytes) before returning. */
        "movlw high(_uECC_pic18_sha_s) \n" "movwf fsr0h,c \n"
        "movlw low(_uECC_pic18_sha_s) \n"  "movwf fsr0l,c \n"
        "movlw 206 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_wipe: \n"
        "clrf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_wipe \n"
        "bra uecc_p18_s512_exit \n"

        /* ---------- Internal 64-bit subroutines (1-level rcall) ---------- */

        /* Zero t1[0..7]. */
        "uecc_p18_s512_clrt1: \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_clrt1_l: \n"
        "clrf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_clrt1_l \n"
        uECC_PIC18_RETURN

        /* 64-bit add: *FSR0++ += *FSR1++ (8 bytes). */
        "uecc_p18_s512_add64: \n"
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "bcf status,0,c \n"
        "uecc_p18_s512_add64_l: \n"
        "movf postinc1,w,c \n"
        "addwfc postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_add64_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= ROTR(src@FSR1, by=W * 8) (whole-byte rotation). */
        "uecc_p18_s512_rot8: \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_rot8_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "xorwf postinc0,f,c \n"
        "incf " uECC_P18_S_TMP2 ",w,b \n"
        "andlw 7 \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_rot8_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= ROTR(src@FSR1, 28) via 1-cycle swapf. */
        "uecc_p18_s512_rot28: \n"
        "movlw 3 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_rot28_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "swapf plusw1,w,c \n"
        "andlw 0Fh \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",w,b \n"
        "andlw 7 \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        "swapf plusw1,w,c \n"
        "andlw 0F0h \n"
        "iorwf " uECC_P18_S_TMP0 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_rot28_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= ROTR(src@FSR1, 8*TMP2 + W) for W in 1..3. */
        "uecc_p18_s512_rotr: \n"
        "movwf " uECC_P18_S_TMP3 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_rotr_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",w,b \n"
        "andlw 7 \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP1 ",b \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s512_rotr_s: \n"
        "rrcf " uECC_P18_S_TMP1 ",f,b \n"
        "rrcf " uECC_P18_S_TMP0 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s512_rotr_s \n"
        "movf " uECC_P18_S_TMP0 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_rotr_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= ROTR(src@FSR1, 8*TMP2 + (8 - W)) via W left shifts (W in 1..3). */
        "uecc_p18_s512_rotl: \n"
        "movwf " uECC_P18_S_TMP3 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_rotl_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",w,b \n"
        "andlw 7 \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP1 ",b \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s512_rotl_s: \n"
        "rlcf " uECC_P18_S_TMP0 ",f,b \n"
        "rlcf " uECC_P18_S_TMP1 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s512_rotl_s \n"
        "movf " uECC_P18_S_TMP1 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_rotl_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= SHR(src@FSR1, 8 - W) via W left shifts (W in 1..2 -> SHR 7 or 6). */
        "uecc_p18_s512_shrl: \n"
        "movwf " uECC_P18_S_TMP3 ",b \n"
        "clrf " uECC_P18_S_TMP2 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 7 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s512_shrl_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",f,b \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP1 ",b \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s512_shrl_s: \n"
        "rlcf " uECC_P18_S_TMP0 ",f,b \n"
        "rlcf " uECC_P18_S_TMP1 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s512_shrl_s \n"
        "movf " uECC_P18_S_TMP1 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s512_shrl_l \n"
        /* Top byte j == 7: (0 : src[7]) << W -> high byte. */
        "movlw 7 \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "clrf " uECC_P18_S_TMP1 ",b \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s512_shrl_top: \n"
        "rlcf " uECC_P18_S_TMP0 ",f,b \n"
        "rlcf " uECC_P18_S_TMP1 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s512_shrl_top \n"
        "movf " uECC_P18_S_TMP1 ",w,b \n"
        "xorwf postinc0,f,c \n"
        uECC_PIC18_RETURN

        "uecc_p18_s512_exit: \n"
        uECC_P18_SHA_RESTORE_FSRS
        uECC_P18_SHA_LEAVE
    );
}

#undef uECC_P18_S512_SET_W
#undef uECC_P18_S512_CH_BYTE
#undef uECC_P18_S512_MAJ_BYTE

#define asm_sha512_compress 1
#define uECC_EMBEDDED_SHA512_COMPRESS pic18_sha512_compress

#endif /* uECC_NEED_BUILTIN_SHA512 */

/* ============================================================================
   PIC18 SHA-256 Compression (shares uECC_pic18_sha_s bank, 100% CT, full wipe)
   ============================================================================ */

#if uECC_SUPPORTS_SHA256

#define uECC_P18_S256_SET_W(n, rnd_delta) \
    "movf " uECC_P18_S_RND ",w,b \n" \
    "addlw " rnd_delta " \n" \
    "andlw 15 \n" \
    "rlncf wreg,w,c \n" \
    "rlncf wreg,w,c \n" \
    uECC_P18_SET_F(n)

#define uECC_P18_S256_CH_BYTE(t1b) \
    "movf postinc1,w,c \n" \
    "xorwf indf2,w,c \n" \
    "andwf postinc0,w,c \n" \
    "xorwf postinc2,w,c \n" \
    "addwfc " t1b ",f,b \n"

#define uECC_P18_S256_MAJ_BYTE(t1b) \
    "movf indf1,w,c \n" \
    "xorwf postinc2,w,c \n" \
    "movwf " uECC_P18_S_TMP0 ",b \n" \
    "movf indf1,w,c \n" \
    "xorwf postinc0,w,c \n" \
    "andwf " uECC_P18_S_TMP0 ",w,b \n" \
    "xorwf postinc1,w,c \n" \
    "addwfc " t1b ",f,b \n"

static void pic18_sha256_compress(uint32_t state[8],
                                  const uint8_t block[64],
                                  const uint32_t k_tbl[64]) {
    const uint8_t *k_rom = (const uint8_t *)k_tbl;
    typedef char uECC_p18_s256_kptr_chk[(sizeof(k_rom) == 2) ? 1 : -1];
    (void)sizeof(uECC_p18_s256_kptr_chk);
    __asm(uECC_P18_SHA_ENTER);
    uECC_pic18_sha_s.st = (uint16_t)state;
    uECC_pic18_sha_s.blk = (uint16_t)block;
    uECC_pic18_sha_s.ktbl = (uint16_t)k_rom;
    uECC_pic18_sha_s.rnd = k_rom[0]; /* inform XC8 of TBLPTR/TABLAT use */
    uECC_P18_SHA_USES_REGS();
    __asm(
        uECC_P18_SHA_BANKSEL
        uECC_P18_SHA_SAVE_FSRS

        "global __mediumconst \n"
        "movf " uECC_P18_S_KL ",w,b \n"
        "movwf tblptrl,c \n"
        "movf " uECC_P18_S_KH ",w,b \n"
        "movwf tblptrh,c \n"
        "movlw low highword(__mediumconst) \n"
        "movwf tblptru,c \n"

        /* Load 16 big-endian 32-bit words from block[64] into w[0..63] (little-endian). */
        "movf " uECC_P18_S_BLKL ",w,b \n" "movwf fsr1l,c \n"
        "movf " uECC_P18_S_BLKH ",w,b \n" "movwf fsr1h,c \n"
        "movlw high(_uECC_pic18_sha_s) \n" "movwf fsr0h,c \n"
        "movlw low(_uECC_pic18_sha_s) \n"  "movwf fsr0l,c \n"
        "movlw 16 \n" "movwf " uECC_P18_S_RND ",b \n"
        "uecc_p18_s256_ldw: \n"
        "movlw 3 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_ldw_b: \n"
        "movf " uECC_P18_S_CNT ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf postinc0,c \n"
        "decf " uECC_P18_S_CNT ",f,b \n"
        "bnn uecc_p18_s256_ldw_b \n"
        "movlw 4 \n"
        "addwf fsr1l,f,c \n"
        "movlw 0 \n"
        "addwfc fsr1h,f,c \n"
        "decfsz " uECC_P18_S_RND ",f,b \n"
        "bra uecc_p18_s256_ldw \n"

        /* Copy state[0..31] -> v[0..31]. */
        "movf " uECC_P18_S_STL ",w,b \n" "movwf fsr1l,c \n"
        "movf " uECC_P18_S_STH ",w,b \n" "movwf fsr1h,c \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_V_BASE)
        "movlw 32 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_cpv: \n"
        "movf postinc1,w,c \n"
        "movwf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_cpv \n"

        "movlw high(_uECC_pic18_sha_s) \n"
        "movwf fsr0h,c \n"
        "movwf fsr1h,c \n"
        "movwf fsr2h,c \n"
        "clrf " uECC_P18_S_RND ",b \n"
        "clrf " uECC_P18_S_HEAD ",b \n"

        /* ==================== Main 64-round loop ==================== */
        "uecc_p18_s256_round: \n"
        "movlw 16 \n"
        "subwf " uECC_P18_S_RND ",w,b \n"
        "bnc uecc_p18_s256_nosched \n"

        /* t1 = s0(w[(i-15)&15]) = ROTR(7) ^ ROTR(18) ^ SHR(3) */
        "rcall uecc_p18_s256_clrt1 \n"
        uECC_P18_S256_SET_W(1, "1")
        "movlw 0 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 1 \n" "rcall uecc_p18_s256_rotl \n" /* ROTR(7): by=0, lsh=1 */
        "movlw 2 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s256_rotr \n" /* ROTR(18): by=2, rsh=2 */
        "movlw 0 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 3 \n" "rcall uecc_p18_s256_shrr \n" /* SHR(3): by=0, rsh=3 */
        uECC_P18_S256_SET_W(0, "0")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s256_add32 \n"

        uECC_P18_S256_SET_W(0, "0")
        uECC_P18_S256_SET_W(1, "9")
        "rcall uecc_p18_s256_add32 \n"

        /* t1 = s1(w[(i-2)&15]) = ROTR(17) ^ ROTR(19) ^ SHR(10) */
        "rcall uecc_p18_s256_clrt1 \n"
        uECC_P18_S256_SET_W(1, "14")
        "movlw 2 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 1 \n" "rcall uecc_p18_s256_rotr \n" /* ROTR(17): by=2, rsh=1 */
        "movlw 2 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 3 \n" "rcall uecc_p18_s256_rotr \n" /* ROTR(19): by=2, rsh=3 */
        "movlw 1 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s256_shrr \n" /* SHR(10): by=1, rsh=2 */
        uECC_P18_S256_SET_W(0, "0")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s256_add32 \n"

        "uecc_p18_s256_nosched: \n"

        /* t1 = S1(e) = ROTR(6) ^ ROTR(11) ^ ROTR(25) */
        "rcall uecc_p18_s256_clrt1 \n"
        uECC_P18_SET_V(1, "16", "28")              /* e */
        "movlw 0 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s256_rotl \n" /* ROTR(6): by=0, lsh=2 */
        "movlw 1 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 3 \n" "rcall uecc_p18_s256_rotr \n" /* ROTR(11): by=1, rsh=3 */
        "movlw 3 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 1 \n" "rcall uecc_p18_s256_rotr \n" /* ROTR(25): by=3, rsh=1 */

        /* t1 += v[h] */
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        uECC_P18_SET_V(1, "28", "28")
        "rcall uecc_p18_s256_add32 \n"

        /* t1 += Ch(e, f, g) */
        uECC_P18_SET_V(0, "16", "28")              /* e */
        uECC_P18_SET_V(1, "20", "28")              /* f */
        uECC_P18_SET_V(2, "24", "28")              /* g */
        "bcf status,0,c \n"
        uECC_P18_S256_CH_BYTE(uECC_P18_S_T1_0)
        uECC_P18_S256_CH_BYTE(uECC_P18_S_T1_1)
        uECC_P18_S256_CH_BYTE(uECC_P18_S_T1_2)
        uECC_P18_S256_CH_BYTE(uECC_P18_S_T1_3)

        /* t1 += K[i] */
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 4 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "bcf status,0,c \n"
        "uecc_p18_s256_addk: \n"
        "tblrd*+ \n"
        "movf tablat,w,c \n"
        "addwfc postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_addk \n"

        /* t1 += w[idx] */
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        uECC_P18_S256_SET_W(1, "0")
        "rcall uecc_p18_s256_add32 \n"

        /* v[d] += t1; v[h] = t1 */
        uECC_P18_SET_V(0, "12", "28")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s256_add32 \n"

        uECC_P18_SET_V(0, "28", "28")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "movlw 4 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_cph: \n"
        "movf postinc1,w,c \n"
        "movwf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_cph \n"

        /* t1 = S0(a) = ROTR(2) ^ ROTR(13) ^ ROTR(22) */
        "rcall uecc_p18_s256_clrt1 \n"
        uECC_P18_SET_V(1, "0", "28")
        "movlw 0 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s256_rotr \n" /* ROTR(2): by=0, rsh=2 */
        "movlw 1 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 3 \n" "rcall uecc_p18_s256_rotl \n" /* ROTR(13): by=1, lsh=3 */
        "movlw 2 \n" "movwf " uECC_P18_S_TMP2 ",b \n"
        "movlw 2 \n" "rcall uecc_p18_s256_rotl \n" /* ROTR(22): by=2, lsh=2 */

        /* t1 += Maj(a, b, c) */
        uECC_P18_SET_V(0, "0", "28")
        uECC_P18_SET_V(1, "4", "28")
        uECC_P18_SET_V(2, "8", "28")
        "bcf status,0,c \n"
        uECC_P18_S256_MAJ_BYTE(uECC_P18_S_T1_0)
        uECC_P18_S256_MAJ_BYTE(uECC_P18_S_T1_1)
        uECC_P18_S256_MAJ_BYTE(uECC_P18_S_T1_2)
        uECC_P18_S256_MAJ_BYTE(uECC_P18_S_T1_3)

        /* v[h] += t1; head = (head - 4) & 28. */
        uECC_P18_SET_V(0, "28", "28")
        uECC_P18_SET_F_IMM(1, uECC_P18_S_T1_BASE)
        "rcall uecc_p18_s256_add32 \n"

        "movf " uECC_P18_S_HEAD ",w,b \n"
        "addlw 28 \n"
        "andlw 28 \n"
        "movwf " uECC_P18_S_HEAD ",b \n"

        "incf " uECC_P18_S_RND ",f,b \n"
        "movlw 64 \n"
        "cpfseq " uECC_P18_S_RND ",b \n"
        "bra uecc_p18_s256_round \n"

        /* Add v[0..31] into state[0..31] (8 x 32-bit adds; head == 0 after 64 rounds). */
        "movf " uECC_P18_S_STL ",w,b \n" "movwf fsr0l,c \n"
        "movf " uECC_P18_S_STH ",w,b \n" "movwf fsr0h,c \n"
        uECC_P18_SET_F_IMM(1, uECC_P18_S_V_BASE)
        "movlw 8 \n" "movwf " uECC_P18_S_RND ",b \n"
        "uecc_p18_s256_fin: \n"
        "rcall uecc_p18_s256_add32 \n"
        "decfsz " uECC_P18_S_RND ",f,b \n"
        "bra uecc_p18_s256_fin \n"

        /* Wipe W[64], v[32], t1[4], and tmp0..3 before returning. */
        "movlw high(_uECC_pic18_sha_s) \n" "movwf fsr0h,c \n"
        "movlw low(_uECC_pic18_sha_s) \n"  "movwf fsr0l,c \n"
        "movlw 64 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_wipe1: \n"
        "clrf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_wipe1 \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_V_BASE)
        "movlw 32 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_wipe2: \n"
        "clrf postinc0,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_wipe2 \n"
        "clrf " uECC_P18_S_T1_0 ",b \n"
        "clrf " uECC_P18_S_T1_1 ",b \n"
        "clrf " uECC_P18_S_T1_2 ",b \n"
        "clrf " uECC_P18_S_T1_3 ",b \n"
        "clrf " uECC_P18_S_TMP0 ",b \n"
        "clrf " uECC_P18_S_TMP1 ",b \n"
        "clrf " uECC_P18_S_TMP2 ",b \n"
        "clrf " uECC_P18_S_TMP3 ",b \n"
        "bra uecc_p18_s256_exit \n"

        /* ---------- Internal 32-bit subroutines (1-level rcall) ---------- */

        "uecc_p18_s256_clrt1: \n"
        "clrf " uECC_P18_S_T1_0 ",b \n"
        "clrf " uECC_P18_S_T1_1 ",b \n"
        "clrf " uECC_P18_S_T1_2 ",b \n"
        "clrf " uECC_P18_S_T1_3 ",b \n"
        uECC_PIC18_RETURN

        "uecc_p18_s256_add32: \n"
        "movlw 4 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "bcf status,0,c \n"
        "uecc_p18_s256_add32_l: \n"
        "movf postinc1,w,c \n"
        "addwfc postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_add32_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= ROTR32(src@FSR1, 8*TMP2 + W) for W in 1..3. */
        "uecc_p18_s256_rotr: \n"
        "movwf " uECC_P18_S_TMP3 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 4 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_rotr_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",w,b \n"
        "andlw 3 \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP1 ",b \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s256_rotr_s: \n"
        "rrcf " uECC_P18_S_TMP1 ",f,b \n"
        "rrcf " uECC_P18_S_TMP0 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s256_rotr_s \n"
        "movf " uECC_P18_S_TMP0 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_rotr_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= ROTR32(src@FSR1, 8*TMP2 + (8 - W)) via W left shifts (W in 1..3). */
        "uecc_p18_s256_rotl: \n"
        "movwf " uECC_P18_S_TMP3 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movlw 4 \n" "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_rotl_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",w,b \n"
        "andlw 3 \n"
        "movwf " uECC_P18_S_TMP2 ",b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP1 ",b \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s256_rotl_s: \n"
        "rlcf " uECC_P18_S_TMP0 ",f,b \n"
        "rlcf " uECC_P18_S_TMP1 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s256_rotl_s \n"
        "movf " uECC_P18_S_TMP1 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_rotl_l \n"
        uECC_PIC18_RETURN

        /* t1 ^= SHR32(src@FSR1, 8*TMP2 + W) for TMP2 in {0, 1}, W in 1..3.
           Active output bytes are 0..(3 - TMP2): for each byte k = TMP2..3,
           lo = src[k], hi = (k < 3 ? src[k + 1] : 0), shifted right W bits. */
        "uecc_p18_s256_shrr: \n"
        "movwf " uECC_P18_S_TMP3 ",b \n"
        uECC_P18_SET_F_IMM(0, uECC_P18_S_T1_BASE)
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "sublw 4 \n"                              /* count = 4 - by (3 or 4) */
        "movwf " uECC_P18_S_CNT ",b \n"
        "uecc_p18_s256_shrr_l: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP0 ",b \n"
        "incf " uECC_P18_S_TMP2 ",f,b \n"
        "clrf " uECC_P18_S_TMP1 ",b \n"
        "movlw 4 \n"
        "cpfseq " uECC_P18_S_TMP2 ",b \n"         /* public index check: 0 when k+1 == 4 */
        "bra uecc_p18_s256_shrr_hi \n"
        "bra uecc_p18_s256_shrr_go \n"
        "uecc_p18_s256_shrr_hi: \n"
        "movf " uECC_P18_S_TMP2 ",w,b \n"
        "movf plusw1,w,c \n"
        "movwf " uECC_P18_S_TMP1 ",b \n"
        "uecc_p18_s256_shrr_go: \n"
        "movf " uECC_P18_S_TMP3 ",w,b \n"
        "uecc_p18_s256_shrr_s: \n"
        "bcf status,0,c \n"
        "rrcf " uECC_P18_S_TMP1 ",f,b \n"
        "rrcf " uECC_P18_S_TMP0 ",f,b \n"
        "decfsz wreg,w,c \n"
        "bra uecc_p18_s256_shrr_s \n"
        "movf " uECC_P18_S_TMP0 ",w,b \n"
        "xorwf postinc0,f,c \n"
        "decfsz " uECC_P18_S_CNT ",f,b \n"
        "bra uecc_p18_s256_shrr_l \n"
        uECC_PIC18_RETURN

        "uecc_p18_s256_exit: \n"
        uECC_P18_SHA_RESTORE_FSRS
        uECC_P18_SHA_LEAVE
    );
}

#undef uECC_P18_S256_SET_W
#undef uECC_P18_S256_CH_BYTE
#undef uECC_P18_S256_MAJ_BYTE

#define asm_sha256_compress 1
#define uECC_EMBEDDED_SHA256_COMPRESS pic18_sha256_compress

#endif /* uECC_SUPPORTS_SHA256 */

#undef uECC_P18_SHA_W_SZ
#undef uECC_P18_SHA_V_SZ
#undef uECC_P18_SHA_T1_SZ
#undef uECC_P18_SHA_TOT_SZ
#undef uECC_P18_SHA_TOT_STR
#undef uECC_P18_S
#undef uECC_P18_S_T1_0
#undef uECC_P18_S_T1_1
#undef uECC_P18_S_T1_2
#undef uECC_P18_S_T1_3
#if uECC_NEED_BUILTIN_SHA512
#undef uECC_P18_S_T1_4
#undef uECC_P18_S_T1_5
#undef uECC_P18_S_T1_6
#undef uECC_P18_S_T1_7
#endif
#undef uECC_P18_S_STL
#undef uECC_P18_S_STH
#undef uECC_P18_S_BLKL
#undef uECC_P18_S_BLKH
#undef uECC_P18_S_TMP0
#undef uECC_P18_S_TMP1
#undef uECC_P18_S_KL
#undef uECC_P18_S_KH
#undef uECC_P18_S_TMP2
#undef uECC_P18_S_TMP3
#undef uECC_P18_S_BSR
#undef uECC_P18_S_F0L
#undef uECC_P18_S_F0H
#undef uECC_P18_S_F1L
#undef uECC_P18_S_F1H
#undef uECC_P18_S_F2L
#undef uECC_P18_S_F2H
#undef uECC_P18_S_RND
#undef uECC_P18_S_HEAD
#undef uECC_P18_S_CNT
#undef uECC_P18_S_V_BASE
#undef uECC_P18_S_T1_BASE
#undef uECC_P18_SHA_BANKSEL
#undef uECC_P18_SHA_ENTER
#undef uECC_P18_SHA_LEAVE
#undef uECC_P18_SHA_USES_REGS
#undef uECC_P18_SHA_SAVE_FSRS
#undef uECC_P18_SHA_RESTORE_FSRS
#undef uECC_P18_SET_F
#undef uECC_P18_SET_F_IMM
#undef uECC_P18_SET_V

#endif /* uECC_pic18 && uECC_EMBEDDED_SHA_ASM */

#endif /* _UECC_ASM_PIC18_SHA_H_ */
