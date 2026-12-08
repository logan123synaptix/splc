/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Embedded AVR (avr-gcc & clang --target=avr compatible) byte-level constant-time
   SHA-256 & SHA-512 compression kernels.
   - Uses only caller-saved registers (r0, r18..r25, X=r26:r27, Z=r30:r31); never
     clobbers frame pointer Y (r28:r29) or zero register r1.
   - Only passes 8-bit/16-bit operands to inline asm (Clang AVR & avr-gcc safe).
   - Reads PROGMEM K tables directly via lpm (supports both __AVR_HAVE_LPMX__ and
     classic lpm into r0 + adiw Z, 1).
   - Circular working-state indexing (zero 8-word shift copy per round), minimal
     1..4-bit bst/ror/bld and bst/lsl/rol/bld chains, strictly constant-time, and
     wipes all stack scratch (W[16], v[8], temporaries) before returning. */

#ifndef _UECC_ASM_AVR_SHA_H_
#define _UECC_ASM_AVR_SHA_H_

#if (uECC_PLATFORM == uECC_avr) && uECC_HAVE_GNU_ASM && uECC_EMBEDDED_SHA_ASM && \
    (uECC_OPTIMIZATION_LEVEL >= 1)

/* ============================================================================
   AVR SHA-256 Compression (4-byte register-resident rotates + PROGMEM lpm)
   ============================================================================ */

#if uECC_SUPPORTS_SHA256

#define AVR_R1_32 \
    "bst  r18, 0 \n\t" \
    "ror  r21 \n\t" "ror  r20 \n\t" "ror  r19 \n\t" "ror  r18 \n\t" \
    "bld  r21, 7 \n\t"

#define AVR_L1_32 \
    "bst  r21, 7 \n\t" \
    "lsl  r18 \n\t" "rol  r19 \n\t" "rol  r20 \n\t" "rol  r21 \n\t" \
    "bld  r18, 0 \n\t"

#define AVR_S1_32 \
    "lsr  r21 \n\t" "ror  r20 \n\t" "ror  r19 \n\t" "ror  r18 \n\t"

#define AVR_LD4_ROT(o0, o1, o2, o3) \
    "ldd  r18, Z+" #o0 " \n\t" \
    "ldd  r19, Z+" #o1 " \n\t" \
    "ldd  r20, Z+" #o2 " \n\t" \
    "ldd  r21, Z+" #o3 " \n\t"

#define AVR_ST4_X \
    "st   X+, r18 \n\t" "st   X+, r19 \n\t" "st   X+, r20 \n\t" "st   X+, r21 \n\t"

#define AVR_XOR4_X \
    "ld   r0, X \n\t" "eor  r18, r0 \n\t" "st   X+, r18 \n\t" \
    "ld   r0, X \n\t" "eor  r19, r0 \n\t" "st   X+, r19 \n\t" \
    "ld   r0, X \n\t" "eor  r20, r0 \n\t" "st   X+, r20 \n\t" \
    "ld   r0, X \n\t" "eor  r21, r0 \n\t" "st   X+, r21 \n\t"

uECC_CT_NOINLINE static void avr_sha256_add32(uint8_t dst[4], const uint8_t src[4]) {
    uint8_t *x = dst;
    const uint8_t *z = src;
    __asm__ volatile (
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "add  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "cc", "memory"
    );
}

uECC_CT_NOINLINE static void avr_sha256_add32_pgm(uint8_t dst[4], const uint8_t *kp) {
    uint8_t *x = dst;
    const uint8_t *z = kp;
#if defined(__AVR_HAVE_LPMX__)
    __asm__ volatile (
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "add  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "cc", "memory"
    );
#else
    /* Classic AVR lacks lpm r0, Z+; adiw r30, 1 overwrites SREG C, so preload
       all 4 PROGMEM bytes into caller-saved registers before the add/adc chain. */
    __asm__ volatile (
        "lpm  \n\t" "mov  r19, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r20, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r21, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t"
        "ld   r18, X \n\t" "add  r18, r19 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r20 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r21 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r0  \n\t" "st   X+, r18 \n\t"
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "cc", "memory"
    );
#endif
}

