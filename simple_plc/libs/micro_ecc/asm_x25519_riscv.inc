/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Constant-time F_{2^255-19} (mod 2^256 - 38) inline assembly for RISC-V
   (RV32IM(C) and RV64IM(C), excluding RV32E). Avoids s0/fp, sp, ra, gp, tp so
   it compiles safely under GCC and Clang with or without -fomit-frame-pointer.
   Included by x25519.inc. */

#ifndef _UECC_ASM_X25519_RISCV_H_
#define _UECC_ASM_X25519_RISCV_H_

/* ============================================================================
   RV32IM(C) F_{2^255-19} constant-time assembly (8 x 32-bit limbs)
   ============================================================================ */
#if uECC_IS_RISCV32_ASM && uECC_X25519_ASM_FE && (uECC_OPTIMIZATION_LEVEL >= 1)

/* Fold carry (in t1, <= 39) * 38 into (a3, a4, a5, a6, a7, s1, s2, s3) and store to a0. */
#define uECC_RV32_FE_REDUCE_FOLD_STORE(r5, r6, r7) \
    "mul   t1, t1, t6 \n\t" \
    "add   a3, a3, t1 \n\t" \
    "sltu  t1, a3, t1 \n\t" \
    "add   a4, a4, t1 \n\t" \
    "sltu  t1, a4, t1 \n\t" \
    "add   a5, a5, t1 \n\t" \
    "sltu  t1, a5, t1 \n\t" \
    "add   a6, a6, t1 \n\t" \
    "sltu  t1, a6, t1 \n\t" \
    "add   a7, a7, t1 \n\t" \
    "sltu  t1, a7, t1 \n\t" \
    "add   " r5 ", " r5 ", t1 \n\t" \
    "sltu  t1, " r5 ", t1 \n\t" \
    "add   " r6 ", " r6 ", t1 \n\t" \
    "sltu  t1, " r6 ", t1 \n\t" \
    "add   " r7 ", " r7 ", t1 \n\t" \
    "sltu  t1, " r7 ", t1 \n\t" \
    "sub   t1, zero, t1 \n\t" \
    "andi  t1, t1, 38 \n\t" \
    "add   a3, a3, t1 \n\t" \
    "sw    a3, 0(a0) \n\t" \
    "sw    a4, 4(a0) \n\t" \
    "sw    a5, 8(a0) \n\t" \
    "sw    a6, 12(a0) \n\t" \
    "sw    a7, 16(a0) \n\t" \
    "sw    " r5 ", 20(a0) \n\t" \
    "sw    " r6 ", 24(a0) \n\t" \
    "sw    " r7 ", 28(a0) \n\t"

#if !(uECC_X25519_FUSED_MUL && uECC_ASM_MULT_UNROLL) || (uECC_SQUARE_FUNC && !uECC_ASM_384_OPT)
/* Constant-time fe25519_reduce512(result, product): result = (lo + 38 * hi) mod (2^256 - 38).
   Uses only 3 callee-saved registers (s1..s3). Alias-safe for result == product. */
#define uECC_RV32_FE_RED_COL(dst, off_lo, off_hi) \
    "lw    t2, " #off_lo "(a1) \n\t" \
    "lw    t3, " #off_hi "(a1) \n\t" \
    "mul   t4, t3, t6 \n\t" \
    "mulhu t5, t3, t6 \n\t" \
    "add   t4, t4, t1 \n\t" \
    "sltu  t0, t4, t1 \n\t" \
    "add   t5, t5, t0 \n\t" \
    "add   " dst ", t4, t2 \n\t" \
    "sltu  t0, " dst ", t2 \n\t" \
    "add   t1, t5, t0 \n\t"

uECC_NOINLINE static void fe25519_reduce512(uint32_t *result, uint32_t *product) {
    register uint32_t *a0 __asm__("a0") = result;
    register uint32_t *a1 __asm__("a1") = product;
    __asm__ volatile (
        "li    t6, 38 \n\t"
        "lw    t2, 0(a1) \n\t"
        "lw    t3, 32(a1) \n\t"
        "mul   t4, t3, t6 \n\t"
        "mulhu t1, t3, t6 \n\t"
        "add   a3, t4, t2 \n\t"
        "sltu  t0, a3, t2 \n\t"
        "add   t1, t1, t0 \n\t"
        uECC_RV32_FE_RED_COL("a4",  4, 36)
        uECC_RV32_FE_RED_COL("a5",  8, 40)
        uECC_RV32_FE_RED_COL("a6", 12, 44)
        uECC_RV32_FE_RED_COL("a7", 16, 48)
        uECC_RV32_FE_RED_COL("s1", 20, 52)
        uECC_RV32_FE_RED_COL("s2", 24, 56)
        uECC_RV32_FE_RED_COL("s3", 28, 60)
        uECC_RV32_FE_REDUCE_FOLD_STORE("s1", "s2", "s3")
        : "+r" (a0), "+r" (a1)
        :
        : "a3", "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3",
          "memory"
    );
}
#define asm_fe25519_reduce512 1
#undef uECC_RV32_FE_RED_COL
#endif /* !(uECC_X25519_FUSED_MUL && uECC_ASM_MULT_UNROLL) || uECC_SQUARE_FUNC */

#if uECC_X25519_FUSED_MUL && uECC_ASM_MULT_UNROLL
/* Fused F_{2^255-19} multiplication: keeps b[0..7] in s1..s8, streams lo[0..7] to a
   32-byte stack buffer (half of product[16]), keeps hi[0..7] in a3..a7, s9..s11, and
   reduces mod 2^256 - 38 inline without a second call or spilling hi[0..7].
   Alias-safe for any overlap between r, a, and b. */
#define uECC_RV32_FE_MUL0(dst, mreg, bj) \
    "mul   t2, " mreg ", " bj " \n\t" \
    "mulhu t3, " mreg ", " bj " \n\t" \
    "add   " dst ", t2, t1 \n\t" \
    "sltu  t4, " dst ", t1 \n\t" \
    "add   t1, t3, t4 \n\t"

#define uECC_RV32_FE_MAC0(dst, mreg, bj, acc) \
    "mul   t2, " mreg ", " bj " \n\t" \
    "mulhu t1, " mreg ", " bj " \n\t" \
    "add   " dst ", t2, " acc " \n\t" \
    "sltu  t4, " dst ", " acc " \n\t" \
    "add   t1, t1, t4 \n\t"

#define uECC_RV32_FE_MAC(dst, cout, mreg, bj, src_acc) \
    "mul   t2, " mreg ", " bj " \n\t" \
    "mulhu t3, " mreg ", " bj " \n\t" \
    "add   t2, t2, t1 \n\t" \
    "sltu  t4, t2, t1 \n\t" \
    "add   t3, t3, t4 \n\t" \
    "add   " dst ", " src_acc ", t2 \n\t" \
    "sltu  t4, " dst ", t2 \n\t" \
    "add   " cout ", t3, t4 \n\t"

#define uECC_RV32_FE_INL_RED(reg, off) \
    "lw    t2, " #off "(t5) \n\t" \
    "mul   t4, " reg ", t6 \n\t" \
    "mulhu t3, " reg ", t6 \n\t" \
    "add   t4, t4, t1 \n\t" \
    "sltu  t0, t4, t1 \n\t" \
    "add   t3, t3, t0 \n\t" \
    "add   " reg ", t4, t2 \n\t" \
    "sltu  t0, " reg ", t2 \n\t" \
    "add   t1, t3, t0 \n\t"

