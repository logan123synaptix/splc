/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Embedded ARM32 / Thumb-2 / Thumb-1 GPR-only constant-time SHA-256 & SHA-512
   compression kernels (ZERO VFP/FPU usage so CONTROL.FPCA remains 0).
   - ARM32 / Thumb-2 (uECC_IS_ARM32_OR_THUMB2):
       * SHA-256: 8-round-unrolled register-resident a..h (r4..r11) using inline
         barrel-shifted nested rotates (19 insns/round compression), rev on ARMv6+
         with ARMv4/v5 barrel-shifter bswap fallback (arm926ej-s safe).
       * SHA-512: GPR-only 64-bit register-pair rotations via inline barrel-shifted
         eor + adds/adc + circular v[8] indexing (~450 B Flash, zero FPU).
   - Thumb-1 (uECC_IS_ARM_THUMB, e.g. Cortex-M0/M0+):
       * Compact low-register (r0..r7) SHA-256 (rors, rev, bics) and SHA-512
         (lsrs/lsls/eors, rev, adds/adcs, bics) with circular v[8] indexing.
   - All kernels are strictly constant-time (zero data-dependent branches),
     end every inline asm block with RESUME_SYNTAX, and wipe all stack scratch
     (W[16], v[8]) before returning. */

#ifndef _UECC_ASM_ARM_SHA_H_
#define _UECC_ASM_ARM_SHA_H_

#if (uECC_IS_ARM32_OR_THUMB2 || uECC_IS_ARM_THUMB) && uECC_HAVE_GNU_ASM && \
    uECC_EMBEDDED_SHA_ASM && (uECC_OPTIMIZATION_LEVEL >= 1) && \
    !defined(__ARMEB__) && \
    !(defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
      (__BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__))

#if uECC_IS_ARM32_OR_THUMB2

#if defined(__ARM_ARCH) && (__ARM_ARCH >= 6)
    #define uECC_ARM_LD_BE32_POST(dst, ptr, tmp) \
        "ldr   " dst ", [" ptr "], #4 \n\t" \
        "rev   " dst ", " dst " \n\t"
#else
    /* ARMv4/v5 (e.g. arm926ej-s): alignment-safe big-endian load without unaligned ldr or rev. */
    #define uECC_ARM_LD_BE32_POST(dst, ptr, tmp) \
        "ldrb  " dst ", [" ptr "], #1 \n\t" \
        "ldrb  " tmp ", [" ptr "], #1 \n\t" \
        "orr   " dst ", " tmp ", " dst ", lsl #8 \n\t" \
        "ldrb  " tmp ", [" ptr "], #1 \n\t" \
        "orr   " dst ", " tmp ", " dst ", lsl #8 \n\t" \
        "ldrb  " tmp ", [" ptr "], #1 \n\t" \
        "orr   " dst ", " tmp ", " dst ", lsl #8 \n\t"
#endif

/* ============================================================================
   ARM32 / Thumb-2 SHA-256 Compression (GPR-only, a..h in r4..r11)
   ============================================================================ */

#if uECC_SUPPORTS_SHA256

/* Single SHA-256 compression round with W[i] already in r0 and K ptr in r12.
   Updates H -> new A and D -> new E; caller rotates register names across 8 rounds. */
#define uECC_ARM_S256_RND_CORE(A, B, C, D, E, F, G, H) \
    "ldr   r1, [r12], #4 \n\t" \
    "add   " H ", " H ", r0 \n\t" \
    "add   " H ", " H ", r1 \n\t" \
    "eor   r1, " E ", " E ", ror #14 \n\t" \
    "eor   r1, " E ", r1, ror #5 \n\t" \
    "add   " H ", " H ", r1, ror #6 \n\t" \
    "eor   r1, " F ", " G " \n\t" \
    "and   r1, r1, " E " \n\t" \
    "eor   r1, r1, " G " \n\t" \
    "add   " H ", " H ", r1 \n\t" \
    "add   " D ", " D ", " H " \n\t" \
    "eor   r1, " A ", " A ", ror #9 \n\t" \
    "eor   r1, " A ", r1, ror #11 \n\t" \
    "add   " H ", " H ", r1, ror #2 \n\t" \
    "orr   r1, " B ", " C " \n\t" \
    "and   r1, r1, " A " \n\t" \
    "and   r2, " B ", " C " \n\t" \
    "orr   r1, r1, r2 \n\t" \
    "add   " H ", " H ", r1 \n\t"

