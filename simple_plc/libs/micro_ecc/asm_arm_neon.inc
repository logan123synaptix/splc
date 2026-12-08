/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* ARMv7-A NEON (Advanced SIMD) kernels (uECC_ARM_NEON=1).
   Compatible with BOTH ARM32 (-marm) and Thumb-2 (-mthumb) builds when __ARM_NEON
   is defined (e.g. -mcpu=cortex-a7 -mfpu=neon).
   Included in three sections when uECC_USE_ARM_NEON == 1:
     1. Core Weierstrass section (from asm_arm.inc):
        - Strictly linear constant-time table scanners (ct_select_comb_point and
          ct_select_ram_point) using vld1.32 + vceq.i32 + vbit.
     2. SHA-512 compression section (from uECC.c with uECC_ASM_ARM_NEON_SHA512):
        - Native 64-bit NEON SHA-512 compression (d0..d7 state, q8..q15 rolling W[16]
          with 2-wide Q-register message schedule, alignment-safe vld1.8 + vrev64.8).
     3. Curve25519 / Ed25519 section (from x25519.inc with uECC_ASM_ARM_NEON_X25519):
        - Strictly linear constant-time fe25519_comb_select (vld1.32 + vceq.i32 + vbit).
        - 2-way parallel Bernstein-Schwabe radix-2^25.5 vmull.u32 / vmlal.u32 field
          engine (X25519 Montgomery ladder, Ed25519 fixed-base binary & comb, Ed25519
          double-scalarmult and half-size verify).
   SECURITY: Strictly ZERO secret-indexed vtbl/vtbx table lookups anywhere. Every
   routine wipes all touched NEON vector registers (veor q0..q15) and secret stack
   temporaries before returning. */

#ifndef uECC_NEON_WIPE_ALL_Q
#define uECC_NEON_WIPE_ALL_Q \
    "veor      q0, q0, q0 \n\t" \
    "veor      q1, q1, q1 \n\t" \
    "veor      q2, q2, q2 \n\t" \
    "veor      q3, q3, q3 \n\t" \
    "veor      q4, q4, q4 \n\t" \
    "veor      q5, q5, q5 \n\t" \
    "veor      q6, q6, q6 \n\t" \
    "veor      q7, q7, q7 \n\t" \
    "veor      q8, q8, q8 \n\t" \
    "veor      q9, q9, q9 \n\t" \
    "veor      q10, q10, q10 \n\t" \
    "veor      q11, q11, q11 \n\t" \
    "veor      q12, q12, q12 \n\t" \
    "veor      q13, q13, q13 \n\t" \
    "veor      q14, q14, q14 \n\t" \
    "veor      q15, q15, q15 \n\t"

#define uECC_NEON_CLOBBER_ALL_Q \
    "q0", "q1", "q2", "q3", "q4", "q5", "q6", "q7", \
    "q8", "q9", "q10", "q11", "q12", "q13", "q14", "q15"
#endif

#if defined(uECC_ASM_ARM_NEON_SHA512)

#ifndef _UECC_ASM_ARM_NEON_SHA512_H_
#define _UECC_ASM_ARM_NEON_SHA512_H_

#if uECC_USE_ARM_NEON && uECC_NEED_BUILTIN_SHA512 && \
    ((uECC_SHA_COMPACT == 0) || (uECC_SHA_COMPACT == 3)) && \
    !defined(__ARMEB__) && \
    !(defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
      (__BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__))

/* Native 64-bit ARMv7-A NEON SHA-512 compression:
   - d0..d7 (q0..q3) hold working state a..h
   - q8..q15 (d16..d31) hold rolling W[0..15] (2 words per Q-register)
   - q4..q7 (d8..d15) hold K+W pairs and scratch
   Zero stack arrays, alignment-safe byte load via vld1.8 + vrev64.8, strictly
   constant-time, wipes q0..q15 before returning. */
uECC_CT_NOINLINE
static void arm_neon_sha512_compress(void *state_ptr,
                                     const uint8_t block[128],
                                     const void *k_tbl_ptr) {
    uint8_t *st_p = (uint8_t *)state_ptr;
    const uint8_t *blk_p = block;
    const uint8_t *kp_p = (const uint8_t *)k_tbl_ptr;
    uint32_t rounds = 5u;

    __asm__ volatile (
        ".syntax unified \n\t"
        /* Load state[0..7] -> d0..d7 */
        "vld1.64   {d0, d1, d2, d3}, [%[st]]! \n\t"
        "vld1.64   {d4, d5, d6, d7}, [%[st]] \n\t"
        "sub       %[st], %[st], #32 \n\t"
        /* Load 128-byte big-endian block -> q8..q15 and byte-swap 64-bit lanes */
        "vld1.8    {q8, q9},   [%[blk]]! \n\t"
        "vld1.8    {q10, q11}, [%[blk]]! \n\t"
        "vld1.8    {q12, q13}, [%[blk]]! \n\t"
        "vld1.8    {q14, q15}, [%[blk]]! \n\t"
        "vrev64.8  q8, q8 \n\t"
        "vrev64.8  q9, q9 \n\t"
        "vrev64.8  q10, q10 \n\t"
        "vrev64.8  q11, q11 \n\t"
        "vrev64.8  q12, q12 \n\t"
        "vrev64.8  q13, q13 \n\t"
        "vrev64.8  q14, q14 \n\t"
        "vrev64.8  q15, q15 \n\t"
        "1: \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q8 \n\t"
        "vshr.u64  d10, d4, #14 \n\t"
        "vsli.64   d10, d4, #50 \n\t"
        "vshr.u64  d11, d4, #18 \n\t"
        "vsli.64   d11, d4, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d4, #41 \n\t"
        "vsli.64   d11, d4, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d4 \n\t"
        "vbsl      d11, d5, d6 \n\t"
        "vadd.i64  d7, d7, d8 \n\t"
        "vadd.i64  d7, d7, d10 \n\t"
        "vadd.i64  d7, d7, d11 \n\t"
        "vadd.i64  d3, d3, d7 \n\t"
        "vshr.u64  d10, d0, #28 \n\t"
        "vsli.64   d10, d0, #36 \n\t"
        "vshr.u64  d11, d0, #34 \n\t"
        "vsli.64   d11, d0, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d0, #39 \n\t"
        "vsli.64   d11, d0, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d0, d1 \n\t"
        "vbsl      d11, d2, d0 \n\t"
        "vadd.i64  d7, d7, d10 \n\t"
        "vadd.i64  d7, d7, d11 \n\t"
        "vshr.u64  d10, d3, #14 \n\t"
        "vsli.64   d10, d3, #50 \n\t"
        "vshr.u64  d11, d3, #18 \n\t"
        "vsli.64   d11, d3, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d3, #41 \n\t"
        "vsli.64   d11, d3, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d3 \n\t"
        "vbsl      d11, d4, d5 \n\t"
        "vadd.i64  d6, d6, d9 \n\t"
        "vadd.i64  d6, d6, d10 \n\t"
        "vadd.i64  d6, d6, d11 \n\t"
        "vadd.i64  d2, d2, d6 \n\t"
        "vshr.u64  d10, d7, #28 \n\t"
        "vsli.64   d10, d7, #36 \n\t"
        "vshr.u64  d11, d7, #34 \n\t"
        "vsli.64   d11, d7, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d7, #39 \n\t"
        "vsli.64   d11, d7, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d7, d0 \n\t"
        "vbsl      d11, d1, d7 \n\t"
        "vadd.i64  d6, d6, d10 \n\t"
        "vadd.i64  d6, d6, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q9 \n\t"
        "vshr.u64  d10, d2, #14 \n\t"
        "vsli.64   d10, d2, #50 \n\t"
        "vshr.u64  d11, d2, #18 \n\t"
        "vsli.64   d11, d2, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d2, #41 \n\t"
        "vsli.64   d11, d2, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d2 \n\t"
        "vbsl      d11, d3, d4 \n\t"
        "vadd.i64  d5, d5, d8 \n\t"
        "vadd.i64  d5, d5, d10 \n\t"
        "vadd.i64  d5, d5, d11 \n\t"
        "vadd.i64  d1, d1, d5 \n\t"
        "vshr.u64  d10, d6, #28 \n\t"
        "vsli.64   d10, d6, #36 \n\t"
        "vshr.u64  d11, d6, #34 \n\t"
        "vsli.64   d11, d6, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d6, #39 \n\t"
        "vsli.64   d11, d6, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d6, d7 \n\t"
        "vbsl      d11, d0, d6 \n\t"
        "vadd.i64  d5, d5, d10 \n\t"
        "vadd.i64  d5, d5, d11 \n\t"
        "vshr.u64  d10, d1, #14 \n\t"
        "vsli.64   d10, d1, #50 \n\t"
        "vshr.u64  d11, d1, #18 \n\t"
        "vsli.64   d11, d1, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d1, #41 \n\t"
        "vsli.64   d11, d1, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d1 \n\t"
        "vbsl      d11, d2, d3 \n\t"
        "vadd.i64  d4, d4, d9 \n\t"
        "vadd.i64  d4, d4, d10 \n\t"
        "vadd.i64  d4, d4, d11 \n\t"
        "vadd.i64  d0, d0, d4 \n\t"
        "vshr.u64  d10, d5, #28 \n\t"
        "vsli.64   d10, d5, #36 \n\t"
        "vshr.u64  d11, d5, #34 \n\t"
        "vsli.64   d11, d5, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d5, #39 \n\t"
        "vsli.64   d11, d5, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d5, d6 \n\t"
        "vbsl      d11, d7, d5 \n\t"
        "vadd.i64  d4, d4, d10 \n\t"
        "vadd.i64  d4, d4, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q10 \n\t"
        "vshr.u64  d10, d0, #14 \n\t"
        "vsli.64   d10, d0, #50 \n\t"
        "vshr.u64  d11, d0, #18 \n\t"
        "vsli.64   d11, d0, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d0, #41 \n\t"
        "vsli.64   d11, d0, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d0 \n\t"
        "vbsl      d11, d1, d2 \n\t"
        "vadd.i64  d3, d3, d8 \n\t"
        "vadd.i64  d3, d3, d10 \n\t"
        "vadd.i64  d3, d3, d11 \n\t"
        "vadd.i64  d7, d7, d3 \n\t"
        "vshr.u64  d10, d4, #28 \n\t"
        "vsli.64   d10, d4, #36 \n\t"
        "vshr.u64  d11, d4, #34 \n\t"
        "vsli.64   d11, d4, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d4, #39 \n\t"
        "vsli.64   d11, d4, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d4, d5 \n\t"
        "vbsl      d11, d6, d4 \n\t"
        "vadd.i64  d3, d3, d10 \n\t"
        "vadd.i64  d3, d3, d11 \n\t"
        "vshr.u64  d10, d7, #14 \n\t"
        "vsli.64   d10, d7, #50 \n\t"
        "vshr.u64  d11, d7, #18 \n\t"
        "vsli.64   d11, d7, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d7, #41 \n\t"
        "vsli.64   d11, d7, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d7 \n\t"
        "vbsl      d11, d0, d1 \n\t"
        "vadd.i64  d2, d2, d9 \n\t"
        "vadd.i64  d2, d2, d10 \n\t"
        "vadd.i64  d2, d2, d11 \n\t"
        "vadd.i64  d6, d6, d2 \n\t"
        "vshr.u64  d10, d3, #28 \n\t"
        "vsli.64   d10, d3, #36 \n\t"
        "vshr.u64  d11, d3, #34 \n\t"
        "vsli.64   d11, d3, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d3, #39 \n\t"
        "vsli.64   d11, d3, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d3, d4 \n\t"
        "vbsl      d11, d5, d3 \n\t"
        "vadd.i64  d2, d2, d10 \n\t"
        "vadd.i64  d2, d2, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q11 \n\t"
        "vshr.u64  d10, d6, #14 \n\t"
        "vsli.64   d10, d6, #50 \n\t"
        "vshr.u64  d11, d6, #18 \n\t"
        "vsli.64   d11, d6, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d6, #41 \n\t"
        "vsli.64   d11, d6, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d6 \n\t"
        "vbsl      d11, d7, d0 \n\t"
        "vadd.i64  d1, d1, d8 \n\t"
        "vadd.i64  d1, d1, d10 \n\t"
        "vadd.i64  d1, d1, d11 \n\t"
        "vadd.i64  d5, d5, d1 \n\t"
        "vshr.u64  d10, d2, #28 \n\t"
        "vsli.64   d10, d2, #36 \n\t"
        "vshr.u64  d11, d2, #34 \n\t"
        "vsli.64   d11, d2, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d2, #39 \n\t"
        "vsli.64   d11, d2, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d2, d3 \n\t"
        "vbsl      d11, d4, d2 \n\t"
        "vadd.i64  d1, d1, d10 \n\t"
        "vadd.i64  d1, d1, d11 \n\t"
        "vshr.u64  d10, d5, #14 \n\t"
        "vsli.64   d10, d5, #50 \n\t"
        "vshr.u64  d11, d5, #18 \n\t"
        "vsli.64   d11, d5, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d5, #41 \n\t"
        "vsli.64   d11, d5, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d5 \n\t"
        "vbsl      d11, d6, d7 \n\t"
        "vadd.i64  d0, d0, d9 \n\t"
        "vadd.i64  d0, d0, d10 \n\t"
        "vadd.i64  d0, d0, d11 \n\t"
        "vadd.i64  d4, d4, d0 \n\t"
        "vshr.u64  d10, d1, #28 \n\t"
        "vsli.64   d10, d1, #36 \n\t"
        "vshr.u64  d11, d1, #34 \n\t"
        "vsli.64   d11, d1, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d1, #39 \n\t"
        "vsli.64   d11, d1, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d1, d2 \n\t"
        "vbsl      d11, d3, d1 \n\t"
        "vadd.i64  d0, d0, d10 \n\t"
        "vadd.i64  d0, d0, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q12 \n\t"
        "vshr.u64  d10, d4, #14 \n\t"
        "vsli.64   d10, d4, #50 \n\t"
        "vshr.u64  d11, d4, #18 \n\t"
        "vsli.64   d11, d4, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d4, #41 \n\t"
        "vsli.64   d11, d4, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d4 \n\t"
        "vbsl      d11, d5, d6 \n\t"
        "vadd.i64  d7, d7, d8 \n\t"
        "vadd.i64  d7, d7, d10 \n\t"
        "vadd.i64  d7, d7, d11 \n\t"
        "vadd.i64  d3, d3, d7 \n\t"
        "vshr.u64  d10, d0, #28 \n\t"
        "vsli.64   d10, d0, #36 \n\t"
        "vshr.u64  d11, d0, #34 \n\t"
        "vsli.64   d11, d0, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d0, #39 \n\t"
        "vsli.64   d11, d0, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d0, d1 \n\t"
        "vbsl      d11, d2, d0 \n\t"
        "vadd.i64  d7, d7, d10 \n\t"
        "vadd.i64  d7, d7, d11 \n\t"
        "vshr.u64  d10, d3, #14 \n\t"
        "vsli.64   d10, d3, #50 \n\t"
        "vshr.u64  d11, d3, #18 \n\t"
        "vsli.64   d11, d3, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d3, #41 \n\t"
        "vsli.64   d11, d3, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d3 \n\t"
        "vbsl      d11, d4, d5 \n\t"
        "vadd.i64  d6, d6, d9 \n\t"
        "vadd.i64  d6, d6, d10 \n\t"
        "vadd.i64  d6, d6, d11 \n\t"
        "vadd.i64  d2, d2, d6 \n\t"
        "vshr.u64  d10, d7, #28 \n\t"
        "vsli.64   d10, d7, #36 \n\t"
        "vshr.u64  d11, d7, #34 \n\t"
        "vsli.64   d11, d7, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d7, #39 \n\t"
        "vsli.64   d11, d7, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d7, d0 \n\t"
        "vbsl      d11, d1, d7 \n\t"
        "vadd.i64  d6, d6, d10 \n\t"
        "vadd.i64  d6, d6, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q13 \n\t"
        "vshr.u64  d10, d2, #14 \n\t"
        "vsli.64   d10, d2, #50 \n\t"
        "vshr.u64  d11, d2, #18 \n\t"
        "vsli.64   d11, d2, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d2, #41 \n\t"
        "vsli.64   d11, d2, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d2 \n\t"
        "vbsl      d11, d3, d4 \n\t"
        "vadd.i64  d5, d5, d8 \n\t"
        "vadd.i64  d5, d5, d10 \n\t"
        "vadd.i64  d5, d5, d11 \n\t"
        "vadd.i64  d1, d1, d5 \n\t"
        "vshr.u64  d10, d6, #28 \n\t"
        "vsli.64   d10, d6, #36 \n\t"
        "vshr.u64  d11, d6, #34 \n\t"
        "vsli.64   d11, d6, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d6, #39 \n\t"
        "vsli.64   d11, d6, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d6, d7 \n\t"
        "vbsl      d11, d0, d6 \n\t"
        "vadd.i64  d5, d5, d10 \n\t"
        "vadd.i64  d5, d5, d11 \n\t"
        "vshr.u64  d10, d1, #14 \n\t"
        "vsli.64   d10, d1, #50 \n\t"
        "vshr.u64  d11, d1, #18 \n\t"
        "vsli.64   d11, d1, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d1, #41 \n\t"
        "vsli.64   d11, d1, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d1 \n\t"
        "vbsl      d11, d2, d3 \n\t"
        "vadd.i64  d4, d4, d9 \n\t"
        "vadd.i64  d4, d4, d10 \n\t"
        "vadd.i64  d4, d4, d11 \n\t"
        "vadd.i64  d0, d0, d4 \n\t"
        "vshr.u64  d10, d5, #28 \n\t"
        "vsli.64   d10, d5, #36 \n\t"
        "vshr.u64  d11, d5, #34 \n\t"
        "vsli.64   d11, d5, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d5, #39 \n\t"
        "vsli.64   d11, d5, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d5, d6 \n\t"
        "vbsl      d11, d7, d5 \n\t"
        "vadd.i64  d4, d4, d10 \n\t"
        "vadd.i64  d4, d4, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q14 \n\t"
        "vshr.u64  d10, d0, #14 \n\t"
        "vsli.64   d10, d0, #50 \n\t"
        "vshr.u64  d11, d0, #18 \n\t"
        "vsli.64   d11, d0, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d0, #41 \n\t"
        "vsli.64   d11, d0, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d0 \n\t"
        "vbsl      d11, d1, d2 \n\t"
        "vadd.i64  d3, d3, d8 \n\t"
        "vadd.i64  d3, d3, d10 \n\t"
        "vadd.i64  d3, d3, d11 \n\t"
        "vadd.i64  d7, d7, d3 \n\t"
        "vshr.u64  d10, d4, #28 \n\t"
        "vsli.64   d10, d4, #36 \n\t"
        "vshr.u64  d11, d4, #34 \n\t"
        "vsli.64   d11, d4, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d4, #39 \n\t"
        "vsli.64   d11, d4, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d4, d5 \n\t"
        "vbsl      d11, d6, d4 \n\t"
        "vadd.i64  d3, d3, d10 \n\t"
        "vadd.i64  d3, d3, d11 \n\t"
        "vshr.u64  d10, d7, #14 \n\t"
        "vsli.64   d10, d7, #50 \n\t"
        "vshr.u64  d11, d7, #18 \n\t"
        "vsli.64   d11, d7, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d7, #41 \n\t"
        "vsli.64   d11, d7, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d7 \n\t"
        "vbsl      d11, d0, d1 \n\t"
        "vadd.i64  d2, d2, d9 \n\t"
        "vadd.i64  d2, d2, d10 \n\t"
        "vadd.i64  d2, d2, d11 \n\t"
        "vadd.i64  d6, d6, d2 \n\t"
        "vshr.u64  d10, d3, #28 \n\t"
        "vsli.64   d10, d3, #36 \n\t"
        "vshr.u64  d11, d3, #34 \n\t"
        "vsli.64   d11, d3, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d3, #39 \n\t"
        "vsli.64   d11, d3, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d3, d4 \n\t"
        "vbsl      d11, d5, d3 \n\t"
        "vadd.i64  d2, d2, d10 \n\t"
        "vadd.i64  d2, d2, d11 \n\t"
        "vld1.64   {d8, d9}, [%[kp]]! \n\t"
        "vadd.i64  q4, q4, q15 \n\t"
        "vshr.u64  d10, d6, #14 \n\t"
        "vsli.64   d10, d6, #50 \n\t"
        "vshr.u64  d11, d6, #18 \n\t"
        "vsli.64   d11, d6, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d6, #41 \n\t"
        "vsli.64   d11, d6, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d6 \n\t"
        "vbsl      d11, d7, d0 \n\t"
        "vadd.i64  d1, d1, d8 \n\t"
        "vadd.i64  d1, d1, d10 \n\t"
        "vadd.i64  d1, d1, d11 \n\t"
        "vadd.i64  d5, d5, d1 \n\t"
        "vshr.u64  d10, d2, #28 \n\t"
        "vsli.64   d10, d2, #36 \n\t"
        "vshr.u64  d11, d2, #34 \n\t"
        "vsli.64   d11, d2, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d2, #39 \n\t"
        "vsli.64   d11, d2, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d2, d3 \n\t"
        "vbsl      d11, d4, d2 \n\t"
        "vadd.i64  d1, d1, d10 \n\t"
        "vadd.i64  d1, d1, d11 \n\t"
        "vshr.u64  d10, d5, #14 \n\t"
        "vsli.64   d10, d5, #50 \n\t"
        "vshr.u64  d11, d5, #18 \n\t"
        "vsli.64   d11, d5, #46 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d5, #41 \n\t"
        "vsli.64   d11, d5, #23 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vmov      d11, d5 \n\t"
        "vbsl      d11, d6, d7 \n\t"
        "vadd.i64  d0, d0, d9 \n\t"
        "vadd.i64  d0, d0, d10 \n\t"
        "vadd.i64  d0, d0, d11 \n\t"
        "vadd.i64  d4, d4, d0 \n\t"
        "vshr.u64  d10, d1, #28 \n\t"
        "vsli.64   d10, d1, #36 \n\t"
        "vshr.u64  d11, d1, #34 \n\t"
        "vsli.64   d11, d1, #30 \n\t"
        "veor      d10, d10, d11 \n\t"
        "vshr.u64  d11, d1, #39 \n\t"
        "vsli.64   d11, d1, #25 \n\t"
        "veor      d10, d10, d11 \n\t"
        "veor      d11, d1, d2 \n\t"
        "vbsl      d11, d3, d1 \n\t"
        "vadd.i64  d0, d0, d10 \n\t"
        "vadd.i64  d0, d0, d11 \n\t"
        "subs      %[cnt], %[cnt], #1 \n\t"
        "beq       2f \n\t"
        "vext.8    q4, q8, q9, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q8, q8, q5 \n\t"
        "vext.8    q4, q12, q13, #8 \n\t"
        "vadd.i64  q8, q8, q4 \n\t"
        "vshr.u64  q5, q15, #19 \n\t"
        "vsli.64   q5, q15, #45 \n\t"
        "vshr.u64  q6, q15, #61 \n\t"
        "vsli.64   q6, q15, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q15, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q8, q8, q5 \n\t"
        "vext.8    q4, q9, q10, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q9, q9, q5 \n\t"
        "vext.8    q4, q13, q14, #8 \n\t"
        "vadd.i64  q9, q9, q4 \n\t"
        "vshr.u64  q5, q8, #19 \n\t"
        "vsli.64   q5, q8, #45 \n\t"
        "vshr.u64  q6, q8, #61 \n\t"
        "vsli.64   q6, q8, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q8, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q9, q9, q5 \n\t"
        "vext.8    q4, q10, q11, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q10, q10, q5 \n\t"
        "vext.8    q4, q14, q15, #8 \n\t"
        "vadd.i64  q10, q10, q4 \n\t"
        "vshr.u64  q5, q9, #19 \n\t"
        "vsli.64   q5, q9, #45 \n\t"
        "vshr.u64  q6, q9, #61 \n\t"
        "vsli.64   q6, q9, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q9, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q10, q10, q5 \n\t"
        "vext.8    q4, q11, q12, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q11, q11, q5 \n\t"
        "vext.8    q4, q15, q8, #8 \n\t"
        "vadd.i64  q11, q11, q4 \n\t"
        "vshr.u64  q5, q10, #19 \n\t"
        "vsli.64   q5, q10, #45 \n\t"
        "vshr.u64  q6, q10, #61 \n\t"
        "vsli.64   q6, q10, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q10, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q11, q11, q5 \n\t"
        "vext.8    q4, q12, q13, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q12, q12, q5 \n\t"
        "vext.8    q4, q8, q9, #8 \n\t"
        "vadd.i64  q12, q12, q4 \n\t"
        "vshr.u64  q5, q11, #19 \n\t"
        "vsli.64   q5, q11, #45 \n\t"
        "vshr.u64  q6, q11, #61 \n\t"
        "vsli.64   q6, q11, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q11, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q12, q12, q5 \n\t"
        "vext.8    q4, q13, q14, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q13, q13, q5 \n\t"
        "vext.8    q4, q9, q10, #8 \n\t"
        "vadd.i64  q13, q13, q4 \n\t"
        "vshr.u64  q5, q12, #19 \n\t"
        "vsli.64   q5, q12, #45 \n\t"
        "vshr.u64  q6, q12, #61 \n\t"
        "vsli.64   q6, q12, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q12, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q13, q13, q5 \n\t"
        "vext.8    q4, q14, q15, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q14, q14, q5 \n\t"
        "vext.8    q4, q10, q11, #8 \n\t"
        "vadd.i64  q14, q14, q4 \n\t"
        "vshr.u64  q5, q13, #19 \n\t"
        "vsli.64   q5, q13, #45 \n\t"
        "vshr.u64  q6, q13, #61 \n\t"
        "vsli.64   q6, q13, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q13, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q14, q14, q5 \n\t"
        "vext.8    q4, q15, q8, #8 \n\t"
        "vshr.u64  q5, q4, #1 \n\t"
        "vsli.64   q5, q4, #63 \n\t"
        "vshr.u64  q6, q4, #8 \n\t"
        "vsli.64   q6, q4, #56 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q4, #7 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q15, q15, q5 \n\t"
        "vext.8    q4, q11, q12, #8 \n\t"
        "vadd.i64  q15, q15, q4 \n\t"
        "vshr.u64  q5, q14, #19 \n\t"
        "vsli.64   q5, q14, #45 \n\t"
        "vshr.u64  q6, q14, #61 \n\t"
        "vsli.64   q6, q14, #3 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vshr.u64  q6, q14, #6 \n\t"
        "veor      q5, q5, q6 \n\t"
        "vadd.i64  q15, q15, q5 \n\t"
        "b         1b \n\t"
        "2: \n\t"
        /* Add working state back to original state[0..7] */
        "vld1.64   {d8, d9, d10, d11},   [%[st]]! \n\t"
        "vld1.64   {d12, d13, d14, d15}, [%[st]] \n\t"
        "sub       %[st], %[st], #32 \n\t"
        "vadd.i64  q0, q0, q4 \n\t"
        "vadd.i64  q1, q1, q5 \n\t"
        "vadd.i64  q2, q2, q6 \n\t"
        "vadd.i64  q3, q3, q7 \n\t"
        "vst1.64   {d0, d1, d2, d3}, [%[st]]! \n\t"
        "vst1.64   {d4, d5, d6, d7}, [%[st]] \n\t"
        uECC_NEON_WIPE_ALL_Q
        RESUME_SYNTAX
        : [st] "+&r" (st_p), [blk] "+&r" (blk_p), [kp] "+&r" (kp_p), [cnt] "+&r" (rounds)
        :
        : "cc", uECC_NEON_CLOBBER_ALL_Q, "memory"
    );
}
#define asm_sha512_compress 1
#define uECC_EMBEDDED_SHA512_COMPRESS arm_neon_sha512_compress