uECC_NOINLINE static void fe25519_mul(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    uint32_t lo[8];
    register uint32_t *a0 __asm__("a0") = r;
    register const uint32_t *a1 __asm__("a1") = a;
    register const uint32_t *a2 __asm__("a2") = b;
    register uint32_t *a3 __asm__("a3") = lo;
    __asm__ volatile (
        "lw    s1, 0(a2) \n\t"
        "lw    s2, 4(a2) \n\t"
        "lw    s3, 8(a2) \n\t"
        "lw    s4, 12(a2) \n\t"
        "lw    s5, 16(a2) \n\t"
        "lw    s6, 20(a2) \n\t"
        "lw    s7, 24(a2) \n\t"
        "lw    s8, 28(a2) \n\t"
        "mv    t5, a3 \n\t"         /* base &lo[0] */
        "mv    a2, a3 \n\t"         /* advancing lo ptr */
        "addi  t6, a1, 32 \n\t"     /* &a[8] */
        /* Row 0 */
        "lw    t0, 0(a1) \n\t"
        "addi  a1, a1, 4 \n\t"
        "mul   t2, t0, s1 \n\t"
        "mulhu t1, t0, s1 \n\t"
        "sw    t2, 0(a2) \n\t"
        "addi  a2, a2, 4 \n\t"
        uECC_RV32_FE_MUL0("a3", "t0", "s2")
        uECC_RV32_FE_MUL0("a4", "t0", "s3")
        uECC_RV32_FE_MUL0("a5", "t0", "s4")
        uECC_RV32_FE_MUL0("a6", "t0", "s5")
        uECC_RV32_FE_MUL0("a7", "t0", "s6")
        uECC_RV32_FE_MUL0("s9", "t0", "s7")
        uECC_RV32_FE_MUL0("s10", "t0", "s8")
        "mv    s11, t1 \n\t"
        /* Rows 1..7 */
        "1: \n\t"
        "lw    t0, 0(a1) \n\t"
        "addi  a1, a1, 4 \n\t"
        uECC_RV32_FE_MAC0("t2", "t0", "s1", "a3")
        "sw    t2, 0(a2) \n\t"
        "addi  a2, a2, 4 \n\t"
        uECC_RV32_FE_MAC("a3", "t1", "t0", "s2", "a4")
        uECC_RV32_FE_MAC("a4", "t1", "t0", "s3", "a5")
        uECC_RV32_FE_MAC("a5", "t1", "t0", "s4", "a6")
        uECC_RV32_FE_MAC("a6", "t1", "t0", "s5", "a7")
        uECC_RV32_FE_MAC("a7", "t1", "t0", "s6", "s9")
        uECC_RV32_FE_MAC("s9", "t1", "t0", "s7", "s10")
        uECC_RV32_FE_MAC("s10", "s11", "t0", "s8", "s11")
        "bne   a1, t6, 1b \n\t"
        /* Inline *38 reduction: hi[0..7] already in a3..a7, s9..s11; lo[0..7] at 0..28(t5) */
        "li    t6, 38 \n\t"
        "lw    t2, 0(t5) \n\t"
        "mul   t4, a3, t6 \n\t"
        "mulhu t1, a3, t6 \n\t"
        "add   a3, t4, t2 \n\t"
        "sltu  t0, a3, t2 \n\t"
        "add   t1, t1, t0 \n\t"
        uECC_RV32_FE_INL_RED("a4", 4)
        uECC_RV32_FE_INL_RED("a5", 8)
        uECC_RV32_FE_INL_RED("a6", 12)
        uECC_RV32_FE_INL_RED("a7", 16)
        uECC_RV32_FE_INL_RED("s9", 20)
        uECC_RV32_FE_INL_RED("s10", 24)
        uECC_RV32_FE_INL_RED("s11", 28)
        uECC_RV32_FE_REDUCE_FOLD_STORE("s9", "s10", "s11")
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3)
        :
        : "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11",
          "memory"
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC && uECC_ASM_384_OPT
/* Fused RV32IM F_{2^255-19} squaring: 28 upper-triangle cross products + doubling + 8 diagonal
   squares (36 muls vs 64 in fe25519_mul), followed immediately by inline *38 reduction in the
   same inline-asm frame (zero second call / register spill overhead). Alias-safe for r == a. */
#if uECC_RV_HAS_ZBA
    #define uECC_RV32_FE_SH1ADD(rd, rs1, rs2) "sh1add " rd ", " rs1 ", " rs2 " \n\t"
#else
    #define uECC_RV32_FE_SH1ADD(rd, rs1, rs2) "slli " rd ", " rs1 ", 1 \n\t" "or " rd ", " rd ", " rs2 " \n\t"
#endif

#define uECC_RV32_FE_SQ_RED_COL(dst, off_lo, off_hi) \
    "lw    t2, " #off_lo "(a1) \n\t" \
    "lw    t3, " #off_hi "(a1) \n\t" \
    "mul   t4, t3, t6 \n\t" \
    "mulhu t5, t3, t6 \n\t" \
    "add   t4, t4, t1 \n\t" \
    "sltu  t0, t4, t1 \n\t" \
    "add   t5, t5, t0 \n\t" \
    "add   " dst ", t4, t2 \n\t" \
    "sltu  t0, " dst ", t2 \n\t" \
    "add   t1, t5, t0 \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_sq(uint32_t *r, const uint32_t *a) {
    uint32_t prod[16];
    register uint32_t *a0 __asm__("a0") = r;
    register const uint32_t *a1 __asm__("a1") = a;
    register uint32_t *a2 __asm__("a2") = prod;
    __asm__ volatile (
        "mv    t5, a0 \n\t"
        "mv    t6, a2 \n\t"
        "mv    a0, a2 \n\t"
        "lw    s1, 0(a1) \n\t"
        "lw    s2, 4(a1) \n\t"
        "lw    s3, 8(a1) \n\t"
        "lw    s4, 12(a1) \n\t"
        "lw    s5, 16(a1) \n\t"
        "lw    s6, 20(a1) \n\t"
        "lw    s7, 24(a1) \n\t"
        "lw    s8, 28(a1) \n\t"
        /* Row 0: a0 * a[1..7] -> prod[1..2], live a3..a7, s9 */
        "mul   t2, s1, s2 \n\t"
        "mulhu t1, s1, s2 \n\t"
        "sw    t2, 4(a0) \n\t"
        uECC_RV32_FE_MUL0("a2", "s1", "s3")
        "sw    a2, 8(a0) \n\t"
        uECC_RV32_FE_MUL0("a3", "s1", "s4")
        uECC_RV32_FE_MUL0("a4", "s1", "s5")
        uECC_RV32_FE_MUL0("a5", "s1", "s6")
        uECC_RV32_FE_MUL0("a6", "s1", "s7")
        uECC_RV32_FE_MUL0("a7", "s1", "s8")
        "mv    s9, t1 \n\t"
        /* Row 1 */
        uECC_RV32_FE_MAC0("t2", "s2", "s3", "a3")
        "sw    t2, 12(a0) \n\t"
        uECC_RV32_FE_MAC("a4", "t1", "s2", "s4", "a4")
        "sw    a4, 16(a0) \n\t"
        uECC_RV32_FE_MAC("a5", "t1", "s2", "s5", "a5")
        uECC_RV32_FE_MAC("a6", "t1", "s2", "s6", "a6")
        uECC_RV32_FE_MAC("a7", "t1", "s2", "s7", "a7")
        uECC_RV32_FE_MAC("s9", "s10", "s2", "s8", "s9")
        /* Row 2 */
        uECC_RV32_FE_MAC0("t2", "s3", "s4", "a5")
        "sw    t2, 20(a0) \n\t"
        uECC_RV32_FE_MAC("a6", "t1", "s3", "s5", "a6")
        "sw    a6, 24(a0) \n\t"
        uECC_RV32_FE_MAC("a7", "t1", "s3", "s6", "a7")
        uECC_RV32_FE_MAC("s9", "t1", "s3", "s7", "s9")
        uECC_RV32_FE_MAC("s10", "s11", "s3", "s8", "s10")
        /* Row 3 */
        uECC_RV32_FE_MAC0("t2", "s4", "s5", "a7")
        "sw    t2, 28(a0) \n\t"
        uECC_RV32_FE_MAC("s9", "t1", "s4", "s6", "s9")
        "sw    s9, 32(a0) \n\t"
        uECC_RV32_FE_MAC("s10", "t1", "s4", "s7", "s10")
        uECC_RV32_FE_MAC("s11", "a2", "s4", "s8", "s11")
        /* Row 4 */
        uECC_RV32_FE_MAC0("t2", "s5", "s6", "s10")
        "sw    t2, 36(a0) \n\t"
        uECC_RV32_FE_MAC("s11", "t1", "s5", "s7", "s11")
        "sw    s11, 40(a0) \n\t"
        uECC_RV32_FE_MAC("a2", "a3", "s5", "s8", "a2")
        /* Row 5 */
        uECC_RV32_FE_MAC0("t2", "s6", "s7", "a2")
        "sw    t2, 44(a0) \n\t"
        uECC_RV32_FE_MAC("a3", "a4", "s6", "s8", "a3")
        "sw    a3, 48(a0) \n\t"
        /* Row 6 */
        uECC_RV32_FE_MAC0("t2", "s7", "s8", "a4")
        "sw    t2, 52(a0) \n\t"
        "sw    t1, 56(a0) \n\t"
        /* Diagonal-doubling pass */
        "sw    zero, 0(a0) \n\t"
        "sw    zero, 60(a0) \n\t"
        "addi  a5, a1, 32 \n\t"
        "li    a6, 0 \n\t"
        "li    a7, 0 \n\t"
        "1: \n\t"
        "lw    t0, 0(a1) \n\t"
        "addi  a1, a1, 4 \n\t"
        "lw    t2, 0(a0) \n\t"
        "lw    t3, 4(a0) \n\t"
        uECC_RV32_FE_SH1ADD("a2", "t2", "a6")
        "srli  a6, t2, 31 \n\t"
        uECC_RV32_FE_SH1ADD("a3", "t3", "a6")
        "srli  a6, t3, 31 \n\t"
        "mul   t2, t0, t0 \n\t"
        "mulhu t3, t0, t0 \n\t"
        "add   a2, a2, a7 \n\t"
        "sltu  a7, a2, a7 \n\t"
        "add   a2, a2, t2 \n\t"
        "sltu  t4, a2, t2 \n\t"
        "or    a7, a7, t4 \n\t"
        "add   a3, a3, a7 \n\t"
        "sltu  a7, a3, a7 \n\t"
        "add   a3, a3, t3 \n\t"
        "sltu  t4, a3, t3 \n\t"
        "or    a7, a7, t4 \n\t"
        "sw    a2, 0(a0) \n\t"
        "sw    a3, 4(a0) \n\t"
        "addi  a0, a0, 8 \n\t"
        "bne   a1, a5, 1b \n\t"
        /* Inline *38 reduction: a0 = result (t5), a1 = prod (t6) */
        "mv    a0, t5 \n\t"
        "mv    a1, t6 \n\t"
        "li    t6, 38 \n\t"
        "lw    t2, 0(a1) \n\t"
        "lw    t3, 32(a1) \n\t"
        "mul   t4, t3, t6 \n\t"
        "mulhu t1, t3, t6 \n\t"
        "add   a3, t4, t2 \n\t"
        "sltu  t0, a3, t2 \n\t"
        "add   t1, t1, t0 \n\t"
        uECC_RV32_FE_SQ_RED_COL("a4",  4, 36)
        uECC_RV32_FE_SQ_RED_COL("a5",  8, 40)
        uECC_RV32_FE_SQ_RED_COL("a6", 12, 44)
        uECC_RV32_FE_SQ_RED_COL("a7", 16, 48)
        uECC_RV32_FE_SQ_RED_COL("s1", 20, 52)
        uECC_RV32_FE_SQ_RED_COL("s2", 24, 56)
        uECC_RV32_FE_SQ_RED_COL("s3", 28, 60)
        uECC_RV32_FE_REDUCE_FOLD_STORE("s1", "s2", "s3")
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11",
          "memory"
    );
}
#define asm_fe25519_sq 1
#undef uECC_RV32_FE_SH1ADD
#undef uECC_RV32_FE_SQ_RED_COL
#endif /* uECC_SQUARE_FUNC && uECC_ASM_384_OPT */
#undef uECC_RV32_FE_MUL0
#undef uECC_RV32_FE_MAC0
#undef uECC_RV32_FE_MAC
#undef uECC_RV32_FE_INL_RED
#endif /* uECC_X25519_FUSED_MUL && uECC_ASM_MULT_UNROLL */

