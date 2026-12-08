/* Session keys (HKDF-SHA256, 68 bytes) and vendor_token (HMAC-SHA256). */
#ifndef PLC_SECURE_KDF_H
#define PLC_SECURE_KDF_H

#include <stdint.h>
#include "splc_secure_wire.h"

#define PLC_SECURE_SHARED_SIZE        32U   /* ECDH shared secret (X) */
#define PLC_SECURE_KEY_SIZE           32U
#define PLC_SECURE_VENDOR_SECRET_SIZE 32U

typedef struct {
    uint8_t k_app_to_mcu[PLC_SECURE_KEY_SIZE];
    uint8_t k_mcu_to_app[PLC_SECURE_KEY_SIZE];
    uint8_t session_id[4];               /* wire byte order, as in the nonce */
} plc_secure_keys_t;

/* Returns 1 on success. On failure *out is zeroed. */
int plc_secure_derive_keys(const uint8_t shared[PLC_SECURE_SHARED_SIZE],
                           const uint8_t app_salt[SPLC_SALT_SIZE],
                           const uint8_t mcu_salt[SPLC_SALT_SIZE],
                           plc_secure_keys_t *out);

/* Returns 1 only if token matches. The secret is passed in by the caller. */
int plc_secure_check_vendor_token(const uint8_t secret[PLC_SECURE_VENDOR_SECRET_SIZE],
                                  const uint8_t app_salt[SPLC_SALT_SIZE],
                                  const uint8_t app_pubkey_xy[SPLC_PUBKEY_XY_SIZE],
                                  const uint8_t token[SPLC_VENDOR_TOKEN_SIZE]);

#endif
