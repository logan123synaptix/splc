# Secure transport, hardware-free part. Shared by splc and mesh_wf non_os.
set(_LIBS ${CMAKE_CURRENT_SOURCE_DIR}/../../libs)
set(_HKDF ${_LIBS}/hkdf)

add_library(splc_secure STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_block.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_kdf.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_aead.c
    ${CMAKE_CURRENT_SOURCE_DIR}/plc_secure_frame.c
    ${_LIBS}/poly1305_donna/poly1305-donna.c
    ${_HKDF}/hkdf.c
    ${_HKDF}/hmac.c
    ${_HKDF}/usha.c
    ${_HKDF}/sha1.c
    ${_HKDF}/sha224-256.c
    ${_HKDF}/sha384-512.c
)
target_include_directories(splc_secure PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(splc_secure PRIVATE ${_HKDF} ${_LIBS}/chacha20 ${_LIBS}/poly1305_donna)
target_compile_features(splc_secure PUBLIC c_std_11)