#undef uECC_RV32_FE_REDUCE_FOLD_STORE

#if uECC_X25519_ASM_HELPERS

#define uECC_RV32_FE_ADD_STEP(dst, off) \
    "lw   t2, " #off "(a1) \n\t" \
    "lw   t3, " #off "(a2) \n\t" \
    "add  " dst ", t2, t1 \n\t" \
    "sltu t1, " dst ", t1 \n\t" \
    "add  " dst ", " dst ", t3 \n\t" \
    "sltu t0, " dst ", t3 \n\t" \
    "or   t1, t1, t0 \n\t"

#define uECC_RV32_FE_SUB_STEP(dst, off) \
    "lw   t2, " #off "(a1) \n\t" \
    "lw   t3, " #off "(a2) \n\t" \
    "sltu t0, t2, t3 \n\t" \
    "sub  t2, t2, t3 \n\t" \
    "sltu t3, t2, t1 \n\t" \
    "sub  " dst ", t2, t1 \n\t" \
    "or   t1, t0, t3 \n\t"

#define uECC_RV32_FE_FOLD_ADD(r0, r1, r2, r3, r4, r5, r6, r7, c, dst) \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "add  " r0 ", " r0 ", " c " \n\t" \
    "sltu " c ", " r0 ", " c " \n\t" \
    "add  " r1 ", " r1 ", " c " \n\t" \
    "sltu " c ", " r1 ", " c " \n\t" \
    "add  " r2 ", " r2 ", " c " \n\t" \
    "sltu " c ", " r2 ", " c " \n\t" \
    "add  " r3 ", " r3 ", " c " \n\t" \
    "sltu " c ", " r3 ", " c " \n\t" \
    "add  " r4 ", " r4 ", " c " \n\t" \
    "sltu " c ", " r4 ", " c " \n\t" \
    "add  " r5 ", " r5 ", " c " \n\t" \
    "sltu " c ", " r5 ", " c " \n\t" \
    "add  " r6 ", " r6 ", " c " \n\t" \
    "sltu " c ", " r6 ", " c " \n\t" \
    "add  " r7 ", " r7 ", " c " \n\t" \
    "sltu " c ", " r7 ", " c " \n\t" \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "add  " r0 ", " r0 ", " c " \n\t" \
    "sw   " r0 ", 0(" dst ") \n\t" \
    "sw   " r1 ", 4(" dst ") \n\t" \
    "sw   " r2 ", 8(" dst ") \n\t" \
    "sw   " r3 ", 12(" dst ") \n\t" \
    "sw   " r4 ", 16(" dst ") \n\t" \
    "sw   " r5 ", 20(" dst ") \n\t" \
    "sw   " r6 ", 24(" dst ") \n\t" \
    "sw   " r7 ", 28(" dst ") \n\t"

#define uECC_RV32_FE_FOLD_SUB(r0, r1, r2, r3, r4, r5, r6, r7, c, tmp, dst) \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "sltu " tmp ", " r0 ", " c " \n\t" \
    "sub  " r0 ", " r0 ", " c " \n\t" \
    "sltu " c ", " r1 ", " tmp " \n\t" \
    "sub  " r1 ", " r1 ", " tmp " \n\t" \
    "sltu " tmp ", " r2 ", " c " \n\t" \
    "sub  " r2 ", " r2 ", " c " \n\t" \
    "sltu " c ", " r3 ", " tmp " \n\t" \
    "sub  " r3 ", " r3 ", " tmp " \n\t" \
    "sltu " tmp ", " r4 ", " c " \n\t" \
    "sub  " r4 ", " r4 ", " c " \n\t" \
    "sltu " c ", " r5 ", " tmp " \n\t" \
    "sub  " r5 ", " r5 ", " tmp " \n\t" \
    "sltu " tmp ", " r6 ", " c " \n\t" \
    "sub  " r6 ", " r6 ", " c " \n\t" \
    "sltu " c ", " r7 ", " tmp " \n\t" \
    "sub  " r7 ", " r7 ", " tmp " \n\t" \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "sub  " r0 ", " r0 ", " c " \n\t" \
    "sw   " r0 ", 0(" dst ") \n\t" \
    "sw   " r1 ", 4(" dst ") \n\t" \
    "sw   " r2 ", 8(" dst ") \n\t" \
    "sw   " r3 ", 12(" dst ") \n\t" \
    "sw   " r4 ", 16(" dst ") \n\t" \
    "sw   " r5 ", 20(" dst ") \n\t" \
    "sw   " r6 ", 24(" dst ") \n\t" \
    "sw   " r7 ", 28(" dst ") \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_add(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *a0 __asm__("a0") = r;
    register const uint32_t *a1 __asm__("a1") = a;
    register const uint32_t *a2 __asm__("a2") = b;
    __asm__ volatile (
        "lw   t2, 0(a1) \n\t"
        "lw   t3, 0(a2) \n\t"
        "add  a3, t2, t3 \n\t"
        "sltu t1, a3, t3 \n\t"
        uECC_RV32_FE_ADD_STEP("a4", 4)
        uECC_RV32_FE_ADD_STEP("a5", 8)
        uECC_RV32_FE_ADD_STEP("a6", 12)
        uECC_RV32_FE_ADD_STEP("a7", 16)
        uECC_RV32_FE_ADD_STEP("s1", 20)
        uECC_RV32_FE_ADD_STEP("s2", 24)
        uECC_RV32_FE_ADD_STEP("s3", 28)
        uECC_RV32_FE_FOLD_ADD("a3", "a4", "a5", "a6", "a7", "s1", "s2", "s3", "t1", "a0")
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t3", "s1", "s2", "s3", "memory"
    );
}
#define asm_fe25519_add 1

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_sub(uint32_t *r, const uint32_t *a, const uint32_t *b) {
    register uint32_t *a0 __asm__("a0") = r;
    register const uint32_t *a1 __asm__("a1") = a;
    register const uint32_t *a2 __asm__("a2") = b;
    __asm__ volatile (
        "lw   t2, 0(a1) \n\t"
        "lw   t3, 0(a2) \n\t"
        "sltu t1, t2, t3 \n\t"
        "sub  a3, t2, t3 \n\t"
        uECC_RV32_FE_SUB_STEP("a4", 4)
        uECC_RV32_FE_SUB_STEP("a5", 8)
        uECC_RV32_FE_SUB_STEP("a6", 12)
        uECC_RV32_FE_SUB_STEP("a7", 16)
        uECC_RV32_FE_SUB_STEP("s1", 20)
        uECC_RV32_FE_SUB_STEP("s2", 24)
        uECC_RV32_FE_SUB_STEP("s3", 28)
        uECC_RV32_FE_FOLD_SUB("a3", "a4", "a5", "a6", "a7", "s1", "s2", "s3", "t1", "t0", "a0")
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t3", "s1", "s2", "s3", "memory"
    );
}
#define asm_fe25519_sub 1

#if uECC_SUPPORTS_x25519
#define uECC_RV32_FE_MULK_STEP(dst, off) \
    "lw    t2, " #off "(a1) \n\t" \
    "mul   t3, t2, a2 \n\t" \
    "mulhu t4, t2, a2 \n\t" \
    "add   " dst ", t3, t1 \n\t" \
    "sltu  t0, " dst ", t1 \n\t" \
    "add   t1, t4, t0 \n\t"