/* Round k (0..7) for rounds 0..15: r3 walks W[0..15] in 32-byte halves. */
#define uECC_ARM_S256_RND_INIT(k, A, B, C, D, E, F, G, H) \
    "ldr   r0, [r3, #" #k "] \n\t" \
    uECC_ARM_S256_RND_CORE(A, B, C, D, E, F, G, H)

/* Round k (0..7) for rounds 16..63: lr is 0 or 32 (half selector);
   W slot offset for (half*8 + k + d) & 15 is (((k+d)&15)*4) ^ lr. */
#define uECC_ARM_S256_RND_SCHED(o0, o1, o9, o14, A, B, C, D, E, F, G, H) \
    "eor   r0, lr, #" #o1 " \n\t" \
    "ldr   r1, [sp, r0] \n\t" \
    "eor   r2, r1, r1, ror #11 \n\t" \
    "mov   r2, r2, ror #7 \n\t" \
    "eor   r2, r2, r1, lsr #3 \n\t" \
    "eor   r0, lr, #" #o14 " \n\t" \
    "ldr   r1, [sp, r0] \n\t" \
    "eor   r3, r1, r1, ror #2 \n\t" \
    "mov   r3, r3, ror #17 \n\t" \
    "eor   r3, r3, r1, lsr #10 \n\t" \
    "add   r2, r2, r3 \n\t" \
    "eor   r0, lr, #" #o9 " \n\t" \
    "ldr   r1, [sp, r0] \n\t" \
    "add   r2, r2, r1 \n\t" \
    "eor   r3, lr, #" #o0 " \n\t" \
    "ldr   r0, [sp, r3] \n\t" \
    "add   r0, r0, r2 \n\t" \
    "str   r0, [sp, r3] \n\t" \
    uECC_ARM_S256_RND_CORE(A, B, C, D, E, F, G, H)

