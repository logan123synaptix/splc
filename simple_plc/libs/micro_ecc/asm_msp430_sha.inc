/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Embedded MSP430 / MSP430X (small and -mlarge) constant-time SHA-256 & SHA-512
   compression kernels using swpb + minimal 1-bit rotate/shift chains (rrc/rlc)
   and circular working-state indexing (zero 8-word state shift copy per round).
   - Respects -mlarge (20-bit pointers via uECC_MSP430_ADDA / read-only indexed loads).
   - Never clobbers frame pointer r4.
   - Strictly constant-time (zero data-dependent branches) and wipes all stack
     scratch (W[16], v[8], temporaries) before returning. */

#ifndef _UECC_ASM_MSP430_SHA_H_
#define _UECC_ASM_MSP430_SHA_H_

#if (uECC_PLATFORM == uECC_msp430) && uECC_HAVE_GNU_ASM && uECC_EMBEDDED_SHA_ASM && \
    (uECC_OPTIMIZATION_LEVEL >= 1)

/* ============================================================================
   MSP430 SHA-256 Compression (32-bit swpb + minimal-shift rotates)
   ============================================================================ */

#if uECC_SUPPORTS_SHA256

#define MSP_R1_32(lo, hi) \
    "bit  #1, " lo " \n\t" \
    "rrc  " hi " \n\t" \
    "rrc  " lo " \n\t"

#define MSP_L1_32(lo, hi) \
    "rla  " lo " \n\t" \
    "rlc  " hi " \n\t" \
    "adc  " lo " \n\t"

#define MSP_S1_32(lo, hi) \
    "clrc \n\t" \
    "rrc  " hi " \n\t" \
    "rrc  " lo " \n\t"

/* Byte-rotate right 8 bits of 32-bit (hi:lo) using scratch t1, t2. */
#define MSP_ROTR8_32(lo, hi, t1, t2) \
    "swpb " lo " \n\t" \
    "swpb " hi " \n\t" \
    "mov  " lo ", " t1 " \n\t" \
    "mov.b " lo ", " lo " \n\t" \
    "xor  " lo ", " t1 " \n\t" \
    "mov.b " hi ", " t2 " \n\t" \
    "xor  " t2 ", " hi " \n\t" \
    "bis  " hi ", " lo " \n\t" \
    "bis  " t2 ", " t1 " \n\t" \
    "mov  " t1 ", " hi " \n\t"

/* Logical shift-right 8 bits of 32-bit (hi:lo) using scratch t2. */
#define MSP_SHR8_32(lo, hi, t2) \
    "swpb " lo " \n\t" \
    "swpb " hi " \n\t" \
    "mov.b " lo ", " lo " \n\t" \
    "mov.b " hi ", " t2 " \n\t" \
    "xor  " t2 ", " hi " \n\t" \
    "bis  " hi ", " lo " \n\t" \
    "mov  " t2 ", " hi " \n\t"

/* S1(e) = ROTR(6) ^ ROTR(11) ^ ROTR(25) */
uECC_CT_NOINLINE static uint32_t msp430_sha256_S1(uint32_t x) {
    register uint16_t r12 __asm__("r12") = (uint16_t)x;
    register uint16_t r13 __asm__("r13") = (uint16_t)(x >> 16);
    __asm__ volatile (
        MSP_ROTR8_32("r12", "r13", "r14", "r15") /* (r13:r12) = ROTR8 */
        "mov  r13, r10 \n\t"
        "mov  r12, r11 \n\t"                     /* (r11:r10) = ROTR24 */
        MSP_R1_32("r10", "r11")                  /* (r11:r10) = ROTR25 */
        "mov  r12, r14 \n\t"
        "mov  r13, r15 \n\t"                     /* (r15:r14) = ROTR8 */
        MSP_L1_32("r12", "r13")
        MSP_L1_32("r12", "r13")                  /* (r13:r12) = ROTR6 */
        "xor  r12, r10 \n\t"
        "xor  r13, r11 \n\t"
        MSP_R1_32("r14", "r15")
        MSP_R1_32("r14", "r15")
        MSP_R1_32("r14", "r15")                  /* (r15:r14) = ROTR11 */
        "xor  r14, r10 \n\t"
        "xor  r15, r11 \n\t"
        "mov  r10, r12 \n\t"
        "mov  r11, r13 \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r10", "r11", "r14", "r15", "cc"
    );
    return ((uint32_t)r13 << 16) | r12;
}