/* Constant-time r = (a * k) mod (2^256 - 38) for small public k <= 121665. */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_mul_small_rv32(uint32_t *r, const uint32_t *a, uint32_t k) {
    register uint32_t *a0 __asm__("a0") = r;
    register const uint32_t *a1 __asm__("a1") = a;
    register uint32_t a2 __asm__("a2") = k;
    __asm__ volatile (
        "lw    t2, 0(a1) \n\t"
        "mul   a3, t2, a2 \n\t"
        "mulhu t1, t2, a2 \n\t"
        uECC_RV32_FE_MULK_STEP("a4", 4)
        uECC_RV32_FE_MULK_STEP("a5", 8)
        uECC_RV32_FE_MULK_STEP("a6", 12)
        uECC_RV32_FE_MULK_STEP("a7", 16)
        uECC_RV32_FE_MULK_STEP("s1", 20)
        uECC_RV32_FE_MULK_STEP("s2", 24)
        uECC_RV32_FE_MULK_STEP("s3", 28)
        "li    t0, 38 \n\t"
        "mul   t1, t1, t0 \n\t"
        "add   a3, a3, t1 \n\t"
        "sltu  t1, a3, t1 \n\t"
        "add   a4, a4, t1 \n\t"
        "sltu  t1, a4, t1 \n\t"
        "add   a5, a5, t1 \n\t"
        "sltu  t1, a5, t1 \n\t"
        "add   a6, a6, t1 \n\t"
        "sltu  t1, a6, t1 \n\t"
        "add   a7, a7, t1 \n\t"
        "sltu  t1, a7, t1 \n\t"
        "add   s1, s1, t1 \n\t"
        "sltu  t1, s1, t1 \n\t"
        "add   s2, s2, t1 \n\t"
        "sltu  t1, s2, t1 \n\t"
        "add   s3, s3, t1 \n\t"
        "sltu  t1, s3, t1 \n\t"
        "sub   t1, zero, t1 \n\t"
        "andi  t1, t1, 38 \n\t"
        "add   a3, a3, t1 \n\t"
        "sw    a3, 0(a0) \n\t"
        "sw    a4, 4(a0) \n\t"
        "sw    a5, 8(a0) \n\t"
        "sw    a6, 12(a0) \n\t"
        "sw    a7, 16(a0) \n\t"
        "sw    s1, 20(a0) \n\t"
        "sw    s2, 24(a0) \n\t"
        "sw    s3, 28(a0) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "a7", "t0", "t1", "t2", "t3", "t4", "s1", "s2", "s3", "memory"
    );
}
#define fe25519_mul121665(r, a) fe25519_mul_small_rv32((r), (a), 121665u)
#define fe25519_mul9(r, a)      fe25519_mul_small_rv32((r), (a), 9u)
#define asm_fe25519_mul121665 1
#define asm_fe25519_mul9 1
#undef uECC_RV32_FE_MULK_STEP
#endif /* uECC_SUPPORTS_x25519 */

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || (uECC_X25519_COMB && !uECC_ASM_384_OPT) || (uECC_SUPPORTS_ed25519 && (!uECC_X25519_COMB || !uECC_ASM_384_OPT))
#define uECC_RV32_FE_CSWAP_STEP(off) \
    "lw   %[t0], " #off "(%[pa]) \n\t" \
    "lw   %[t1], " #off "(%[pb]) \n\t" \
    "xor  %[t2], %[t0], %[t1] \n\t" \
    "and  %[t2], %[t2], %[m] \n\t" \
    "xor  %[t0], %[t0], %[t2] \n\t" \
    "xor  %[t1], %[t1], %[t2] \n\t" \
    "sw   %[t0], " #off "(%[pa]) \n\t" \
    "sw   %[t1], " #off "(%[pb]) \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_cswap(uint32_t *a, uint32_t *b, uint32_t swap) {
    uint32_t m = (uint32_t)0 - swap, t0, t1, t2;
    __asm__ volatile (
        uECC_RV32_FE_CSWAP_STEP(0)
        uECC_RV32_FE_CSWAP_STEP(4)
        uECC_RV32_FE_CSWAP_STEP(8)
        uECC_RV32_FE_CSWAP_STEP(12)
        uECC_RV32_FE_CSWAP_STEP(16)
        uECC_RV32_FE_CSWAP_STEP(20)
        uECC_RV32_FE_CSWAP_STEP(24)
        uECC_RV32_FE_CSWAP_STEP(28)
        : [t0] "=&r" (t0), [t1] "=&r" (t1), [t2] "=&r" (t2)
        : [pa] "r" (a), [pb] "r" (b), [m] "r" (m)
        : "memory"
    );
}
#define asm_fe25519_cswap 1
#undef uECC_RV32_FE_CSWAP_STEP
#endif /* cswap needed */

#if uECC_X25519_ASM_ADDSUB
/* Fused single-load sum = a + b, diff = a - b (mod 2^256 - 38): keeps both 8-word
   results completely in registers (zero intermediate memory stores/reloads, alias-safe). */
#define uECC_RV32_FE_AS_STEP(sr, dr, off) \
    "lw   t2, " #off "(a2) \n\t" \
    "lw   t3, " #off "(a3) \n\t" \
    "add  " sr ", t2, t0 \n\t" \
    "sltu t0, " sr ", t0 \n\t" \
    "add  " sr ", " sr ", t3 \n\t" \
    "sltu t4, " sr ", t3 \n\t" \
    "or   t0, t0, t4 \n\t" \
    "sltu t4, t2, t3 \n\t" \
    "sub  t2, t2, t3 \n\t" \
    "sltu t5, t2, t1 \n\t" \
    "sub  " dr ", t2, t1 \n\t" \
    "or   t1, t4, t5 \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_addsub(uint32_t *sum,
                                         uint32_t *diff,
                                         const uint32_t *a,
                                         const uint32_t *b) {
    register uint32_t *a0 __asm__("a0") = sum;
    register uint32_t *a1 __asm__("a1") = diff;
    register const uint32_t *a2 __asm__("a2") = a;
    register const uint32_t *a3 __asm__("a3") = b;
    __asm__ volatile (
        "lw   t2, 0(a2) \n\t"
        "lw   t3, 0(a3) \n\t"
        "add  a4, t2, t3 \n\t"
        "sltu t0, a4, t3 \n\t"
        "sltu t1, t2, t3 \n\t"
        "sub  s5, t2, t3 \n\t"
        uECC_RV32_FE_AS_STEP("a5", "s6",  4)
        uECC_RV32_FE_AS_STEP("a6", "s7",  8)
        uECC_RV32_FE_AS_STEP("a7", "s8",  12)
        uECC_RV32_FE_AS_STEP("s1", "s9",  16)
        uECC_RV32_FE_AS_STEP("s2", "s10", 20)
        uECC_RV32_FE_AS_STEP("s3", "s11", 24)
        uECC_RV32_FE_AS_STEP("s4", "t6",  28)
        uECC_RV32_FE_FOLD_ADD("a4", "a5", "a6", "a7", "s1", "s2", "s3", "s4", "t0", "a0")
        uECC_RV32_FE_FOLD_SUB("s5", "s6", "s7", "s8", "s9", "s10", "s11", "t6", "t1", "t2", "a1")
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3)
        :
        : "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11",
          "memory"
    );
}
#define asm_fe25519_addsub 1
#undef uECC_RV32_FE_AS_STEP
#endif /* uECC_X25519_ASM_ADDSUB */