__attribute__((naked, noinline))
static void arm_sha256_compress(uint32_t state[8] uECC_MAYBE_UNUSED,
                                const uint8_t block[64] uECC_MAYBE_UNUSED,
                                const uint32_t k_tbl[64] uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r4-r11, lr} \n\t"       /* 40 B; saved state at [sp, #72] after sub #72 */
        "sub   sp, sp, #72 \n\t"            /* W[0..15] at [sp, #0..#60], k_end at [sp, #64] */
        "mov   r12, r2 \n\t"                /* r12 = kp */
        "add   r0, r2, #256 \n\t"
        "str   r0, [sp, #64] \n\t"          /* k_end = k_tbl + 64 */

        /* Load 16 big-endian 32-bit words from block (r1) into W[0..15] (sp). */
        "mov   r2, sp \n\t"
        "add   r4, sp, #64 \n\t"
        "1: \n\t"
        uECC_ARM_LD_BE32_POST("r0", "r1", "r3")
        "str   r0, [r2], #4 \n\t"
        "cmp   r2, r4 \n\t"
        "bne   1b \n\t"

        /* Load state[0..7] -> r4..r11 (a..h). */
        "ldr   r0, [sp, #72] \n\t"
        "ldmia r0, {r4-r11} \n\t"

        /* Rounds 0..15 (2 x 8 rounds). */
        "mov   r3, sp \n\t"
        "add   lr, sp, #64 \n\t"
        "2: \n\t"
        uECC_ARM_S256_RND_INIT(0,  "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11")
        uECC_ARM_S256_RND_INIT(4,  "r11", "r4", "r5", "r6", "r7", "r8", "r9", "r10")
        uECC_ARM_S256_RND_INIT(8,  "r10", "r11", "r4", "r5", "r6", "r7", "r8", "r9")
        uECC_ARM_S256_RND_INIT(12, "r9", "r10", "r11", "r4", "r5", "r6", "r7", "r8")
        uECC_ARM_S256_RND_INIT(16, "r8", "r9", "r10", "r11", "r4", "r5", "r6", "r7")
        uECC_ARM_S256_RND_INIT(20, "r7", "r8", "r9", "r10", "r11", "r4", "r5", "r6")
        uECC_ARM_S256_RND_INIT(24, "r6", "r7", "r8", "r9", "r10", "r11", "r4", "r5")
        uECC_ARM_S256_RND_INIT(28, "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r4")
        "add   r3, r3, #32 \n\t"
        "cmp   r3, lr \n\t"
        "bne   2b \n\t"

        /* Rounds 16..63 (6 x 8 rounds; lr toggles 0 <-> 32 each iteration). */
        "mov   lr, #0 \n\t"
        "3: \n\t"
        uECC_ARM_S256_RND_SCHED(0,  4,  36, 56, "r4",  "r5",  "r6",  "r7",  "r8",  "r9",  "r10", "r11")
        uECC_ARM_S256_RND_SCHED(4,  8,  40, 60, "r11", "r4",  "r5",  "r6",  "r7",  "r8",  "r9",  "r10")
        uECC_ARM_S256_RND_SCHED(8,  12, 44, 0,  "r10", "r11", "r4",  "r5",  "r6",  "r7",  "r8",  "r9")
        uECC_ARM_S256_RND_SCHED(12, 16, 48, 4,  "r9",  "r10", "r11", "r4",  "r5",  "r6",  "r7",  "r8")
        uECC_ARM_S256_RND_SCHED(16, 20, 52, 8,  "r8",  "r9",  "r10", "r11", "r4",  "r5",  "r6",  "r7")
        uECC_ARM_S256_RND_SCHED(20, 24, 56, 12, "r7",  "r8",  "r9",  "r10", "r11", "r4",  "r5",  "r6")
        uECC_ARM_S256_RND_SCHED(24, 28, 60, 16, "r6",  "r7",  "r8",  "r9",  "r10", "r11", "r4",  "r5")
        uECC_ARM_S256_RND_SCHED(28, 32, 0,  20, "r5",  "r6",  "r7",  "r8",  "r9",  "r10", "r11", "r4")
        "eor   lr, lr, #32 \n\t"
        "ldr   r0, [sp, #64] \n\t"
        "cmp   r12, r0 \n\t"
        "bne   3b \n\t"

        /* state[0..7] += {r4..r11}. */
        "ldr   r0, [sp, #72] \n\t"
        "ldmia r0, {r1, r2, r3, lr} \n\t"
        "add   r4, r4, r1 \n\t"
        "add   r5, r5, r2 \n\t"
        "add   r6, r6, r3 \n\t"
        "add   r7, r7, lr \n\t"
        "stmia r0!, {r4-r7} \n\t"
        "ldmia r0, {r1, r2, r3, lr} \n\t"
        "add   r8, r8, r1 \n\t"
        "add   r9, r9, r2 \n\t"
        "add   r10, r10, r3 \n\t"
        "add   r11, r11, lr \n\t"
        "stmia r0, {r8-r11} \n\t"

        /* Wipe W[0..15] and scratch on stack before returning. */
        "mov   r0, #0 \n\t"
        "mov   r1, sp \n\t"
        "add   r2, sp, #68 \n\t"
        "4: \n\t"
        "str   r0, [r1], #4 \n\t"
        "cmp   r1, r2 \n\t"
        "bne   4b \n\t"

        "add   sp, sp, #72 \n\t"
        "pop   {r0, r4-r11, lr} \n\t"
        "bx    lr \n\t"
        RESUME_SYNTAX
    );
}

#undef uECC_ARM_S256_RND_CORE
#undef uECC_ARM_S256_RND_INIT
#undef uECC_ARM_S256_RND_SCHED

#define asm_sha256_compress 1
#define uECC_EMBEDDED_SHA256_COMPRESS arm_sha256_compress

#endif /* uECC_SUPPORTS_SHA256 */

/* ============================================================================
   ARM32 / Thumb-2 SHA-512 Compression (GPR-only, zero VFP, ~450 B Flash)
   Guarded by (uECC_SHA_COMPACT == 0 || 3) so state and sha512_K are 8B-aligned.
   ============================================================================ */

#if uECC_NEED_BUILTIN_SHA512 && ((uECC_SHA_COMPACT == 0) || (uECC_SHA_COMPACT == 3)) && !defined(asm_sha512_compress)