/* out = S1(e) = ROTR(6) ^ ROTR(11) ^ ROTR(25) */
uECC_CT_NOINLINE static void avr_sha256_S1(uint8_t out[4], const uint8_t e[4]) {
    uint8_t *x = out;
    const uint8_t *z = e;
    __asm__ volatile (
        AVR_LD4_ROT(3, 0, 1, 2)
        AVR_R1_32                                /* ROTR(25) */
        AVR_ST4_X
        "sbiw r26, 4 \n\t"
        AVR_LD4_ROT(1, 2, 3, 0)
        AVR_L1_32 AVR_L1_32                      /* ROTR(6) */
        AVR_XOR4_X
        "sbiw r26, 4 \n\t"
        AVR_LD4_ROT(1, 2, 3, 0)
        AVR_R1_32 AVR_R1_32 AVR_R1_32            /* ROTR(11) */
        AVR_XOR4_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "cc", "memory"
    );
}

/* out = S0(a) = ROTR(2) ^ ROTR(13) ^ ROTR(22) */
uECC_CT_NOINLINE static void avr_sha256_S0(uint8_t out[4], const uint8_t a[4]) {
    uint8_t *x = out;
    const uint8_t *z = a;
    __asm__ volatile (
        AVR_LD4_ROT(0, 1, 2, 3)
        AVR_R1_32 AVR_R1_32                      /* ROTR(2) */
        AVR_ST4_X
        "sbiw r26, 4 \n\t"
        AVR_LD4_ROT(2, 3, 0, 1)
        AVR_L1_32 AVR_L1_32 AVR_L1_32            /* ROTR(13) */
        AVR_XOR4_X
        "sbiw r26, 4 \n\t"
        AVR_LD4_ROT(3, 0, 1, 2)
        AVR_L1_32 AVR_L1_32                      /* ROTR(22) */
        AVR_XOR4_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "cc", "memory"
    );
}

/* out = s0(w) = ROTR(7) ^ ROTR(18) ^ SHR(3) */
uECC_CT_NOINLINE static void avr_sha256_s0(uint8_t out[4], const uint8_t w[4]) {
    uint8_t *x = out;
    const uint8_t *z = w;
    __asm__ volatile (
        AVR_LD4_ROT(1, 2, 3, 0)
        AVR_L1_32                                /* ROTR(7) */
        AVR_ST4_X
        "sbiw r26, 4 \n\t"
        AVR_LD4_ROT(2, 3, 0, 1)
        AVR_R1_32 AVR_R1_32                      /* ROTR(18) */
        AVR_XOR4_X
        "sbiw r26, 4 \n\t"
        AVR_LD4_ROT(0, 1, 2, 3)
        AVR_S1_32 AVR_S1_32 AVR_S1_32            /* SHR(3) */
        AVR_XOR4_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "cc", "memory"
    );
}

/* out = s1(w) = ROTR(17) ^ ROTR(19) ^ SHR(10) */
uECC_CT_NOINLINE static void avr_sha256_s1(uint8_t out[4], const uint8_t w[4]) {
    uint8_t *x = out;
    const uint8_t *z = w;
    __asm__ volatile (
        AVR_LD4_ROT(2, 3, 0, 1)
        AVR_R1_32                                /* ROTR(17) */
        AVR_ST4_X
        "sbiw r26, 4 \n\t"
        AVR_R1_32 AVR_R1_32                      /* ROTR(19) */
        AVR_XOR4_X
        "sbiw r26, 4 \n\t"
        "ldd  r18, Z+1 \n\t"
        "ldd  r19, Z+2 \n\t"
        "ldd  r20, Z+3 \n\t"
        "clr  r21 \n\t"
        AVR_S1_32 AVR_S1_32                      /* SHR(10) = SHR(SHR(8), 2) */
        AVR_XOR4_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "cc", "memory"
    );
}

