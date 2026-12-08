/* Copyright 2026, Kenneth MacKay. Licensed under the BSD 2-clause license. */

/* Hardware-accelerated AArch64 SHA-256 (ARMv8.0 Crypto) & SHA-512 (ARMv8.2 Crypto)
   compression kernels with compile-time fast path and runtime HWCAP / sysctl dispatch:
   - SHA-256: sha256h / sha256h2 / sha256su0 / sha256su1 (4x16-round rolling loop,
     zero stack message schedule, caller-saved registers only).
   - SHA-512: sha512h / sha512h2 / sha512su0 / sha512su1 (5x16-round rolling loop,
     all 24 caller-saved v0..v7, v16..v31 registers, zero callee-saved spills).
   - Runtime dispatch populated once via __attribute__((constructor)) + relaxed atomic
     cache (Linux/Android getauxval(AT_HWCAP), Apple sysctlbyname, FreeBSD elf_aux_info),
     gracefully falling back to portable C when hardware support is absent or on
     freestanding / -march=armv8-a+nosimd builds (zero SIGILL, zero link errors).
   - Strictly constant-time; wipes secret vector registers on exit when
     uECC_CONSTANT_TIME != 0. Zero external headers; freestanding C99 & C++ clean. */

#ifndef _UECC_ASM_ARM64_SHA_H_
#define _UECC_ASM_ARM64_SHA_H_

#if (uECC_PLATFORM == uECC_arm64) && uECC_HAVE_GNU_ASM && uECC_ARM64_SHA_ASM && \
    (uECC_OPTIMIZATION_LEVEL >= 1)

#define UECC_ARM64_FEAT_SHA2   (1u << 0)
#define UECC_ARM64_FEAT_SHA512 (1u << 1)
#define UECC_ARM64_FEAT_INIT   (1u << 7)

#if defined(__ARM_NEON) && !defined(__AARCH64EB__) && \
    !(defined(__BYTE_ORDER__) && defined(__ORDER_LITTLE_ENDIAN__) && \
      (__BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__))
    #define uECC_ARM64_SHA_SIMD_OK 1
#else
    #define uECC_ARM64_SHA_SIMD_OK 0
#endif

#if defined(__clang__) || (defined(__GNUC__) && (__GNUC__ >= 8))
    #define uECC_ARM64_SHA_HAVE_TARGET_ATTR 1
#else
    #define uECC_ARM64_SHA_HAVE_TARGET_ATTR 0
#endif

#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
    #define uECC_ARM64_SHA_HAVE_OS_DETECT 1
#else
    #define uECC_ARM64_SHA_HAVE_OS_DETECT 0
#endif

#if uECC_ARM64_SHA_SIMD_OK && (defined(__ARM_FEATURE_SHA2) || defined(__ARM_FEATURE_CRYPTO))
    #define uECC_ARM64_STATIC_SHA2 1
    #define uECC_ARM64_CAN_SHA2    1
    #define uECC_ARM64_HAS_SHA2()  1
    #define uECC_ARM64_TARGET_SHA2 uECC_CT_NOINLINE
#elif uECC_ARM64_SHA_SIMD_OK && uECC_ARM64_SHA_HAVE_TARGET_ATTR && uECC_ARM64_SHA_HAVE_OS_DETECT
    #define uECC_ARM64_STATIC_SHA2 0
    #define uECC_ARM64_CAN_SHA2    1
    #define uECC_ARM64_HAS_SHA2()  ((uECC_arm64_sha_get_features() & UECC_ARM64_FEAT_SHA2) != 0u)
    #define uECC_ARM64_TARGET_SHA2 __attribute__((target("+crypto"), noinline))
#else
    #define uECC_ARM64_STATIC_SHA2 0
    #define uECC_ARM64_CAN_SHA2    0
    #define uECC_ARM64_HAS_SHA2()  0
    #define uECC_ARM64_TARGET_SHA2
#endif

#if uECC_ARM64_SHA_SIMD_OK && (defined(__ARM_FEATURE_SHA512) || defined(__ARM_FEATURE_SHA3))
    #define uECC_ARM64_STATIC_SHA512 1
    #define uECC_ARM64_CAN_SHA512    1
    #define uECC_ARM64_HAS_SHA512()  1
    #define uECC_ARM64_TARGET_SHA512 uECC_CT_NOINLINE