__attribute__((naked, noinline))
static void arm_sha512_compress(void *state_ptr uECC_MAYBE_UNUSED,
                                const uint8_t block[128] uECC_MAYBE_UNUSED,
                                const void *k_tbl_ptr uECC_MAYBE_UNUSED) {
    __asm__ volatile (
        ".syntax unified \n\t"
        "push  {r0, r4-r11, lr} \n\t"       /* 40 B; saved state at [sp, #192] after sub #192 */
        "sub   sp, sp, #192 \n\t"           /* W[0..15] at [sp, #0..#127], v[0..7] at [sp, #128..#191] */
        "mov   r9, r2 \n\t"                 /* r9 = kp */
        "add   r8, sp, #128 \n\t"           /* r8 = &v[0] */

        /* Load 16 big-endian 64-bit words from block (r1) -> W[0..15] (little-endian (lo, hi)). */
        "mov   r4, sp \n\t"
        "1: \n\t"
        uECC_ARM_LD_BE32_POST("r3", "r1", "r5")
        uECC_ARM_LD_BE32_POST("r2", "r1", "r5")
        "stmia r4!, {r2, r3} \n\t"
        "cmp   r4, r8 \n\t"
        "bne   1b \n\t"

        /* Copy state[0..7] (64 B) -> v[0..7] ([r8]). */
        "ldr   r0, [sp, #192] \n\t"
        "mov   r1, r8 \n\t"
        "ldmia r0!, {r2-r5} \n\t"  "stmia r1!, {r2-r5} \n\t"
        "ldmia r0!, {r2-r5} \n\t"  "stmia r1!, {r2-r5} \n\t"
        "ldmia r0!, {r2-r5} \n\t"  "stmia r1!, {r2-r5} \n\t"
        "ldmia r0!, {r2-r5} \n\t"  "stmia r1!, {r2-r5} \n\t"

        "mov   r10, #0 \n\t"                /* r10 = rnd (0..79) */
        "mov   r11, #0 \n\t"                /* r11 = head (0, 8, .., 56) */

        /* ==================== Main 80-round loop ==================== */
        "2: \n\t"
        "cmp   r10, #16 \n\t"
        "bhs   3f \n\t"
        "add   r0, sp, r10, lsl #3 \n\t"
        "ldmia r0, {r4, r5} \n\t"           /* (r4, r5) = W[rnd] */
        "b     4f \n\t"

        "3: \n\t"
        /* w15 = W[(rnd + 1) & 15] -> s0(w15) in (r4, r5) */
        "add   r0, r10, #1 \n\t"
        "and   r0, r0, #15 \n\t"
        "add   r0, sp, r0, lsl #3 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "lsr   r4, r2, #1 \n\t"
        "eor   r4, r4, r3, lsl #31 \n\t"
        "eor   r4, r4, r2, lsr #8 \n\t"
        "eor   r4, r4, r3, lsl #24 \n\t"
        "eor   r4, r4, r2, lsr #7 \n\t"
        "eor   r4, r4, r3, lsl #25 \n\t"
        "lsr   r5, r3, #1 \n\t"
        "eor   r5, r5, r2, lsl #31 \n\t"
        "eor   r5, r5, r3, lsr #8 \n\t"
        "eor   r5, r5, r2, lsl #24 \n\t"
        "eor   r5, r5, r3, lsr #7 \n\t"

        /* w2 = W[(rnd + 14) & 15] -> s1(w2) in (r6, r7) */
        "add   r0, r10, #14 \n\t"
        "and   r0, r0, #15 \n\t"
        "add   r0, sp, r0, lsl #3 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "lsr   r6, r2, #19 \n\t"
        "eor   r6, r6, r3, lsl #13 \n\t"
        "eor   r6, r6, r3, lsr #29 \n\t"
        "eor   r6, r6, r2, lsl #3 \n\t"
        "eor   r6, r6, r2, lsr #6 \n\t"
        "eor   r6, r6, r3, lsl #26 \n\t"
        "lsr   r7, r3, #19 \n\t"
        "eor   r7, r7, r2, lsl #13 \n\t"
        "eor   r7, r7, r2, lsr #29 \n\t"
        "eor   r7, r7, r3, lsl #3 \n\t"
        "eor   r7, r7, r3, lsr #6 \n\t"

        "adds  r4, r4, r6 \n\t"
        "adc   r5, r5, r7 \n\t"
        /* + W[(rnd + 9) & 15] */
        "add   r0, r10, #9 \n\t"
        "and   r0, r0, #15 \n\t"
        "add   r0, sp, r0, lsl #3 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "adds  r4, r4, r2 \n\t"
        "adc   r5, r5, r3 \n\t"
        /* + W[rnd & 15] and store back */
        "and   r0, r10, #15 \n\t"
        "add   r0, sp, r0, lsl #3 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "adds  r4, r4, r2 \n\t"
        "adc   r5, r5, r3 \n\t"
        "stmia r0, {r4, r5} \n\t"

        "4: \n\t"
        /* (r4, r5) = wi; add K[rnd] + v[h] */
        "ldmia r9!, {r0, r1} \n\t"
        "adds  r4, r4, r0 \n\t"
        "adc   r5, r5, r1 \n\t"
        "add   r0, r11, #56 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r0, r1} \n\t"
        "adds  r4, r4, r0 \n\t"
        "adc   r5, r5, r1 \n\t"

        /* Load e -> (r2, r3); S1(e) = ROTR(14)^ROTR(18)^ROTR(41) -> (r6, r7) */
        "add   r0, r11, #32 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "lsr   r6, r2, #14 \n\t"
        "eor   r6, r6, r3, lsl #18 \n\t"
        "eor   r6, r6, r2, lsr #18 \n\t"
        "eor   r6, r6, r3, lsl #14 \n\t"
        "eor   r6, r6, r3, lsr #9 \n\t"
        "eor   r6, r6, r2, lsl #23 \n\t"
        "lsr   r7, r3, #14 \n\t"
        "eor   r7, r7, r2, lsl #18 \n\t"
        "eor   r7, r7, r3, lsr #18 \n\t"
        "eor   r7, r7, r2, lsl #14 \n\t"
        "eor   r7, r7, r2, lsr #9 \n\t"
        "eor   r7, r7, r3, lsl #23 \n\t"
        "adds  r4, r4, r6 \n\t"
        "adc   r5, r5, r7 \n\t"

        /* + Ch(e, f, g) = ((f ^ g) & e) ^ g */
        "add   r0, r11, #40 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r6, r7} \n\t"
        "add   r0, r11, #48 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r12, lr} \n\t"
        "eor   r6, r6, r12 \n\t"
        "and   r6, r6, r2 \n\t"
        "eor   r6, r6, r12 \n\t"
        "eor   r7, r7, lr \n\t"
        "and   r7, r7, r3 \n\t"
        "eor   r7, r7, lr \n\t"
        "adds  r4, r4, r6 \n\t"
        "adc   r5, r5, r7 \n\t"             /* (r4, r5) = temp1 */

        /* v[d] += temp1 */
        "add   r0, r11, #24 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "adds  r2, r2, r4 \n\t"
        "adc   r3, r3, r5 \n\t"
        "stmia r0, {r2, r3} \n\t"

        /* Load a -> (r2, r3); temp1 += S0(a) = ROTR(28)^ROTR(34)^ROTR(39) */
        "add   r0, r8, r11 \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "lsr   r6, r2, #28 \n\t"
        "eor   r6, r6, r3, lsl #4 \n\t"
        "eor   r6, r6, r3, lsr #2 \n\t"
        "eor   r6, r6, r2, lsl #30 \n\t"
        "eor   r6, r6, r3, lsr #7 \n\t"
        "eor   r6, r6, r2, lsl #25 \n\t"
        "lsr   r7, r3, #28 \n\t"
        "eor   r7, r7, r2, lsl #4 \n\t"
        "eor   r7, r7, r2, lsr #2 \n\t"
        "eor   r7, r7, r3, lsl #30 \n\t"
        "eor   r7, r7, r2, lsr #7 \n\t"
        "eor   r7, r7, r3, lsl #25 \n\t"
        "adds  r4, r4, r6 \n\t"
        "adc   r5, r5, r7 \n\t"

        /* + Maj(a, b, c) = (a & (b | c)) | (b & c) */
        "add   r0, r11, #8 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r6, r7} \n\t"
        "add   r0, r11, #16 \n\t"
        "and   r0, r0, #56 \n\t"
        "add   r0, r8, r0 \n\t"
        "ldmia r0, {r12, lr} \n\t"
        "orr   r0, r6, r12 \n\t"
        "and   r0, r0, r2 \n\t"
        "and   r1, r6, r12 \n\t"
        "orr   r0, r0, r1 \n\t"
        "orr   r1, r7, lr \n\t"
        "and   r1, r1, r3 \n\t"
        "and   r6, r7, lr \n\t"
        "orr   r1, r1, r6 \n\t"
        "adds  r4, r4, r0 \n\t"
        "adc   r5, r5, r1 \n\t"             /* (r4, r5) = temp1 + temp2 = new a */

        /* v[h] = new a; head = (head - 8) & 56 */
        "add   r11, r11, #56 \n\t"
        "and   r11, r11, #56 \n\t"
        "add   r0, r8, r11 \n\t"
        "stmia r0, {r4, r5} \n\t"

        "add   r10, r10, #1 \n\t"
        "cmp   r10, #80 \n\t"
        "blo   2b \n\t"

        /* Add v[0..7] into state[0..7] (head == 0 after 80 rounds). */
        "ldr   r0, [sp, #192] \n\t"
        "mov   r1, r8 \n\t"
        "mov   r10, #8 \n\t"
        "5: \n\t"
        "ldmia r0, {r2, r3} \n\t"
        "ldmia r1!, {r4, r5} \n\t"
        "adds  r2, r2, r4 \n\t"
        "adc   r3, r3, r5 \n\t"
        "stmia r0!, {r2, r3} \n\t"
        "subs  r10, r10, #1 \n\t"
        "bne   5b \n\t"

        /* Wipe W[0..15] and v[0..7] (192 B) before returning. */
        "mov   r0, #0 \n\t"
        "mov   r1, sp \n\t"
        "add   r2, sp, #192 \n\t"
        "6: \n\t"
        "str   r0, [r1], #4 \n\t"
        "cmp   r1, r2 \n\t"
        "bne   6b \n\t"

        "add   sp, sp, #192 \n\t"
        "pop   {r0, r4-r11, lr} \n\t"
        "bx    lr \n\t"
        RESUME_SYNTAX
    );
}

