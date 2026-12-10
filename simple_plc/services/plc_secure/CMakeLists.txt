# Secure transport, hardware-free part. Shared by splc and mesh_wf non_os.
set(_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/../../libs)

add_library(splc_secure STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_block.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_kdf.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_aead.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_frame.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_handshake.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_link.c
    ${_LIBS}/micro_ecc/uECC.c
    ${_LIBS}/poly1305_donna/poly1305-donna.c
)
target_include_directories(splc_secure PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(splc_secure PRIVATE ${_LIBS}/chacha20 ${_LIBS}/poly1305_donna)
# sx_hash.h / sx_trng.h: the drivers (sx_sha256, sx_hmac_sha256, sx_trng_read) are in platforms/.
# splc_secure CALLS them, so it must come BEFORE the platform library on the link line. Without this
# edge CMake puts splc_platform_* ahead of splc_secure; the linker (with -flto) then pulls the
# stm32h5_trng/hash members only in its second pass, after LTO already dropped HAL_RNG_*/HAL_HASH_*/hhash.
target_link_libraries(splc_secure PUBLIC splc_components ${SPLC_PLATFORM_TARGET})
target_compile_features(splc_secure PUBLIC c_std_11)

# micro-ecc: P-256 only, constant time, always -O2 (also in Debug).
target_include_directories(splc_secure PRIVATE ${_LIBS}/micro_ecc)
set_source_files_properties(${_LIBS}/micro_ecc/uECC.c PROPERTIES COMPILE_OPTIONS "-O2")
target_compile_definitions(splc_secure PRIVATE
    uECC_CONSTANT_TIME=1
    uECC_OPTIMIZATION_LEVEL=2
    uECC_SUPPORTS_secp160r1=0
    uECC_SUPPORTS_secp192r1=0
    uECC_SUPPORTS_secp224r1=0
    uECC_SUPPORTS_secp256k1=0)