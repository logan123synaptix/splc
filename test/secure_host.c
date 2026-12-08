/* PC test of services/plc_secure. Run through test_secure_host.py. */
#include <stdio.h>
#include <string.h>
#include "plc_secure_block.h"
#include "plc_secure_kdf.h"
#include "plc_secure_aead.h"
#include "plc_secure_frame.h"

static int fails;
#define CHECK(c, name) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", name); fails += !ok; } while (0)

static void seal(uint8_t *b)
{
    uint32_t c = plc_secure_crc32(b, 0xFC);
    for (int i = 0; i < 4; i++) b[0xFC + i] = (uint8_t)(c >> (8 * i));
}

static void make_valid(uint8_t *b, const uint8_t *uid)
{
    memset(b, 0xFF, 256);
    memcpy(b, "\x43\x4C\x50\x53", 4);
    b[4] = 1; memset(b + 5, 0, 3);
    memset(b + 8, 0x11, 32);
    memset(b + 0x28, 0x22, 144);
    memcpy(b + 0x28, uid, 12);
    seal(b);
}

static plc_secure_block_state_t state(const uint8_t *b, const uint8_t *uid)
{
    return plc_secure_block_check(b, uid).state;
}

static void test_kdf(void)
{
    static const uint8_t okm[68] = {
        0x4C,0x7B,0x1D,0x29,0xFD,0x46,0xF5,0x99,0x4D,0x0E,0x21,0xD8,0x13,0xCE,0x15,0xBF,
        0x55,0x13,0xE9,0x89,0x6F,0xA1,0xB5,0x51,0x4D,0xDE,0x6A,0xD0,0x16,0xA6,0x46,0x9D,
        0xB5,0x1B,0xA5,0x30,0x13,0x37,0xE9,0x3A,0x9F,0xF8,0xDB,0x3C,0xC5,0x36,0x7E,0x75,
        0x39,0xE6,0x5B,0x77,0xBB,0x62,0x0D,0x35,0xCF,0x73,0x4A,0x8E,0x34,0x26,0xA3,0xA9,
        0x74,0xAC,0xFA,0x01 };
    static const uint8_t token[8] = {0xED,0xE8,0x31,0xC9,0x0E,0x1B,0xDC,0x62};
    uint8_t ikm[32], sa[16], sm[16], secret[32], pub[64], bad[8];
    plc_secure_keys_t k;

    for (int i = 0; i < 32; i++) { ikm[i] = (uint8_t)i; secret[i] = (uint8_t)(0x10 + i); }
    for (int i = 0; i < 16; i++) { sa[i] = (uint8_t)(0xA0 + i); sm[i] = (uint8_t)(0xB0 + i); }
    for (int i = 0; i < 64; i++) pub[i] = (uint8_t)(i + 1);

    CHECK(plc_secure_derive_keys(ikm, sa, sm, &k) && !memcmp(k.k_app_to_mcu, okm, 32) &&
          !memcmp(k.k_mcu_to_app, okm + 32, 32) && !memcmp(k.session_id, okm + 64, 4), "V1 session keys");
    CHECK(plc_secure_check_vendor_token(secret, sa, pub, token), "V3 vendor_token");

    int all = 1;
    for (int i = 0; i < 8; i++) {
        memcpy(bad, token, 8); bad[i] ^= 1;
        all &= !plc_secure_check_vendor_token(secret, sa, pub, bad);
    }
    CHECK(all, "token with one wrong bit rejected");
    pub[63] ^= 1;
    CHECK(!plc_secure_check_vendor_token(secret, sa, pub, token), "changed public key rejected");
}

static void unhex(const char *s, uint8_t *out)
{
    unsigned v;
    for (; sscanf(s, "%2x", &v) == 1; s += 2) *out++ = (uint8_t)v;
}