#elif uECC_ARM64_SHA_SIMD_OK && uECC_ARM64_SHA_HAVE_TARGET_ATTR && uECC_ARM64_SHA_HAVE_OS_DETECT
    #define uECC_ARM64_STATIC_SHA512 0
    #define uECC_ARM64_CAN_SHA512    1
    #define uECC_ARM64_HAS_SHA512()  ((uECC_arm64_sha_get_features() & UECC_ARM64_FEAT_SHA512) != 0u)
    #define uECC_ARM64_TARGET_SHA512 __attribute__((target("+sha3"), noinline))
#else
    #define uECC_ARM64_STATIC_SHA512 0
    #define uECC_ARM64_CAN_SHA512    0
    #define uECC_ARM64_HAS_SHA512()  0
    #define uECC_ARM64_TARGET_SHA512
#endif

#define uECC_ARM64_SHA_NEED_RUNTIME \
    ((uECC_SUPPORTS_SHA256 && uECC_ARM64_CAN_SHA2 && !uECC_ARM64_STATIC_SHA2) || \
     (uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT == 0) && \
      uECC_ARM64_CAN_SHA512 && !uECC_ARM64_STATIC_SHA512))

#if uECC_ARM64_SHA_NEED_RUNTIME

#if defined(__linux__)
#ifdef __cplusplus
extern "C"
#endif
unsigned long uECC_arm64_getauxval(unsigned long)
    __asm__("getauxval") __attribute__((weak));
#elif defined(__APPLE__)
#ifdef __cplusplus
extern "C"
#endif
int uECC_arm64_sysctlbyname(const char *, void *, size_t *, void *, size_t)
    __asm__("_sysctlbyname") __attribute__((weak_import));
#elif defined(__FreeBSD__)
#ifdef __cplusplus
extern "C"
#endif
int uECC_arm64_elf_aux_info(int, void *, int)
    __asm__("elf_aux_info") __attribute__((weak));
#endif

static uint32_t uECC_arm64_sha_features_ = 0u;

static uint32_t uECC_arm64_sha_detect_features(void) {
    uint32_t feats = UECC_ARM64_FEAT_INIT;
#if defined(__linux__)
    if (uECC_arm64_getauxval) {
        unsigned long hwcap = uECC_arm64_getauxval(16ul); /* AT_HWCAP */
        if (hwcap & (1ul << 6)) {  /* HWCAP_SHA2 */
            feats |= UECC_ARM64_FEAT_SHA2;
        }
        if (hwcap & (1ul << 21)) { /* HWCAP_SHA512 */
            feats |= UECC_ARM64_FEAT_SHA512;
        }
    }
#elif defined(__APPLE__)
    if (uECC_arm64_sysctlbyname) {
        int32_t val = 0;
        size_t len = sizeof(val);
        if (uECC_arm64_sysctlbyname("hw.optional.arm.FEAT_SHA256",
                                    &val, &len, (void *)0, 0) == 0 && val != 0) {
            feats |= UECC_ARM64_FEAT_SHA2;
        }
        val = 0;
        len = sizeof(val);
        if (uECC_arm64_sysctlbyname("hw.optional.arm.FEAT_SHA512",
                                    &val, &len, (void *)0, 0) == 0 && val != 0) {
            feats |= UECC_ARM64_FEAT_SHA512;
        } else {
            val = 0;
            len = sizeof(val);
            if (uECC_arm64_sysctlbyname("hw.optional.armv8_2_sha512",
                                        &val, &len, (void *)0, 0) == 0 && val != 0) {
                feats |= UECC_ARM64_FEAT_SHA512;
            }
        }
    }
#elif defined(__FreeBSD__)
    if (uECC_arm64_elf_aux_info) {
        unsigned long hwcap = 0ul;
        if (uECC_arm64_elf_aux_info(25, &hwcap, (int)sizeof(hwcap)) == 0) { /* AT_HWCAP */
            if (hwcap & (1ul << 6)) {  /* HWCAP_SHA2 */
                feats |= UECC_ARM64_FEAT_SHA2;
            }
            if (hwcap & (1ul << 21)) { /* HWCAP_SHA512 */
                feats |= UECC_ARM64_FEAT_SHA512;
            }
        }
    }
#endif
    __atomic_store_n(&uECC_arm64_sha_features_, feats, __ATOMIC_RELAXED);
    return feats;
}