#endif /* uECC_USE_ARM_NEON && SHA512 && COMPACT 0/3 && little-endian */
#endif /* _UECC_ASM_ARM_NEON_SHA512_H_ */

#elif !defined(uECC_ASM_ARM_NEON_X25519)

#ifndef _UECC_ASM_ARM_NEON_CORE_H_
#define _UECC_ASM_ARM_NEON_CORE_H_

#if uECC_USE_ARM_NEON

/* ============================================================================
   1. ARMv7-A NEON Strictly Linear Constant-Time Weierstrass Table Scanners
      (vld1.32 + vceq.i32 + vbit; ZERO vtbl/vtbx; wipes all touched Q regs)
   ============================================================================ */

#if uECC_HAS_WEIERSTRASS && uECC_FIXED_BASE_COMB
#define asm_ct_select_comb_point 1
#define uECC_COMB_SELECT_CONTIG 1
uECC_MAYBE_UNUSED uECC_NOINLINE
static void ct_select_comb_point(uECC_word_t *out,
                                 const uECC_word_t *tbl,
                                 uint8_t idx,
                                 uint8_t neg,
                                 uECC_Curve curve) {
    uECC_word_t ny[uECC_MAX_WORDS];
    uECC_word_t nmask = ct_bit_mask((uECC_word_t)neg);
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    unsigned nw_u = (unsigned)nw;
    unsigned n2 = 2u * nw_u;
    uECC_word_t *oy = out + nw_u;
    unsigned j;

    if (n2 == 16u) {
        /* Fast single-pass 64-byte (P-256 / K-256 / BP-256) linear NEON scan */
        const uint32_t *p = tbl;
        uint32_t *dst = out;
        uint32_t cnt = (uint32_t)uECC_COMB_PTS;
        uint32_t r_idx = (uint32_t)idx;
        __asm__ volatile (
            ".syntax unified \n\t"
            "veor      q0, q0, q0 \n\t"
            "veor      q1, q1, q1 \n\t"
            "veor      q2, q2, q2 \n\t"
            "veor      q3, q3, q3 \n\t"
            "vdup.32   q4, %[idx] \n\t"
            "vmov.i32  q5, #0 \n\t"
            "vmov.i32  q6, #1 \n\t"
            "1: \n\t"
            "vld1.32   {q8, q9},   [%[p]]! \n\t"
            "vld1.32   {q10, q11}, [%[p]]! \n\t"
            "vceq.i32  q12, q5, q4 \n\t"
            "vbit      q0, q8, q12 \n\t"
            "vbit      q1, q9, q12 \n\t"
            "vbit      q2, q10, q12 \n\t"
            "vbit      q3, q11, q12 \n\t"
            "vadd.i32  q5, q5, q6 \n\t"
            "subs      %[cnt], %[cnt], #1 \n\t"
            "bne       1b \n\t"
            "vst1.32   {q0, q1}, [%[dst]]! \n\t"
            "vst1.32   {q2, q3}, [%[dst]]! \n\t"
            uECC_NEON_WIPE_ALL_Q
            RESUME_SYNTAX
            : [p] "+&r" (p), [dst] "+&r" (dst), [cnt] "+&r" (cnt)
            : [idx] "r" (r_idx)
            : "cc", uECC_NEON_CLOBBER_ALL_Q, "memory"
        );
    } else if (n2 == 24u) {
        /* Fast single-pass 96-byte (P-384 / BP-384) linear NEON scan */
        const uint32_t *p = tbl;
        uint32_t *dst = out;
        uint32_t cnt = (uint32_t)uECC_COMB_PTS;
        uint32_t r_idx = (uint32_t)idx;
        __asm__ volatile (
            ".syntax unified \n\t"
            "veor      q0, q0, q0 \n\t"
            "veor      q1, q1, q1 \n\t"
            "veor      q2, q2, q2 \n\t"
            "veor      q3, q3, q3 \n\t"
            "veor      q14, q14, q14 \n\t"
            "veor      q15, q15, q15 \n\t"
            "vdup.32   q4, %[idx] \n\t"
            "vmov.i32  q5, #0 \n\t"
            "vmov.i32  q6, #1 \n\t"
            "1: \n\t"
            "vld1.32   {q8, q9},   [%[p]]! \n\t"
            "vld1.32   {q10, q11}, [%[p]]! \n\t"
            "vld1.32   {q12, q13}, [%[p]]! \n\t"
            "vceq.i32  q7, q5, q4 \n\t"
            "vbit      q0, q8, q7 \n\t"
            "vbit      q1, q9, q7 \n\t"
            "vbit      q2, q10, q7 \n\t"
            "vbit      q3, q11, q7 \n\t"
            "vbit      q14, q12, q7 \n\t"
            "vbit      q15, q13, q7 \n\t"
            "vadd.i32  q5, q5, q6 \n\t"
            "subs      %[cnt], %[cnt], #1 \n\t"
            "bne       1b \n\t"
            "vst1.32   {q0, q1},   [%[dst]]! \n\t"
            "vst1.32   {q2, q3},   [%[dst]]! \n\t"
            "vst1.32   {q14, q15}, [%[dst]]! \n\t"
            uECC_NEON_WIPE_ALL_Q
            RESUME_SYNTAX
            : [p] "+&r" (p), [dst] "+&r" (dst), [cnt] "+&r" (cnt)
            : [idx] "r" (r_idx)
            : "cc", uECC_NEON_CLOBBER_ALL_Q, "memory"
        );
    } else {
        /* Generic linear NEON scan for smaller curves (n2 = 10, 12, 14) */
        uint32_t stride = n2 * 4u;
        uint32_t r_idx = (uint32_t)idx;
        for (j = 0u; j + 4u <= n2; j += 4u) {
            const uint8_t *p = (const uint8_t *)(tbl + j);
            uint32_t cnt = (uint32_t)uECC_COMB_PTS;
            uint32_t *dst = out + j;
            __asm__ volatile (
                ".syntax unified \n\t"
                "veor      q0, q0, q0 \n\t"
                "vdup.32   q1, %[idx] \n\t"
                "vmov.i32  q2, #0 \n\t"
                "vmov.i32  q3, #1 \n\t"
                "1: \n\t"
                "vld1.32   {q8}, [%[p]] \n\t"
                "add       %[p], %[p], %[st] \n\t"
                "vceq.i32  q9, q2, q1 \n\t"
                "vbit      q0, q8, q9 \n\t"
                "vadd.i32  q2, q2, q3 \n\t"
                "subs      %[cnt], %[cnt], #1 \n\t"
                "bne       1b \n\t"
                "vst1.32   {q0}, [%[dst]] \n\t"
                "veor      q0, q0, q0 \n\t"
                "veor      q1, q1, q1 \n\t"
                "veor      q2, q2, q2 \n\t"
                "veor      q3, q3, q3 \n\t"
                "veor      q8, q8, q8 \n\t"
                "veor      q9, q9, q9 \n\t"
                RESUME_SYNTAX
                : [p] "+&r" (p), [cnt] "+&r" (cnt)
                : [dst] "r" (dst), [idx] "r" (r_idx), [st] "r" (stride)
                : "cc", "q0", "q1", "q2", "q3", "q8", "q9", "memory"
            );
        }
        if (j < n2) {
            const uint8_t *p = (const uint8_t *)(tbl + j);
            uint32_t cnt = (uint32_t)uECC_COMB_PTS;
            uint32_t *dst = out + j;
            __asm__ volatile (
                ".syntax unified \n\t"
                "veor      d0, d0, d0 \n\t"
                "vdup.32   d1, %[idx] \n\t"
                "vmov.i32  d2, #0 \n\t"
                "vmov.i32  d3, #1 \n\t"
                "1: \n\t"
                "vld1.32   {d16}, [%[p]] \n\t"
                "add       %[p], %[p], %[st] \n\t"
                "vceq.i32  d17, d2, d1 \n\t"
                "vbit      d0, d16, d17 \n\t"
                "vadd.i32  d2, d2, d3 \n\t"
                "subs      %[cnt], %[cnt], #1 \n\t"
                "bne       1b \n\t"
                "vst1.32   {d0}, [%[dst]] \n\t"
                "veor      q0, q0, q0 \n\t"
                "veor      q1, q1, q1 \n\t"
                "veor      q8, q8, q8 \n\t"
                RESUME_SYNTAX
                : [p] "+&r" (p), [cnt] "+&r" (cnt)
                : [dst] "r" (dst), [idx] "r" (r_idx), [st] "r" (stride)
                : "cc", "q0", "q1", "q8", "memory"
            );
        }
    }

    uECC_vli_sub(ny, curve->p, oy, nw);
    uECC_BARRIER_G(nmask);
    for (j = 0u; j < nw_u; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}
#endif /* uECC_HAS_WEIERSTRASS && uECC_FIXED_BASE_COMB */

#if uECC_HAS_WEIERSTRASS && uECC_MULT_WINDOW
#define asm_ct_select_ram_point 1
uECC_MAYBE_UNUSED uECC_CT_NOINLINE
static void ct_select_ram_point(uECC_word_t *ox,
                                uECC_word_t *oy,
                                const uECC_word_t *point,
                                const uECC_word_t *tab_x,
                                const uECC_word_t *tab_y,
                                uint8_t idx,
                                uint8_t neg,
                                uECC_Curve curve) {
    uECC_word_t ny[uECC_MAX_WORDS];
    uECC_word_t bn = (uECC_word_t)neg;
    uECC_word_t nmask;
    wordcount_t nw = uECC_CURVE_NUM_WORDS(curve);
    unsigned nw_u = (unsigned)nw;
    unsigned j;
    uint32_t n_pts = (uint32_t)((1u << (uECC_MULT_WINDOW - 1)) - 1u);
    uint32_t r_idx = (uint32_t)idx;

    uECC_BARRIER_R(bn);
    nmask = (uECC_word_t)0 - bn;

    if (nw_u == 8u) {
        const uint32_t *px = tab_x;
        const uint32_t *py = tab_y;
        const uint32_t *ptx = point;
        const uint32_t *pty = point + 8u;
        uint32_t *dx = ox;
        uint32_t *dy = oy;
        uint32_t cnt = n_pts;
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q0, q1}, [%[ptx]] \n\t"
            "vld1.32   {q2, q3}, [%[pty]] \n\t"
            "vdup.32   q4, %[idx] \n\t"
            "vmov.i32  q5, #1 \n\t"
            "vmov.i32  q6, #1 \n\t"
            "1: \n\t"
            "vld1.32   {q8, q9},   [%[px]]! \n\t"
            "vld1.32   {q10, q11}, [%[py]]! \n\t"
            "vceq.i32  q12, q5, q4 \n\t"
            "vbit      q0, q8, q12 \n\t"
            "vbit      q1, q9, q12 \n\t"
            "vbit      q2, q10, q12 \n\t"
            "vbit      q3, q11, q12 \n\t"
            "vadd.i32  q5, q5, q6 \n\t"
            "subs      %[cnt], %[cnt], #1 \n\t"
            "bne       1b \n\t"
            "vst1.32   {q0, q1}, [%[dx]] \n\t"
            "vst1.32   {q2, q3}, [%[dy]] \n\t"
            uECC_NEON_WIPE_ALL_Q
            RESUME_SYNTAX
            : [px] "+&r" (px), [py] "+&r" (py), [cnt] "+&r" (cnt)
            : [ptx] "r" (ptx), [pty] "r" (pty), [dx] "r" (dx), [dy] "r" (dy), [idx] "r" (r_idx)
            : "cc", uECC_NEON_CLOBBER_ALL_Q, "memory"
        );
    } else if (nw_u == 12u) {
        const uint32_t *px = tab_x;
        const uint32_t *py = tab_y;
        const uint32_t *ptx = point;
        const uint32_t *pty = point + 12u;
        uint32_t *dx = ox;
        uint32_t *dy = oy;
        uint32_t cnt = n_pts;
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q0, q1}, [%[ptx]]! \n\t"
            "vld1.32   {q2},     [%[ptx]] \n\t"
            "vld1.32   {q3},     [%[pty]]! \n\t"
            "vld1.32   {q14, q15}, [%[pty]] \n\t"
            "vdup.32   q4, %[idx] \n\t"
            "vmov.i32  q5, #1 \n\t"
            "vmov.i32  q6, #1 \n\t"
            "1: \n\t"
            "vld1.32   {q8, q9},   [%[px]]! \n\t"
            "vld1.32   {q10},      [%[px]]! \n\t"
            "vld1.32   {q11, q12}, [%[py]]! \n\t"
            "vld1.32   {q13},      [%[py]]! \n\t"
            "vceq.i32  q7, q5, q4 \n\t"
            "vbit      q0, q8, q7 \n\t"
            "vbit      q1, q9, q7 \n\t"
            "vbit      q2, q10, q7 \n\t"
            "vbit      q3, q11, q7 \n\t"
            "vbit      q14, q12, q7 \n\t"
            "vbit      q15, q13, q7 \n\t"
            "vadd.i32  q5, q5, q6 \n\t"
            "subs      %[cnt], %[cnt], #1 \n\t"
            "bne       1b \n\t"
            "vst1.32   {q0, q1},   [%[dx]]! \n\t"
            "vst1.32   {q2},       [%[dx]] \n\t"
            "vst1.32   {q3},       [%[dy]]! \n\t"
            "vst1.32   {q14, q15}, [%[dy]] \n\t"
            uECC_NEON_WIPE_ALL_Q
            RESUME_SYNTAX
            : [px] "+&r" (px), [py] "+&r" (py), [ptx] "+&r" (ptx), [pty] "+&r" (pty),
              [dx] "+&r" (dx), [dy] "+&r" (dy), [cnt] "+&r" (cnt)
            : [idx] "r" (r_idx)
            : "cc", uECC_NEON_CLOBBER_ALL_Q, "memory"
        );
    } else {
        unsigned m;
        for (j = 0u; j < nw_u; ++j) {
            ox[j] = point[j];
            oy[j] = point[nw_u + j];
        }
        for (m = 0u; m < (unsigned)n_pts; ++m) {
            uECC_word_t diff = (uECC_word_t)((unsigned)idx ^ (m + 1u));
            uECC_word_t mask = (uECC_word_t)~ct_bit_mask(ct_is_nonzero_bit(diff));
            for (j = 0u; j < nw_u; ++j) {
                ox[j] ^= (ox[j] ^ tab_x[m * nw_u + j]) & mask;
                oy[j] ^= (oy[j] ^ tab_y[m * nw_u + j]) & mask;
            }
        }
    }

    uECC_vli_sub(ny, curve->p, oy, nw);
    for (j = 0u; j < nw_u; ++j) {
        oy[j] ^= (oy[j] ^ ny[j]) & nmask;
    }
}
#endif /* uECC_HAS_WEIERSTRASS && uECC_MULT_WINDOW */