#define asm_sha512_compress 1
#define uECC_EMBEDDED_SHA512_COMPRESS arm_sha512_compress

#endif /* uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT == 0 || 3) */

#undef uECC_ARM_LD_BE32_POST

#elif uECC_IS_ARM_THUMB

/* ============================================================================
   Thumb-1 (Cortex-M0 / M0+) Fast & Compact Low-Register SHA-256 & SHA-512
   - 100% alignment-safe on ARMv6-M (no unaligned ldr HardFault).
   - Zero NOINLINE helper-call thrash; uses inline rors/bics/adds/adcs.
   - Strictly constant-time (zero data-dependent branches) and full stack wipe.
   ============================================================================ */

static __inline__ __attribute__((always_inline)) uint32_t thumb1_load_be32(const uint8_t *p) {
#if defined(__ARM_ARCH) && (__ARM_ARCH >= 6)
    /* block is always ctx->buf (offset 40 / 72, >= 4-byte aligned). */
    uint32_t v;
    __asm__ (
        ".syntax unified \n\t"
        "ldr   %0, [%1] \n\t"
        "rev   %0, %0 \n\t"
        RESUME_SYNTAX
        : "=&l" (v)
        : "l" (p), "m" (*(const uint8_t (*)[4])p)
    );
    return v;
#else
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  |  (uint32_t)p[3];
#endif
}