static void test_aead(void)
{
    static const char text[] = "Ladies and Gentlemen of the class of '99: If I could offer you "
                               "only one tip for the future, sunscreen would be it.";
    uint8_t key[32], nonce[12], aad[16], buf[128], tag[16], want[16], ct[16];
    size_t n = sizeof text - 1;

    /* RFC 8439 section 2.8.2 */
    for (int i = 0; i < 32; i++) key[i] = (uint8_t)(0x80 + i);
    unhex("070000004041424344454647", nonce);
    unhex("50515253c0c1c2c3c4c5c6c7", aad);
    unhex("1ae10b594f09e26a7e902ecbd0600691", want);
    unhex("d31a8d34648e60db7b86afbc53ef7ec2", ct);
    memcpy(buf, text, n);
    plc_secure_aead_seal(key, nonce, aad, 12, buf, n, tag);
    CHECK(!memcmp(buf, ct, 16) && !memcmp(tag, want, 16), "RFC 8439 2.8.2 seal");
    CHECK(plc_secure_aead_open(key, nonce, aad, 12, buf, n, tag) && !memcmp(buf, text, n),
          "RFC 8439 2.8.2 open");

    /* ICD V2 */
    unhex("4c7b1d29fd46f5994d0e21d813ce15bf5513e9896fa1b5514dde6ad016a6469d", key);
    unhex("785634120000000000000000", nonce);
    unhex("53580800785634120000000000000000", aad);
    unhex("010308200001" "87a0", buf);
    unhex("b6975e8f1668e94e", ct);
    unhex("3ee324f1e013366ea416659125c6b052", want);
    plc_secure_aead_seal(key, nonce, aad, 16, buf, 8, tag);
    CHECK(!memcmp(buf, ct, 8) && !memcmp(tag, want, 16), "V2 ciphertext and tag");

    tag[15] ^= 1;
    CHECK(!plc_secure_aead_open(key, nonce, aad, 16, buf, 8, tag) && !memcmp(buf, ct, 8),
          "bad tag rejected, buffer untouched");
    tag[15] ^= 1; aad[2] ^= 1;
    CHECK(!plc_secure_aead_open(key, nonce, aad, 16, buf, 8, tag), "changed header rejected");
}

/* App-side frame (App -> MCU key) for the tests. */
static size_t app_frame(const plc_secure_keys_t *k, uint64_t counter, uint8_t *f, size_t len)
{
    uint8_t nonce[12];
    memset(f, 0, 16);
    f[0] = 0x53; f[1] = 0x58; f[2] = (uint8_t)len; f[3] = (uint8_t)(len >> 8);
    memcpy(f + 4, k->session_id, 4);
    for (int i = 0; i < 8; i++) f[8 + i] = (uint8_t)(counter >> (8 * i));
    memcpy(nonce, k->session_id, 4);
    memcpy(nonce + 4, f + 8, 8);
    memset(f + 16, 0xAB, len);
    plc_secure_aead_seal(k->k_app_to_mcu, nonce, f, 16, f + 16, len, f + 16 + len);
    return len + 32;
}

static int accepts(plc_secure_session_t *s, const plc_secure_keys_t *k, uint64_t counter, size_t len)
{
    uint8_t f[300];
    return plc_secure_frame_open(s, f, app_frame(k, counter, f, len)) == len;
}