__attribute__((constructor))
static void uECC_arm64_sha_init_features(void) {
    (void)uECC_arm64_sha_detect_features();
}

uECC_MAYBE_UNUSED
static uint32_t uECC_arm64_sha_get_features(void) {
    uint32_t f = __atomic_load_n(&uECC_arm64_sha_features_, __ATOMIC_RELAXED);
    if (__builtin_expect(!(f & UECC_ARM64_FEAT_INIT), 0)) {
        f = uECC_arm64_sha_detect_features();
    }
    return f;
}

#endif /* uECC_ARM64_SHA_NEED_RUNTIME */

/* ============================================================================
   SHA-256: ARMv8.0 Crypto hardware compression (sha256h/h2/su0/su1)
   ============================================================================ */

#if uECC_SUPPORTS_SHA256 && uECC_ARM64_CAN_SHA2

#if uECC_CONSTANT_TIME
    #define ARM64_SHA256_WIPE \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v5.2d, #0\n\t" \
        "movi   v6.2d, #0\n\t" \
        "movi   v7.2d, #0\n\t" \
        "movi   v16.2d, #0\n\t" \
        "movi   v17.2d, #0\n\t"
#else
    #define ARM64_SHA256_WIPE ""
#endif

uECC_MAYBE_UNUSED uECC_ARM64_TARGET_SHA2
static void arm64_sha256_compress_hw(uint32_t state[8],
                                     const uint8_t block[64],
                                     const uint32_t k_tbl[64]) {
    const uint32_t *kp = k_tbl;
    uint32_t cnt = 4u;

#define ARM64_SHA256_4RNDS(W, K) \
    "add      v16.4s, " W ".4s, " K ".4s\n\t" \
    "mov      v17.16b, v0.16b\n\t" \
    "sha256h  q0, q1, v16.4s\n\t" \
    "sha256h2 q1, q17, v16.4s\n\t"

    __asm__ volatile (
        "ld1    {v0.4s, v1.4s}, [%[st]]\n\t"
        "mov    v2.16b, v0.16b\n\t"
        "mov    v3.16b, v1.16b\n\t"
        "ld1    {v4.16b, v5.16b, v6.16b, v7.16b}, [%[blk]]\n\t"
        "rev32  v4.16b, v4.16b\n\t"
        "rev32  v5.16b, v5.16b\n\t"
        "rev32  v6.16b, v6.16b\n\t"
        "rev32  v7.16b, v7.16b\n\t"
        "1:\n\t"
        "ld1    {v18.4s, v19.4s, v20.4s, v21.4s}, [%[kp]], #64\n\t"
        ARM64_SHA256_4RNDS("v4", "v18")
        ARM64_SHA256_4RNDS("v5", "v19")
        ARM64_SHA256_4RNDS("v6", "v20")
        ARM64_SHA256_4RNDS("v7", "v21")
        "subs   %w[cnt], %w[cnt], #1\n\t"
        "b.eq   2f\n\t"
        "sha256su0 v4.4s, v5.4s\n\t"
        "sha256su1 v4.4s, v6.4s, v7.4s\n\t"
        "sha256su0 v5.4s, v6.4s\n\t"
        "sha256su1 v5.4s, v7.4s, v4.4s\n\t"
        "sha256su0 v6.4s, v7.4s\n\t"
        "sha256su1 v6.4s, v4.4s, v5.4s\n\t"
        "sha256su0 v7.4s, v4.4s\n\t"
        "sha256su1 v7.4s, v5.4s, v6.4s\n\t"
        "b      1b\n\t"
        "2:\n\t"
        "add    v0.4s, v0.4s, v2.4s\n\t"
        "add    v1.4s, v1.4s, v3.4s\n\t"
        "st1    {v0.4s, v1.4s}, [%[st]]\n\t"
        ARM64_SHA256_WIPE
        : [kp] "+&r"(kp), [cnt] "+&r"(cnt)
        : [st] "r"(state), [blk] "r"(block)
        : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
          "v16", "v17", "v18", "v19", "v20", "v21", "cc", "memory"
    );

#undef ARM64_SHA256_4RNDS
}