/* S0(a) = ROTR(2) ^ ROTR(13) ^ ROTR(22) */
uECC_CT_NOINLINE static uint32_t msp430_sha256_S0(uint32_t x) {
    register uint16_t r12 __asm__("r12") = (uint16_t)x;
    register uint16_t r13 __asm__("r13") = (uint16_t)(x >> 16);
    __asm__ volatile (
        "mov  r12, r14 \n\t"
        "mov  r13, r15 \n\t"
        MSP_R1_32("r12", "r13")
        MSP_R1_32("r12", "r13")                  /* (r13:r12) = ROTR2 */
        "mov  r12, r10 \n\t"
        "mov  r13, r11 \n\t"
        "mov  r15, r12 \n\t"
        "mov  r14, r13 \n\t"                     /* (r13:r12) = ROTR16 */
        MSP_L1_32("r12", "r13")
        MSP_L1_32("r12", "r13")
        MSP_L1_32("r12", "r13")                  /* (r13:r12) = ROTR13 */
        "xor  r12, r10 \n\t"
        "xor  r13, r11 \n\t"
        "mov  r14, r12 \n\t"
        "mov  r15, r13 \n\t"
        MSP_ROTR8_32("r12", "r13", "r14", "r15") /* (r12:r13) = ROTR24 */
        MSP_L1_32("r13", "r12")
        MSP_L1_32("r13", "r12")                  /* (r12:r13) = ROTR22 */
        "xor  r13, r10 \n\t"
        "xor  r12, r11 \n\t"
        "mov  r10, r12 \n\t"
        "mov  r11, r13 \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r10", "r11", "r14", "r15", "cc"
    );
    return ((uint32_t)r13 << 16) | r12;
}

/* s0(x) = ROTR(7) ^ ROTR(18) ^ SHR(3) */
uECC_CT_NOINLINE static uint32_t msp430_sha256_s0(uint32_t x) {
    register uint16_t r12 __asm__("r12") = (uint16_t)x;
    register uint16_t r13 __asm__("r13") = (uint16_t)(x >> 16);
    __asm__ volatile (
        "mov  r12, r14 \n\t"
        "mov  r13, r15 \n\t"
        MSP_S1_32("r12", "r13")
        MSP_S1_32("r12", "r13")
        MSP_S1_32("r12", "r13")                  /* (r13:r12) = SHR3 */
        "mov  r12, r10 \n\t"
        "mov  r13, r11 \n\t"
        "mov  r15, r12 \n\t"
        "mov  r14, r13 \n\t"                     /* (r13:r12) = ROTR16 */
        MSP_R1_32("r12", "r13")
        MSP_R1_32("r12", "r13")                  /* (r13:r12) = ROTR18 */
        "xor  r12, r10 \n\t"
        "xor  r13, r11 \n\t"
        "mov  r14, r12 \n\t"
        "mov  r15, r13 \n\t"
        MSP_ROTR8_32("r12", "r13", "r14", "r15") /* (r13:r12) = ROTR8 */
        MSP_L1_32("r12", "r13")                  /* (r13:r12) = ROTR7 */
        "xor  r12, r10 \n\t"
        "xor  r13, r11 \n\t"
        "mov  r10, r12 \n\t"
        "mov  r11, r13 \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r10", "r11", "r14", "r15", "cc"
    );
    return ((uint32_t)r13 << 16) | r12;
}