#endif /* uECC_USE_ARM_NEON */
#endif /* _UECC_ASM_ARM_NEON_CORE_H_ */

#else /* defined(uECC_ASM_ARM_NEON_X25519) */

#ifndef _UECC_ASM_ARM_NEON_X25519_H_
#define _UECC_ASM_ARM_NEON_X25519_H_

#if uECC_USE_ARM_NEON

/* ============================================================================
   2. ARMv7-A NEON Constant-Time Linear fe25519_comb_select
      (vld1.32 + vceq.i32 + vbit; ZERO vtbl/vtbx; wipes all touched Q regs)
   ============================================================================ */

#if uECC_X25519_COMB
#define asm_fe25519_comb_select 1
uECC_MAYBE_UNUSED uECC_NOINLINE
static void fe25519_comb_select(uint32_t *niels_out,
                                uint32_t *tmp,
                                const uint32_t *tbl,
                                uint8_t idx,
                                uint8_t neg) {
    const uint32_t *p = tbl;
    uint32_t *dst = niels_out;
    uint32_t cnt = (uint32_t)uECC_X25519_COMB_PTS;
    uint32_t r_idx = (uint32_t)idx;
    uint32_t bn = (uint32_t)neg;
    uint32_t neg_mask;
    (void)tmp;

    uECC_BARRIER_R(bn);
    neg_mask = (uint32_t)0 - bn;
    uECC_BARRIER_G(neg_mask);
    __asm__ volatile (
        ".syntax unified \n\t"
        "veor      q0, q0, q0 \n\t"
        "veor      q1, q1, q1 \n\t"
        "veor      q2, q2, q2 \n\t"
        "veor      q3, q3, q3 \n\t"
        "veor      q14, q14, q14 \n\t"
        "veor      q15, q15, q15 \n\t"
        "vdup.32   q4, %[idx] \n\t"
        "vmov.i32  q5, #0 \n\t"
        "vmov.i32  q6, #1 \n\t"
        "1: \n\t"
        "vld1.32   {q8, q9},   [%[p]]! \n\t"
        "vld1.32   {q10, q11}, [%[p]]! \n\t"
        "vld1.32   {q12, q13}, [%[p]]! \n\t"
        "vceq.i32  q7, q5, q4 \n\t"
        "vbit      q0, q8, q7 \n\t"
        "vbit      q1, q9, q7 \n\t"
        "vbit      q2, q10, q7 \n\t"
        "vbit      q3, q11, q7 \n\t"
        "vbit      q14, q12, q7 \n\t"
        "vbit      q15, q13, q7 \n\t"
        "vadd.i32  q5, q5, q6 \n\t"
        "subs      %[cnt], %[cnt], #1 \n\t"
        "bne       1b \n\t"
        "vdup.32   q7, %[nm] \n\t"
        "veor      q8, q0, q2 \n\t"
        "veor      q9, q1, q3 \n\t"
        "vand      q8, q8, q7 \n\t"
        "vand      q9, q9, q7 \n\t"
        "veor      q0, q0, q8 \n\t"
        "veor      q2, q2, q8 \n\t"
        "veor      q1, q1, q9 \n\t"
        "veor      q3, q3, q9 \n\t"
        "vst1.32   {q0, q1},   [%[dst]]! \n\t"
        "vst1.32   {q2, q3},   [%[dst]]! \n\t"
        "vst1.32   {q14, q15}, [%[dst]]! \n\t"
        uECC_NEON_WIPE_ALL_Q
        RESUME_SYNTAX
        : [p] "+&r" (p), [dst] "+&r" (dst), [cnt] "+&r" (cnt)
        : [idx] "r" (r_idx), [nm] "r" (neg_mask)
        : "cc", uECC_NEON_CLOBBER_ALL_Q, "memory"
    );

    {
        uint32_t *d = niels_out + 16u;
        uint32_t borrow = 0u;
        unsigned i;
        for (i = 0u; i < 8u; ++i) {
            uint32_t top = (i == 0u) ? 0xFFFFFFDAu : 0xFFFFFFFFu;
            uint32_t di = d[i];
            uint32_t sub1 = top - di;
            uint32_t b1 = (uint32_t)uECC_WORD_LT(top, sub1);
            uint32_t sub2 = sub1 - borrow;
            uint32_t b2 = (uint32_t)uECC_WORD_LT(sub1, sub2);
            borrow = b1 | b2;
            d[i] = di ^ ((di ^ sub2) & neg_mask);
        }
    }
}
#endif /* uECC_X25519_COMB */

/* ============================================================================
   3. ARMv7-A NEON 2-Way Parallel Radix-2^25.5 Bernstein-Schwabe Field Engine
      (vmull.u32 / vmlal.u32; zero register spills; wipes Q regs on exit)
   ============================================================================ */

typedef struct {
    uint32_t limb[10][2]; /* [limb_index][lane: 0..1], 80 bytes */
} neon_fe2;

typedef struct {
    neon_fe2 XY; /* lane 0 = X, lane 1 = Y */
    neon_fe2 ZT; /* lane 0 = Z, lane 1 = T */
} neon_ed2_pt;

typedef struct {
    neon_fe2 YmYp; /* lane 0 = Y-X, lane 1 = Y+X */
    neon_fe2 T2Z2; /* lane 0 = 2d*T, lane 1 = 2*Z */
} neon_ed2_cached;

#if uECC_SUPPORTS_ed25519
static const uint32_t NEON_FE2_2P[10] = {
    0x07FFFFDAu, 0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu, 0x07FFFFFEu,
    0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu
};
#endif

/* Unzipped 2p vector constants: [0..3] = limbs 0..3, [4..7] = limbs 4..7 (and [4..5] = limbs 8..9) */
static const uint32_t NEON_FE2_2P_VEC[8] = {
    0x07FFFFDAu, 0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu,
    0x07FFFFFEu, 0x03FFFFFEu, 0x07FFFFFEu, 0x03FFFFFEu
};

uECC_MAYBE_UNUSED static const uint32_t NEON_FE2_4P_VEC[8] = {
    0x0FFFFFB4u, 0x07FFFFFCu, 0x0FFFFFFCu, 0x07FFFFFCu,
    0x0FFFFFFCu, 0x07FFFFFCu, 0x0FFFFFFCu, 0x07FFFFFCu
};

static inline void neon_wipe_all_q(void) {
    __asm__ volatile (
        ".syntax unified \n\t"
        uECC_NEON_WIPE_ALL_Q
        RESUME_SYNTAX
        : : : uECC_NEON_CLOBBER_ALL_Q
    );
}

static inline void neon_wipe_mem(void *p, unsigned bytes) {
    volatile uint32_t *vp = (volatile uint32_t *)p;
    unsigned i;
    for (i = 0u; i < bytes / 4u; ++i) {
        vp[i] = 0u;
    }
}

static void neon_fe_to_10(uint32_t out[10], const uint32_t in[8]) {
    uint32_t w0 = in[0], w1 = in[1], w2 = in[2], w3 = in[3];
    uint32_t w4 = in[4], w5 = in[5], w6 = in[6], w7 = in[7];
    uint32_t top = w7 >> 31;
    out[0] = (w0 & 0x03FFFFFFu) + top * 19u;
    out[1] = ((w0 >> 26) | (w1 << 6)) & 0x01FFFFFFu;
    out[2] = ((w1 >> 19) | (w2 << 13)) & 0x03FFFFFFu;
    out[3] = ((w2 >> 13) | (w3 << 19)) & 0x01FFFFFFu;
    out[4] = (w3 >> 6) & 0x03FFFFFFu;
    out[5] = w4 & 0x01FFFFFFu;
    out[6] = ((w4 >> 25) | (w5 << 7)) & 0x03FFFFFFu;
    out[7] = ((w5 >> 19) | (w6 << 13)) & 0x01FFFFFFu;
    out[8] = ((w6 >> 12) | (w7 << 20)) & 0x03FFFFFFu;
    out[9] = (w7 >> 6) & 0x01FFFFFFu;
}

static void neon_fe_from_10(uint32_t out[8], const uint32_t in[10]) {
    uint32_t t[10];
    uint32_t c, q, mask;
    unsigned i;
    for (i = 0u; i < 10u; ++i) t[i] = in[i];
    for (i = 0u; i < 2u; ++i) {
        c = t[0] >> 26; t[0] &= 0x03FFFFFFu; t[1] += c;
        c = t[1] >> 25; t[1] &= 0x01FFFFFFu; t[2] += c;
        c = t[2] >> 26; t[2] &= 0x03FFFFFFu; t[3] += c;
        c = t[3] >> 25; t[3] &= 0x01FFFFFFu; t[4] += c;
        c = t[4] >> 26; t[4] &= 0x03FFFFFFu; t[5] += c;
        c = t[5] >> 25; t[5] &= 0x01FFFFFFu; t[6] += c;
        c = t[6] >> 26; t[6] &= 0x03FFFFFFu; t[7] += c;
        c = t[7] >> 25; t[7] &= 0x01FFFFFFu; t[8] += c;
        c = t[8] >> 26; t[8] &= 0x03FFFFFFu; t[9] += c;
        c = t[9] >> 25; t[9] &= 0x01FFFFFFu; t[0] += c * 19u;
    }
    q = (t[0] + 19u) >> 26;
    q = (t[1] + q) >> 25;
    q = (t[2] + q) >> 26;
    q = (t[3] + q) >> 25;
    q = (t[4] + q) >> 26;
    q = (t[5] + q) >> 25;
    q = (t[6] + q) >> 26;
    q = (t[7] + q) >> 25;
    q = (t[8] + q) >> 26;
    q = (t[9] + q) >> 25;
    uECC_BARRIER_R(q);
    mask = (uint32_t)0 - q;
    uECC_BARRIER_G(mask);
    t[0] += 19u & mask;
    c = t[0] >> 26; t[0] &= 0x03FFFFFFu; t[1] += c;
    c = t[1] >> 25; t[1] &= 0x01FFFFFFu; t[2] += c;
    c = t[2] >> 26; t[2] &= 0x03FFFFFFu; t[3] += c;
    c = t[3] >> 25; t[3] &= 0x01FFFFFFu; t[4] += c;
    c = t[4] >> 26; t[4] &= 0x03FFFFFFu; t[5] += c;
    c = t[5] >> 25; t[5] &= 0x01FFFFFFu; t[6] += c;
    c = t[6] >> 26; t[6] &= 0x03FFFFFFu; t[7] += c;
    c = t[7] >> 25; t[7] &= 0x01FFFFFFu; t[8] += c;
    c = t[8] >> 26; t[8] &= 0x03FFFFFFu; t[9] += c;
    t[9] &= 0x01FFFFFFu;
    out[0] = t[0] | (t[1] << 26);
    out[1] = (t[1] >> 6) | (t[2] << 19);
    out[2] = (t[2] >> 13) | (t[3] << 13);
    out[3] = (t[3] >> 19) | (t[4] << 6);
    out[4] = t[5] | (t[6] << 25);
    out[5] = (t[6] >> 7) | (t[7] << 19);
    out[6] = (t[7] >> 13) | (t[8] << 12);
    out[7] = (t[8] >> 20) | (t[9] << 6);
}