#undef uECC_RV32_FE_ADD_STEP
#undef uECC_RV32_FE_SUB_STEP
#undef uECC_RV32_FE_FOLD_ADD
#undef uECC_RV32_FE_FOLD_SUB

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_COMB && uECC_ASM_384_OPT && !uECC_USE_RVV
/* Constant-time RV32IM Niels comb point selector & conditional negator:
   Pass 1 selects yp[0..7] and ym[0..7] together in registers, conditionally swaps & stores;
   Pass 2 selects d2xy[0..7], conditionally negates mod (2^256 - 38), & stores. Zero stack. */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_comb_select(uECC_word_t *niels_out,
                                              uECC_word_t *tmp,
                                              const uECC_word_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    register uECC_word_t *a0 __asm__("a0") = niels_out;
    register const uECC_word_t *a1 __asm__("a1") = tbl;
    register uint32_t a2 __asm__("a2") = (uint32_t)idx;
    register uint32_t a3 __asm__("a3") = (uint32_t)neg;
    register uint32_t a4 __asm__("a4") = (uint32_t)uECC_X25519_COMB_PTS;
    (void)tmp;
    __asm__ volatile (
        "mv    t4, a3 \n\t"
        "mv    t5, a4 \n\t"
        "mv    t6, a1 \n\t"
        /* Pass 1: scan yp[0..7] (s1..s8) + ym[0..7] (s9..s11, a3..a7) */
        "li    s1, 0 \n\t"
        "li    s2, 0 \n\t"
        "li    s3, 0 \n\t"
        "li    s4, 0 \n\t"
        "li    s5, 0 \n\t"
        "li    s6, 0 \n\t"
        "li    s7, 0 \n\t"
        "li    s8, 0 \n\t"
        "li    s9, 0 \n\t"
        "li    s10, 0 \n\t"
        "li    s11, 0 \n\t"
        "li    a3, 0 \n\t"
        "li    a4, 0 \n\t"
        "li    a5, 0 \n\t"
        "li    a6, 0 \n\t"
        "li    a7, 0 \n\t"
        "li    t0, 0 \n\t"
        "1: \n\t"
        "xor   t2, t0, a2 \n\t"
        "sltiu t2, t2, 1 \n\t"
        "sub   t2, zero, t2 \n\t"
        "lw    t3, 0(a1) \n\t" "and t3, t3, t2 \n\t" "or s1, s1, t3 \n\t"
        "lw    t3, 4(a1) \n\t" "and t3, t3, t2 \n\t" "or s2, s2, t3 \n\t"
        "lw    t3, 8(a1) \n\t" "and t3, t3, t2 \n\t" "or s3, s3, t3 \n\t"
        "lw    t3, 12(a1) \n\t" "and t3, t3, t2 \n\t" "or s4, s4, t3 \n\t"
        "lw    t3, 16(a1) \n\t" "and t3, t3, t2 \n\t" "or s5, s5, t3 \n\t"
        "lw    t3, 20(a1) \n\t" "and t3, t3, t2 \n\t" "or s6, s6, t3 \n\t"
        "lw    t3, 24(a1) \n\t" "and t3, t3, t2 \n\t" "or s7, s7, t3 \n\t"
        "lw    t3, 28(a1) \n\t" "and t3, t3, t2 \n\t" "or s8, s8, t3 \n\t"
        "lw    t3, 32(a1) \n\t" "and t3, t3, t2 \n\t" "or s9, s9, t3 \n\t"
        "lw    t3, 36(a1) \n\t" "and t3, t3, t2 \n\t" "or s10, s10, t3 \n\t"
        "lw    t3, 40(a1) \n\t" "and t3, t3, t2 \n\t" "or s11, s11, t3 \n\t"
        "lw    t3, 44(a1) \n\t" "and t3, t3, t2 \n\t" "or a3, a3, t3 \n\t"
        "lw    t3, 48(a1) \n\t" "and t3, t3, t2 \n\t" "or a4, a4, t3 \n\t"
        "lw    t3, 52(a1) \n\t" "and t3, t3, t2 \n\t" "or a5, a5, t3 \n\t"
        "lw    t3, 56(a1) \n\t" "and t3, t3, t2 \n\t" "or a6, a6, t3 \n\t"
        "lw    t3, 60(a1) \n\t" "and t3, t3, t2 \n\t" "or a7, a7, t3 \n\t"
        "addi  a1, a1, 96 \n\t"
        "addi  t0, t0, 1 \n\t"
        "bne   t0, t5, 1b \n\t"
        /* Conditional swap yp <-> ym when neg == 1 and store to niels_out[0..15] */
        "sub   t2, zero, t4 \n\t"
        "xor   t3, s1, s9 \n\t" "and t3, t3, t2 \n\t" "xor s1, s1, t3 \n\t" "xor s9, s9, t3 \n\t" "sw s1, 0(a0) \n\t" "sw s9, 32(a0) \n\t"
        "xor   t3, s2, s10 \n\t" "and t3, t3, t2 \n\t" "xor s2, s2, t3 \n\t" "xor s10, s10, t3 \n\t" "sw s2, 4(a0) \n\t" "sw s10, 36(a0) \n\t"
        "xor   t3, s3, s11 \n\t" "and t3, t3, t2 \n\t" "xor s3, s3, t3 \n\t" "xor s11, s11, t3 \n\t" "sw s3, 8(a0) \n\t" "sw s11, 40(a0) \n\t"
        "xor   t3, s4, a3 \n\t" "and t3, t3, t2 \n\t" "xor s4, s4, t3 \n\t" "xor a3, a3, t3 \n\t" "sw s4, 12(a0) \n\t" "sw a3, 44(a0) \n\t"
        "xor   t3, s5, a4 \n\t" "and t3, t3, t2 \n\t" "xor s5, s5, t3 \n\t" "xor a4, a4, t3 \n\t" "sw s5, 16(a0) \n\t" "sw a4, 48(a0) \n\t"
        "xor   t3, s6, a5 \n\t" "and t3, t3, t2 \n\t" "xor s6, s6, t3 \n\t" "xor a5, a5, t3 \n\t" "sw s6, 20(a0) \n\t" "sw a5, 52(a0) \n\t"
        "xor   t3, s7, a6 \n\t" "and t3, t3, t2 \n\t" "xor s7, s7, t3 \n\t" "xor a6, a6, t3 \n\t" "sw s7, 24(a0) \n\t" "sw a6, 56(a0) \n\t"
        "xor   t3, s8, a7 \n\t" "and t3, t3, t2 \n\t" "xor s8, s8, t3 \n\t" "xor a7, a7, t3 \n\t" "sw s8, 28(a0) \n\t" "sw a7, 60(a0) \n\t"
        /* Pass 2: scan d2xy[0..7] (s1..s8) */
        "mv    a1, t6 \n\t"
        "li    s1, 0 \n\t"
        "li    s2, 0 \n\t"
        "li    s3, 0 \n\t"
        "li    s4, 0 \n\t"
        "li    s5, 0 \n\t"
        "li    s6, 0 \n\t"
        "li    s7, 0 \n\t"
        "li    s8, 0 \n\t"
        "li    t0, 0 \n\t"
        "2: \n\t"
        "xor   t2, t0, a2 \n\t"
        "sltiu t2, t2, 1 \n\t"
        "sub   t2, zero, t2 \n\t"
        "lw    t3, 64(a1) \n\t" "and t3, t3, t2 \n\t" "or s1, s1, t3 \n\t"
        "lw    t3, 68(a1) \n\t" "and t3, t3, t2 \n\t" "or s2, s2, t3 \n\t"
        "lw    t3, 72(a1) \n\t" "and t3, t3, t2 \n\t" "or s3, s3, t3 \n\t"
        "lw    t3, 76(a1) \n\t" "and t3, t3, t2 \n\t" "or s4, s4, t3 \n\t"
        "lw    t3, 80(a1) \n\t" "and t3, t3, t2 \n\t" "or s5, s5, t3 \n\t"
        "lw    t3, 84(a1) \n\t" "and t3, t3, t2 \n\t" "or s6, s6, t3 \n\t"
        "lw    t3, 88(a1) \n\t" "and t3, t3, t2 \n\t" "or s7, s7, t3 \n\t"
        "lw    t3, 92(a1) \n\t" "and t3, t3, t2 \n\t" "or s8, s8, t3 \n\t"
        "addi  a1, a1, 96 \n\t"
        "addi  t0, t0, 1 \n\t"
        "bne   t0, t5, 2b \n\t"
        /* Conditional negate d2xy mod (2^256 - 38) and store to niels_out[16..23] */
        "sltu  t1, zero, s1 \n\t" "sub a3, zero, s1 \n\t"
        "sltu  t0, zero, s2 \n\t" "sub a4, zero, s2 \n\t" "sltu t3, a4, t1 \n\t" "sub a4, a4, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s3 \n\t" "sub a5, zero, s3 \n\t" "sltu t3, a5, t1 \n\t" "sub a5, a5, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s4 \n\t" "sub a6, zero, s4 \n\t" "sltu t3, a6, t1 \n\t" "sub a6, a6, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s5 \n\t" "sub a7, zero, s5 \n\t" "sltu t3, a7, t1 \n\t" "sub a7, a7, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s6 \n\t" "sub s9, zero, s6 \n\t" "sltu t3, s9, t1 \n\t" "sub s9, s9, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s7 \n\t" "sub s10, zero, s7 \n\t" "sltu t3, s10, t1 \n\t" "sub s10, s10, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s8 \n\t" "sub s11, zero, s8 \n\t" "sltu t3, s11, t1 \n\t" "sub s11, s11, t1 \n\t" "or t1, t0, t3 \n\t"
        "sub   t1, zero, t1 \n\t" "andi t1, t1, 38 \n\t"
        "sltu  t0, a3, t1 \n\t" "sub a3, a3, t1 \n\t"
        "sltu  t1, a4, t0 \n\t" "sub a4, a4, t0 \n\t"
        "sltu  t0, a5, t1 \n\t" "sub a5, a5, t1 \n\t"
        "sltu  t1, a6, t0 \n\t" "sub a6, a6, t0 \n\t"
        "sltu  t0, a7, t1 \n\t" "sub a7, a7, t1 \n\t"
        "sltu  t1, s9, t0 \n\t" "sub s9, s9, t0 \n\t"
        "sltu  t0, s10, t1 \n\t" "sub s10, s10, t1 \n\t"
        "sltu  t1, s11, t0 \n\t" "sub s11, s11, t0 \n\t"
        "sub   t1, zero, t1 \n\t" "andi t1, t1, 38 \n\t"
        "sub   a3, a3, t1 \n\t"
        "sub   t2, zero, t4 \n\t"
        "xor   t3, s1, a3 \n\t" "and t3, t3, t2 \n\t" "xor s1, s1, t3 \n\t" "sw s1, 64(a0) \n\t"
        "xor   t3, s2, a4 \n\t" "and t3, t3, t2 \n\t" "xor s2, s2, t3 \n\t" "sw s2, 68(a0) \n\t"
        "xor   t3, s3, a5 \n\t" "and t3, t3, t2 \n\t" "xor s3, s3, t3 \n\t" "sw s3, 72(a0) \n\t"
        "xor   t3, s4, a6 \n\t" "and t3, t3, t2 \n\t" "xor s4, s4, t3 \n\t" "sw s4, 76(a0) \n\t"
        "xor   t3, s5, a7 \n\t" "and t3, t3, t2 \n\t" "xor s5, s5, t3 \n\t" "sw s5, 80(a0) \n\t"
        "xor   t3, s6, s9 \n\t" "and t3, t3, t2 \n\t" "xor s6, s6, t3 \n\t" "sw s6, 84(a0) \n\t"
        "xor   t3, s7, s10 \n\t" "and t3, t3, t2 \n\t" "xor s7, s7, t3 \n\t" "sw s7, 88(a0) \n\t"
        "xor   t3, s8, s11 \n\t" "and t3, t3, t2 \n\t" "xor s8, s8, t3 \n\t" "sw s8, 92(a0) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3), "+r" (a4)
        :
        : "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11",
          "memory"
    );
}
#define asm_fe25519_comb_select 1
#endif /* uECC_X25519_COMB && uECC_ASM_384_OPT */


/* ============================================================================
   RV64IM(C) F_{2^255-19} constant-time assembly (4 x 64-bit limbs)
   ============================================================================ */
#elif uECC_IS_RISCV64_ASM && uECC_X25519_ASM_FE && (uECC_OPTIMIZATION_LEVEL >= 1)

/* Reduce (r0..r3) + 38 * (h0..h3) mod (2^256 - 38) and store to a0[0..3].
   Clobbers t0..t6. */
#define uECC_RV64_FE_RED_STORE(r0, r1, r2, r3, h0, h1, h2, h3) \
    "li    t6, 38 \n\t" \
    "mul   t4, " h0 ", t6 \n\t" \
    "mulhu t1, " h0 ", t6 \n\t" \
    "add   " r0 ", " r0 ", t4 \n\t" \
    "sltu  t0, " r0 ", t4 \n\t" \
    "add   t1, t1, t0 \n\t" \
    "mul   t4, " h1 ", t6 \n\t" \
    "mulhu t5, " h1 ", t6 \n\t" \
    "add   t4, t4, t1 \n\t" \
    "sltu  t0, t4, t1 \n\t" \
    "add   t5, t5, t0 \n\t" \
    "add   " r1 ", " r1 ", t4 \n\t" \
    "sltu  t0, " r1 ", t4 \n\t" \
    "add   t1, t5, t0 \n\t" \
    "mul   t4, " h2 ", t6 \n\t" \
    "mulhu t5, " h2 ", t6 \n\t" \
    "add   t4, t4, t1 \n\t" \
    "sltu  t0, t4, t1 \n\t" \
    "add   t5, t5, t0 \n\t" \
    "add   " r2 ", " r2 ", t4 \n\t" \
    "sltu  t0, " r2 ", t4 \n\t" \
    "add   t1, t5, t0 \n\t" \
    "mul   t4, " h3 ", t6 \n\t" \
    "mulhu t5, " h3 ", t6 \n\t" \
    "add   t4, t4, t1 \n\t" \
    "sltu  t0, t4, t1 \n\t" \
    "add   t5, t5, t0 \n\t" \
    "add   " r3 ", " r3 ", t4 \n\t" \
    "sltu  t0, " r3 ", t4 \n\t" \
    "add   t1, t5, t0 \n\t" \
    /* Fold carry t1 (<= 39) * 38 into (r0..r3) and wrap any final carry * 38 into r0 */ \
    "mul   t1, t1, t6 \n\t" \
    "add   " r0 ", " r0 ", t1 \n\t" \
    "sltu  t1, " r0 ", t1 \n\t" \
    "add   " r1 ", " r1 ", t1 \n\t" \
    "sltu  t1, " r1 ", t1 \n\t" \
    "add   " r2 ", " r2 ", t1 \n\t" \
    "sltu  t1, " r2 ", t1 \n\t" \
    "add   " r3 ", " r3 ", t1 \n\t" \
    "sltu  t1, " r3 ", t1 \n\t" \
    "sub   t1, zero, t1 \n\t" \
    "andi  t1, t1, 38 \n\t" \
    "add   " r0 ", " r0 ", t1 \n\t" \
    "sd    " r0 ", 0(a0) \n\t" \
    "sd    " r1 ", 8(a0) \n\t" \
    "sd    " r2 ", 16(a0) \n\t" \
    "sd    " r3 ", 24(a0) \n\t"