/* s1(x) = ROTR(17) ^ ROTR(19) ^ SHR(10) */
uECC_CT_NOINLINE static uint32_t msp430_sha256_s1(uint32_t x) {
    register uint16_t r12 __asm__("r12") = (uint16_t)x;
    register uint16_t r13 __asm__("r13") = (uint16_t)(x >> 16);
    __asm__ volatile (
        "mov  r12, r14 \n\t"
        "mov  r13, r15 \n\t"
        "mov  r15, r12 \n\t"
        "mov  r14, r13 \n\t"                     /* (r13:r12) = ROTR16 */
        MSP_R1_32("r12", "r13")                  /* (r13:r12) = ROTR17 */
        "mov  r12, r10 \n\t"
        "mov  r13, r11 \n\t"
        MSP_R1_32("r12", "r13")
        MSP_R1_32("r12", "r13")                  /* (r13:r12) = ROTR19 */
        "xor  r12, r10 \n\t"
        "xor  r13, r11 \n\t"
        "mov  r14, r12 \n\t"
        "mov  r15, r13 \n\t"
        MSP_SHR8_32("r12", "r13", "r15")         /* (r13:r12) = SHR8 */
        MSP_S1_32("r12", "r13")
        MSP_S1_32("r12", "r13")                  /* (r13:r12) = SHR10 */
        "xor  r12, r10 \n\t"
        "xor  r13, r11 \n\t"
        "mov  r10, r12 \n\t"
        "mov  r11, r13 \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r10", "r11", "r14", "r15", "cc"
    );
    return ((uint32_t)r13 << 16) | r12;
}

uECC_CT_NOINLINE static void msp430_sha256_compress(uint32_t state[8],
                                                    const uint8_t block[64],
                                                    const uint32_t k_tbl[64]) {
    uint32_t W[16];
    uint32_t v[8];
    unsigned i;
    unsigned head = 0u;

    /* Load 16 big-endian 32-bit words (alignment-safe, -mlarge safe). */
    {
        register uint16_t *r12 __asm__("r12") = (uint16_t *)W;
        register const uint8_t *r13 __asm__("r13") = block;
        register uint16_t r14 __asm__("r14") = 16u;
        __asm__ volatile (
            "1: \n\t"
            "mov.b @r13+, r15 \n\t"
            "swpb  r15 \n\t"
            "mov.b @r13+, r11 \n\t"
            "bis   r11, r15 \n\t"
            "mov   r15, 2(r12) \n\t"
            "mov.b @r13+, r15 \n\t"
            "swpb  r15 \n\t"
            "mov.b @r13+, r11 \n\t"
            "bis   r11, r15 \n\t"
            "mov   r15, 0(r12) \n\t"
            uECC_MSP430_ADDA " #4, r12 \n\t"
            "dec   r14 \n\t"
            "jnz   1b \n\t"
            : "+r" (r12), "+r" (r13), "+r" (r14)
            :
            : "r11", "r15", "cc", "memory"
        );
    }

    for (i = 0; i < 8u; ++i) {
        v[i] = state[i];
    }

    for (i = 0; i < 64u; ++i) {
        uint32_t w;
        uint32_t a, b, c, e, f, g, h;
        uint32_t ki, temp1, temp2;

        if (i < 16u) {
            w = W[i];
        } else {
            uint32_t s0 = msp430_sha256_s0(W[(i + 1u) & 15u]);
            uint32_t s1 = msp430_sha256_s1(W[(i + 14u) & 15u]);
            w = W[i & 15u] + s0 + W[(i + 9u) & 15u] + s1;
            W[i & 15u] = w;
        }

        a = v[head];
        b = v[(head + 1u) & 7u];
        c = v[(head + 2u) & 7u];
        e = v[(head + 4u) & 7u];
        f = v[(head + 5u) & 7u];
        g = v[(head + 6u) & 7u];
        h = v[(head + 7u) & 7u];

        /* Barrier avoids msp430-elf-gcc -Os addsi3 carry-clobber bug on ROM table load. */
        ki = k_tbl[i];
        __asm__("" : "+r" (ki));

        temp1 = h + msp430_sha256_S1(e) + (((f ^ g) & e) ^ g) + ki + w;
        temp2 = msp430_sha256_S0(a) + ((a & (b | c)) | (b & c));

        v[(head + 3u) & 7u] += temp1;
        v[(head + 7u) & 7u] = temp1 + temp2;
        head = (head - 1u) & 7u;
    }

    /* After 64 rounds (8 * 8), head == 0. */
    for (i = 0; i < 8u; ++i) {
        state[i] += v[i];
    }

    /* Wipe working state and message schedule before returning. */
    {
        volatile uint32_t *wp = W;
        volatile uint32_t *vp = v;
        for (i = 0; i < 16u; ++i) {
            wp[i] = 0;
        }
        for (i = 0; i < 8u; ++i) {
            vp[i] = 0;
        }
    }
}

#undef MSP_R1_32
#undef MSP_L1_32
#undef MSP_S1_32
#undef MSP_ROTR8_32
#undef MSP_SHR8_32

