#include "plc_secure_aead.h"
#include "plc_secure_util.h"
#include "poly1305-donna.h"
#define CHACHA20_IMPLEMENTATION
#include "ChaCha20.h"

/* Callers keep len far below the 32-bit block counter limit (frames are <= 216 B),
 * so the library's abort() on counter wrap is never reached. */

static void compute_tag(const uint8_t key[32], const uint8_t *nonce,
                        const uint8_t *aad, size_t aad_len,
                        const uint8_t *cipher, size_t len, uint8_t tag[16])
{
    static const uint8_t zeros[16] = { 0 };
    ChaCha20_Ctx chacha;
    poly1305_context poly;
    uint8_t otk[32] = { 0 };   /* one-time Poly1305 key: keystream block 0 */
    uint8_t lengths[16];

    ChaCha20_init(&chacha, key, nonce, 0U);
    ChaCha20_xor(&chacha, otk, sizeof otk);
    ChaCha20_clear(&chacha);

    for (int i = 0; i < 8; i++) {
        lengths[i]     = (uint8_t)((uint64_t)aad_len >> (8 * i));
        lengths[8 + i] = (uint8_t)((uint64_t)len >> (8 * i));
    }

    poly1305_init(&poly, otk);
    poly1305_update(&poly, aad, aad_len);
    poly1305_update(&poly, zeros, (16U - (aad_len % 16U)) % 16U);
    poly1305_update(&poly, cipher, len);
    poly1305_update(&poly, zeros, (16U - (len % 16U)) % 16U);
    poly1305_update(&poly, lengths, sizeof lengths);
    poly1305_finish(&poly, tag);

    plc_secure_wipe(otk, sizeof otk);
    plc_secure_wipe(&poly, sizeof poly);
}

static void crypt(const uint8_t key[32], const uint8_t *nonce, uint8_t *buf, size_t len)
{
    ChaCha20_Ctx chacha;

    ChaCha20_init(&chacha, key, nonce, 1U);
    ChaCha20_xor(&chacha, buf, len);
    ChaCha20_clear(&chacha);
}

void plc_secure_aead_seal(const uint8_t key[32], const uint8_t nonce[PLC_SECURE_NONCE_SIZE],
                          const uint8_t *aad, size_t aad_len,
                          uint8_t *buf, size_t len, uint8_t tag[PLC_SECURE_TAG_SIZE])
{
    crypt(key, nonce, buf, len);
    compute_tag(key, nonce, aad, aad_len, buf, len, tag);
}

int plc_secure_aead_open(const uint8_t key[32], const uint8_t nonce[PLC_SECURE_NONCE_SIZE],
                         const uint8_t *aad, size_t aad_len,
                         uint8_t *buf, size_t len, const uint8_t tag[PLC_SECURE_TAG_SIZE])
{
    uint8_t expected[PLC_SECURE_TAG_SIZE];

    compute_tag(key, nonce, aad, aad_len, buf, len, expected);
    int ok = plc_secure_equal(expected, tag, PLC_SECURE_TAG_SIZE);
    plc_secure_wipe(expected, sizeof expected);
    if (ok) {
        crypt(key, nonce, buf, len);
    }
    return ok;
}