uECC_NOINLINE
static void neon_fe2_mul(neon_fe2 *r, const neon_fe2 *a, const neon_fe2 *b) {
    uint32_t *rp = &r->limb[0][0];
    const uint32_t *ap = &a->limb[0][0];
    const uint32_t *bp = &b->limb[0][0];
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q10, q11}, [%[a]]! \n\t"
        "vld1.32   {q12, q13}, [%[a]]! \n\t"
        "vld1.32   {q14},      [%[a]]! \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vmull.u32 q0, d20, d30 \n\t"
        "vmull.u32 q1, d21, d30 \n\t"
        "vmull.u32 q2, d22, d30 \n\t"
        "vmull.u32 q3, d23, d30 \n\t"
        "vmull.u32 q4, d24, d30 \n\t"
        "vmull.u32 q5, d25, d30 \n\t"
        "vmull.u32 q6, d26, d30 \n\t"
        "vmull.u32 q7, d27, d30 \n\t"
        "vmull.u32 q8, d28, d30 \n\t"
        "vmull.u32 q9, d29, d30 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q1, d20, d30 \n\t"
        "vmlal.u32 q3, d22, d30 \n\t"
        "vmlal.u32 q5, d24, d30 \n\t"
        "vmlal.u32 q7, d26, d30 \n\t"
        "vmlal.u32 q9, d28, d30 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vadd.u32  d31, d31, d31 \n\t"
        "vmlal.u32 q2, d21, d30 \n\t"
        "vmlal.u32 q4, d23, d30 \n\t"
        "vmlal.u32 q6, d25, d30 \n\t"
        "vmlal.u32 q8, d27, d30 \n\t"
        "vmlal.u32 q0, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q2, d20, d30 \n\t"
        "vmlal.u32 q3, d21, d30 \n\t"
        "vmlal.u32 q4, d22, d30 \n\t"
        "vmlal.u32 q5, d23, d30 \n\t"
        "vmlal.u32 q6, d24, d30 \n\t"
        "vmlal.u32 q7, d25, d30 \n\t"
        "vmlal.u32 q8, d26, d30 \n\t"
        "vmlal.u32 q9, d27, d30 \n\t"
        "vmlal.u32 q0, d28, d31 \n\t"
        "vmlal.u32 q1, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q3, d20, d30 \n\t"
        "vmlal.u32 q5, d22, d30 \n\t"
        "vmlal.u32 q7, d24, d30 \n\t"
        "vmlal.u32 q9, d26, d30 \n\t"
        "vmlal.u32 q1, d28, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vadd.u32  d31, d31, d31 \n\t"
        "vmlal.u32 q4, d21, d30 \n\t"
        "vmlal.u32 q6, d23, d30 \n\t"
        "vmlal.u32 q8, d25, d30 \n\t"
        "vmlal.u32 q0, d27, d31 \n\t"
        "vmlal.u32 q2, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q4, d20, d30 \n\t"
        "vmlal.u32 q5, d21, d30 \n\t"
        "vmlal.u32 q6, d22, d30 \n\t"
        "vmlal.u32 q7, d23, d30 \n\t"
        "vmlal.u32 q8, d24, d30 \n\t"
        "vmlal.u32 q9, d25, d30 \n\t"
        "vmlal.u32 q0, d26, d31 \n\t"
        "vmlal.u32 q1, d27, d31 \n\t"
        "vmlal.u32 q2, d28, d31 \n\t"
        "vmlal.u32 q3, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q5, d20, d30 \n\t"
        "vmlal.u32 q7, d22, d30 \n\t"
        "vmlal.u32 q9, d24, d30 \n\t"
        "vmlal.u32 q1, d26, d31 \n\t"
        "vmlal.u32 q3, d28, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vadd.u32  d31, d31, d31 \n\t"
        "vmlal.u32 q6, d21, d30 \n\t"
        "vmlal.u32 q8, d23, d30 \n\t"
        "vmlal.u32 q0, d25, d31 \n\t"
        "vmlal.u32 q2, d27, d31 \n\t"
        "vmlal.u32 q4, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q6, d20, d30 \n\t"
        "vmlal.u32 q7, d21, d30 \n\t"
        "vmlal.u32 q8, d22, d30 \n\t"
        "vmlal.u32 q9, d23, d30 \n\t"
        "vmlal.u32 q0, d24, d31 \n\t"
        "vmlal.u32 q1, d25, d31 \n\t"
        "vmlal.u32 q2, d26, d31 \n\t"
        "vmlal.u32 q3, d27, d31 \n\t"
        "vmlal.u32 q4, d28, d31 \n\t"
        "vmlal.u32 q5, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q7, d20, d30 \n\t"
        "vmlal.u32 q9, d22, d30 \n\t"
        "vmlal.u32 q1, d24, d31 \n\t"
        "vmlal.u32 q3, d26, d31 \n\t"
        "vmlal.u32 q5, d28, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vadd.u32  d31, d31, d31 \n\t"
        "vmlal.u32 q8, d21, d30 \n\t"
        "vmlal.u32 q0, d23, d31 \n\t"
        "vmlal.u32 q2, d25, d31 \n\t"
        "vmlal.u32 q4, d27, d31 \n\t"
        "vmlal.u32 q6, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q8, d20, d30 \n\t"
        "vmlal.u32 q9, d21, d30 \n\t"
        "vmlal.u32 q0, d22, d31 \n\t"
        "vmlal.u32 q1, d23, d31 \n\t"
        "vmlal.u32 q2, d24, d31 \n\t"
        "vmlal.u32 q3, d25, d31 \n\t"
        "vmlal.u32 q4, d26, d31 \n\t"
        "vmlal.u32 q5, d27, d31 \n\t"
        "vmlal.u32 q6, d28, d31 \n\t"
        "vmlal.u32 q7, d29, d31 \n\t"
        "vld1.32   {d30}, [%[b]]! \n\t"
        "vshl.u32  d31, d30, #4 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vadd.u32  d31, d31, d30 \n\t"
        "vmlal.u32 q9, d20, d30 \n\t"
        "vmlal.u32 q1, d22, d31 \n\t"
        "vmlal.u32 q3, d24, d31 \n\t"
        "vmlal.u32 q5, d26, d31 \n\t"
        "vmlal.u32 q7, d28, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vadd.u32  d31, d31, d31 \n\t"
        "vmlal.u32 q0, d21, d31 \n\t"
        "vmlal.u32 q2, d23, d31 \n\t"
        "vmlal.u32 q4, d25, d31 \n\t"
        "vmlal.u32 q6, d27, d31 \n\t"
        "vmlal.u32 q8, d29, d31 \n\t"
        "vceq.i32  q14, q14, q14 \n\t"
        "vshr.u64  q14, q14, #38 \n\t"
        "vshr.u64  q15, q14, #1 \n\t"
        "vshr.u64  q10, q0, #26 \n\t"
        "vand      q0, q0, q14 \n\t"
        "vadd.i64  q1, q1, q10 \n\t"
        "vshr.u64  q10, q1, #25 \n\t"
        "vand      q1, q1, q15 \n\t"
        "vadd.i64  q2, q2, q10 \n\t"
        "vshr.u64  q10, q2, #26 \n\t"
        "vand      q2, q2, q14 \n\t"
        "vadd.i64  q3, q3, q10 \n\t"
        "vshr.u64  q10, q3, #25 \n\t"
        "vand      q3, q3, q15 \n\t"
        "vadd.i64  q4, q4, q10 \n\t"
        "vshr.u64  q10, q4, #26 \n\t"
        "vand      q4, q4, q14 \n\t"
        "vadd.i64  q5, q5, q10 \n\t"
        "vshr.u64  q10, q5, #25 \n\t"
        "vand      q5, q5, q15 \n\t"
        "vadd.i64  q6, q6, q10 \n\t"
        "vshr.u64  q10, q6, #26 \n\t"
        "vand      q6, q6, q14 \n\t"
        "vadd.i64  q7, q7, q10 \n\t"
        "vshr.u64  q10, q7, #25 \n\t"
        "vand      q7, q7, q15 \n\t"
        "vadd.i64  q8, q8, q10 \n\t"
        "vshr.u64  q10, q8, #26 \n\t"
        "vand      q8, q8, q14 \n\t"
        "vadd.i64  q9, q9, q10 \n\t"
        "vshr.u64  q10, q9, #25 \n\t"
        "vand      q9, q9, q15 \n\t"
        "vshl.u64  q11, q10, #4 \n\t"
        "vadd.i64  q11, q11, q10 \n\t"
        "vadd.i64  q11, q11, q10 \n\t"
        "vadd.i64  q11, q11, q10 \n\t"
        "vadd.i64  q0, q0, q11 \n\t"
        "vshr.u64  q10, q0, #26 \n\t"
        "vand      q0, q0, q14 \n\t"
        "vadd.i64  q1, q1, q10 \n\t"
        "vshr.u64  q10, q1, #25 \n\t"
        "vand      q1, q1, q15 \n\t"
        "vadd.i64  q2, q2, q10 \n\t"
        "vmovn.i64 d20, q0 \n\t"
        "vmovn.i64 d21, q1 \n\t"
        "vmovn.i64 d22, q2 \n\t"
        "vmovn.i64 d23, q3 \n\t"
        "vmovn.i64 d24, q4 \n\t"
        "vmovn.i64 d25, q5 \n\t"
        "vmovn.i64 d26, q6 \n\t"
        "vmovn.i64 d27, q7 \n\t"
        "vmovn.i64 d28, q8 \n\t"
        "vmovn.i64 d29, q9 \n\t"
        "vst1.32   {q10, q11}, [%[r]]! \n\t"
        "vst1.32   {q12, q13}, [%[r]]! \n\t"
        "vst1.32   {q14}, [%[r]]! \n\t"
        RESUME_SYNTAX
        : [r] "+&r" (rp), [a] "+&r" (ap), [b] "+&r" (bp)
        :
        : uECC_NEON_CLOBBER_ALL_Q, "memory"
    );
}

uECC_NOINLINE
static void neon_fe2_sq(neon_fe2 *r, const neon_fe2 *a) {
    uint32_t *rp = &r->limb[0][0];
    const uint32_t *ap = &a->limb[0][0];
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q10, q11}, [%[a]]! \n\t"
        "vld1.32   {q12, q13}, [%[a]]! \n\t"
        "vld1.32   {q14},      [%[a]]! \n\t"
        "vmull.u32 q0, d20, d20 \n\t"
        "vadd.u32  d31, d21, d21 \n\t"
        "vmull.u32 q2, d21, d31 \n\t"
        "vmull.u32 q1, d20, d31 \n\t"
        "vadd.u32  d31, d22, d22 \n\t"
        "vmull.u32 q4, d22, d22 \n\t"
        "vmlal.u32 q2, d20, d31 \n\t"
        "vmull.u32 q3, d21, d31 \n\t"
        "vadd.u32  d31, d23, d23 \n\t"
        "vmull.u32 q6, d23, d31 \n\t"
        "vmlal.u32 q3, d20, d31 \n\t"
        "vmlal.u32 q4, d21, d31 \n\t"
        "vmlal.u32 q4, d21, d31 \n\t"
        "vmull.u32 q5, d22, d31 \n\t"
        "vadd.u32  d31, d24, d24 \n\t"
        "vmull.u32 q8, d24, d24 \n\t"
        "vmlal.u32 q4, d20, d31 \n\t"
        "vmlal.u32 q5, d21, d31 \n\t"
        "vmlal.u32 q6, d22, d31 \n\t"
        "vmull.u32 q7, d23, d31 \n\t"
        "vadd.u32  d31, d25, d25 \n\t"
        "vshl.u32  d30, d25, #4 \n\t"
        "vadd.u32  d30, d30, d25 \n\t"
        "vadd.u32  d30, d30, d25 \n\t"
        "vadd.u32  d30, d30, d25 \n\t"
        "vmlal.u32 q0, d31, d30 \n\t"
        "vmlal.u32 q5, d20, d31 \n\t"
        "vmlal.u32 q6, d21, d31 \n\t"
        "vmlal.u32 q6, d21, d31 \n\t"
        "vmlal.u32 q7, d22, d31 \n\t"
        "vmlal.u32 q8, d23, d31 \n\t"
        "vmlal.u32 q8, d23, d31 \n\t"
        "vmull.u32 q9, d24, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vadd.u32  d31, d26, d26 \n\t"
        "vshl.u32  d30, d26, #4 \n\t"
        "vadd.u32  d30, d30, d26 \n\t"
        "vadd.u32  d30, d30, d26 \n\t"
        "vadd.u32  d30, d30, d26 \n\t"
        "vmlal.u32 q2, d26, d30 \n\t"
        "vmlal.u32 q6, d20, d31 \n\t"
        "vmlal.u32 q7, d21, d31 \n\t"
        "vmlal.u32 q8, d22, d31 \n\t"
        "vmlal.u32 q9, d23, d31 \n\t"
        "vmlal.u32 q0, d24, d30 \n\t"
        "vmlal.u32 q0, d24, d30 \n\t"
        "vmlal.u32 q1, d25, d30 \n\t"
        "vmlal.u32 q1, d25, d30 \n\t"
        "vadd.u32  d31, d27, d27 \n\t"
        "vshl.u32  d30, d27, #4 \n\t"
        "vadd.u32  d30, d30, d27 \n\t"
        "vadd.u32  d30, d30, d27 \n\t"
        "vadd.u32  d30, d30, d27 \n\t"
        "vmlal.u32 q4, d31, d30 \n\t"
        "vmlal.u32 q7, d20, d31 \n\t"
        "vmlal.u32 q8, d21, d31 \n\t"
        "vmlal.u32 q8, d21, d31 \n\t"
        "vmlal.u32 q9, d22, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vmlal.u32 q0, d23, d30 \n\t"
        "vmlal.u32 q0, d23, d30 \n\t"
        "vmlal.u32 q1, d24, d30 \n\t"
        "vmlal.u32 q2, d25, d30 \n\t"
        "vmlal.u32 q2, d25, d30 \n\t"
        "vmlal.u32 q3, d26, d30 \n\t"
        "vadd.u32  d31, d28, d28 \n\t"
        "vshl.u32  d30, d28, #4 \n\t"
        "vadd.u32  d30, d30, d28 \n\t"
        "vadd.u32  d30, d30, d28 \n\t"
        "vadd.u32  d30, d30, d28 \n\t"
        "vmlal.u32 q6, d28, d30 \n\t"
        "vmlal.u32 q8, d20, d31 \n\t"
        "vmlal.u32 q9, d21, d31 \n\t"
        "vmlal.u32 q0, d22, d30 \n\t"
        "vmlal.u32 q0, d22, d30 \n\t"
        "vmlal.u32 q1, d23, d30 \n\t"
        "vmlal.u32 q1, d23, d30 \n\t"
        "vmlal.u32 q2, d24, d30 \n\t"
        "vmlal.u32 q2, d24, d30 \n\t"
        "vmlal.u32 q3, d25, d30 \n\t"
        "vmlal.u32 q3, d25, d30 \n\t"
        "vmlal.u32 q4, d26, d30 \n\t"
        "vmlal.u32 q4, d26, d30 \n\t"
        "vmlal.u32 q5, d27, d30 \n\t"
        "vmlal.u32 q5, d27, d30 \n\t"
        "vadd.u32  d31, d29, d29 \n\t"
        "vshl.u32  d30, d29, #4 \n\t"
        "vadd.u32  d30, d30, d29 \n\t"
        "vadd.u32  d30, d30, d29 \n\t"
        "vadd.u32  d30, d30, d29 \n\t"
        "vmlal.u32 q8, d31, d30 \n\t"
        "vmlal.u32 q9, d20, d31 \n\t"
        "vadd.u32  d30, d30, d30 \n\t"
        "vmlal.u32 q0, d21, d30 \n\t"
        "vmlal.u32 q0, d21, d30 \n\t"
        "vmlal.u32 q1, d22, d30 \n\t"
        "vmlal.u32 q2, d23, d30 \n\t"
        "vmlal.u32 q2, d23, d30 \n\t"
        "vmlal.u32 q3, d24, d30 \n\t"
        "vmlal.u32 q4, d25, d30 \n\t"
        "vmlal.u32 q4, d25, d30 \n\t"
        "vmlal.u32 q5, d26, d30 \n\t"
        "vmlal.u32 q6, d27, d30 \n\t"
        "vmlal.u32 q6, d27, d30 \n\t"
        "vmlal.u32 q7, d28, d30 \n\t"
        "vceq.i32  q14, q14, q14 \n\t"
        "vshr.u64  q14, q14, #38 \n\t"
        "vshr.u64  q15, q14, #1 \n\t"
        "vshr.u64  q10, q0, #26 \n\t"
        "vand      q0, q0, q14 \n\t"
        "vadd.i64  q1, q1, q10 \n\t"
        "vshr.u64  q10, q1, #25 \n\t"
        "vand      q1, q1, q15 \n\t"
        "vadd.i64  q2, q2, q10 \n\t"
        "vshr.u64  q10, q2, #26 \n\t"
        "vand      q2, q2, q14 \n\t"
        "vadd.i64  q3, q3, q10 \n\t"
        "vshr.u64  q10, q3, #25 \n\t"
        "vand      q3, q3, q15 \n\t"
        "vadd.i64  q4, q4, q10 \n\t"
        "vshr.u64  q10, q4, #26 \n\t"
        "vand      q4, q4, q14 \n\t"
        "vadd.i64  q5, q5, q10 \n\t"
        "vshr.u64  q10, q5, #25 \n\t"
        "vand      q5, q5, q15 \n\t"
        "vadd.i64  q6, q6, q10 \n\t"
        "vshr.u64  q10, q6, #26 \n\t"
        "vand      q6, q6, q14 \n\t"
        "vadd.i64  q7, q7, q10 \n\t"
        "vshr.u64  q10, q7, #25 \n\t"
        "vand      q7, q7, q15 \n\t"
        "vadd.i64  q8, q8, q10 \n\t"
        "vshr.u64  q10, q8, #26 \n\t"
        "vand      q8, q8, q14 \n\t"
        "vadd.i64  q9, q9, q10 \n\t"
        "vshr.u64  q10, q9, #25 \n\t"
        "vand      q9, q9, q15 \n\t"
        "vshl.u64  q11, q10, #4 \n\t"
        "vadd.i64  q11, q11, q10 \n\t"
        "vadd.i64  q11, q11, q10 \n\t"
        "vadd.i64  q11, q11, q10 \n\t"
        "vadd.i64  q0, q0, q11 \n\t"
        "vshr.u64  q10, q0, #26 \n\t"
        "vand      q0, q0, q14 \n\t"
        "vadd.i64  q1, q1, q10 \n\t"
        "vshr.u64  q10, q1, #25 \n\t"
        "vand      q1, q1, q15 \n\t"
        "vadd.i64  q2, q2, q10 \n\t"
        "vmovn.i64 d20, q0 \n\t"
        "vmovn.i64 d21, q1 \n\t"
        "vmovn.i64 d22, q2 \n\t"
        "vmovn.i64 d23, q3 \n\t"
        "vmovn.i64 d24, q4 \n\t"
        "vmovn.i64 d25, q5 \n\t"
        "vmovn.i64 d26, q6 \n\t"
        "vmovn.i64 d27, q7 \n\t"
        "vmovn.i64 d28, q8 \n\t"
        "vmovn.i64 d29, q9 \n\t"
        "vst1.32   {q10, q11}, [%[r]]! \n\t"
        "vst1.32   {q12, q13}, [%[r]]! \n\t"
        "vst1.32   {q14}, [%[r]]! \n\t"
        RESUME_SYNTAX
        : [r] "+&r" (rp), [a] "+&r" (ap)
        :
        : uECC_NEON_CLOBBER_ALL_Q, "memory"
    );
}