#if uECC_SUPPORTS_SHA256

/* Inline nested Thumb-1 rors (zero call overhead, beats 2-shift+or by 2+ insns each). */
static __inline__ __attribute__((always_inline)) uint32_t thumb1_sha256_S1(uint32_t e) {
    uint32_t r, t;
    __asm__ (
        ".syntax unified \n\t"
        "movs  %[r], %[e] \n\t"
        "movs  %[t], #14 \n\t"  "rors  %[r], %[t] \n\t"  "eors  %[r], %[e] \n\t"
        "movs  %[t], #5 \n\t"   "rors  %[r], %[t] \n\t"  "eors  %[r], %[e] \n\t"
        "movs  %[t], #6 \n\t"   "rors  %[r], %[t] \n\t"
        RESUME_SYNTAX
        : [r] "=&l" (r), [t] "=&l" (t)
        : [e] "l" (e)
        : "cc"
    );
    return r;
}

static __inline__ __attribute__((always_inline)) uint32_t thumb1_sha256_S0(uint32_t a) {
    uint32_t r, t;
    __asm__ (
        ".syntax unified \n\t"
        "movs  %[r], %[a] \n\t"
        "movs  %[t], #9 \n\t"   "rors  %[r], %[t] \n\t"  "eors  %[r], %[a] \n\t"
        "movs  %[t], #11 \n\t"  "rors  %[r], %[t] \n\t"  "eors  %[r], %[a] \n\t"
        "movs  %[t], #2 \n\t"   "rors  %[r], %[t] \n\t"
        RESUME_SYNTAX
        : [r] "=&l" (r), [t] "=&l" (t)
        : [a] "l" (a)
        : "cc"
    );
    return r;
}