#define asm_sha256_compress 1
#define uECC_EMBEDDED_SHA256_COMPRESS msp430_sha256_compress

#endif /* uECC_SUPPORTS_SHA256 */

/* ============================================================================
   MSP430 SHA-512 Compression (64-bit swpb + minimal-shift 16-bit-word asm)
   Guarded by (uECC_SHA_COMPACT != 1) so state and sha512_K are >= 2-byte aligned.
   ============================================================================ */

#if uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT != 1)

/* 64-bit rotate right by 1 bit of (w3:w2:w1:w0) in 5 single-word instructions. */
#define MSP_R1_64(w0, w1, w2, w3) \
    "bit  #1, " w0 " \n\t" \
    "rrc  " w3 " \n\t" \
    "rrc  " w2 " \n\t" \
    "rrc  " w1 " \n\t" \
    "rrc  " w0 " \n\t"

/* 64-bit rotate left by 1 bit of (w3:w2:w1:w0) in 5 single-word instructions. */
#define MSP_L1_64(w0, w1, w2, w3) \
    "rla  " w0 " \n\t" \
    "rlc  " w1 " \n\t" \
    "rlc  " w2 " \n\t" \
    "rlc  " w3 " \n\t" \
    "adc  " w0 " \n\t"

/* Split 64-bit byte-shift right 8 bits of (w3:w2:w1:w0) using scratch t1, t2:
   Output: (w3:w2:w1:w0) = SHR(X, 8) (top byte of w3 is 0), and t1 = (B0 << 8).
   Thus ROTR(X, 8) has top word (w3 | t1), while SHR(X, 7) is 1x (rla t1; rlc w0..w3)
   and SHR(X, 6) is 2x (rla t1; rlc w0..w3). 19 single-word instructions. */
#define MSP_SHR8_SPLIT_64(w0, w1, w2, w3, t1, t2) \
    "swpb " w0 " \n\t" \
    "swpb " w1 " \n\t" \
    "swpb " w2 " \n\t" \
    "swpb " w3 " \n\t" \
    "mov  " w0 ", " t1 " \n\t" \
    "mov.b " w0 ", " w0 " \n\t" \
    "xor  " w0 ", " t1 " \n\t" \
    "mov.b " w1 ", " t2 " \n\t" \
    "xor  " t2 ", " w1 " \n\t" \
    "bis  " w1 ", " w0 " \n\t" \
    "mov  " t2 ", " w1 " \n\t" \
    "mov.b " w2 ", " t2 " \n\t" \
    "xor  " t2 ", " w2 " \n\t" \
    "bis  " w2 ", " w1 " \n\t" \
    "mov  " t2 ", " w2 " \n\t" \
    "mov.b " w3 ", " t2 " \n\t" \
    "xor  " t2 ", " w3 " \n\t" \
    "bis  " w3 ", " w2 " \n\t" \
    "mov  " t2 ", " w3 " \n\t"

#define MSP_ROTR8_64(w0, w1, w2, w3, t1, t2) \
    MSP_SHR8_SPLIT_64(w0, w1, w2, w3, t1, t2) \
    "bis  " t1 ", " w3 " \n\t"

/* dst += s0(x), where s0(x) = ROTR(x, 1) ^ ROTR(x, 8) ^ SHR(x, 7). */
uECC_CT_NOINLINE static void msp430_sha512_add_s0(uint16_t dst[4], const uint16_t x[4]) {
    register uint16_t *r12 __asm__("r12") = dst;
    register const uint16_t *r13 __asm__("r13") = x;
    __asm__ volatile (
        "mov  0(r13), r5 \n\t"
        "mov  2(r13), r6 \n\t"
        "mov  4(r13), r7 \n\t"
        "mov  6(r13), r8 \n\t"
        MSP_SHR8_SPLIT_64("r5", "r6", "r7", "r8", "r14", "r15")
        /* acc (r15:r11:r10:r9) = ROTR(x, 8) = (r8|r14 : r7 : r6 : r5). */
        "mov  r5, r9 \n\t"
        "mov  r6, r10 \n\t"
        "mov  r7, r11 \n\t"
        "mov  r8, r15 \n\t"
        "bis  r14, r15 \n\t"
        /* (r8:r7:r6:r5) = SHR(x, 7) via 1 left shift from SHR(x, 8) with C = B0[7]. */
        "rla  r14 \n\t"
        "rlc  r5 \n\t"
        "rlc  r6 \n\t"
        "rlc  r7 \n\t"
        "rlc  r8 \n\t"
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        /* Reload x and compute ROTR(x, 1). */
        "mov  0(r13), r5 \n\t"
        "mov  2(r13), r6 \n\t"
        "mov  4(r13), r7 \n\t"
        "mov  6(r13), r8 \n\t"
        MSP_R1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        /* dst += acc */
        "add  r9,  0(r12) \n\t"
        "addc r10, 2(r12) \n\t"
        "addc r11, 4(r12) \n\t"
        "addc r15, 6(r12) \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r14", "r15", "cc", "memory"
    );
}

