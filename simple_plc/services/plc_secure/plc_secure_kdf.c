#include "plc_secure_kdf.h"
#include <string.h>
#include "plc_secure_util.h"
#include "sha.h"

#define INFO      "SPLC-SEC-V2-SESSION"
#define OKM_SIZE  68

int plc_secure_derive_keys(const uint8_t shared[PLC_SECURE_SHARED_SIZE],
                           const uint8_t app_salt[SPLC_SALT_SIZE],
                           const uint8_t mcu_salt[SPLC_SALT_SIZE],
                           plc_secure_keys_t *out)
{
    uint8_t salt[2 * SPLC_SALT_SIZE];
    uint8_t okm[OKM_SIZE];

    memcpy(salt, app_salt, SPLC_SALT_SIZE);
    memcpy(salt + SPLC_SALT_SIZE, mcu_salt, SPLC_SALT_SIZE);

    int ok = hkdf(SHA256, salt, (int)sizeof salt, shared, (int)PLC_SECURE_SHARED_SIZE,
                  (const unsigned char *)INFO, (int)(sizeof INFO - 1), okm, OKM_SIZE) == shaSuccess;
    if (ok) {
        memcpy(out->k_app_to_mcu, okm, 32);
        memcpy(out->k_mcu_to_app, okm + 32, 32);
        memcpy(out->session_id, okm + 64, 4);
    } else {
        plc_secure_wipe(out, sizeof *out);
    }
    plc_secure_wipe(okm, sizeof okm);
    return ok;
}

int plc_secure_check_vendor_token(const uint8_t secret[PLC_SECURE_VENDOR_SECRET_SIZE],
                                  const uint8_t app_salt[SPLC_SALT_SIZE],
                                  const uint8_t app_pubkey_xy[SPLC_PUBKEY_XY_SIZE],
                                  const uint8_t token[SPLC_VENDOR_TOKEN_SIZE])
{
    uint8_t msg[SPLC_SALT_SIZE + SPLC_PUBKEY_XY_SIZE];
    uint8_t mac[USHAMaxHashSize];

    memcpy(msg, app_salt, SPLC_SALT_SIZE);
    memcpy(msg + SPLC_SALT_SIZE, app_pubkey_xy, SPLC_PUBKEY_XY_SIZE);

    int ok = hmac(SHA256, msg, (int)sizeof msg, secret,
                  (int)PLC_SECURE_VENDOR_SECRET_SIZE, mac) == shaSuccess &&
             plc_secure_equal(mac, token, SPLC_VENDOR_TOKEN_SIZE);
    plc_secure_wipe(mac, sizeof mac);
    return ok;
}