#undef ARM64_SHA256_WIPE

#define asm_sha256_compress 1
#define asm_sha256_need_c_fallback (!uECC_ARM64_STATIC_SHA2)

#endif /* uECC_SUPPORTS_SHA256 && uECC_ARM64_CAN_SHA2 */

/* ============================================================================
   SHA-512: ARMv8.2 Crypto hardware compression (sha512h/h2/su0/su1)
   ============================================================================ */

#if uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT == 0) && uECC_ARM64_CAN_SHA512

#if uECC_CONSTANT_TIME
    #define ARM64_SHA512_WIPE \
        "movi   v0.2d, #0\n\t" \
        "movi   v1.2d, #0\n\t" \
        "movi   v2.2d, #0\n\t" \
        "movi   v3.2d, #0\n\t" \
        "movi   v4.2d, #0\n\t" \
        "movi   v5.2d, #0\n\t" \
        "movi   v6.2d, #0\n\t" \
        "movi   v7.2d, #0\n\t" \
        "movi   v16.2d, #0\n\t" \
        "movi   v17.2d, #0\n\t" \
        "movi   v18.2d, #0\n\t" \
        "movi   v19.2d, #0\n\t" \
        "movi   v24.2d, #0\n\t" \
        "movi   v25.2d, #0\n\t" \
        "movi   v26.2d, #0\n\t" \
        "movi   v27.2d, #0\n\t" \
        "movi   v28.2d, #0\n\t" \
        "movi   v29.2d, #0\n\t" \
        "movi   v30.2d, #0\n\t" \
        "movi   v31.2d, #0\n\t"
#else
    #define ARM64_SHA512_WIPE ""
#endif