uECC_CT_NOINLINE static void avr_sha256_compress(uint32_t state[8],
                                                 const uint8_t block[64],
                                                 const uint32_t k_tbl[64]) {
    uint8_t *st = (uint8_t *)state;
    const uint8_t *kp = (const uint8_t *)k_tbl;
    uint8_t w[16][4];
    uint8_t v[8][4];
    uint8_t t1[4], t2[4], tmp[4];
    uint8_t i, j;
    uint8_t head = 0u;

    for (i = 0; i < 16u; ++i) {
        const uint8_t *p = block + (unsigned)i * 4u;
        w[i][0] = p[3];
        w[i][1] = p[2];
        w[i][2] = p[1];
        w[i][3] = p[0];
    }
    for (i = 0; i < 32u; ++i) {
        (&v[0][0])[i] = st[i];
    }

    for (i = 0; i < 64u; ++i) {
        uint8_t idx = (uint8_t)(i & 15u);
        uint8_t ia = head;
        uint8_t ib = (uint8_t)((head + 1u) & 7u);
        uint8_t ic = (uint8_t)((head + 2u) & 7u);
        uint8_t id = (uint8_t)((head + 3u) & 7u);
        uint8_t ie = (uint8_t)((head + 4u) & 7u);
        uint8_t iff = (uint8_t)((head + 5u) & 7u);
        uint8_t ig = (uint8_t)((head + 6u) & 7u);
        uint8_t ih = (uint8_t)((head + 7u) & 7u);

        if (i >= 16u) {
            avr_sha256_s0(t1, w[(i + 1u) & 15u]);
            avr_sha256_s1(t2, w[(i + 14u) & 15u]);
            avr_sha256_add32(w[idx], t1);
            avr_sha256_add32(w[idx], w[(i + 9u) & 15u]);
            avr_sha256_add32(w[idx], t2);
        }

        avr_sha256_S1(t1, v[ie]);
        avr_sha256_add32(t1, v[ih]);
        for (j = 0; j < 4u; ++j) {
            tmp[j] = (uint8_t)(((v[iff][j] ^ v[ig][j]) & v[ie][j]) ^ v[ig][j]);
        }
        avr_sha256_add32(t1, tmp);
        avr_sha256_add32_pgm(t1, kp);
        kp += 4u;
        avr_sha256_add32(t1, w[idx]);

        avr_sha256_S0(t2, v[ia]);
        for (j = 0; j < 4u; ++j) {
            tmp[j] = (uint8_t)((v[ia][j] & (v[ib][j] | v[ic][j])) | (v[ib][j] & v[ic][j]));
        }
        avr_sha256_add32(t2, tmp);

        avr_sha256_add32(v[id], t1);
        for (j = 0; j < 4u; ++j) {
            v[ih][j] = t1[j];
        }
        avr_sha256_add32(v[ih], t2);
        head = ih;
    }

    for (i = 0; i < 8u; ++i) {
        avr_sha256_add32(st + (unsigned)i * 4u, v[i]);
    }

    {
        volatile uint8_t *p = &w[0][0];
        for (i = 0; i < 64u; ++i) {
            p[i] = 0;
        }
        p = &v[0][0];
        for (i = 0; i < 32u; ++i) {
            p[i] = 0;
        }
        for (j = 0; j < 4u; ++j) {
            ((volatile uint8_t *)t1)[j] = 0;
            ((volatile uint8_t *)t2)[j] = 0;
            ((volatile uint8_t *)tmp)[j] = 0;
        }
    }
}

#undef AVR_R1_32
#undef AVR_L1_32
#undef AVR_S1_32
#undef AVR_LD4_ROT
#undef AVR_ST4_X
#undef AVR_XOR4_X

#define asm_sha256_compress 1
#define uECC_EMBEDDED_SHA256_COMPRESS avr_sha256_compress

#endif /* uECC_SUPPORTS_SHA256 */

/* ============================================================================
   AVR SHA-512 Compression (8-byte register-resident rotates + PROGMEM lpm)
   ============================================================================ */

#if uECC_NEED_BUILTIN_SHA512

#define AVR_R1_64 \
    "bst  r18, 0 \n\t" \
    "ror  r25 \n\t" "ror  r24 \n\t" "ror  r23 \n\t" "ror  r22 \n\t" \
    "ror  r21 \n\t" "ror  r20 \n\t" "ror  r19 \n\t" "ror  r18 \n\t" \
    "bld  r25, 7 \n\t"