static __inline__ __attribute__((always_inline)) uint32_t thumb1_sha256_s0(uint32_t x) {
    uint32_t r, t;
    __asm__ (
        ".syntax unified \n\t"
        "movs  %[r], %[x] \n\t"
        "movs  %[t], #11 \n\t"  "rors  %[r], %[t] \n\t"  "eors  %[r], %[x] \n\t"
        "movs  %[t], #7 \n\t"   "rors  %[r], %[t] \n\t"
        "lsrs  %[t], %[x], #3 \n\t"  "eors  %[r], %[t] \n\t"
        RESUME_SYNTAX
        : [r] "=&l" (r), [t] "=&l" (t)
        : [x] "l" (x)
        : "cc"
    );
    return r;
}

static __inline__ __attribute__((always_inline)) uint32_t thumb1_sha256_s1(uint32_t x) {
    uint32_t r, t;
    __asm__ (
        ".syntax unified \n\t"
        "movs  %[r], %[x] \n\t"
        "movs  %[t], #2 \n\t"   "rors  %[r], %[t] \n\t"  "eors  %[r], %[x] \n\t"
        "movs  %[t], #17 \n\t"  "rors  %[r], %[t] \n\t"
        "lsrs  %[t], %[x], #10 \n\t" "eors  %[r], %[t] \n\t"
        RESUME_SYNTAX
        : [r] "=&l" (r), [t] "=&l" (t)
        : [x] "l" (x)
        : "cc"
    );
    return r;
}

uECC_CT_NOINLINE static void thumb1_sha256_compress(uint32_t state[8],
                                                    const uint8_t block[64],
                                                    const uint32_t k_tbl[64]) {
    uint32_t W[16];
    uint32_t a, b, c, d, e, f, g, h;
    unsigned i;

    for (i = 0; i < 16u; ++i) {
        W[i] = thumb1_load_be32(block + i * 4u);
    }

    a = state[0]; b = state[1]; c = state[2]; d = state[3];
    e = state[4]; f = state[5]; g = state[6]; h = state[7];

    for (i = 0; i < 64u; ++i) {
        uint32_t w, ch, temp1, temp2;
        if (i < 16u) {
            w = W[i];
        } else {
            w = W[i & 15u] + thumb1_sha256_s0(W[(i + 1u) & 15u]) +
                W[(i + 9u) & 15u] + thumb1_sha256_s1(W[(i + 14u) & 15u]);
            W[i & 15u] = w;
        }
        {
            uint32_t ch1 = f, ch2 = g;
            __asm__ (
                ".syntax unified \n\t"
                "ands  %[ch1], %[e] \n\t"
                "bics  %[ch2], %[e] \n\t"
                "eors  %[ch1], %[ch2] \n\t"
                RESUME_SYNTAX
                : [ch1] "+&l" (ch1), [ch2] "+l" (ch2)
                : [e] "l" (e)
                : "cc"
            );
            ch = ch1;
        }
        temp1 = h + thumb1_sha256_S1(e) + ch + k_tbl[i] + w;
        temp2 = thumb1_sha256_S0(a) + ((a & (b | c)) | (b & c));
        h = g; g = f; f = e; e = d + temp1;
        d = c; c = b; b = a; a = temp1 + temp2;
    }

    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;

    {
        volatile uint32_t *wp = W;
        for (i = 0; i < 16u; ++i) {
            wp[i] = 0;
        }
    }
}

#define asm_sha256_compress 1
#define uECC_EMBEDDED_SHA256_COMPRESS thumb1_sha256_compress

#endif /* uECC_SUPPORTS_SHA256 */

#if uECC_NEED_BUILTIN_SHA512 && ((uECC_SHA_COMPACT == 0) || (uECC_SHA_COMPACT == 3))

static __inline__ __attribute__((always_inline)) uint64_t thumb1_rotr64(uint64_t x, unsigned n) {
    uint32_t lo = (uint32_t)x;
    uint32_t hi = (uint32_t)(x >> 32);
    uint32_t rlo, rhi;
    if (n < 32u) {
        rlo = (lo >> n) | (hi << (32u - n));
        rhi = (hi >> n) | (lo << (32u - n));
    } else {
        unsigned s = n - 32u;
        rlo = (hi >> s) | (lo << (32u - s));
        rhi = (lo >> s) | (hi << (32u - s));
    }
    return ((uint64_t)rhi << 32) | (uint64_t)rlo;
}

