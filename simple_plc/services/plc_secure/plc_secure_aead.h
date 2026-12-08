/* ChaCha20-Poly1305 AEAD (RFC 8439 section 2.8), in place. */
#ifndef PLC_SECURE_AEAD_H
#define PLC_SECURE_AEAD_H

#include <stddef.h>
#include <stdint.h>

#define PLC_SECURE_NONCE_SIZE 12U
#define PLC_SECURE_TAG_SIZE   16U

/* Encrypts buf in place and writes the tag. A (key, nonce) pair must never
 * be used twice. */
void plc_secure_aead_seal(const uint8_t key[32], const uint8_t nonce[PLC_SECURE_NONCE_SIZE],
                          const uint8_t *aad, size_t aad_len,
                          uint8_t *buf, size_t len, uint8_t tag[PLC_SECURE_TAG_SIZE]);

/* Returns 1 and decrypts buf in place if the tag is good; otherwise returns 0
 * and leaves buf untouched. */
int plc_secure_aead_open(const uint8_t key[32], const uint8_t nonce[PLC_SECURE_NONCE_SIZE],
                         const uint8_t *aad, size_t aad_len,
                         uint8_t *buf, size_t len, const uint8_t tag[PLC_SECURE_TAG_SIZE]);

#endif