/* dst += s1(x), where s1(x) = ROTR(x, 19) ^ ROTR(x, 61) ^ SHR(x, 6). */
uECC_CT_NOINLINE static void msp430_sha512_add_s1(uint16_t dst[4], const uint16_t x[4]) {
    register uint16_t *r12 __asm__("r12") = dst;
    register const uint16_t *r13 __asm__("r13") = x;
    __asm__ volatile (
        "mov  0(r13), r5 \n\t"
        "mov  2(r13), r6 \n\t"
        "mov  4(r13), r7 \n\t"
        "mov  6(r13), r8 \n\t"
        MSP_SHR8_SPLIT_64("r5", "r6", "r7", "r8", "r14", "r15")
        /* SHR(x, 6) = 2x (rla r14; rlc r5..r8) from SHR(x, 8). */
        "rla  r14 \n\t"
        "rlc  r5 \n\t"
        "rlc  r6 \n\t"
        "rlc  r7 \n\t"
        "rlc  r8 \n\t"
        "rla  r14 \n\t"
        "rlc  r5 \n\t"
        "rlc  r6 \n\t"
        "rlc  r7 \n\t"
        "rlc  r8 \n\t"
        "mov  r5, r9 \n\t"
        "mov  r6, r10 \n\t"
        "mov  r7, r11 \n\t"
        "mov  r8, r15 \n\t"
        /* ROTR(x, 61) = ROTL(x, 3). */
        "mov  0(r13), r5 \n\t"
        "mov  2(r13), r6 \n\t"
        "mov  4(r13), r7 \n\t"
        "mov  6(r13), r8 \n\t"
        MSP_L1_64("r5", "r6", "r7", "r8")
        MSP_L1_64("r5", "r6", "r7", "r8")
        MSP_L1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        /* ROTR(x, 19) = ROTR(ROTR(x, 16), 3). */
        "mov  2(r13), r5 \n\t"
        "mov  4(r13), r6 \n\t"
        "mov  6(r13), r7 \n\t"
        "mov  0(r13), r8 \n\t"
        MSP_R1_64("r5", "r6", "r7", "r8")
        MSP_R1_64("r5", "r6", "r7", "r8")
        MSP_R1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        /* dst += acc */
        "add  r9,  0(r12) \n\t"
        "addc r10, 2(r12) \n\t"
        "addc r11, 4(r12) \n\t"
        "addc r15, 6(r12) \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r14", "r15", "cc", "memory"
    );
}