/* NEON caller-saved (q0..q3, q8..q15) 2-way carry normalization:
   brings both lanes strictly to < 2^26 (even) / < 2^25 (odd). Zero vpush/vpop. */
static void neon_fe2_carry(neon_fe2 *a) {
    uint32_t *ap = &a->limb[0][0];
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q0, q1}, [%[a]]! \n\t"
        "vld1.32   {q2, q3}, [%[a]]! \n\t"
        "vld1.32   {q8},     [%[a]] \n\t"
        "sub       %[a], %[a], #64 \n\t"
        /* d0..d7 = limbs 0..7, d16..d17 = limbs 8..9; d30 = M26, d31 = M25 */
        "vceq.i32  q15, q15, q15 \n\t"
        "vshr.u32  d30, d30, #6 \n\t"
        "vshr.u32  d31, d31, #7 \n\t"
        "vshr.u32  d18, d0, #26 \n\t" "vand d0, d0, d30 \n\t" "vadd.i32 d1, d1, d18 \n\t"
        "vshr.u32  d18, d1, #25 \n\t" "vand d1, d1, d31 \n\t" "vadd.i32 d2, d2, d18 \n\t"
        "vshr.u32  d18, d2, #26 \n\t" "vand d2, d2, d30 \n\t" "vadd.i32 d3, d3, d18 \n\t"
        "vshr.u32  d18, d3, #25 \n\t" "vand d3, d3, d31 \n\t" "vadd.i32 d4, d4, d18 \n\t"
        "vshr.u32  d18, d4, #26 \n\t" "vand d4, d4, d30 \n\t" "vadd.i32 d5, d5, d18 \n\t"
        "vshr.u32  d18, d5, #25 \n\t" "vand d5, d5, d31 \n\t" "vadd.i32 d6, d6, d18 \n\t"
        "vshr.u32  d18, d6, #26 \n\t" "vand d6, d6, d30 \n\t" "vadd.i32 d7, d7, d18 \n\t"
        "vshr.u32  d18, d7, #25 \n\t" "vand d7, d7, d31 \n\t" "vadd.i32 d16, d16, d18 \n\t"
        "vshr.u32  d18, d16, #26 \n\t" "vand d16, d16, d30 \n\t" "vadd.i32 d17, d17, d18 \n\t"
        "vshr.u32  d18, d17, #25 \n\t" "vand d17, d17, d31 \n\t"
        "vshl.u32  d19, d18, #4 \n\t"
        "vadd.i32  d19, d19, d18 \n\t"
        "vadd.i32  d19, d19, d18 \n\t"
        "vadd.i32  d19, d19, d18 \n\t"
        "vadd.i32  d0, d0, d19 \n\t"
        "vshr.u32  d18, d0, #26 \n\t" "vand d0, d0, d30 \n\t" "vadd.i32 d1, d1, d18 \n\t"
        "vst1.32   {q0, q1}, [%[a]]! \n\t"
        "vst1.32   {q2, q3}, [%[a]]! \n\t"
        "vst1.32   {q8},     [%[a]] \n\t"
        RESUME_SYNTAX
        : [a] "+&r" (ap)
        :
        : "q0", "q1", "q2", "q3", "q8", "q9", "q15", "memory"
    );
}

/* NEON caller-saved (q0..q3, q8..q15) constant-time swap of two neon_fe2 (80 B each). */
uECC_MAYBE_UNUSED
static inline void neon_fe2_cswap(neon_fe2 *a, neon_fe2 *b, uint32_t swap) {
    uint32_t bs = swap;
    uint32_t mask;
    uint32_t *ap = &a->limb[0][0];
    uint32_t *bp = &b->limb[0][0];
    uECC_BARRIER_R(bs);
    mask = (uint32_t)0 - bs;
    uECC_BARRIER_G(mask);
    __asm__ volatile (
        ".syntax unified \n\t"
        "vdup.32   q15, %[m] \n\t"
        "vld1.32   {q0, q1}, [%[a]] \n\t"
        "vld1.32   {q8, q9}, [%[b]] \n\t"
        "veor      q10, q0, q8 \n\t"  "veor q11, q1, q9 \n\t"
        "vand      q10, q10, q15 \n\t" "vand q11, q11, q15 \n\t"
        "veor      q0, q0, q10 \n\t"  "veor q8, q8, q10 \n\t"
        "veor      q1, q1, q11 \n\t"  "veor q9, q9, q11 \n\t"
        "vst1.32   {q0, q1}, [%[a]]! \n\t"
        "vst1.32   {q8, q9}, [%[b]]! \n\t"
        "vld1.32   {q0, q1}, [%[a]] \n\t"
        "vld1.32   {q8, q9}, [%[b]] \n\t"
        "veor      q10, q0, q8 \n\t"  "veor q11, q1, q9 \n\t"
        "vand      q10, q10, q15 \n\t" "vand q11, q11, q15 \n\t"
        "veor      q0, q0, q10 \n\t"  "veor q8, q8, q10 \n\t"
        "veor      q1, q1, q11 \n\t"  "veor q9, q9, q11 \n\t"
        "vst1.32   {q0, q1}, [%[a]]! \n\t"
        "vst1.32   {q8, q9}, [%[b]]! \n\t"
        "vld1.32   {q0}, [%[a]] \n\t"
        "vld1.32   {q8}, [%[b]] \n\t"
        "veor      q10, q0, q8 \n\t"
        "vand      q10, q10, q15 \n\t"
        "veor      q0, q0, q10 \n\t"  "veor q8, q8, q10 \n\t"
        "vst1.32   {q0}, [%[a]] \n\t"
        "vst1.32   {q8}, [%[b]] \n\t"
        RESUME_SYNTAX
        : [a] "+&r" (ap), [b] "+&r" (bp)
        : [m] "r" (mask)
        : "q0", "q1", "q8", "q9", "q10", "q11", "q15", "memory"
    );
}

/* NEON caller-saved (lane0 + lane1, lane0 + 2p - lane1) in 23 instructions. */
static inline void neon_fe2_addsub(neon_fe2 *out, const neon_fe2 *in) {
    uint32_t *op = &out->limb[0][0];
    const uint32_t *ip = &in->limb[0][0];
    const uint32_t *p2 = NEON_FE2_2P_VEC;
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q14, q15}, [%[p2]] \n\t"
        "vld1.32   {q0, q1}, [%[in]]! \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vadd.i32  q2, q0, q1 \n\t"
        "vadd.i32  q3, q0, q14 \n\t"
        "vsub.i32  q3, q3, q1 \n\t"
        "vzip.32   q2, q3 \n\t"
        "vst1.32   {q2, q3}, [%[out]]! \n\t"
        "vld1.32   {q0, q1}, [%[in]]! \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vadd.i32  q2, q0, q1 \n\t"
        "vadd.i32  q3, q0, q15 \n\t"
        "vsub.i32  q3, q3, q1 \n\t"
        "vzip.32   q2, q3 \n\t"
        "vst1.32   {q2, q3}, [%[out]]! \n\t"
        "vld1.32   {q0}, [%[in]] \n\t"
        "vtrn.32   d0, d1 \n\t"
        "vadd.i32  d4, d0, d1 \n\t"
        "vadd.i32  d5, d0, d30 \n\t"
        "vsub.i32  d5, d5, d1 \n\t"
        "vtrn.32   d4, d5 \n\t"
        "vst1.32   {q2}, [%[out]] \n\t"
        RESUME_SYNTAX
        : [out] "+&r" (op), [in] "+&r" (ip)
        : [p2] "r" (p2)
        : "q0", "q1", "q2", "q3", "q14", "q15", "memory"
    );
}

/* NEON caller-saved (lane0 + 2p - lane1, lane0 + lane1) in 23 instructions. */
static inline void neon_fe2_subadd(neon_fe2 *out, const neon_fe2 *in) {
    uint32_t *op = &out->limb[0][0];
    const uint32_t *ip = &in->limb[0][0];
    const uint32_t *p2 = NEON_FE2_2P_VEC;
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q14, q15}, [%[p2]] \n\t"
        "vld1.32   {q0, q1}, [%[in]]! \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vadd.i32  q2, q0, q14 \n\t"
        "vsub.i32  q2, q2, q1 \n\t"
        "vadd.i32  q3, q0, q1 \n\t"
        "vzip.32   q2, q3 \n\t"
        "vst1.32   {q2, q3}, [%[out]]! \n\t"
        "vld1.32   {q0, q1}, [%[in]]! \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vadd.i32  q2, q0, q15 \n\t"
        "vsub.i32  q2, q2, q1 \n\t"
        "vadd.i32  q3, q0, q1 \n\t"
        "vzip.32   q2, q3 \n\t"
        "vst1.32   {q2, q3}, [%[out]]! \n\t"
        "vld1.32   {q0}, [%[in]] \n\t"
        "vtrn.32   d0, d1 \n\t"
        "vadd.i32  d4, d0, d30 \n\t"
        "vsub.i32  d4, d4, d1 \n\t"
        "vadd.i32  d5, d0, d1 \n\t"
        "vtrn.32   d4, d5 \n\t"
        "vst1.32   {q2}, [%[out]] \n\t"
        RESUME_SYNTAX
        : [out] "+&r" (op), [in] "+&r" (ip)
        : [p2] "r" (p2)
        : "q0", "q1", "q2", "q3", "q14", "q15", "memory"
    );
}

/* NEON caller-saved (lane1 + 2p - lane0, lane1 + lane0) in 23 instructions.
   Used for (B - A, B + A), (D - C, D + C), and (Y - X, Y + X). */
static inline void neon_fe2_rsubadd(neon_fe2 *out, const neon_fe2 *in) {
    uint32_t *op = &out->limb[0][0];
    const uint32_t *ip = &in->limb[0][0];
    const uint32_t *p2 = NEON_FE2_2P_VEC;
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q14, q15}, [%[p2]] \n\t"
        "vld1.32   {q0, q1}, [%[in]]! \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vadd.i32  q2, q1, q14 \n\t"
        "vsub.i32  q2, q2, q0 \n\t"
        "vadd.i32  q3, q1, q0 \n\t"
        "vzip.32   q2, q3 \n\t"
        "vst1.32   {q2, q3}, [%[out]]! \n\t"
        "vld1.32   {q0, q1}, [%[in]]! \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vadd.i32  q2, q1, q15 \n\t"
        "vsub.i32  q2, q2, q0 \n\t"
        "vadd.i32  q3, q1, q0 \n\t"
        "vzip.32   q2, q3 \n\t"
        "vst1.32   {q2, q3}, [%[out]]! \n\t"
        "vld1.32   {q0}, [%[in]] \n\t"
        "vtrn.32   d0, d1 \n\t"
        "vadd.i32  d4, d1, d30 \n\t"
        "vsub.i32  d4, d4, d0 \n\t"
        "vadd.i32  d5, d1, d0 \n\t"
        "vtrn.32   d4, d5 \n\t"
        "vst1.32   {q2}, [%[out]] \n\t"
        RESUME_SYNTAX
        : [out] "+&r" (op), [in] "+&r" (ip)
        : [p2] "r" (p2)
        : "q0", "q1", "q2", "q3", "q14", "q15", "memory"
    );
}

/* NEON caller-saved cross-transpose for Ed25519 final multiply pair:
   Given op1 = (E, H) and op2 = (F, G), replaces them in-place with
   op1' = (F, E) and op2' = (G, H) so neon_fe2_mul(op1', op2') = (F*G, E*H) = (Z', T'). */
uECC_MAYBE_UNUSED
static inline void neon_fe2_cross_efhg(neon_fe2 *op1, neon_fe2 *op2) {
    uint32_t *p1 = &op1->limb[0][0];
    uint32_t *p2 = &op2->limb[0][0];
    __asm__ volatile (
        ".syntax unified \n\t"
        "vld1.32   {q0, q1}, [%[a]] \n\t"
        "vld1.32   {q2, q3}, [%[b]] \n\t"
        "vuzp.32   q0, q1 \n\t" /* q0=E, q1=H */
        "vuzp.32   q2, q3 \n\t" /* q2=F, q3=G */
        "vmov      q8, q2 \n\t" "vmov q9, q0 \n\t" "vzip.32 q8, q9 \n\t" /* (F, E) */
        "vzip.32   q3, q1 \n\t"                                           /* (G, H) */
        "vst1.32   {q8, q9}, [%[a]]! \n\t"
        "vst1.32   {q3}, [%[b]]! \n\t"
        "vst1.32   {q1}, [%[b]]! \n\t"
        "vld1.32   {q0, q1}, [%[a]] \n\t"
        "vld1.32   {q2, q3}, [%[b]] \n\t"
        "vuzp.32   q0, q1 \n\t"
        "vuzp.32   q2, q3 \n\t"
        "vmov      q8, q2 \n\t" "vmov q9, q0 \n\t" "vzip.32 q8, q9 \n\t"
        "vzip.32   q3, q1 \n\t"
        "vst1.32   {q8, q9}, [%[a]]! \n\t"
        "vst1.32   {q3}, [%[b]]! \n\t"
        "vst1.32   {q1}, [%[b]]! \n\t"
        "vld1.32   {q0}, [%[a]] \n\t"
        "vld1.32   {q2}, [%[b]] \n\t"
        "vtrn.32   d0, d1 \n\t" /* d0=E, d1=H */
        "vtrn.32   d4, d5 \n\t" /* d4=F, d5=G */
        "vmov      d16, d4 \n\t" "vmov d17, d0 \n\t" "vtrn.32 d16, d17 \n\t"
        "vtrn.32   d5, d1 \n\t" "vmov d18, d5 \n\t" "vmov d19, d1 \n\t"
        "vst1.32   {q8}, [%[a]] \n\t"
        "vst1.32   {q9}, [%[b]] \n\t"
        RESUME_SYNTAX
        : [a] "+&r" (p1), [b] "+&r" (p2)
        :
        : "q0", "q1", "q2", "q3", "q8", "q9", "memory"
    );
}