#if uECC_X25519_FUSED_MUL && uECC_ASM_MULT_UNROLL
#define uECC_RV64_FE_MUL0(dst, mreg, bj) \
    "mul   t2, " mreg ", " bj " \n\t" \
    "mulhu t3, " mreg ", " bj " \n\t" \
    "add   " dst ", t2, t1 \n\t" \
    "sltu  t4, " dst ", t1 \n\t" \
    "add   t1, t3, t4 \n\t"

#define uECC_RV64_FE_MAC0(dst, mreg, bj, acc) \
    "mul   t2, " mreg ", " bj " \n\t" \
    "mulhu t1, " mreg ", " bj " \n\t" \
    "add   " dst ", t2, " acc " \n\t" \
    "sltu  t4, " dst ", " acc " \n\t" \
    "add   t1, t1, t4 \n\t"

#define uECC_RV64_FE_MAC(dst, cout, mreg, bj, src_acc) \
    "mul   t2, " mreg ", " bj " \n\t" \
    "mulhu t3, " mreg ", " bj " \n\t" \
    "add   t2, t2, t1 \n\t" \
    "sltu  t4, t2, t1 \n\t" \
    "add   t3, t3, t4 \n\t" \
    "add   " dst ", " src_acc ", t2 \n\t" \
    "sltu  t4, " dst ", t2 \n\t" \
    "add   " cout ", t3, t4 \n\t"

/* Zero-stack register-resident F_{2^255-19} multiplication (16 + 4 = 20 muls).
   Alias-safe for any overlap between r, a, and b. */
uECC_NOINLINE static void fe25519_mul(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    register uint64_t *a0 __asm__("a0") = r;
    register const uint64_t *a1 __asm__("a1") = a;
    register const uint64_t *a2 __asm__("a2") = b;
    __asm__ volatile (
        "ld    s1, 0(a2) \n\t"
        "ld    s2, 8(a2) \n\t"
        "ld    s3, 16(a2) \n\t"
        "ld    s4, 24(a2) \n\t"
        /* Row 0 */
        "ld    t0, 0(a1) \n\t"
        "mul   s5, t0, s1 \n\t"
        "mulhu t1, t0, s1 \n\t"
        uECC_RV64_FE_MUL0("a3", "t0", "s2")
        uECC_RV64_FE_MUL0("a4", "t0", "s3")
        uECC_RV64_FE_MUL0("a5", "t0", "s4")
        "mv    a6, t1 \n\t"
        /* Row 1 */
        "ld    t0, 8(a1) \n\t"
        uECC_RV64_FE_MAC0("s6", "t0", "s1", "a3")
        uECC_RV64_FE_MAC("a3", "t1", "t0", "s2", "a4")
        uECC_RV64_FE_MAC("a4", "t1", "t0", "s3", "a5")
        uECC_RV64_FE_MAC("a5", "a6", "t0", "s4", "a6")
        /* Row 2 */
        "ld    t0, 16(a1) \n\t"
        uECC_RV64_FE_MAC0("s7", "t0", "s1", "a3")
        uECC_RV64_FE_MAC("a3", "t1", "t0", "s2", "a4")
        uECC_RV64_FE_MAC("a4", "t1", "t0", "s3", "a5")
        uECC_RV64_FE_MAC("a5", "a6", "t0", "s4", "a6")
        /* Row 3 */
        "ld    t0, 24(a1) \n\t"
        uECC_RV64_FE_MAC0("s8", "t0", "s1", "a3")
        uECC_RV64_FE_MAC("a3", "t1", "t0", "s2", "a4")
        uECC_RV64_FE_MAC("a4", "t1", "t0", "s3", "a5")
        uECC_RV64_FE_MAC("a5", "a6", "t0", "s4", "a6")
        uECC_RV64_FE_RED_STORE("s5", "s6", "s7", "s8", "a3", "a4", "a5", "a6")
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8",
          "memory"
    );
}
#define asm_fe25519_mul 1

#if uECC_SQUARE_FUNC
/* Zero-stack register-resident F_{2^255-19} squaring (10 + 4 = 14 muls).
   Alias-safe for r == a. */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_sq(uint64_t *r, const uint64_t *a) {
    register uint64_t *a0 __asm__("a0") = r;
    register const uint64_t *a1 __asm__("a1") = a;
    __asm__ volatile (
        "ld    s1, 0(a1) \n\t"
        "ld    s2, 8(a1) \n\t"
        "ld    s3, 16(a1) \n\t"
        "ld    s4, 24(a1) \n\t"
        /* Cross products into (a2..a7) */
        "mul   a2, s1, s2 \n\t"
        "mulhu t1, s1, s2 \n\t"
        uECC_RV64_FE_MUL0("a3", "s1", "s3")
        uECC_RV64_FE_MUL0("a4", "s1", "s4")
        "mv    a5, t1 \n\t"
        uECC_RV64_FE_MAC0("t2", "s2", "s3", "a4")
        "mv    a4, t2 \n\t"
        uECC_RV64_FE_MAC("a5", "a6", "s2", "s4", "a5")
        uECC_RV64_FE_MAC0("t2", "s3", "s4", "a6")
        "mv    a6, t2 \n\t"
        "mv    a7, t1 \n\t"
        /* Double (a2..a7) */
        "srli  t5, a7, 63 \n\t"
#if uECC_RV_HAS_ZBA
        "srli  t4, a6, 63 \n\t"
        "sh1add a7, a7, t4 \n\t"
        "srli  t4, a5, 63 \n\t"
        "sh1add a6, a6, t4 \n\t"
        "srli  t4, a4, 63 \n\t"
        "sh1add a5, a5, t4 \n\t"
        "srli  t4, a3, 63 \n\t"
        "sh1add a4, a4, t4 \n\t"
        "srli  t4, a2, 63 \n\t"
        "sh1add a3, a3, t4 \n\t"
#else
        "slli  a7, a7, 1 \n\t"
        "srli  t4, a6, 63 \n\t"
        "or    a7, a7, t4 \n\t"
        "slli  a6, a6, 1 \n\t"
        "srli  t4, a5, 63 \n\t"
        "or    a6, a6, t4 \n\t"
        "slli  a5, a5, 1 \n\t"
        "srli  t4, a4, 63 \n\t"
        "or    a5, a5, t4 \n\t"
        "slli  a4, a4, 1 \n\t"
        "srli  t4, a3, 63 \n\t"
        "or    a4, a4, t4 \n\t"
        "slli  a3, a3, 1 \n\t"
        "srli  t4, a2, 63 \n\t"
        "or    a3, a3, t4 \n\t"
#endif
        "slli  a2, a2, 1 \n\t"
        /* Add diagonal squares s1^2..s4^2 -> (s5..s8, a3..a6) */
        "mul   s5, s1, s1 \n\t"
        "mulhu t1, s1, s1 \n\t"
        "add   s6, a2, t1 \n\t"
        "sltu  t0, s6, t1 \n\t"
        "mul   t2, s2, s2 \n\t"
        "mulhu t3, s2, s2 \n\t"
        "add   s7, a3, t0 \n\t"
        "sltu  t0, s7, t0 \n\t"
        "add   s7, s7, t2 \n\t"
        "sltu  t4, s7, t2 \n\t"
        "or    t0, t0, t4 \n\t"
        "add   s8, a4, t0 \n\t"
        "sltu  t0, s8, t0 \n\t"
        "add   s8, s8, t3 \n\t"
        "sltu  t4, s8, t3 \n\t"
        "or    t0, t0, t4 \n\t"
        "mul   t2, s3, s3 \n\t"
        "mulhu t3, s3, s3 \n\t"
        "add   a3, a5, t0 \n\t"
        "sltu  t0, a3, t0 \n\t"
        "add   a3, a3, t2 \n\t"
        "sltu  t4, a3, t2 \n\t"
        "or    t0, t0, t4 \n\t"
        "add   a4, a6, t0 \n\t"
        "sltu  t0, a4, t0 \n\t"
        "add   a4, a4, t3 \n\t"
        "sltu  t4, a4, t3 \n\t"
        "or    t0, t0, t4 \n\t"
        "mul   t2, s4, s4 \n\t"
        "mulhu t3, s4, s4 \n\t"
        "add   a5, a7, t0 \n\t"
        "sltu  t0, a5, t0 \n\t"
        "add   a5, a5, t2 \n\t"
        "sltu  t4, a5, t2 \n\t"
        "or    t0, t0, t4 \n\t"
        "add   a6, t5, t0 \n\t"
        "add   a6, a6, t3 \n\t"
        uECC_RV64_FE_RED_STORE("s5", "s6", "s7", "s8", "a3", "a4", "a5", "a6")
        : "+r" (a0), "+r" (a1)
        :
        : "a2", "a3", "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8",
          "memory"
    );
}
#define asm_fe25519_sq 1
#endif /* uECC_SQUARE_FUNC */

