#include "plc_secure_kdf.h"
#include <string.h>
#include "plc_secure_util.h"
#include "sx_hash.h"

#define INFO      "SPLC-SEC-V2-SESSION"
#define INFO_LEN  (sizeof INFO - 1U)
#define OKM_SIZE  68U

/* HKDF-SHA256 (RFC 5869) on top of sx_hmac_sha256. */
int plc_secure_derive_keys(const uint8_t shared[PLC_SECURE_SHARED_SIZE],
                           const uint8_t app_salt[SPLC_SALT_SIZE],
                           const uint8_t mcu_salt[SPLC_SALT_SIZE],
                           plc_secure_keys_t *out)
{
    uint8_t salt[2 * SPLC_SALT_SIZE];
    uint8_t prk[SX_SHA256_SIZE];
    uint8_t t[SX_SHA256_SIZE];
    uint8_t block[SX_SHA256_SIZE + INFO_LEN + 1U];
    uint8_t okm[OKM_SIZE];
    size_t done = 0U;
    size_t t_len = 0U;

    memcpy(salt, app_salt, SPLC_SALT_SIZE);
    memcpy(salt + SPLC_SALT_SIZE, mcu_salt, SPLC_SALT_SIZE);

    /* Extract */
    int ok = sx_hmac_sha256(salt, sizeof salt, shared, PLC_SECURE_SHARED_SIZE, prk);

    /* Expand: T(n) = HMAC(PRK, T(n-1) || info || n) */
    for (uint8_t n = 1U; ok && done < OKM_SIZE; n++) {
        memcpy(block, t, t_len);
        memcpy(block + t_len, INFO, INFO_LEN);
        block[t_len + INFO_LEN] = n;
        ok = sx_hmac_sha256(prk, sizeof prk, block, t_len + INFO_LEN + 1U, t);
        if (ok) {
            size_t take = OKM_SIZE - done < sizeof t ? OKM_SIZE - done : sizeof t;
            memcpy(okm + done, t, take);
            done += take;
            t_len = sizeof t;
        }
    }

    if (ok) {
        memcpy(out->k_app_to_mcu, okm, 32);
        memcpy(out->k_mcu_to_app, okm + 32, 32);
        memcpy(out->session_id, okm + 64, 4);
    } else {
        plc_secure_wipe(out, sizeof *out);
    }
    plc_secure_wipe(prk, sizeof prk);
    plc_secure_wipe(t, sizeof t);
    plc_secure_wipe(block, sizeof block);
    plc_secure_wipe(okm, sizeof okm);
    return ok;
}

int plc_secure_check_vendor_token(const uint8_t secret[PLC_SECURE_VENDOR_SECRET_SIZE],
                                  const uint8_t app_salt[SPLC_SALT_SIZE],
                                  const uint8_t app_pubkey_xy[SPLC_PUBKEY_XY_SIZE],
                                  const uint8_t token[SPLC_VENDOR_TOKEN_SIZE])
{
    uint8_t msg[SPLC_SALT_SIZE + SPLC_PUBKEY_XY_SIZE];
    uint8_t mac[SX_SHA256_SIZE];

    memcpy(msg, app_salt, SPLC_SALT_SIZE);
    memcpy(msg + SPLC_SALT_SIZE, app_pubkey_xy, SPLC_PUBKEY_XY_SIZE);

    int ok = sx_hmac_sha256(secret, PLC_SECURE_VENDOR_SECRET_SIZE, msg, sizeof msg, mac) &&
             plc_secure_equal(mac, token, SPLC_VENDOR_TOKEN_SIZE);
    plc_secure_wipe(mac, sizeof mac);
    return ok;
}