/* dst = S1(e) = ROTR(e, 14) ^ ROTR(e, 18) ^ ROTR(e, 41). */
uECC_CT_NOINLINE static void msp430_sha512_S1(uint16_t dst[4], const uint16_t e[4]) {
    register uint16_t *r12 __asm__("r12") = dst;
    register const uint16_t *r13 __asm__("r13") = e;
    __asm__ volatile (
        /* ROTR(e, 41) = ROTR(ROTR(ROTR(e, 32), 8), 1). */
        "mov  4(r13), r5 \n\t"
        "mov  6(r13), r6 \n\t"
        "mov  0(r13), r7 \n\t"
        "mov  2(r13), r8 \n\t"
        MSP_ROTR8_64("r5", "r6", "r7", "r8", "r14", "r15")
        MSP_R1_64("r5", "r6", "r7", "r8")
        "mov  r5, r9 \n\t"
        "mov  r6, r10 \n\t"
        "mov  r7, r11 \n\t"
        "mov  r8, r15 \n\t"
        /* ROTR(e, 14) = ROTL(ROTR(e, 16), 2). */
        "mov  2(r13), r5 \n\t"
        "mov  4(r13), r6 \n\t"
        "mov  6(r13), r7 \n\t"
        "mov  0(r13), r8 \n\t"
        MSP_L1_64("r5", "r6", "r7", "r8")
        MSP_L1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        /* ROTR(e, 18) = ROTR(ROTR(e, 16), 2). */
        "mov  2(r13), r5 \n\t"
        "mov  4(r13), r6 \n\t"
        "mov  6(r13), r7 \n\t"
        "mov  0(r13), r8 \n\t"
        MSP_R1_64("r5", "r6", "r7", "r8")
        MSP_R1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        "mov  r9,  0(r12) \n\t"
        "mov  r10, 2(r12) \n\t"
        "mov  r11, 4(r12) \n\t"
        "mov  r15, 6(r12) \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r14", "r15", "cc", "memory"
    );
}

/* dst = S0(a) = ROTR(a, 28) ^ ROTR(a, 34) ^ ROTR(a, 39). */
uECC_CT_NOINLINE static void msp430_sha512_S0(uint16_t dst[4], const uint16_t a[4]) {
    register uint16_t *r12 __asm__("r12") = dst;
    register const uint16_t *r13 __asm__("r13") = a;
    __asm__ volatile (
        /* ROTR(a, 39) = ROTL(ROTR(ROTR(a, 32), 8), 1). */
        "mov  4(r13), r5 \n\t"
        "mov  6(r13), r6 \n\t"
        "mov  0(r13), r7 \n\t"
        "mov  2(r13), r8 \n\t"
        MSP_ROTR8_64("r5", "r6", "r7", "r8", "r14", "r15")
        MSP_L1_64("r5", "r6", "r7", "r8")
        "mov  r5, r9 \n\t"
        "mov  r6, r10 \n\t"
        "mov  r7, r11 \n\t"
        "mov  r8, r15 \n\t"
        /* ROTR(a, 34) = ROTR(ROTR(a, 32), 2). */
        "mov  4(r13), r5 \n\t"
        "mov  6(r13), r6 \n\t"
        "mov  0(r13), r7 \n\t"
        "mov  2(r13), r8 \n\t"
        MSP_R1_64("r5", "r6", "r7", "r8")
        MSP_R1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        /* ROTR(a, 28) = ROTL(ROTR(a, 32), 4). */
        "mov  4(r13), r5 \n\t"
        "mov  6(r13), r6 \n\t"
        "mov  0(r13), r7 \n\t"
        "mov  2(r13), r8 \n\t"
        MSP_L1_64("r5", "r6", "r7", "r8")
        MSP_L1_64("r5", "r6", "r7", "r8")
        MSP_L1_64("r5", "r6", "r7", "r8")
        MSP_L1_64("r5", "r6", "r7", "r8")
        "xor  r5, r9 \n\t"
        "xor  r6, r10 \n\t"
        "xor  r7, r11 \n\t"
        "xor  r8, r15 \n\t"
        "mov  r9,  0(r12) \n\t"
        "mov  r10, 2(r12) \n\t"
        "mov  r11, 4(r12) \n\t"
        "mov  r15, 6(r12) \n\t"
        : "+r" (r12), "+r" (r13)
        :
        : "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r14", "r15", "cc", "memory"
    );
}

#define MSP_ADD64(d, s) \
    __asm__ volatile ( \
        "add  0(%[src]), 0(%[dst]) \n\t" \
        "addc 2(%[src]), 2(%[dst]) \n\t" \
        "addc 4(%[src]), 4(%[dst]) \n\t" \
        "addc 6(%[src]), 6(%[dst]) \n\t" \
        : : [dst] "r" (d), [src] "r" (s) : "cc", "memory" \
    )