#undef uECC_RV64_FE_MUL0
#undef uECC_RV64_FE_MAC0
#undef uECC_RV64_FE_MAC
#else /* !uECC_X25519_FUSED_MUL || !uECC_ASM_MULT_UNROLL: compact L1 mul via vli_mult + reduce */
uECC_NOINLINE static void fe25519_mul(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    uint64_t product[8];
    register uint64_t *a0 __asm__("a0");
    register uint64_t *a1 __asm__("a1");
    uECC_vli_mult(product, a, b, 4);
    a0 = r;
    a1 = product;
    __asm__ volatile (
        "ld    a2, 0(a1) \n\t"
        "ld    a3, 8(a1) \n\t"
        "ld    a4, 16(a1) \n\t"
        "ld    a5, 24(a1) \n\t"
        "ld    a6, 32(a1) \n\t"
        "ld    a7, 40(a1) \n\t"
        "ld    t2, 48(a1) \n\t"
        "ld    t3, 56(a1) \n\t"
        uECC_RV64_FE_RED_STORE("a2", "a3", "a4", "a5", "a6", "a7", "t2", "t3")
        : "+r" (a0), "+r" (a1)
        :
        : "a2", "a3", "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5", "t6",
          "memory"
    );
}
#define asm_fe25519_mul 1
#endif /* uECC_X25519_FUSED_MUL && uECC_ASM_MULT_UNROLL */

#undef uECC_RV64_FE_RED_STORE

#if uECC_X25519_ASM_HELPERS

#define uECC_RV64_FE_ADD_STEP(dst, off) \
    "ld   t2, " #off "(a1) \n\t" \
    "ld   t3, " #off "(a2) \n\t" \
    "add  " dst ", t2, t1 \n\t" \
    "sltu t1, " dst ", t1 \n\t" \
    "add  " dst ", " dst ", t3 \n\t" \
    "sltu t0, " dst ", t3 \n\t" \
    "or   t1, t1, t0 \n\t"

#define uECC_RV64_FE_SUB_STEP(dst, off) \
    "ld   t2, " #off "(a1) \n\t" \
    "ld   t3, " #off "(a2) \n\t" \
    "sltu t0, t2, t3 \n\t" \
    "sub  t2, t2, t3 \n\t" \
    "sltu t3, t2, t1 \n\t" \
    "sub  " dst ", t2, t1 \n\t" \
    "or   t1, t0, t3 \n\t"

#define uECC_RV64_FE_FOLD_ADD(r0, r1, r2, r3, c, dst) \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "add  " r0 ", " r0 ", " c " \n\t" \
    "sltu " c ", " r0 ", " c " \n\t" \
    "add  " r1 ", " r1 ", " c " \n\t" \
    "sltu " c ", " r1 ", " c " \n\t" \
    "add  " r2 ", " r2 ", " c " \n\t" \
    "sltu " c ", " r2 ", " c " \n\t" \
    "add  " r3 ", " r3 ", " c " \n\t" \
    "sltu " c ", " r3 ", " c " \n\t" \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "add  " r0 ", " r0 ", " c " \n\t" \
    "sd   " r0 ", 0(" dst ") \n\t" \
    "sd   " r1 ", 8(" dst ") \n\t" \
    "sd   " r2 ", 16(" dst ") \n\t" \
    "sd   " r3 ", 24(" dst ") \n\t"

#define uECC_RV64_FE_FOLD_SUB(r0, r1, r2, r3, c, tmp, dst) \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "sltu " tmp ", " r0 ", " c " \n\t" \
    "sub  " r0 ", " r0 ", " c " \n\t" \
    "sltu " c ", " r1 ", " tmp " \n\t" \
    "sub  " r1 ", " r1 ", " tmp " \n\t" \
    "sltu " tmp ", " r2 ", " c " \n\t" \
    "sub  " r2 ", " r2 ", " c " \n\t" \
    "sltu " c ", " r3 ", " tmp " \n\t" \
    "sub  " r3 ", " r3 ", " tmp " \n\t" \
    "sub  " c ", zero, " c " \n\t" \
    "andi " c ", " c ", 38 \n\t" \
    "sub  " r0 ", " r0 ", " c " \n\t" \
    "sd   " r0 ", 0(" dst ") \n\t" \
    "sd   " r1 ", 8(" dst ") \n\t" \
    "sd   " r2 ", 16(" dst ") \n\t" \
    "sd   " r3 ", 24(" dst ") \n\t"

/* Zero callee-saved register fe25519_add / fe25519_sub (4 x 64-bit limbs). */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_add(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    register uint64_t *a0 __asm__("a0") = r;
    register const uint64_t *a1 __asm__("a1") = a;
    register const uint64_t *a2 __asm__("a2") = b;
    __asm__ volatile (
        "ld   t2, 0(a1) \n\t"
        "ld   t3, 0(a2) \n\t"
        "add  a3, t2, t3 \n\t"
        "sltu t1, a3, t3 \n\t"
        uECC_RV64_FE_ADD_STEP("a4", 8)
        uECC_RV64_FE_ADD_STEP("a5", 16)
        uECC_RV64_FE_ADD_STEP("a6", 24)
        uECC_RV64_FE_FOLD_ADD("a3", "a4", "a5", "a6", "t1", "a0")
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "t0", "t1", "t2", "t3", "memory"
    );
}
#define asm_fe25519_add 1

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_sub(uint64_t *r, const uint64_t *a, const uint64_t *b) {
    register uint64_t *a0 __asm__("a0") = r;
    register const uint64_t *a1 __asm__("a1") = a;
    register const uint64_t *a2 __asm__("a2") = b;
    __asm__ volatile (
        "ld   t2, 0(a1) \n\t"
        "ld   t3, 0(a2) \n\t"
        "sltu t1, t2, t3 \n\t"
        "sub  a3, t2, t3 \n\t"
        uECC_RV64_FE_SUB_STEP("a4", 8)
        uECC_RV64_FE_SUB_STEP("a5", 16)
        uECC_RV64_FE_SUB_STEP("a6", 24)
        uECC_RV64_FE_FOLD_SUB("a3", "a4", "a5", "a6", "t1", "t0", "a0")
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "t0", "t1", "t2", "t3", "memory"
    );
}
#define asm_fe25519_sub 1

#if uECC_SUPPORTS_x25519
#define uECC_RV64_FE_MULK_STEP(dst, off) \
    "ld    t2, " #off "(a1) \n\t" \
    "mul   t3, t2, a2 \n\t" \
    "mulhu t4, t2, a2 \n\t" \
    "add   " dst ", t3, t1 \n\t" \
    "sltu  t0, " dst ", t1 \n\t" \
    "add   t1, t4, t0 \n\t"

/* Zero callee-saved register fe25519_mul_small for public k <= 121665. */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_mul_small_rv64(uint64_t *r, const uint64_t *a, uint64_t k) {
    register uint64_t *a0 __asm__("a0") = r;
    register const uint64_t *a1 __asm__("a1") = a;
    register uint64_t a2 __asm__("a2") = k;
    __asm__ volatile (
        "ld    t2, 0(a1) \n\t"
        "mul   a3, t2, a2 \n\t"
        "mulhu t1, t2, a2 \n\t"
        uECC_RV64_FE_MULK_STEP("a4", 8)
        uECC_RV64_FE_MULK_STEP("a5", 16)
        uECC_RV64_FE_MULK_STEP("a6", 24)
        "li    t0, 38 \n\t"
        "mul   t1, t1, t0 \n\t"
        "add   a3, a3, t1 \n\t"
        "sltu  t1, a3, t1 \n\t"
        "add   a4, a4, t1 \n\t"
        "sltu  t1, a4, t1 \n\t"
        "add   a5, a5, t1 \n\t"
        "sltu  t1, a5, t1 \n\t"
        "add   a6, a6, t1 \n\t"
        "sltu  t1, a6, t1 \n\t"
        "sub   t1, zero, t1 \n\t"
        "andi  t1, t1, 38 \n\t"
        "add   a3, a3, t1 \n\t"
        "sd    a3, 0(a0) \n\t"
        "sd    a4, 8(a0) \n\t"
        "sd    a5, 16(a0) \n\t"
        "sd    a6, 24(a0) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2)
        :
        : "a3", "a4", "a5", "a6", "t0", "t1", "t2", "t3", "t4", "memory"
    );
}
#define fe25519_mul121665(r, a) fe25519_mul_small_rv64((r), (a), 121665ull)
#define fe25519_mul9(r, a)      fe25519_mul_small_rv64((r), (a), 9ull)
#define asm_fe25519_mul121665 1
#define asm_fe25519_mul9 1
#undef uECC_RV64_FE_MULK_STEP
#endif /* uECC_SUPPORTS_x25519 */

#if (uECC_SUPPORTS_x25519 && !uECC_X25519_PTR_SWAP) || (uECC_X25519_COMB && !uECC_ASM_384_OPT) || (uECC_SUPPORTS_ed25519 && (!uECC_X25519_COMB || !uECC_ASM_384_OPT))
#define uECC_RV64_FE_CSWAP_STEP(off) \
    "ld   %[t0], " #off "(%[pa]) \n\t" \
    "ld   %[t1], " #off "(%[pb]) \n\t" \
    "xor  %[t2], %[t0], %[t1] \n\t" \
    "and  %[t2], %[t2], %[m] \n\t" \
    "xor  %[t0], %[t0], %[t2] \n\t" \
    "xor  %[t1], %[t1], %[t2] \n\t" \
    "sd   %[t0], " #off "(%[pa]) \n\t" \
    "sd   %[t1], " #off "(%[pb]) \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_cswap(uint64_t *a, uint64_t *b, uint64_t swap) {
    uint64_t m = (uint64_t)0 - swap, t0, t1, t2;
    __asm__ volatile (
        uECC_RV64_FE_CSWAP_STEP(0)
        uECC_RV64_FE_CSWAP_STEP(8)
        uECC_RV64_FE_CSWAP_STEP(16)
        uECC_RV64_FE_CSWAP_STEP(24)
        : [t0] "=&r" (t0), [t1] "=&r" (t1), [t2] "=&r" (t2)
        : [pa] "r" (a), [pb] "r" (b), [m] "r" (m)
        : "memory"
    );
}
#define asm_fe25519_cswap 1
#undef uECC_RV64_FE_CSWAP_STEP
#endif /* cswap needed */