static void test_frame(void)
{
    plc_secure_keys_t k;
    plc_secure_session_t s;
    uint8_t f[300], copy[300], v2[40];
    size_t n;

    memset(&k, 0, sizeof k);
    unhex("4c7b1d29fd46f5994d0e21d813ce15bf5513e9896fa1b5514dde6ad016a6469d", k.k_app_to_mcu);
    unhex("b51ba5301337e93a9ff8db3cc5367e7539e65b77bb620d35cf734a8e3426a3a9", k.k_mcu_to_app);
    unhex("78563412", k.session_id);
    unhex("53580800785634120000000000000000b6975e8f1668e94e"
          "3ee324f1e013366ea416659125c6b052", v2);

    plc_secure_session_start(&s, &k);
    memcpy(f, v2, 40);
    CHECK(plc_secure_frame_open(&s, f, 40) == 8 && !memcmp(f + 16, "\x01\x03\x08\x20\x00\x01\x87\xa0", 8),
          "V2 frame accepted");
    memcpy(f, v2, 40);
    CHECK(plc_secure_frame_open(&s, f, 40) == 0, "replay rejected");
    CHECK(accepts(&s, &k, 5, 8) && s.rx_expected == 6, "gap in counter accepted");
    CHECK(!accepts(&s, &k, 4, 8), "older counter rejected");

    n = app_frame(&k, 100, f, 8); f[n - 1] ^= 1;
    CHECK(plc_secure_frame_open(&s, f, n) == 0 && s.rx_expected == 6, "forged frame does not move counter");

    int all = 1;
    n = app_frame(&k, 7, copy, 8);
    for (size_t i = 0; i < n; i++) {
        memcpy(f, copy, n); f[i] ^= 1;
        all &= plc_secure_frame_open(&s, f, n) == 0;
    }
    CHECK(all, "any changed byte rejected");
    memcpy(f, copy, n);
    CHECK(plc_secure_frame_open(&s, f, n - 1) == 0 && plc_secure_frame_open(&s, f, 32) == 0 &&
          plc_secure_frame_open(&s, f, 10) == 0, "short or truncated rejected");

    CHECK(accepts(&s, &k, 8, 216), "216 B accepted");
    CHECK(!accepts(&s, &k, 9, 217), "217 B rejected");
    CHECK(!accepts(&s, &k, UINT64_MAX, 8), "counter UINT64_MAX rejected");

    memset(f + 16, 0x5A, 8);
    n = plc_secure_frame_seal(&s, f, sizeof f, 8);
    uint8_t nonce[12] = {0x78,0x56,0x34,0x12};
    CHECK(n == 40 && s.tx_counter == 1 &&
          plc_secure_aead_open(k.k_mcu_to_app, nonce, f, 16, f + 16, 8, f + 24) && f[16] == 0x5A,
          "reply uses MCU -> App key, counter 0");
    CHECK(plc_secure_frame_seal(&s, f, sizeof f, 217) == 0 && plc_secure_frame_seal(&s, f, 39, 8) == 0,
          "seal refuses too long or small buffer");

    plc_secure_session_end(&s);
    memcpy(f, v2, 40);
    CHECK(plc_secure_frame_open(&s, f, 40) == 0 && plc_secure_frame_seal(&s, f, sizeof f, 8) == 0,
          "ended session does nothing");
}

int main(void)
{
    uint8_t b[256], uid[12] = {1,2,3,4,5,6,7,8,9,10,11,12};
    plc_secure_block_t r;

    memset(b, 0, sizeof b);
    memcpy(b, "\x43\x4C\x50\x53", 4);
    CHECK(plc_secure_crc32(b, 252) == 0xD5E47684UL, "V4 CRC-32");

    memset(b, 0xFF, sizeof b);
    CHECK(state(b, uid) == PLC_SECURE_BLOCK_UNPROVISIONED, "all 0xFF = unprovisioned");
    b[255] = 0xFE;
    CHECK(state(b, uid) == PLC_SECURE_BLOCK_FAILSAFE, "one byte not 0xFF = fail-safe");
    memset(b, 0, sizeof b);
    CHECK(state(b, uid) == PLC_SECURE_BLOCK_FAILSAFE, "all 0x00 = fail-safe");

    make_valid(b, uid);
    r = plc_secure_block_check(b, uid);
    CHECK(r.state == PLC_SECURE_BLOCK_VALID && r.strict == 1, "valid, strict");
    CHECK(r.device_privkey == b + 8 && r.device_cert == b + 0x28, "pointers");
    b[4] = 0; seal(b);
    r = plc_secure_block_check(b, uid);
    CHECK(r.state == PLC_SECURE_BLOCK_VALID && r.strict == 0, "valid, not strict");

    int all = 1;
    make_valid(b, uid);
    for (int i = 0; i < 256; i++) {
        b[i] ^= 1;
        all &= (state(b, uid) == PLC_SECURE_BLOCK_FAILSAFE);
        b[i] ^= 1;
    }
    CHECK(all, "any single flipped bit (one per byte) = fail-safe");

    b[0] = 0; seal(b);
    CHECK(state(b, uid) == PLC_SECURE_BLOCK_FAILSAFE, "wrong magic, good CRC");
    make_valid(b, uid);
    uid[11] ^= 1;
    r = plc_secure_block_check(b, uid);
    CHECK(r.state == PLC_SECURE_BLOCK_FAILSAFE && r.device_privkey == NULL, "foreign UID, no key");
    CHECK(state(NULL, uid) == PLC_SECURE_BLOCK_FAILSAFE, "NULL block");

    test_kdf();
    test_aead();
    test_frame();

    printf("\nTOTAL FAIL = %d\n", fails);
    return fails != 0;
}