#define AVR_L1_64 \
    "bst  r25, 7 \n\t" \
    "lsl  r18 \n\t" "rol  r19 \n\t" "rol  r20 \n\t" "rol  r21 \n\t" \
    "rol  r22 \n\t" "rol  r23 \n\t" "rol  r24 \n\t" "rol  r25 \n\t" \
    "bld  r18, 0 \n\t"

#define AVR_LD8_ROT(o0, o1, o2, o3, o4, o5, o6, o7) \
    "ldd  r18, Z+" #o0 " \n\t" "ldd  r19, Z+" #o1 " \n\t" \
    "ldd  r20, Z+" #o2 " \n\t" "ldd  r21, Z+" #o3 " \n\t" \
    "ldd  r22, Z+" #o4 " \n\t" "ldd  r23, Z+" #o5 " \n\t" \
    "ldd  r24, Z+" #o6 " \n\t" "ldd  r25, Z+" #o7 " \n\t"

#define AVR_ST8_X \
    "st   X+, r18 \n\t" "st   X+, r19 \n\t" "st   X+, r20 \n\t" "st   X+, r21 \n\t" \
    "st   X+, r22 \n\t" "st   X+, r23 \n\t" "st   X+, r24 \n\t" "st   X+, r25 \n\t"

#define AVR_XOR8_X \
    "ld   r0, X \n\t" "eor  r18, r0 \n\t" "st   X+, r18 \n\t" \
    "ld   r0, X \n\t" "eor  r19, r0 \n\t" "st   X+, r19 \n\t" \
    "ld   r0, X \n\t" "eor  r20, r0 \n\t" "st   X+, r20 \n\t" \
    "ld   r0, X \n\t" "eor  r21, r0 \n\t" "st   X+, r21 \n\t" \
    "ld   r0, X \n\t" "eor  r22, r0 \n\t" "st   X+, r22 \n\t" \
    "ld   r0, X \n\t" "eor  r23, r0 \n\t" "st   X+, r23 \n\t" \
    "ld   r0, X \n\t" "eor  r24, r0 \n\t" "st   X+, r24 \n\t" \
    "ld   r0, X \n\t" "eor  r25, r0 \n\t" "st   X+, r25 \n\t"

uECC_CT_NOINLINE static void avr_sha512_add64(uint8_t dst[8], const uint8_t src[8]) {
    uint8_t *x = dst;
    const uint8_t *z = src;
    __asm__ volatile (
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "add  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "ld   r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "cc", "memory"
    );
}

uECC_CT_NOINLINE static void avr_sha512_add64_pgm(uint8_t dst[8], const uint8_t *kp) {
    uint8_t *x = dst;
    const uint8_t *z = kp;
#if defined(__AVR_HAVE_LPMX__)
    __asm__ volatile (
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "add  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "lpm  r0, Z+ \n\t" "adc  r18, r0 \n\t" "st   X+, r18 \n\t"
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "cc", "memory"
    );
#else
    /* Classic AVR lacks lpm r0, Z+; adiw r30, 1 overwrites SREG C, so preload
       all 8 PROGMEM bytes into caller-saved registers before the add/adc chain. */
    __asm__ volatile (
        "lpm  \n\t" "mov  r19, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r20, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r21, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r22, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r23, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r24, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t" "mov  r25, r0 \n\t" "adiw r30, 1 \n\t"
        "lpm  \n\t"
        "ld   r18, X \n\t" "add  r18, r19 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r20 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r21 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r22 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r23 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r24 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r25 \n\t" "st   X+, r18 \n\t"
        "ld   r18, X \n\t" "adc  r18, r0  \n\t" "st   X+, r18 \n\t"
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "r22", "r23", "r24", "r25", "cc", "memory"
    );
#endif
}