uECC_MAYBE_UNUSED uECC_ARM64_TARGET_SHA512
static void arm64_sha512_compress_hw(uint64_t state[8],
                                     const uint8_t block[128],
                                     const uint64_t k_tbl[80]) {
    const uint64_t *kp = k_tbl;
    const uint8_t *bp = block;
    uint32_t cnt = 5u;

/* 2 SHA-512 rounds rotating (AB, CD, EF, GH) -> (GH=new_AB, AB=new_CD, CD=new_EF, EF=new_GH). */
#define ARM64_SHA512_2RNDS(AB, CD, EF, GH, Q_CD, Q_GH, W, K) \
    "add      v16.2d, " W ".2d, " K ".2d\n\t" \
    "ext      v17.16b, " EF ".16b, " GH ".16b, #8\n\t" \
    "ext      v18.16b, " CD ".16b, " EF ".16b, #8\n\t" \
    "ext      v16.16b, v16.16b, v16.16b, #8\n\t" \
    "add      " GH ".2d, " GH ".2d, v16.2d\n\t" \
    "sha512h  " Q_GH ", q17, v18.2d\n\t" \
    "mov      v16.16b, " GH ".16b\n\t" \
    "sha512h2 " Q_GH ", " Q_CD ", " AB ".2d\n\t" \
    "add      " CD ".2d, " CD ".2d, v16.2d\n\t"

#define ARM64_SHA512_SCHED2(W0, W1, W4, W5, W7) \
    "sha512su0 " W0 ".2d, " W1 ".2d\n\t" \
    "ext       v19.16b, " W4 ".16b, " W5 ".16b, #8\n\t" \
    "sha512su1 " W0 ".2d, " W7 ".2d, v19.2d\n\t"

    __asm__ volatile (
        "ld1    {v0.2d, v1.2d, v2.2d, v3.2d}, [%[st]]\n\t"
        "mov    v4.16b, v0.16b\n\t"
        "mov    v5.16b, v1.16b\n\t"
        "mov    v6.16b, v2.16b\n\t"
        "mov    v7.16b, v3.16b\n\t"
        "ld1    {v24.16b, v25.16b, v26.16b, v27.16b}, [%[bp]], #64\n\t"
        "ld1    {v28.16b, v29.16b, v30.16b, v31.16b}, [%[bp]]\n\t"
        "rev64  v24.16b, v24.16b\n\t"
        "rev64  v25.16b, v25.16b\n\t"
        "rev64  v26.16b, v26.16b\n\t"
        "rev64  v27.16b, v27.16b\n\t"
        "rev64  v28.16b, v28.16b\n\t"
        "rev64  v29.16b, v29.16b\n\t"
        "rev64  v30.16b, v30.16b\n\t"
        "rev64  v31.16b, v31.16b\n\t"
        "1:\n\t"
        "ld1    {v20.2d, v21.2d, v22.2d, v23.2d}, [%[kp]], #64\n\t"
        ARM64_SHA512_2RNDS("v0", "v1", "v2", "v3", "q1", "q3", "v24", "v20")
        ARM64_SHA512_2RNDS("v3", "v0", "v1", "v2", "q0", "q2", "v25", "v21")
        ARM64_SHA512_2RNDS("v2", "v3", "v0", "v1", "q3", "q1", "v26", "v22")
        ARM64_SHA512_2RNDS("v1", "v2", "v3", "v0", "q2", "q0", "v27", "v23")
        "ld1    {v20.2d, v21.2d, v22.2d, v23.2d}, [%[kp]], #64\n\t"
        ARM64_SHA512_2RNDS("v0", "v1", "v2", "v3", "q1", "q3", "v28", "v20")
        ARM64_SHA512_2RNDS("v3", "v0", "v1", "v2", "q0", "q2", "v29", "v21")
        ARM64_SHA512_2RNDS("v2", "v3", "v0", "v1", "q3", "q1", "v30", "v22")
        ARM64_SHA512_2RNDS("v1", "v2", "v3", "v0", "q2", "q0", "v31", "v23")
        "subs   %w[cnt], %w[cnt], #1\n\t"
        "b.eq   2f\n\t"
        ARM64_SHA512_SCHED2("v24", "v25", "v28", "v29", "v31")
        ARM64_SHA512_SCHED2("v25", "v26", "v29", "v30", "v24")
        ARM64_SHA512_SCHED2("v26", "v27", "v30", "v31", "v25")
        ARM64_SHA512_SCHED2("v27", "v28", "v31", "v24", "v26")
        ARM64_SHA512_SCHED2("v28", "v29", "v24", "v25", "v27")
        ARM64_SHA512_SCHED2("v29", "v30", "v25", "v26", "v28")
        ARM64_SHA512_SCHED2("v30", "v31", "v26", "v27", "v29")
        ARM64_SHA512_SCHED2("v31", "v24", "v27", "v28", "v30")
        "b      1b\n\t"
        "2:\n\t"
        "add    v0.2d, v0.2d, v4.2d\n\t"
        "add    v1.2d, v1.2d, v5.2d\n\t"
        "add    v2.2d, v2.2d, v6.2d\n\t"
        "add    v3.2d, v3.2d, v7.2d\n\t"
        "st1    {v0.2d, v1.2d, v2.2d, v3.2d}, [%[st]]\n\t"
        ARM64_SHA512_WIPE
        : [kp] "+&r"(kp), [bp] "+&r"(bp), [cnt] "+&r"(cnt)
        : [st] "r"(state)
        : "v0", "v1", "v2", "v3", "v4", "v5", "v6", "v7",
          "v16", "v17", "v18", "v19", "v20", "v21", "v22", "v23",
          "v24", "v25", "v26", "v27", "v28", "v29", "v30", "v31",
          "cc", "memory"
    );

#undef ARM64_SHA512_2RNDS
#undef ARM64_SHA512_SCHED2
}

#undef ARM64_SHA512_WIPE

#define asm_sha512_compress 1
#define asm_sha512_need_c_fallback (!uECC_ARM64_STATIC_SHA512)

#endif /* uECC_NEED_BUILTIN_SHA512 && (uECC_SHA_COMPACT == 0) && uECC_ARM64_CAN_SHA512 */

#endif /* AArch64 GNU asm && uECC_ARM64_SHA_ASM && L >= 1 */
#endif /* _UECC_ASM_ARM64_SHA_H_ */