#if uECC_SUPPORTS_x25519
/* Single Montgomery doubling on XZ2 = (X2, Z2) using 2-way NEON helpers. */
uECC_MAYBE_UNUSED static void neon_x25519_dbl(neon_fe2 *XZ2, const neon_fe2 *x1_a24) {
    neon_fe2 AB, AABB, op1, op2, a24_res;
    neon_fe2_addsub(&AB, XZ2);        /* (X2+Z2, X2-Z2) */
    neon_fe2_sq(&AABB, &AB);          /* (AA, BB) */
    neon_fe2_subadd(&op1, &AABB);     /* lane 0 = E = AA - BB */
    neon_fe2_mul(&a24_res, &op1, x1_a24); /* lane 0 = 121665 * E */
    {
        /* Pack op1' = (AA, E), op2' = (BB, AA + 121665*E) in NEON */
        const uint32_t *pa = &AABB.limb[0][0];
        const uint32_t *pe = &op1.limb[0][0];
        const uint32_t *pt = &a24_res.limb[0][0];
        uint32_t *o1 = &op1.limb[0][0];
        uint32_t *o2 = &op2.limb[0][0];
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q0, q1}, [%[pa]]! \n\t"  /* (AA, BB) */
            "vld1.32   {q2, q3}, [%[pe]]! \n\t"  /* (E, _) */
            "vld1.32   {q8, q9}, [%[pt]]! \n\t"  /* (a24E, _) */
            "vuzp.32   q0, q1 \n\t"              /* q0=AA, q1=BB */
            "vuzp.32   q2, q3 \n\t"              /* q2=E */
            "vuzp.32   q8, q9 \n\t"              /* q8=a24E */
            "vadd.i32  q10, q0, q8 \n\t"         /* AA + a24E */
            "vmov      q11, q0 \n\t"
            "vzip.32   q11, q2 \n\t"             /* (AA, E) */
            "vzip.32   q1, q10 \n\t"             /* (BB, AA + a24E) */
            "vst1.32   {q11}, [%[o1]]! \n\t"
            "vst1.32   {q2}, [%[o1]]! \n\t"
            "vst1.32   {q1}, [%[o2]]! \n\t"
            "vst1.32   {q10}, [%[o2]]! \n\t"
            "vld1.32   {q0, q1}, [%[pa]]! \n\t"
            "vld1.32   {q2, q3}, [%[pe]]! \n\t"
            "vld1.32   {q8, q9}, [%[pt]]! \n\t"
            "vuzp.32   q0, q1 \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vuzp.32   q8, q9 \n\t"
            "vadd.i32  q10, q0, q8 \n\t"
            "vmov      q11, q0 \n\t"
            "vzip.32   q11, q2 \n\t"
            "vzip.32   q1, q10 \n\t"
            "vst1.32   {q11}, [%[o1]]! \n\t"
            "vst1.32   {q2}, [%[o1]]! \n\t"
            "vst1.32   {q1}, [%[o2]]! \n\t"
            "vst1.32   {q10}, [%[o2]]! \n\t"
            "vld1.32   {q0}, [%[pa]] \n\t"
            "vld1.32   {q2}, [%[pe]] \n\t"
            "vld1.32   {q8}, [%[pt]] \n\t"
            "vtrn.32   d0, d1 \n\t"              /* d0=AA, d1=BB */
            "vtrn.32   d4, d5 \n\t"              /* d4=E */
            "vtrn.32   d16, d17 \n\t"            /* d16=a24E */
            "vadd.i32  d20, d0, d16 \n\t"
            "vmov      d22, d0 \n\t" "vmov d23, d4 \n\t" "vtrn.32 d22, d23 \n\t"
            "vmov      d18, d1 \n\t" "vmov d19, d20 \n\t" "vtrn.32 d18, d19 \n\t"
            "vst1.32   {q11}, [%[o1]] \n\t"
            "vst1.32   {q9},  [%[o2]] \n\t"
            RESUME_SYNTAX
            : [pa] "+&r" (pa), [pe] "+&r" (pe), [pt] "+&r" (pt),
              [o1] "+&r" (o1), [o2] "+&r" (o2)
            :
            : "q0", "q1", "q2", "q3", "q8", "q9", "q10", "q11", "memory"
        );
    }
    neon_fe2_mul(XZ2, &op1, &op2);
}

/* Constant-time 2-way NEON X25519 Montgomery ladder (fully NEON-vectorized step:
   2 neon_fe2_sq + 3 neon_fe2_mul + NEON cswap/addsub/repack; zero scalar inner loops). */
uECC_NOINLINE
static void neon_x25519_ladder(uint32_t x2_out[8],
                               uint32_t z2_out[8],
                               const uint32_t x1_in[8],
                               const uint32_t z3_rand[8],
                               const uint8_t k[32],
                               int base_is_9) {
    neon_fe2 XZ2, XZ3, x1_a24, AB, CD, DACB, AABB, op1, op2, tmp_sq, t3_z3;
    uint32_t x1_10[10], z3_10[10], out10[10];
    uint32_t swap = 0u;
    int pos;
    unsigned i;
    (void)base_is_9;

    neon_fe_to_10(x1_10, x1_in);
    neon_fe_to_10(z3_10, z3_rand);
    for (i = 0u; i < 10u; ++i) {
        x1_a24.limb[i][0] = (i == 0u) ? 121665u : 0u;
        x1_a24.limb[i][1] = x1_10[i];
        op1.limb[i][0] = z3_10[i];
        op1.limb[i][1] = z3_10[i];
        op2.limb[i][0] = x1_10[i];
        op2.limb[i][1] = (i == 0u) ? 1u : 0u;
    }
    neon_fe2_mul(&op2, &op1, &op2); /* lane 0 = x1 * z3 */
    for (i = 0u; i < 10u; ++i) {
        XZ2.limb[i][0] = z3_10[i];
        XZ2.limb[i][1] = 0u;
        XZ3.limb[i][0] = op2.limb[i][0];
        XZ3.limb[i][1] = z3_10[i];
    }

    for (pos = 254; pos >= (uECC_X25519_CLAMP_TAIL ? 3 : 0); --pos) {
        uint32_t kt = (uint32_t)((k[pos >> 3] >> (pos & 7)) & 1u);
        swap ^= kt;
        neon_fe2_cswap(&XZ2, &XZ3, swap);
        swap = kt;

        neon_fe2_addsub(&AB, &XZ2);     /* (X2+Z2, X2-Z2) = (A, B) */
        neon_fe2_subadd(&CD, &XZ3);     /* (X3-Z3, X3+Z3) = (D, C) */
        neon_fe2_mul(&DACB, &AB, &CD);  /* (D*A, C*B) */
        neon_fe2_sq(&AABB, &AB);        /* (A^2, B^2) */
        neon_fe2_addsub(&op1, &DACB);   /* (DA+CB, DA-CB) */
        neon_fe2_sq(&tmp_sq, &op1);     /* (X3', (DA-CB)^2) */

        /* Pack op1 = (E = AA+2p-BB, t3 = (DA-CB)^2) in NEON (caller-saved only) */
        {
            const uint32_t *pa = &AABB.limb[0][0];
            const uint32_t *ps = &tmp_sq.limb[0][0];
            uint32_t *o1 = &op1.limb[0][0];
            const uint32_t *p2 = NEON_FE2_2P_VEC;
            __asm__ volatile (
                ".syntax unified \n\t"
                "vld1.32   {q14, q15}, [%[p2]] \n\t"
                "vld1.32   {q0, q1}, [%[pa]]! \n\t"
                "vld1.32   {q2, q3}, [%[ps]]! \n\t"
                "vuzp.32   q0, q1 \n\t"      /* q0=AA, q1=BB */
                "vuzp.32   q2, q3 \n\t"      /* q3=t3 */
                "vadd.i32  q0, q0, q14 \n\t"
                "vsub.i32  q0, q0, q1 \n\t"  /* q0=E */
                "vzip.32   q0, q3 \n\t"      /* (E, t3) */
                "vst1.32   {q0}, [%[o1]]! \n\t"
                "vst1.32   {q3}, [%[o1]]! \n\t"
                "vld1.32   {q0, q1}, [%[pa]]! \n\t"
                "vld1.32   {q2, q3}, [%[ps]]! \n\t"
                "vuzp.32   q0, q1 \n\t"
                "vuzp.32   q2, q3 \n\t"
                "vadd.i32  q0, q0, q15 \n\t"
                "vsub.i32  q0, q0, q1 \n\t"
                "vzip.32   q0, q3 \n\t"
                "vst1.32   {q0}, [%[o1]]! \n\t"
                "vst1.32   {q3}, [%[o1]]! \n\t"
                "vld1.32   {q0}, [%[pa]] \n\t"
                "vld1.32   {q2}, [%[ps]] \n\t"
                "vtrn.32   d0, d1 \n\t"
                "vtrn.32   d4, d5 \n\t"
                "vadd.i32  d0, d0, d30 \n\t"
                "vsub.i32  d0, d0, d1 \n\t"
                "vmov      d1, d5 \n\t"
                "vtrn.32   d0, d1 \n\t"
                "vst1.32   {q0}, [%[o1]] \n\t"
                RESUME_SYNTAX
                : [pa] "+&r" (pa), [ps] "+&r" (ps), [o1] "+&r" (o1)
                : [p2] "r" (p2)
                : "q0", "q1", "q2", "q3", "q14", "q15", "memory"
            );
        }
        neon_fe2_mul(&t3_z3, &op1, &x1_a24); /* (121665*E, x1*(DA-CB)^2) */

        /* Pack op1'=(AA, E), op2'=(BB, AA+a24E), XZ3=(X3', Z3') in NEON (caller-saved only) */
        {
            const uint32_t *pa = &AABB.limb[0][0];
            const uint32_t *ps = &tmp_sq.limb[0][0];
            const uint32_t *pt = &t3_z3.limb[0][0];
            uint32_t *o1 = &op1.limb[0][0];
            uint32_t *o2 = &op2.limb[0][0];
            uint32_t *x3 = &XZ3.limb[0][0];
            __asm__ volatile (
                ".syntax unified \n\t"
                /* Limbs 0..3 */
                "vld1.32   {q0, q1}, [%[pa]]! \n\t"  /* (AA, BB) */
                "vld1.32   {q2, q3}, [%[o1]] \n\t"   /* (E, t3) */
                "vld1.32   {q8, q9}, [%[pt]]! \n\t"  /* (a24E, Z3') */
                "vld1.32   {q10, q11}, [%[ps]]! \n\t" /* (X3', t3) */
                "vuzp.32   q0, q1 \n\t"              /* q0=AA, q1=BB */
                "vuzp.32   q2, q3 \n\t"              /* q2=E */
                "vuzp.32   q8, q9 \n\t"              /* q8=a24E, q9=Z3' */
                "vuzp.32   q10, q11 \n\t"            /* q10=X3' */
                "vadd.i32  q12, q0, q8 \n\t"         /* AA + a24E */
                "vmov      q13, q0 \n\t"
                "vzip.32   q13, q2 \n\t"             /* (AA, E) */
                "vzip.32   q1, q12 \n\t"             /* (BB, AA+a24E) */
                "vzip.32   q10, q9 \n\t"             /* (X3', Z3') */
                "vst1.32   {q13}, [%[o1]]! \n\t"
                "vst1.32   {q2}, [%[o1]]! \n\t"
                "vst1.32   {q1}, [%[o2]]! \n\t"
                "vst1.32   {q12}, [%[o2]]! \n\t"
                "vst1.32   {q10}, [%[x3]]! \n\t"
                "vst1.32   {q9}, [%[x3]]! \n\t"
                /* Limbs 4..7 */
                "vld1.32   {q0, q1}, [%[pa]]! \n\t"
                "vld1.32   {q2, q3}, [%[o1]] \n\t"
                "vld1.32   {q8, q9}, [%[pt]]! \n\t"
                "vld1.32   {q10, q11}, [%[ps]]! \n\t"
                "vuzp.32   q0, q1 \n\t"
                "vuzp.32   q2, q3 \n\t"
                "vuzp.32   q8, q9 \n\t"
                "vuzp.32   q10, q11 \n\t"
                "vadd.i32  q12, q0, q8 \n\t"
                "vmov      q13, q0 \n\t"
                "vzip.32   q13, q2 \n\t"
                "vzip.32   q1, q12 \n\t"
                "vzip.32   q10, q9 \n\t"
                "vst1.32   {q13}, [%[o1]]! \n\t"
                "vst1.32   {q2}, [%[o1]]! \n\t"
                "vst1.32   {q1}, [%[o2]]! \n\t"
                "vst1.32   {q12}, [%[o2]]! \n\t"
                "vst1.32   {q10}, [%[x3]]! \n\t"
                "vst1.32   {q9}, [%[x3]]! \n\t"
                /* Limbs 8..9 */
                "vld1.32   {q0}, [%[pa]] \n\t"
                "vld1.32   {q2}, [%[o1]] \n\t"
                "vld1.32   {q8}, [%[pt]] \n\t"
                "vld1.32   {q10}, [%[ps]] \n\t"
                "vtrn.32   d0, d1 \n\t"              /* d0=AA, d1=BB */
                "vtrn.32   d4, d5 \n\t"              /* d4=E */
                "vtrn.32   d16, d17 \n\t"            /* d16=a24E, d17=Z3' */
                "vtrn.32   d20, d21 \n\t"            /* d20=X3' */
                "vadd.i32  d24, d0, d16 \n\t"        /* AA+a24E */
                "vmov      d26, d0 \n\t" "vmov d27, d4 \n\t" "vtrn.32 d26, d27 \n\t"
                "vmov      d28, d1 \n\t" "vmov d29, d24 \n\t" "vtrn.32 d28, d29 \n\t"
                "vmov      d21, d17 \n\t" "vtrn.32 d20, d21 \n\t"
                "vst1.32   {q13}, [%[o1]] \n\t"
                "vst1.32   {q14}, [%[o2]] \n\t"
                "vst1.32   {q10}, [%[x3]] \n\t"
                RESUME_SYNTAX
                : [pa] "+&r" (pa), [ps] "+&r" (ps), [pt] "+&r" (pt),
                  [o1] "+&r" (o1), [o2] "+&r" (o2), [x3] "+&r" (x3)
                :
                : "q0", "q1", "q2", "q3", "q8", "q9", "q10", "q11",
                  "q12", "q13", "q14", "memory"
            );
        }
        neon_fe2_mul(&XZ2, &op1, &op2); /* (AA*BB, E*(AA + 121665*E)) */
    }

    neon_fe2_cswap(&XZ2, &XZ3, swap);

#if uECC_X25519_CLAMP_TAIL
    neon_x25519_dbl(&XZ2, &x1_a24);
    neon_x25519_dbl(&XZ2, &x1_a24);
    neon_x25519_dbl(&XZ2, &x1_a24);
#endif

    for (i = 0u; i < 10u; ++i) out10[i] = XZ2.limb[i][0];
    neon_fe_from_10(x2_out, out10);
    for (i = 0u; i < 10u; ++i) out10[i] = XZ2.limb[i][1];
    neon_fe_from_10(z2_out, out10);

    neon_wipe_all_q();
    neon_wipe_mem(&XZ2, sizeof(XZ2));
    neon_wipe_mem(&XZ3, sizeof(XZ3));
    neon_wipe_mem(&AB, sizeof(AB));
    neon_wipe_mem(&CD, sizeof(CD));
    neon_wipe_mem(&DACB, sizeof(DACB));
    neon_wipe_mem(&AABB, sizeof(AABB));
    neon_wipe_mem(&op1, sizeof(op1));
    neon_wipe_mem(&op2, sizeof(op2));
    neon_wipe_mem(&tmp_sq, sizeof(tmp_sq));
    neon_wipe_mem(&t3_z3, sizeof(t3_z3));
    neon_wipe_mem(out10, sizeof(out10));
}
#endif /* uECC_SUPPORTS_x25519 */

/* ---- 2-Way Parallel NEON Ed25519 Extended Group Operations ---- */

