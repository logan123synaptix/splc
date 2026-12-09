/* SHA-256 and HMAC-SHA256. Chip-independent contract; the firmware driver lives in platforms/. */
#ifndef SX_HASH_H
#define SX_HASH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SX_SHA256_SIZE 32U

/* msg_len must be non-zero. false = error: digest is wiped and must not be used.
 * Call from one task only. */
bool sx_sha256(const uint8_t *msg, size_t msg_len, uint8_t digest[SX_SHA256_SIZE]);

/* key_len and msg_len must be non-zero. false = error: mac is wiped and must not be used.
 * Call from one task only. */
bool sx_hmac_sha256(const uint8_t *key, size_t key_len,
                    const uint8_t *msg, size_t msg_len,
                    uint8_t mac[SX_SHA256_SIZE]);

#endif /* SX_HASH_H */