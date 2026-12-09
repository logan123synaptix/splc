/* PC TEST ONLY: sx_hmac_sha256 in software (libs/hkdf). Never part of the firmware. */
#include "sx_hash.h"
#include "sha.h"

bool sx_hmac_sha256(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len,
                    uint8_t mac[SX_SHA256_SIZE])
{
    uint8_t full[USHAMaxHashSize];
    if (hmac(SHA256, msg, (int)msg_len, key, (int)key_len, full) != shaSuccess) {
        return false;
    }
    for (size_t i = 0; i < SX_SHA256_SIZE; i++) {
        mac[i] = full[i];
    }
    return true;
}