/* dst += Ch(e, f, g) = ((f ^ g) & e) ^ g (64-bit, zero temp buffer). */
uECC_CT_NOINLINE static void msp430_sha512_add_ch(uint16_t dst[4],
                                                  const uint16_t e[4],
                                                  const uint16_t f[4],
                                                  const uint16_t g[4]) {
    register uint16_t *r12 __asm__("r12") = dst;
    register const uint16_t *r13 __asm__("r13") = e;
    register const uint16_t *r14 __asm__("r14") = f;
    register const uint16_t *r15 __asm__("r15") = g;
    __asm__ volatile (
        "mov  0(r14), r8 \n\t"  "xor  0(r15), r8 \n\t"  "and  0(r13), r8 \n\t"  "xor  0(r15), r8 \n\t"
        "mov  2(r14), r9 \n\t"  "xor  2(r15), r9 \n\t"  "and  2(r13), r9 \n\t"  "xor  2(r15), r9 \n\t"
        "mov  4(r14), r10 \n\t" "xor  4(r15), r10 \n\t" "and  4(r13), r10 \n\t" "xor  4(r15), r10 \n\t"
        "mov  6(r14), r11 \n\t" "xor  6(r15), r11 \n\t" "and  6(r13), r11 \n\t" "xor  6(r15), r11 \n\t"
        "add  r8,  0(r12) \n\t"
        "addc r9,  2(r12) \n\t"
        "addc r10, 4(r12) \n\t"
        "addc r11, 6(r12) \n\t"
        : "+r" (r12), "+r" (r13), "+r" (r14), "+r" (r15)
        :
        : "r8", "r9", "r10", "r11", "cc", "memory"
    );
}

/* dst += Maj(a, b, c) = (a & (b | c)) | (b & c) (64-bit, zero temp buffer). */
uECC_CT_NOINLINE static void msp430_sha512_add_maj(uint16_t dst[4],
                                                   const uint16_t a[4],
                                                   const uint16_t b[4],
                                                   const uint16_t c[4]) {
    register uint16_t *r12 __asm__("r12") = dst;
    register const uint16_t *r13 __asm__("r13") = a;
    register const uint16_t *r14 __asm__("r14") = b;
    register const uint16_t *r15 __asm__("r15") = c;
    __asm__ volatile (
        "mov  0(r14), r8 \n\t"  "mov  r8, r7 \n\t"  "bis  0(r15), r8 \n\t"  "and  0(r13), r8 \n\t"  "and  0(r15), r7 \n\t"  "bis  r7, r8 \n\t"
        "mov  2(r14), r9 \n\t"  "mov  r9, r7 \n\t"  "bis  2(r15), r9 \n\t"  "and  2(r13), r9 \n\t"  "and  2(r15), r7 \n\t"  "bis  r7, r9 \n\t"
        "mov  4(r14), r10 \n\t" "mov  r10, r7 \n\t" "bis  4(r15), r10 \n\t" "and  4(r13), r10 \n\t" "and  4(r15), r7 \n\t" "bis  r7, r10 \n\t"
        "mov  6(r14), r11 \n\t" "mov  r11, r7 \n\t" "bis  6(r15), r11 \n\t" "and  6(r13), r11 \n\t" "and  6(r15), r7 \n\t" "bis  r7, r11 \n\t"
        "add  r8,  0(r12) \n\t"
        "addc r9,  2(r12) \n\t"
        "addc r10, 4(r12) \n\t"
        "addc r11, 6(r12) \n\t"
        : "+r" (r12), "+r" (r13), "+r" (r14), "+r" (r15)
        :
        : "r7", "r8", "r9", "r10", "r11", "cc", "memory"
    );
}