/* out = s0(w) = ROTR(1) ^ ROTR(8) ^ SHR(7) */
uECC_CT_NOINLINE static void avr_sha512_s0(uint8_t out[8], const uint8_t w[8]) {
    uint8_t *x = out;
    const uint8_t *z = w;
    __asm__ volatile (
        AVR_LD8_ROT(1, 2, 3, 4, 5, 6, 7, 0)      /* ROTR(8) */
        AVR_ST8_X
        "sbiw r26, 8 \n\t"
        "mov  r0, r25 \n\t"                      /* r0 = w[0] */
        "clr  r25 \n\t"                          /* (r25..r18) = SHR(w, 8) */
        "lsl  r0 \n\t"
        "rol  r18 \n\t" "rol  r19 \n\t" "rol  r20 \n\t" "rol  r21 \n\t"
        "rol  r22 \n\t" "rol  r23 \n\t" "rol  r24 \n\t" "rol  r25 \n\t" /* SHR(7) */
        AVR_XOR8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(0, 1, 2, 3, 4, 5, 6, 7)
        AVR_R1_64                                /* ROTR(1) */
        AVR_XOR8_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "r22", "r23", "r24", "r25", "cc", "memory"
    );
}

/* out = s1(w) = ROTR(19) ^ ROTR(61) ^ SHR(6) */
uECC_CT_NOINLINE static void avr_sha512_s1(uint8_t out[8], const uint8_t w[8]) {
    uint8_t *x = out;
    const uint8_t *z = w;
    __asm__ volatile (
        AVR_LD8_ROT(1, 2, 3, 4, 5, 6, 7, 0)
        "mov  r0, r25 \n\t"
        "clr  r25 \n\t"
        "lsl  r0 \n\t"
        "rol  r18 \n\t" "rol  r19 \n\t" "rol  r20 \n\t" "rol  r21 \n\t"
        "rol  r22 \n\t" "rol  r23 \n\t" "rol  r24 \n\t" "rol  r25 \n\t"
        "lsl  r0 \n\t"
        "rol  r18 \n\t" "rol  r19 \n\t" "rol  r20 \n\t" "rol  r21 \n\t"
        "rol  r22 \n\t" "rol  r23 \n\t" "rol  r24 \n\t" "rol  r25 \n\t" /* SHR(6) */
        AVR_ST8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(0, 1, 2, 3, 4, 5, 6, 7)
        AVR_L1_64 AVR_L1_64 AVR_L1_64            /* ROTR(61) = ROTL(3) */
        AVR_XOR8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(2, 3, 4, 5, 6, 7, 0, 1)
        AVR_R1_64 AVR_R1_64 AVR_R1_64            /* ROTR(19) */
        AVR_XOR8_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "r22", "r23", "r24", "r25", "cc", "memory"
    );
}

/* out = S1(e) = ROTR(14) ^ ROTR(18) ^ ROTR(41) */
uECC_CT_NOINLINE static void avr_sha512_S1(uint8_t out[8], const uint8_t e[8]) {
    uint8_t *x = out;
    const uint8_t *z = e;
    __asm__ volatile (
        AVR_LD8_ROT(5, 6, 7, 0, 1, 2, 3, 4)
        AVR_R1_64                                /* ROTR(41) */
        AVR_ST8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(2, 3, 4, 5, 6, 7, 0, 1)
        AVR_L1_64 AVR_L1_64                      /* ROTR(14) */
        AVR_XOR8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(2, 3, 4, 5, 6, 7, 0, 1)
        AVR_R1_64 AVR_R1_64                      /* ROTR(18) */
        AVR_XOR8_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "r22", "r23", "r24", "r25", "cc", "memory"
    );
}

/* out = S0(a) = ROTR(28) ^ ROTR(34) ^ ROTR(39) */
uECC_CT_NOINLINE static void avr_sha512_S0(uint8_t out[8], const uint8_t a[8]) {
    uint8_t *x = out;
    const uint8_t *z = a;
    __asm__ volatile (
        AVR_LD8_ROT(5, 6, 7, 0, 1, 2, 3, 4)
        AVR_L1_64                                /* ROTR(39) */
        AVR_ST8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(4, 5, 6, 7, 0, 1, 2, 3)
        AVR_R1_64 AVR_R1_64                      /* ROTR(34) */
        AVR_XOR8_X
        "sbiw r26, 8 \n\t"
        AVR_LD8_ROT(4, 5, 6, 7, 0, 1, 2, 3)
        AVR_L1_64 AVR_L1_64 AVR_L1_64 AVR_L1_64  /* ROTR(28) */
        AVR_XOR8_X
        : "+x" (x), "+z" (z)
        :
        : "r0", "r18", "r19", "r20", "r21", "r22", "r23", "r24", "r25", "cc", "memory"
    );
}