#if uECC_X25519_ASM_ADDSUB
/* Fused single-load sum = a + b, diff = a - b (mod 2^256 - 38) on RV64IM. */
#define uECC_RV64_FE_AS_STEP(sr, dr, off) \
    "ld   t2, " #off "(a2) \n\t" \
    "ld   t3, " #off "(a3) \n\t" \
    "add  " sr ", t2, t0 \n\t" \
    "sltu t0, " sr ", t0 \n\t" \
    "add  " sr ", " sr ", t3 \n\t" \
    "sltu t4, " sr ", t3 \n\t" \
    "or   t0, t0, t4 \n\t" \
    "sltu t4, t2, t3 \n\t" \
    "sub  t2, t2, t3 \n\t" \
    "sltu t5, t2, t1 \n\t" \
    "sub  " dr ", t2, t1 \n\t" \
    "or   t1, t4, t5 \n\t"

uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_addsub(uint64_t *sum,
                                         uint64_t *diff,
                                         const uint64_t *a,
                                         const uint64_t *b) {
    register uint64_t *a0 __asm__("a0") = sum;
    register uint64_t *a1 __asm__("a1") = diff;
    register const uint64_t *a2 __asm__("a2") = a;
    register const uint64_t *a3 __asm__("a3") = b;
    __asm__ volatile (
        "ld   t2, 0(a2) \n\t"
        "ld   t3, 0(a3) \n\t"
        "add  a4, t2, t3 \n\t"
        "sltu t0, a4, t3 \n\t"
        "sltu t1, t2, t3 \n\t"
        "sub  s1, t2, t3 \n\t"
        uECC_RV64_FE_AS_STEP("a5", "s2", 8)
        uECC_RV64_FE_AS_STEP("a6", "s3", 16)
        uECC_RV64_FE_AS_STEP("a7", "s4", 24)
        uECC_RV64_FE_FOLD_ADD("a4", "a5", "a6", "a7", "t0", "a0")
        uECC_RV64_FE_FOLD_SUB("s1", "s2", "s3", "s4", "t1", "t2", "a1")
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3)
        :
        : "a4", "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5",
          "s1", "s2", "s3", "s4",
          "memory"
    );
}
#define asm_fe25519_addsub 1
#undef uECC_RV64_FE_AS_STEP
#endif /* uECC_X25519_ASM_ADDSUB */

#undef uECC_RV64_FE_ADD_STEP
#undef uECC_RV64_FE_SUB_STEP
#undef uECC_RV64_FE_FOLD_ADD
#undef uECC_RV64_FE_FOLD_SUB

#endif /* uECC_X25519_ASM_HELPERS */

#if uECC_X25519_COMB && uECC_ASM_384_OPT && !uECC_USE_RVV
/* Single-pass constant-time RV64IM Niels comb point selector & conditional negator:
   holds all 12 words (96 B) of (yp, ym, d2xy) in s1..s11, a7 with zero stack spills. */
uECC_MAYBE_UNUSED uECC_NOINLINE static void fe25519_comb_select(uECC_word_t *niels_out,
                                              uECC_word_t *tmp,
                                              const uECC_word_t *tbl,
                                              uint8_t idx,
                                              uint8_t neg) {
    register uECC_word_t *a0 __asm__("a0") = niels_out;
    register const uECC_word_t *a1 __asm__("a1") = tbl;
    register uint64_t a2 __asm__("a2") = (uint64_t)idx;
    register uint64_t a3 __asm__("a3") = (uint64_t)neg;
    register uint64_t a4 __asm__("a4") = (uint64_t)uECC_X25519_COMB_PTS;
    (void)tmp;
    __asm__ volatile (
        "mv    t4, a3 \n\t"
        "mv    t5, a4 \n\t"
        "li    s1, 0 \n\t"
        "li    s2, 0 \n\t"
        "li    s3, 0 \n\t"
        "li    s4, 0 \n\t"
        "li    s5, 0 \n\t"
        "li    s6, 0 \n\t"
        "li    s7, 0 \n\t"
        "li    s8, 0 \n\t"
        "li    s9, 0 \n\t"
        "li    s10, 0 \n\t"
        "li    s11, 0 \n\t"
        "li    a7, 0 \n\t"
        "li    t0, 0 \n\t"
        "1: \n\t"
        "xor   t2, t0, a2 \n\t"
        "sltiu t2, t2, 1 \n\t"
        "sub   t2, zero, t2 \n\t"
        "ld    t3, 0(a1) \n\t" "and t3, t3, t2 \n\t" "or s1, s1, t3 \n\t"
        "ld    t3, 8(a1) \n\t" "and t3, t3, t2 \n\t" "or s2, s2, t3 \n\t"
        "ld    t3, 16(a1) \n\t" "and t3, t3, t2 \n\t" "or s3, s3, t3 \n\t"
        "ld    t3, 24(a1) \n\t" "and t3, t3, t2 \n\t" "or s4, s4, t3 \n\t"
        "ld    t3, 32(a1) \n\t" "and t3, t3, t2 \n\t" "or s5, s5, t3 \n\t"
        "ld    t3, 40(a1) \n\t" "and t3, t3, t2 \n\t" "or s6, s6, t3 \n\t"
        "ld    t3, 48(a1) \n\t" "and t3, t3, t2 \n\t" "or s7, s7, t3 \n\t"
        "ld    t3, 56(a1) \n\t" "and t3, t3, t2 \n\t" "or s8, s8, t3 \n\t"
        "ld    t3, 64(a1) \n\t" "and t3, t3, t2 \n\t" "or s9, s9, t3 \n\t"
        "ld    t3, 72(a1) \n\t" "and t3, t3, t2 \n\t" "or s10, s10, t3 \n\t"
        "ld    t3, 80(a1) \n\t" "and t3, t3, t2 \n\t" "or s11, s11, t3 \n\t"
        "ld    t3, 88(a1) \n\t" "and t3, t3, t2 \n\t" "or a7, a7, t3 \n\t"
        "addi  a1, a1, 96 \n\t"
        "addi  t0, t0, 1 \n\t"
        "bne   t0, t5, 1b \n\t"
        /* Conditional swap yp <-> ym when neg == 1 and store to niels_out[0..7] */
        "sub   t2, zero, t4 \n\t"
        "xor   t3, s1, s5 \n\t" "and t3, t3, t2 \n\t" "xor s1, s1, t3 \n\t" "xor s5, s5, t3 \n\t" "sd s1, 0(a0) \n\t" "sd s5, 32(a0) \n\t"
        "xor   t3, s2, s6 \n\t" "and t3, t3, t2 \n\t" "xor s2, s2, t3 \n\t" "xor s6, s6, t3 \n\t" "sd s2, 8(a0) \n\t" "sd s6, 40(a0) \n\t"
        "xor   t3, s3, s7 \n\t" "and t3, t3, t2 \n\t" "xor s3, s3, t3 \n\t" "xor s7, s7, t3 \n\t" "sd s3, 16(a0) \n\t" "sd s7, 48(a0) \n\t"
        "xor   t3, s4, s8 \n\t" "and t3, t3, t2 \n\t" "xor s4, s4, t3 \n\t" "xor s8, s8, t3 \n\t" "sd s4, 24(a0) \n\t" "sd s8, 56(a0) \n\t"
        /* Conditional negate d2xy mod (2^256 - 38) and store to niels_out[8..11] */
        "sltu  t1, zero, s9 \n\t" "sub a3, zero, s9 \n\t"
        "sltu  t0, zero, s10 \n\t" "sub a4, zero, s10 \n\t" "sltu t3, a4, t1 \n\t" "sub a4, a4, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, s11 \n\t" "sub a5, zero, s11 \n\t" "sltu t3, a5, t1 \n\t" "sub a5, a5, t1 \n\t" "or t1, t0, t3 \n\t"
        "sltu  t0, zero, a7 \n\t" "sub a6, zero, a7 \n\t" "sltu t3, a6, t1 \n\t" "sub a6, a6, t1 \n\t" "or t1, t0, t3 \n\t"
        "sub   t1, zero, t1 \n\t" "andi t1, t1, 38 \n\t"
        "sltu  t0, a3, t1 \n\t" "sub a3, a3, t1 \n\t"
        "sltu  t1, a4, t0 \n\t" "sub a4, a4, t0 \n\t"
        "sltu  t0, a5, t1 \n\t" "sub a5, a5, t1 \n\t"
        "sltu  t1, a6, t0 \n\t" "sub a6, a6, t0 \n\t"
        "sub   t1, zero, t1 \n\t" "andi t1, t1, 38 \n\t"
        "sub   a3, a3, t1 \n\t"
        "xor   t3, s9, a3 \n\t" "and t3, t3, t2 \n\t" "xor s9, s9, t3 \n\t" "sd s9, 64(a0) \n\t"
        "xor   t3, s10, a4 \n\t" "and t3, t3, t2 \n\t" "xor s10, s10, t3 \n\t" "sd s10, 72(a0) \n\t"
        "xor   t3, s11, a5 \n\t" "and t3, t3, t2 \n\t" "xor s11, s11, t3 \n\t" "sd s11, 80(a0) \n\t"
        "xor   t3, a7, a6 \n\t" "and t3, t3, t2 \n\t" "xor a7, a7, t3 \n\t" "sd a7, 88(a0) \n\t"
        : "+r" (a0), "+r" (a1), "+r" (a2), "+r" (a3), "+r" (a4)
        :
        : "a5", "a6", "a7",
          "t0", "t1", "t2", "t3", "t4", "t5",
          "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11",
          "memory"
    );
}
#define asm_fe25519_comb_select 1
#endif /* uECC_X25519_COMB && uECC_ASM_384_OPT */

#endif /* RV32 / RV64 dispatch */


#endif /* _UECC_ASM_X25519_RISCV_H_ */