static __inline__ __attribute__((always_inline)) uint64_t thumb1_shr64(uint64_t x, unsigned n) {
    uint32_t lo = (uint32_t)x;
    uint32_t hi = (uint32_t)(x >> 32);
    uint32_t rlo = (lo >> n) | (hi << (32u - n));
    uint32_t rhi = hi >> n;
    return ((uint64_t)rhi << 32) | (uint64_t)rlo;
}

static __inline__ __attribute__((always_inline)) uint64_t thumb1_ch64(uint64_t e,
                                                                      uint64_t f,
                                                                      uint64_t g) {
    uint32_t e0 = (uint32_t)e, e1 = (uint32_t)(e >> 32);
    uint32_t f0 = (uint32_t)f, f1 = (uint32_t)(f >> 32);
    uint32_t g0 = (uint32_t)g, g1 = (uint32_t)(g >> 32);
    __asm__ (
        ".syntax unified \n\t"
        "ands  %[f0], %[e0] \n\t"  "bics  %[g0], %[e0] \n\t"  "eors  %[f0], %[g0] \n\t"
        "ands  %[f1], %[e1] \n\t"  "bics  %[g1], %[e1] \n\t"  "eors  %[f1], %[g1] \n\t"
        RESUME_SYNTAX
        : [f0] "+&l" (f0), [g0] "+&l" (g0), [f1] "+&l" (f1), [g1] "+l" (g1)
        : [e0] "l" (e0), [e1] "l" (e1)
        : "cc"
    );
    return ((uint64_t)f1 << 32) | (uint64_t)f0;
}

uECC_CT_NOINLINE static void thumb1_sha512_compress(void *state_ptr,
                                                    const uint8_t block[128],
                                                    const void *k_tbl_ptr) {
    uint64_t *state = (uint64_t *)state_ptr;
    const uint64_t *kp = (const uint64_t *)k_tbl_ptr;
    uint64_t W[16];
    uint64_t a, b, c, d, e, f, g, h;
    unsigned i;

    for (i = 0; i < 16u; ++i) {
        uint32_t hi = thumb1_load_be32(block + i * 8u);
        uint32_t lo = thumb1_load_be32(block + i * 8u + 4u);
        W[i] = ((uint64_t)hi << 32) | (uint64_t)lo;
    }

    a = state[0]; b = state[1]; c = state[2]; d = state[3];
    e = state[4]; f = state[5]; g = state[6]; h = state[7];

    for (i = 0; i < 80u; ++i) {
        uint64_t wi, S1, S0, ch, maj, t1, t2;
        if (i < 16u) {
            wi = W[i];
        } else {
            uint64_t w1 = W[(i + 1u) & 15u];
            uint64_t w14 = W[(i + 14u) & 15u];
            uint64_t s0 = thumb1_rotr64(w1, 1u) ^ thumb1_rotr64(w1, 8u) ^ thumb1_shr64(w1, 7u);
            uint64_t s1 = thumb1_rotr64(w14, 19u) ^ thumb1_rotr64(w14, 61u) ^ thumb1_shr64(w14, 6u);
            wi = W[i & 15u] + s0 + W[(i + 9u) & 15u] + s1;
            W[i & 15u] = wi;
        }
        S1 = thumb1_rotr64(e, 14u) ^ thumb1_rotr64(e, 18u) ^ thumb1_rotr64(e, 41u);
        ch = thumb1_ch64(e, f, g);
        t1 = h + S1 + ch + kp[i] + wi;
        S0 = thumb1_rotr64(a, 28u) ^ thumb1_rotr64(a, 34u) ^ thumb1_rotr64(a, 39u);
        maj = (a & (b | c)) | (b & c);
        t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
    state[4] += e; state[5] += f; state[6] += g; state[7] += h;

    {
        volatile uint64_t *wp = W;
        for (i = 0; i < 16u; ++i) {
            wp[i] = 0;
        }
    }
}

#define asm_sha512_compress 1
#define uECC_EMBEDDED_SHA512_COMPRESS thumb1_sha512_compress

#endif /* uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT == 0 || 3) */

#endif /* uECC_IS_ARM32_OR_THUMB2 / uECC_IS_ARM_THUMB */

#endif /* ARM && uECC_EMBEDDED_SHA_ASM && little-endian */

#endif /* _UECC_ASM_ARM_SHA_H_ */