uECC_CT_NOINLINE static void avr_sha512_compress(void *state_ptr,
                                                 const uint8_t block[128],
                                                 const void *k_tbl_ptr) {
    uint8_t *st = (uint8_t *)state_ptr;
    const uint8_t *kp = (const uint8_t *)k_tbl_ptr;
    uint8_t w[16][8];
    uint8_t v[8][8];
    uint8_t t1[8], t2[8], tmp[8];
    uint8_t i, j;
    uint8_t head = 0u;

    for (i = 0; i < 16u; ++i) {
        const uint8_t *p = block + (unsigned)i * 8u;
        for (j = 0; j < 8u; ++j) {
            w[i][j] = p[7u - j];
        }
    }
    for (i = 0; i < 64u; ++i) {
        (&v[0][0])[i] = st[i];
    }

    for (i = 0; i < 80u; ++i) {
        uint8_t idx = (uint8_t)(i & 15u);
        uint8_t ia = head;
        uint8_t ib = (uint8_t)((head + 1u) & 7u);
        uint8_t ic = (uint8_t)((head + 2u) & 7u);
        uint8_t id = (uint8_t)((head + 3u) & 7u);
        uint8_t ie = (uint8_t)((head + 4u) & 7u);
        uint8_t iff = (uint8_t)((head + 5u) & 7u);
        uint8_t ig = (uint8_t)((head + 6u) & 7u);
        uint8_t ih = (uint8_t)((head + 7u) & 7u);

        if (i >= 16u) {
            avr_sha512_s0(t1, w[(i + 1u) & 15u]);
            avr_sha512_s1(t2, w[(i + 14u) & 15u]);
            avr_sha512_add64(w[idx], t1);
            avr_sha512_add64(w[idx], w[(i + 9u) & 15u]);
            avr_sha512_add64(w[idx], t2);
        }

        avr_sha512_S1(t1, v[ie]);
        avr_sha512_add64(t1, v[ih]);
        for (j = 0; j < 8u; ++j) {
            tmp[j] = (uint8_t)(((v[iff][j] ^ v[ig][j]) & v[ie][j]) ^ v[ig][j]);
        }
        avr_sha512_add64(t1, tmp);
        avr_sha512_add64_pgm(t1, kp);
        kp += 8u;
        avr_sha512_add64(t1, w[idx]);

        avr_sha512_S0(t2, v[ia]);
        for (j = 0; j < 8u; ++j) {
            tmp[j] = (uint8_t)((v[ia][j] & (v[ib][j] | v[ic][j])) | (v[ib][j] & v[ic][j]));
        }
        avr_sha512_add64(t2, tmp);

        avr_sha512_add64(v[id], t1);
        for (j = 0; j < 8u; ++j) {
            v[ih][j] = t1[j];
        }
        avr_sha512_add64(v[ih], t2);
        head = ih;
    }

    for (i = 0; i < 8u; ++i) {
        avr_sha512_add64(st + (unsigned)i * 8u, v[i]);
    }

    {
        volatile uint8_t *p = &w[0][0];
        for (i = 0; i < 128u; ++i) {
            p[i] = 0;
        }
        p = &v[0][0];
        for (i = 0; i < 64u; ++i) {
            p[i] = 0;
        }
        for (j = 0; j < 8u; ++j) {
            ((volatile uint8_t *)t1)[j] = 0;
            ((volatile uint8_t *)t2)[j] = 0;
            ((volatile uint8_t *)tmp)[j] = 0;
        }
    }
}

#undef AVR_R1_64
#undef AVR_L1_64
#undef AVR_LD8_ROT
#undef AVR_ST8_X
#undef AVR_XOR8_X

#define asm_sha512_compress 1
#define uECC_EMBEDDED_SHA512_COMPRESS avr_sha512_compress

#endif /* uECC_NEED_BUILTIN_SHA512 */

#undef uECC_AVR_LPM_R0

#endif /* uECC_avr && uECC_EMBEDDED_SHA_ASM */

#endif /* _UECC_ASM_AVR_SHA_H_ */