uECC_MAYBE_UNUSED
static void neon_ed2_dbl(neon_ed2_pt *P) {
    neon_fe2 AB, in2, EZ2, EF, op1, op2;
    neon_fe2_sq(&AB, &P->XY); /* (A = X^2, B = Y^2) */
    /* in2 = (X + Y, Z) in NEON */
    {
        const uint32_t *pxy = &P->XY.limb[0][0];
        const uint32_t *pzt = &P->ZT.limb[0][0];
        uint32_t *pi2 = &in2.limb[0][0];
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q0, q1}, [%[xy]]! \n\t"
            "vld1.32   {q2, q3}, [%[zt]]! \n\t"
            "vuzp.32   q0, q1 \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vadd.i32  q0, q0, q1 \n\t"
            "vzip.32   q0, q2 \n\t"
            "vst1.32   {q0}, [%[o]]! \n\t"
            "vst1.32   {q2}, [%[o]]! \n\t"
            "vld1.32   {q0, q1}, [%[xy]]! \n\t"
            "vld1.32   {q2, q3}, [%[zt]]! \n\t"
            "vuzp.32   q0, q1 \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vadd.i32  q0, q0, q1 \n\t"
            "vzip.32   q0, q2 \n\t"
            "vst1.32   {q0}, [%[o]]! \n\t"
            "vst1.32   {q2}, [%[o]]! \n\t"
            "vld1.32   {q0}, [%[xy]] \n\t"
            "vld1.32   {q2}, [%[zt]] \n\t"
            "vtrn.32   d0, d1 \n\t"
            "vtrn.32   d4, d5 \n\t"
            "vadd.i32  d0, d0, d1 \n\t"
            "vmov      d1, d4 \n\t"
            "vtrn.32   d0, d1 \n\t"
            "vst1.32   {q0}, [%[o]] \n\t"
            RESUME_SYNTAX
            : [xy] "+&r" (pxy), [zt] "+&r" (pzt), [o] "+&r" (pi2)
            :
            : "q0", "q1", "q2", "q3", "memory"
        );
    }
    neon_fe2_sq(&EZ2, &in2); /* ((X+Y)^2, Z^2) */
    /* EF = ((X+Y)^2 + 4p - B - A, 2*Z^2 + A + 2p - B) in NEON, then carry */
    {
        const uint32_t *pab = &AB.limb[0][0];
        const uint32_t *pez = &EZ2.limb[0][0];
        uint32_t *pef = &EF.limb[0][0];
        const uint32_t *p2 = NEON_FE2_2P_VEC;
        const uint32_t *p4 = NEON_FE2_4P_VEC;
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q12, q13}, [%[p2]] \n\t"
            "vld1.32   {q14, q15}, [%[p4]] \n\t"
            "vld1.32   {q0, q1}, [%[ab]]! \n\t"  /* (A, B) */
            "vld1.32   {q2, q3}, [%[ez]]! \n\t"  /* (S, Z2) */
            "vuzp.32   q0, q1 \n\t"              /* q0=A, q1=B */
            "vuzp.32   q2, q3 \n\t"              /* q2=S, q3=Z2 */
            "vadd.i32  q8, q2, q14 \n\t" "vsub.i32 q8, q8, q1 \n\t" "vsub.i32 q8, q8, q0 \n\t"
            "vadd.i32  q9, q3, q3 \n\t"  "vadd.i32 q9, q9, q0 \n\t" "vadd.i32 q9, q9, q12 \n\t" "vsub.i32 q9, q9, q1 \n\t"
            "vzip.32   q8, q9 \n\t"
            "vst1.32   {q8, q9}, [%[ef]]! \n\t"
            "vld1.32   {q0, q1}, [%[ab]]! \n\t"
            "vld1.32   {q2, q3}, [%[ez]]! \n\t"
            "vuzp.32   q0, q1 \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vadd.i32  q8, q2, q15 \n\t" "vsub.i32 q8, q8, q1 \n\t" "vsub.i32 q8, q8, q0 \n\t"
            "vadd.i32  q9, q3, q3 \n\t"  "vadd.i32 q9, q9, q0 \n\t" "vadd.i32 q9, q9, q13 \n\t" "vsub.i32 q9, q9, q1 \n\t"
            "vzip.32   q8, q9 \n\t"
            "vst1.32   {q8, q9}, [%[ef]]! \n\t"
            "vld1.32   {q0}, [%[ab]] \n\t"
            "vld1.32   {q2}, [%[ez]] \n\t"
            "vtrn.32   d0, d1 \n\t"
            "vtrn.32   d4, d5 \n\t"
            "vadd.i32  d16, d4, d30 \n\t" "vsub.i32 d16, d16, d1 \n\t" "vsub.i32 d16, d16, d0 \n\t"
            "vadd.i32  d17, d5, d5 \n\t"  "vadd.i32 d17, d17, d0 \n\t" "vadd.i32 d17, d17, d26 \n\t" "vsub.i32 d17, d17, d1 \n\t"
            "vtrn.32   d16, d17 \n\t"
            "vst1.32   {q8}, [%[ef]] \n\t"
            RESUME_SYNTAX
            : [ab] "+&r" (pab), [ez] "+&r" (pez), [ef] "+&r" (pef)
            : [p2] "r" (p2), [p4] "r" (p4)
            : "q0", "q1", "q2", "q3", "q8", "q9", "q12", "q13", "q14", "q15", "memory"
        );
    }
    neon_fe2_carry(&EF);
    /* op1 = (E, H = B+A), op2 = (F, G = B+2p-A) in NEON */
    {
        const uint32_t *pab = &AB.limb[0][0];
        const uint32_t *pef = &EF.limb[0][0];
        uint32_t *o1 = &op1.limb[0][0];
        uint32_t *o2 = &op2.limb[0][0];
        const uint32_t *p2 = NEON_FE2_2P_VEC;
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q14, q15}, [%[p2]] \n\t"
            "vld1.32   {q0, q1}, [%[ab]]! \n\t"
            "vld1.32   {q2, q3}, [%[ef]]! \n\t"
            "vuzp.32   q0, q1 \n\t"      /* q0=A, q1=B */
            "vuzp.32   q2, q3 \n\t"      /* q2=E, q3=F */
            "vadd.i32  q8, q1, q0 \n\t"  /* H=B+A */
            "vadd.i32  q9, q1, q14 \n\t" "vsub.i32 q9, q9, q0 \n\t" /* G=B+2p-A */
            "vzip.32   q2, q8 \n\t"      /* (E, H) */
            "vzip.32   q3, q9 \n\t"      /* (F, G) */
            "vst1.32   {q2}, [%[o1]]! \n\t"
            "vst1.32   {q8}, [%[o1]]! \n\t"
            "vst1.32   {q3}, [%[o2]]! \n\t"
            "vst1.32   {q9}, [%[o2]]! \n\t"
            "vld1.32   {q0, q1}, [%[ab]]! \n\t"
            "vld1.32   {q2, q3}, [%[ef]]! \n\t"
            "vuzp.32   q0, q1 \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vadd.i32  q8, q1, q0 \n\t"
            "vadd.i32  q9, q1, q15 \n\t" "vsub.i32 q9, q9, q0 \n\t"
            "vzip.32   q2, q8 \n\t"
            "vzip.32   q3, q9 \n\t"
            "vst1.32   {q2}, [%[o1]]! \n\t"
            "vst1.32   {q8}, [%[o1]]! \n\t"
            "vst1.32   {q3}, [%[o2]]! \n\t"
            "vst1.32   {q9}, [%[o2]]! \n\t"
            "vld1.32   {q0}, [%[ab]] \n\t"
            "vld1.32   {q2}, [%[ef]] \n\t"
            "vtrn.32   d0, d1 \n\t"
            "vtrn.32   d4, d5 \n\t"
            "vadd.i32  d16, d1, d0 \n\t"
            "vadd.i32  d17, d1, d30 \n\t" "vsub.i32 d17, d17, d0 \n\t"
            "vmov      d18, d4 \n\t" "vmov d19, d16 \n\t" "vtrn.32 d18, d19 \n\t"
            "vmov      d20, d5 \n\t" "vmov d21, d17 \n\t" "vtrn.32 d20, d21 \n\t"
            "vst1.32   {q9},  [%[o1]] \n\t"
            "vst1.32   {q10}, [%[o2]] \n\t"
            RESUME_SYNTAX
            : [ab] "+&r" (pab), [ef] "+&r" (pef), [o1] "+&r" (o1), [o2] "+&r" (o2)
            : [p2] "r" (p2)
            : "q0", "q1", "q2", "q3", "q8", "q9", "q10", "q14", "q15", "memory"
        );
    }
    neon_fe2_mul(&P->XY, &op1, &op2); /* (X'=E*F, Y'=H*G) */
    neon_fe2_cross_efhg(&op1, &op2);  /* (F, E), (G, H) */
    neon_fe2_mul(&P->ZT, &op1, &op2); /* (Z'=F*G, T'=E*H) */
}

uECC_MAYBE_UNUSED
static void neon_ed2_add(neon_ed2_pt *P, const neon_ed2_cached *C, int neg) {
    neon_fe2 op1, op2, AB, CD;
    uint32_t bn = (uint32_t)neg;
    uint32_t nmask;
    bn = (bn | ((uint32_t)0 - bn)) >> 31;
    uECC_BARRIER_R(bn);
    nmask = (uint32_t)0 - bn;
    uECC_BARRIER_G(nmask);

    /* op1 = (Y-X, Y+X), op2 = CT-swapped C->YmYp */
    neon_fe2_rsubadd(&op1, &P->XY);
    {
        const uint32_t *pc = &C->YmYp.limb[0][0];
        uint32_t *o2 = &op2.limb[0][0];
        __asm__ volatile (
            ".syntax unified \n\t"
            "vdup.32   q15, %[nm] \n\t"
            "vld1.32   {q0, q1}, [%[pc]]! \n\t"
            "vrev64.32 q2, q0 \n\t" "vrev64.32 q3, q1 \n\t"
            "vbit      q0, q2, q15 \n\t" "vbit q1, q3, q15 \n\t"
            "vst1.32   {q0, q1}, [%[o2]]! \n\t"
            "vld1.32   {q0, q1}, [%[pc]]! \n\t"
            "vrev64.32 q2, q0 \n\t" "vrev64.32 q3, q1 \n\t"
            "vbit      q0, q2, q15 \n\t" "vbit q1, q3, q15 \n\t"
            "vst1.32   {q0, q1}, [%[o2]]! \n\t"
            "vld1.32   {q0}, [%[pc]] \n\t"
            "vrev64.32 q2, q0 \n\t"
            "vbit      q0, q2, q15 \n\t"
            "vst1.32   {q0}, [%[o2]] \n\t"
            RESUME_SYNTAX
            : [pc] "+&r" (pc), [o2] "+&r" (o2)
            : [nm] "r" (nmask)
            : "q0", "q1", "q2", "q3", "q15", "memory"
        );
    }
    neon_fe2_mul(&AB, &op1, &op2); /* (A, B) */

    /* op1 = (T1, Z1) = vrev64.32(P->ZT), op2 = (CT-neg(C->T2Z2.l0), C->T2Z2.l1) */
    {
        const uint32_t *pzt = &P->ZT.limb[0][0];
        const uint32_t *ptz = &C->T2Z2.limb[0][0];
        uint32_t *o1 = &op1.limb[0][0];
        uint32_t *o2 = &op2.limb[0][0];
        const uint32_t *p2 = NEON_FE2_2P_VEC;
        __asm__ volatile (
            ".syntax unified \n\t"
            "vld1.32   {q14, q15}, [%[p2]] \n\t"
            "vdup.32   q13, %[nm] \n\t"
            /* Limbs 0..3 */
            "vld1.32   {q0, q1}, [%[pzt]]! \n\t"
            "vrev64.32 q0, q0 \n\t" "vrev64.32 q1, q1 \n\t"
            "vst1.32   {q0, q1}, [%[o1]]! \n\t"
            "vld1.32   {q2, q3}, [%[ptz]]! \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vsub.i32  q8, q14, q2 \n\t"
            "vbit      q2, q8, q13 \n\t"
            "vzip.32   q2, q3 \n\t"
            "vst1.32   {q2, q3}, [%[o2]]! \n\t"
            /* Limbs 4..7 */
            "vld1.32   {q0, q1}, [%[pzt]]! \n\t"
            "vrev64.32 q0, q0 \n\t" "vrev64.32 q1, q1 \n\t"
            "vst1.32   {q0, q1}, [%[o1]]! \n\t"
            "vld1.32   {q2, q3}, [%[ptz]]! \n\t"
            "vuzp.32   q2, q3 \n\t"
            "vsub.i32  q8, q15, q2 \n\t"
            "vbit      q2, q8, q13 \n\t"
            "vzip.32   q2, q3 \n\t"
            "vst1.32   {q2, q3}, [%[o2]]! \n\t"
            /* Limbs 8..9 */
            "vld1.32   {q0}, [%[pzt]] \n\t"
            "vrev64.32 q0, q0 \n\t"
            "vst1.32   {q0}, [%[o1]] \n\t"
            "vld1.32   {q2}, [%[ptz]] \n\t"
            "vtrn.32   d4, d5 \n\t"
            "vsub.i32  d16, d30, d4 \n\t"
            "vbit      d4, d16, d26 \n\t"
            "vtrn.32   d4, d5 \n\t"
            "vst1.32   {q2}, [%[o2]] \n\t"
            RESUME_SYNTAX
            : [pzt] "+&r" (pzt), [ptz] "+&r" (ptz), [o1] "+&r" (o1), [o2] "+&r" (o2)
            : [p2] "r" (p2), [nm] "r" (nmask)
            : "q0", "q1", "q2", "q3", "q8", "q13", "q14", "q15", "memory"
        );
    }
    neon_fe2_mul(&CD, &op1, &op2); /* (Cc, D) */

    neon_fe2_rsubadd(&op1, &AB);   /* (E = B+2p-A, H = B+A) */
    neon_fe2_rsubadd(&op2, &CD);   /* (F = D+2p-Cc, G = D+Cc) */
    neon_fe2_mul(&P->XY, &op1, &op2); /* (X'=E*F, Y'=H*G) */
    neon_fe2_cross_efhg(&op1, &op2);  /* (F, E), (G, H) */
    neon_fe2_mul(&P->ZT, &op1, &op2); /* (Z'=F*G, T'=E*H) */
}


uECC_MAYBE_UNUSED
static void neon_ed2_pack_niels(neon_ed2_cached *C, const uint32_t niels[24]) {
    uint32_t yp[10], ym[10], d2xy[10];
    unsigned k;
    neon_fe_to_10(yp, niels);
    neon_fe_to_10(ym, niels + 8u);
    neon_fe_to_10(d2xy, niels + 16u);
    for (k = 0u; k < 10u; ++k) {
        C->YmYp.limb[k][0] = ym[k];
        C->YmYp.limb[k][1] = yp[k];
        C->T2Z2.limb[k][0] = d2xy[k];
        C->T2Z2.limb[k][1] = (k == 0u) ? 2u : 0u;
    }
}

#if uECC_X25519_COMB
uECC_NOINLINE
static void neon_ed25519_scalarmult_base_comb(uint32_t X_out[8],
                                              uint32_t Y_out[8],
                                              uint32_t Z_out[8],
                                              const uint32_t Z_rand[8],
#if uECC_C25519_COMB_ODD
                                              const uint8_t m[33],
                                              const uint32_t *comb_tbl,
#else
                                              const uint8_t scalar[32],
                                              const uint32_t *neg_B,
                                              const uint32_t *comb_tbl,
#endif
                                              int need_X) {
    neon_ed2_pt P;
    neon_ed2_cached N;
    uint32_t niels_raw[8 * 3], tmpw[8], z10[10], out10[10];
    const int b = uECC_X25519_COMB_D / uECC_X25519_COMB_TABLES;
    int j, t, i;
    unsigned u;
#if !uECC_C25519_COMB_ODD
    uint8_t m[32];
#if uECC_SUPPORTS_ed25519
    uint32_t is_even = (uint32_t)((scalar[0] & 1u) ^ 1u);
#endif
    for (u = 0u; u < 31u; ++u) {
        m[u] = (uint8_t)((scalar[u] >> 1) | (scalar[u + 1u] << 7));
    }
    m[31] = (uint8_t)(scalar[31] >> 1);
#if (uECC_X25519_COMB_TEETH == 4)
    m[31] |= 0x80u;
#else
    m[31] |= 0x40u;
#endif
#endif

    neon_fe_to_10(z10, Z_rand);
    for (u = 0u; u < 10u; ++u) {
        P.XY.limb[u][0] = 0u;
        P.XY.limb[u][1] = z10[u];
        P.ZT.limb[u][0] = z10[u];
        P.ZT.limb[u][1] = 0u;
    }

    for (j = b - 1; j >= 0; --j) {
        if (j < b - 1) {
            neon_ed2_dbl(&P);
        }
        for (t = 0; t < uECC_X25519_COMB_TABLES; ++t) {
            int col = j + t * b;
            int top_pos = col + (uECC_X25519_COMB_TEETH - 1) * uECC_X25519_COMB_D;
            uint8_t neg = (uint8_t)(((m[top_pos >> 3] >> (top_pos & 7)) & 1u) ^ 1u);
            uint8_t idx = 0u;
            const uint32_t *tbl = comb_tbl + (unsigned)t * (unsigned)uECC_X25519_COMB_PTS *
                (unsigned)(8u * 3);
            for (i = 0; i < uECC_X25519_COMB_TEETH - 1; ++i) {
                int pos = col + i * uECC_X25519_COMB_D;
                uint8_t bit = (uint8_t)((m[pos >> 3] >> (pos & 7)) & 1u);
                idx |= (uint8_t)((bit ^ neg) << i);
            }
            fe25519_comb_select(niels_raw, tmpw, tbl, idx, neg);
            neon_ed2_pack_niels(&N, niels_raw);
            neon_ed2_add(&P, &N, 0);
        }
    }

#if !uECC_C25519_COMB_ODD
#if uECC_SUPPORTS_ed25519
    {
        uint32_t be = is_even;
        uint32_t mask;
        uECC_BARRIER_R(be);
        mask = (uint32_t)0 - be;
        uECC_BARRIER_G(mask);
        for (u = 0u; u < (unsigned)(8u * 3); ++u) {
            uint32_t id_w = (u == 0u || u == 8u) ? 1u : 0u;
            niels_raw[u] = (neg_B[u] & mask) | (id_w & ~mask);
        }
    }
#else
    for (u = 0u; u < (unsigned)(8u * 3); ++u) niels_raw[u] = neg_B[u];
#endif
    neon_ed2_pack_niels(&N, niels_raw);
    neon_ed2_add(&P, &N, 0);
#endif

    if (need_X) {
        for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][0];
        neon_fe_from_10(X_out, out10);
    }
    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][1];
    neon_fe_from_10(Y_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.ZT.limb[u][0];
    neon_fe_from_10(Z_out, out10);

    neon_wipe_all_q();
    neon_wipe_mem(&P, sizeof(P));
    neon_wipe_mem(&N, sizeof(N));
    neon_wipe_mem(niels_raw, sizeof(niels_raw));
    neon_wipe_mem(z10, sizeof(z10));
    neon_wipe_mem(out10, sizeof(out10));
#if !uECC_C25519_COMB_ODD
    neon_wipe_mem(m, sizeof(m));
#endif
}
#endif /* uECC_X25519_COMB */

#if uECC_SUPPORTS_ed25519

#if !uECC_X25519_COMB
uECC_NOINLINE
static void neon_ed25519_scalarmult_base_bin(uint32_t X_out[8],
                                             uint32_t Y_out[8],
                                             uint32_t Z_out[8],
                                             const uint32_t Z_rand[8],
                                             const uint8_t scalar[32],
                                             const uint32_t *B_niels) {
    neon_ed2_pt P;
    neon_ed2_cached N, idN;
    uint32_t z10[10], out10[10];
    uint8_t m[32];
    uint32_t is_even = (uint32_t)((scalar[0] & 1u) ^ 1u);
    int i;
    unsigned u;

    for (u = 0u; u < 31u; ++u) {
        m[u] = (uint8_t)((scalar[u] >> 1) | (scalar[u + 1u] << 7));
    }
    m[31] = (uint8_t)((scalar[31] >> 1) | 0x40u);

    neon_fe_to_10(z10, Z_rand);
    for (u = 0u; u < 10u; ++u) {
        P.XY.limb[u][0] = 0u;
        P.XY.limb[u][1] = z10[u];
        P.ZT.limb[u][0] = z10[u];
        P.ZT.limb[u][1] = 0u;
    }
    neon_ed2_pack_niels(&N, B_niels);

    for (i = 254; i >= 0; --i) {
        int neg = (int)(((m[i >> 3] >> (i & 7)) & 1u) ^ 1u);
        if (i < 254) {
            neon_ed2_dbl(&P);
        }
        neon_ed2_add(&P, &N, neg);
    }

    {
        uint32_t be = is_even;
        uint32_t mask;
        uECC_BARRIER_R(be);
        mask = (uint32_t)0 - be;
        uECC_BARRIER_G(mask);
        for (u = 0u; u < 10u; ++u) {
            uint32_t one = (u == 0u) ? 1u : 0u;
            uint32_t two = (u == 0u) ? 2u : 0u;
            uint32_t neg_d2 = NEON_FE2_2P[u] - N.T2Z2.limb[u][0];
            idN.YmYp.limb[u][0] = (N.YmYp.limb[u][1] & mask) | (one & ~mask);
            idN.YmYp.limb[u][1] = (N.YmYp.limb[u][0] & mask) | (one & ~mask);
            idN.T2Z2.limb[u][0] = neg_d2 & mask;
            idN.T2Z2.limb[u][1] = two;
        }
    }
    neon_ed2_add(&P, &idN, 0);

    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][0];
    neon_fe_from_10(X_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][1];
    neon_fe_from_10(Y_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.ZT.limb[u][0];
    neon_fe_from_10(Z_out, out10);

    neon_wipe_all_q();
    neon_wipe_mem(&P, sizeof(P));
    neon_wipe_mem(&N, sizeof(N));
    neon_wipe_mem(&idN, sizeof(idN));
    neon_wipe_mem(z10, sizeof(z10));
    neon_wipe_mem(out10, sizeof(out10));
    neon_wipe_mem(m, sizeof(m));
}
#endif /* !uECC_X25519_COMB */