uECC_CT_NOINLINE static void msp430_sha512_compress(void *state_ptr,
                                                    const uint8_t block[128],
                                                    const void *k_tbl_ptr) {
    uint16_t *state = (uint16_t *)state_ptr;
    const uint16_t *kp = (const uint16_t *)k_tbl_ptr;
    uint16_t w[16][4];
    uint16_t v[8][4];
    uint16_t t1[4];
    uint16_t t2[4];
    uint8_t i;
    uint8_t head = 0u;

    /* Load 16 big-endian 64-bit words into little-endian 16-bit word quads. */
    {
        register uint16_t *r12 __asm__("r12") = &w[0][0];
        register const uint8_t *r13 __asm__("r13") = block;
        register uint16_t r14 __asm__("r14") = 16u;
        __asm__ volatile (
            "1: \n\t"
            "mov.b @r13+, r15 \n\t" "swpb r15 \n\t" "mov.b @r13+, r11 \n\t" "bis r11, r15 \n\t" "mov r15, 6(r12) \n\t"
            "mov.b @r13+, r15 \n\t" "swpb r15 \n\t" "mov.b @r13+, r11 \n\t" "bis r11, r15 \n\t" "mov r15, 4(r12) \n\t"
            "mov.b @r13+, r15 \n\t" "swpb r15 \n\t" "mov.b @r13+, r11 \n\t" "bis r11, r15 \n\t" "mov r15, 2(r12) \n\t"
            "mov.b @r13+, r15 \n\t" "swpb r15 \n\t" "mov.b @r13+, r11 \n\t" "bis r11, r15 \n\t" "mov r15, 0(r12) \n\t"
            uECC_MSP430_ADDA " #8, r12 \n\t"
            "dec   r14 \n\t"
            "jnz   1b \n\t"
            : "+r" (r12), "+r" (r13), "+r" (r14)
            :
            : "r11", "r15", "cc", "memory"
        );
    }

    /* Copy state[0..31] -> v[0..7][0..3]. */
    {
        register uint16_t *r12 __asm__("r12") = &v[0][0];
        register const uint16_t *r13 __asm__("r13") = state;
        register uint16_t r14 __asm__("r14") = 32u;
        __asm__ volatile (
            "1: \n\t"
            "mov   @r13+, 0(r12) \n\t"
            uECC_MSP430_ADDA " #2, r12 \n\t"
            "dec   r14 \n\t"
            "jnz   1b \n\t"
            : "+r" (r12), "+r" (r13), "+r" (r14)
            :
            : "cc", "memory"
        );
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
            msp430_sha512_add_s0(w[idx], w[(i - 15u) & 15u]);
            MSP_ADD64(w[idx], w[(i - 7u) & 15u]);
            msp430_sha512_add_s1(w[idx], w[(i - 2u) & 15u]);
        }

        msp430_sha512_S1(t1, v[ie]);
        MSP_ADD64(t1, v[ih]);
        msp430_sha512_add_ch(t1, v[ie], v[iff], v[ig]);
        MSP_ADD64(t1, kp);
        kp += 4u;
        MSP_ADD64(t1, w[idx]);

        msp430_sha512_S0(t2, v[ia]);
        msp430_sha512_add_maj(t2, v[ia], v[ib], v[ic]);

        MSP_ADD64(v[id], t1);
        __asm__ volatile (
            "mov  0(%[a]), 0(%[d]) \n\t"
            "mov  2(%[a]), 2(%[d]) \n\t"
            "mov  4(%[a]), 4(%[d]) \n\t"
            "mov  6(%[a]), 6(%[d]) \n\t"
            "add  0(%[b]), 0(%[d]) \n\t"
            "addc 2(%[b]), 2(%[d]) \n\t"
            "addc 4(%[b]), 4(%[d]) \n\t"
            "addc 6(%[b]), 6(%[d]) \n\t"
            : : [d] "r" (v[ih]), [a] "r" (t1), [b] "r" (t2)
            : "cc", "memory"
        );
        head = ih;
    }

    /* After 80 rounds (10 * 8), head == 0. Add v[0..7] into state[0..7]. */
    for (i = 0; i < 8u; ++i) {
        MSP_ADD64(state + (unsigned)i * 4u, v[i]);
    }

    /* Wipe W[16], v[8], t1, t2 before returning. */
    {
        volatile uint16_t *p = &w[0][0];
        for (i = 0; i < 64u; ++i) {
            p[i] = 0;
        }
        p = &v[0][0];
        for (i = 0; i < 32u; ++i) {
            p[i] = 0;
        }
        p = t1;
        for (i = 0; i < 4u; ++i) {
            p[i] = 0;
        }
        p = t2;
        for (i = 0; i < 4u; ++i) {
            p[i] = 0;
        }
    }
}

#undef MSP_R1_64
#undef MSP_L1_64
#undef MSP_SHR8_SPLIT_64
#undef MSP_ROTR8_64
#undef MSP_ADD64

#define asm_sha512_compress 1
#define uECC_EMBEDDED_SHA512_COMPRESS msp430_sha512_compress

#endif /* uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT != 1) */

#endif /* uECC_msp430 && uECC_EMBEDDED_SHA_ASM */

#endif /* _UECC_ASM_MSP430_SHA_H_ */