static void neon_ed2_d2_10(uint32_t d2_10[10]) {
    static const uint32_t d2_8x32[8] = {
        0x26b2f159u, 0xebd69b94u, 0x8283b156u, 0x00e0149au,
        0xeef3d130u, 0x198e80f2u, 0x56dffce7u, 0x2406d9dcu
    };
    neon_fe_to_10(d2_10, d2_8x32);
}

static void neon_ed2_to_cached(neon_ed2_cached *C, const neon_ed2_pt *P, const uint32_t d2_10[10]) {
    neon_fe2 op1, op2, prod;
    unsigned k;
    for (k = 0u; k < 10u; ++k) {
        op1.limb[k][0] = P->ZT.limb[k][1]; op1.limb[k][1] = 0u;
        op2.limb[k][0] = d2_10[k];         op2.limb[k][1] = 0u;
    }
    neon_fe2_mul(&prod, &op1, &op2);
    for (k = 0u; k < 10u; ++k) {
        uint32_t X = P->XY.limb[k][0], Y = P->XY.limb[k][1], Z = P->ZT.limb[k][0];
        C->YmYp.limb[k][0] = Y + NEON_FE2_2P[k] - X;
        C->YmYp.limb[k][1] = Y + X;
        C->T2Z2.limb[k][0] = prod.limb[k][0];
        C->T2Z2.limb[k][1] = Z + Z;
    }
    neon_fe2_carry(&C->YmYp);
    neon_fe2_carry(&C->T2Z2);
}

#if !uECC_ED25519_HALFSIZE_VERIFY
uECC_MAYBE_UNUSED
static uint8_t neon_ed2_comb_mbit(const uint8_t s[32], int pos) {
#if uECC_X25519_COMB
    if (pos == uECC_X25519_COMB_TEETH * uECC_X25519_COMB_D - 1) return 1u;
#endif
    if (pos >= 254) return 0u;
    return (uint8_t)((s[(pos + 1) >> 3] >> ((pos + 1) & 7)) & 1u);
}

uECC_NOINLINE
static void neon_ed25519_double_scalarmult(
    uint32_t X_out[8], uint32_t Y_out[8], uint32_t Z_out[8],
    const uint8_t s[32], const uint8_t k_sc[32],
    const uint32_t Ax[8], const uint32_t Ay[8], const uint32_t At[8],
    const uint32_t *B_odd_tbl, uint8_t wB, uint8_t wA,
    int8_t (*wmof_next_fn)(const uint8_t *, int *, uint8_t)) {
    neon_ed2_pt P, P2;
    neon_ed2_cached tabA[1u << (uECC_ED25519_VERIFY_WA - 2)], C2, N;
    uint32_t d2_10[10], x10[10], y10[10], t10[10], out10[10];
    unsigned a_pts = 1u << (wA - 2u);
    int apos = 256, i;
    int8_t adig;
    unsigned u;
    (void)B_odd_tbl; (void)wB;

    neon_ed2_d2_10(d2_10);
    neon_fe_to_10(x10, Ax);
    neon_fe_to_10(y10, Ay);
    neon_fe_to_10(t10, At);
    for (u = 0u; u < 10u; ++u) {
        P.XY.limb[u][0] = NEON_FE2_2P[u] - x10[u];
        P.XY.limb[u][1] = y10[u];
        P.ZT.limb[u][0] = (u == 0u) ? 1u : 0u;
        P.ZT.limb[u][1] = NEON_FE2_2P[u] - t10[u];
    }
    neon_fe2_carry(&P.XY);
    neon_fe2_carry(&P.ZT);
    neon_ed2_to_cached(&tabA[0], &P, d2_10);
    if (a_pts > 1u) {
        P2 = P;
        neon_ed2_dbl(&P2);
        neon_ed2_to_cached(&C2, &P2, d2_10);
        for (u = 1u; u < a_pts; ++u) {
            neon_ed2_add(&P, &C2, 0);
            neon_ed2_to_cached(&tabA[u], &P, d2_10);
        }
    }

    for (u = 0u; u < 10u; ++u) {
        P.XY.limb[u][0] = 0u; P.XY.limb[u][1] = (u == 0u) ? 1u : 0u;
        P.ZT.limb[u][0] = (u == 0u) ? 1u : 0u; P.ZT.limb[u][1] = 0u;
    }
    adig = wmof_next_fn(k_sc, &apos, wA);

#if uECC_ED25519_VERIFY_COMB_REUSE && uECC_X25519_COMB
    {
        const int b = uECC_X25519_COMB_D / uECC_X25519_COMB_TABLES;
        i = (apos > b - 1) ? apos : (b - 1);
        for (; i >= 0; --i) {
            if (i < b) {
                int t;
                for (t = 0; t < uECC_X25519_COMB_TABLES; ++t) {
                    int col = i + t * b;
                    int top_pos = col + (uECC_X25519_COMB_TEETH - 1) * uECC_X25519_COMB_D;
                    uint8_t neg = (uint8_t)(neon_ed2_comb_mbit(s, top_pos) ^ 1u);
                    uint8_t idx = 0u;
                    int ti;
                    const uint32_t *pt;
                    for (ti = 0; ti < uECC_X25519_COMB_TEETH - 1; ++ti) {
                        uint8_t bit = neon_ed2_comb_mbit(s, col + ti * uECC_X25519_COMB_D);
                        idx |= (uint8_t)((bit ^ neg) << ti);
                    }
                    pt = x25519_comb_table +
                         ((unsigned)t * (unsigned)uECC_X25519_COMB_PTS + (unsigned)idx) *
                         (unsigned)(8u * 3);
                    neon_ed2_pack_niels(&N, pt);
                    neon_ed2_add(&P, &N, (int)neg);
                }
            }
            if (i == apos) {
                int neg = (adig < 0);
                unsigned mag = (unsigned)(neg ? -adig : adig);
                neon_ed2_add(&P, &tabA[mag >> 1], neg);
                --apos;
                adig = wmof_next_fn(k_sc, &apos, wA);
            }
            if (i > 0) neon_ed2_dbl(&P);
        }
        if ((s[0] & 1u) == 0u) {
            neon_ed2_pack_niels(&N, x25519_comb_neg_B);
            neon_ed2_add(&P, &N, 0);
        }
    }
#else
    {
        int bpos = 256;
        int8_t bdig = wmof_next_fn(s, &bpos, wB);
        i = (bpos > apos) ? bpos : apos;
        for (; i >= 0; --i) {
            if (i == bpos) {
                int neg = (bdig < 0);
                unsigned mag = (unsigned)(neg ? -bdig : bdig);
                neon_ed2_pack_niels(&N, B_odd_tbl + (mag >> 1) * 24u);
                neon_ed2_add(&P, &N, neg);
                --bpos;
                bdig = wmof_next_fn(s, &bpos, wB);
            }
            if (i == apos) {
                int neg = (adig < 0);
                unsigned mag = (unsigned)(neg ? -adig : adig);
                neon_ed2_add(&P, &tabA[mag >> 1], neg);
                --apos;
                adig = wmof_next_fn(k_sc, &apos, wA);
            }
            if (i > 0) neon_ed2_dbl(&P);
        }
    }
#endif

    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][0];
    neon_fe_from_10(X_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][1];
    neon_fe_from_10(Y_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.ZT.limb[u][0];
    neon_fe_from_10(Z_out, out10);
    neon_wipe_all_q();
}
#else /* uECC_ED25519_HALFSIZE_VERIFY */
uECC_MAYBE_UNUSED
static uint8_t neon_ed2_comb_mbit_half(const uint8_t s[32], int pos) {
#if uECC_X25519_COMB
    if (pos == uECC_X25519_COMB_TEETH * uECC_X25519_COMB_D - 1) return 1u;
#endif
    if (pos >= 254) return 0u;
    return (uint8_t)((s[(pos + 1) >> 3] >> ((pos + 1) & 7)) & 1u);
}

uECC_NOINLINE
static void neon_ed25519_halfsize_scalarmult(
    uint32_t X_out[8], uint32_t Y_out[8], uint32_t Z_out[8],
    const uint8_t *w, const uint8_t *v0, const uint8_t v1[32],
    int v1_neg, int max_pos,
    const uint32_t Ax[8], const uint32_t Ay[8], const uint32_t At[8],
    const uint32_t Rx[8], const uint32_t Ry[8], const uint32_t Rt[8],
    const uint32_t *B_odd_tbl, const uint32_t *B128_tbl,
    uint8_t wB, uint8_t wHalf,
    int8_t (*wmof_next_fn)(const uint8_t *, int *, uint8_t)) {
    neon_ed2_pt P, P2;
    neon_ed2_cached tabR[1u << (((uECC_ED25519_VERIFY_WA > 4) ? 4 : uECC_ED25519_VERIFY_WA) - 2)];
    neon_ed2_cached tabA[1u << (((uECC_ED25519_VERIFY_WA > 4) ? 4 : uECC_ED25519_VERIFY_WA) - 2)];
    neon_ed2_cached C2, N;
    uint32_t d2_10[10], x10[10], y10[10], t10[10], out10[10];
    unsigned h_pts = 1u << (wHalf - 2u);
    int rpos = v0 ? max_pos : -1, apos = max_pos, i;
    int8_t rdig = 0, adig;
    unsigned u;
    (void)B_odd_tbl; (void)B128_tbl; (void)wB;

    neon_ed2_d2_10(d2_10);
    if (v0) {
        neon_fe_to_10(x10, Rx); neon_fe_to_10(y10, Ry); neon_fe_to_10(t10, Rt);
        for (u = 0u; u < 10u; ++u) {
            P.XY.limb[u][0] = NEON_FE2_2P[u] - x10[u];
            P.XY.limb[u][1] = y10[u];
            P.ZT.limb[u][0] = (u == 0u) ? 1u : 0u;
            P.ZT.limb[u][1] = NEON_FE2_2P[u] - t10[u];
        }
        neon_fe2_carry(&P.XY);
        neon_fe2_carry(&P.ZT);
        neon_ed2_to_cached(&tabR[0], &P, d2_10);
        if (h_pts > 1u) {
            P2 = P; neon_ed2_dbl(&P2); neon_ed2_to_cached(&C2, &P2, d2_10);
            for (u = 1u; u < h_pts; ++u) {
                neon_ed2_add(&P, &C2, 0);
                neon_ed2_to_cached(&tabR[u], &P, d2_10);
            }
        }
    }
    neon_fe_to_10(x10, Ax); neon_fe_to_10(y10, Ay); neon_fe_to_10(t10, At);
    for (u = 0u; u < 10u; ++u) {
        P.XY.limb[u][0] = v1_neg ? x10[u] : (NEON_FE2_2P[u] - x10[u]);
        P.XY.limb[u][1] = y10[u];
        P.ZT.limb[u][0] = (u == 0u) ? 1u : 0u;
        P.ZT.limb[u][1] = v1_neg ? t10[u] : (NEON_FE2_2P[u] - t10[u]);
    }
    neon_fe2_carry(&P.XY);
    neon_fe2_carry(&P.ZT);
    neon_ed2_to_cached(&tabA[0], &P, d2_10);
    if (h_pts > 1u) {
        P2 = P; neon_ed2_dbl(&P2); neon_ed2_to_cached(&C2, &P2, d2_10);
        for (u = 1u; u < h_pts; ++u) {
            neon_ed2_add(&P, &C2, 0);
            neon_ed2_to_cached(&tabA[u], &P, d2_10);
        }
    }

    for (u = 0u; u < 10u; ++u) {
        P.XY.limb[u][0] = 0u; P.XY.limb[u][1] = (u == 0u) ? 1u : 0u;
        P.ZT.limb[u][0] = (u == 0u) ? 1u : 0u; P.ZT.limb[u][1] = 0u;
    }
    if (v0) rdig = wmof_next_fn(v0, &rpos, wHalf);
    adig = wmof_next_fn(v1, &apos, wHalf);

#if uECC_X25519_COMB
    {
        const int b = uECC_X25519_COMB_D / uECC_X25519_COMB_TABLES;
        uint8_t w_nz = 0u;
        if (w) { for (u = 0u; u < 32u; ++u) w_nz |= w[u]; }
        i = (rpos > apos) ? rpos : apos;
        if (w_nz && (b - 1 > i)) i = b - 1;
        for (; i >= 0; --i) {
            if (w_nz && (i < b)) {
                int t;
                for (t = 0; t < uECC_X25519_COMB_TABLES; ++t) {
                    int col = i + t * b;
                    int top_pos = col + (uECC_X25519_COMB_TEETH - 1) * uECC_X25519_COMB_D;
                    uint8_t neg = (uint8_t)(neon_ed2_comb_mbit_half(w, top_pos) ^ 1u);
                    uint8_t idx = 0u;
                    int ti;
                    const uint32_t *pt;
                    for (ti = 0; ti < uECC_X25519_COMB_TEETH - 1; ++ti) {
                        uint8_t bit = neon_ed2_comb_mbit_half(w, col + ti * uECC_X25519_COMB_D);
                        idx |= (uint8_t)((bit ^ neg) << ti);
                    }
                    pt = x25519_comb_table +
                         ((unsigned)t * (unsigned)uECC_X25519_COMB_PTS + (unsigned)idx) *
                         (unsigned)(8u * 3);
                    neon_ed2_pack_niels(&N, pt);
                    neon_ed2_add(&P, &N, (int)neg);
                }
            }
            if (i == rpos) {
                int neg = (rdig < 0);
                unsigned mag = (unsigned)(neg ? -rdig : rdig);
                neon_ed2_add(&P, &tabR[mag >> 1], neg);
                --rpos; rdig = wmof_next_fn(v0, &rpos, wHalf);
            }
            if (i == apos) {
                int neg = (adig < 0);
                unsigned mag = (unsigned)(neg ? -adig : adig);
                neon_ed2_add(&P, &tabA[mag >> 1], neg);
                --apos; adig = wmof_next_fn(v1, &apos, wHalf);
            }
            if (i > 0) neon_ed2_dbl(&P);
        }
        if (w_nz && ((w[0] & 1u) == 0u)) {
            neon_ed2_pack_niels(&N, x25519_comb_neg_B);
            neon_ed2_add(&P, &N, 0);
        }
    }
#else
    {
        uint8_t w0_buf[32], w1_buf[32];
        int b0pos = -1, b1pos = -1;
        int8_t b0dig = 0, b1dig = 0;
        if (w) {
            for (u = 0u; u < 16u; ++u) {
                w0_buf[u] = w[u];
                w1_buf[u] = w[16u + u];
                w0_buf[16u + u] = 0u;
                w1_buf[16u + u] = 0u;
            }
            b0pos = 128;
            b1pos = 128;
            b0dig = wmof_next_fn(w0_buf, &b0pos, wB);
            b1dig = wmof_next_fn(w1_buf, &b1pos, (uint8_t)2u);
        }
        i = (rpos > apos) ? rpos : apos;
        if (b0pos > i) i = b0pos;
        if (b1pos > i) i = b1pos;
        for (; i >= 0; --i) {
            if (i == b0pos) {
                int neg = (b0dig < 0);
                unsigned mag = (unsigned)(neg ? -b0dig : b0dig);
                neon_ed2_pack_niels(&N, B_odd_tbl + (mag >> 1) * 24u);
                neon_ed2_add(&P, &N, neg);
                --b0pos; b0dig = wmof_next_fn(w0_buf, &b0pos, wB);
            }
            if (i == b1pos) {
                neon_ed2_pack_niels(&N, B128_tbl);
                neon_ed2_add(&P, &N, (b1dig < 0));
                --b1pos; b1dig = wmof_next_fn(w1_buf, &b1pos, (uint8_t)2u);
            }
            if (i == rpos) {
                int neg = (rdig < 0);
                unsigned mag = (unsigned)(neg ? -rdig : rdig);
                neon_ed2_add(&P, &tabR[mag >> 1], neg);
                --rpos; rdig = wmof_next_fn(v0, &rpos, wHalf);
            }
            if (i == apos) {
                int neg = (adig < 0);
                unsigned mag = (unsigned)(neg ? -adig : adig);
                neon_ed2_add(&P, &tabA[mag >> 1], neg);
                --apos; adig = wmof_next_fn(v1, &apos, wHalf);
            }
            if (i > 0) neon_ed2_dbl(&P);
        }
    }
#endif

    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][0];
    neon_fe_from_10(X_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.XY.limb[u][1];
    neon_fe_from_10(Y_out, out10);
    for (u = 0u; u < 10u; ++u) out10[u] = P.ZT.limb[u][0];
    neon_fe_from_10(Z_out, out10);
    neon_wipe_all_q();
}
#endif /* uECC_ED25519_HALFSIZE_VERIFY */

#endif /* uECC_SUPPORTS_ed25519 */

#define asm_x25519_arm_neon 1

#endif /* uECC_USE_ARM_NEON */
#endif /* _UECC_ASM_ARM_NEON_X25519_H_ */

#endif /* section dispatch */
