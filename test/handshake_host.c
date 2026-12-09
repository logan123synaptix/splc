/* PC TEST ONLY. Reads "now_ms request_hex" lines, runs plc_secure_handshake(), prints the result.
 * argv: vendor_secret_hex device_privkey_hex. Driven by test_handshake_host.py. */
#include <stdio.h>
#include <stdlib.h>
#include "plc_secure_handshake.h"
#include "sx_trng.h"

/* NOT random: it only has to differ between calls in this test. */
bool sx_trng_read(uint8_t *out, size_t len)
{
    for (size_t i = 0; i < len; i++) out[i] = (uint8_t)(rand() >> 4);
    return true;
}

static size_t unhex(const char *s, uint8_t *out, size_t cap)
{
    size_t n = 0;
    unsigned v;
    while (n < cap && sscanf(s + 2 * n, "%2x", &v) == 1) out[n++] = (uint8_t)v;
    return n;
}

static void hex(const void *p, size_t n)
{
    for (size_t i = 0; i < n; i++) printf("%02x", ((const uint8_t *)p)[i]);
}

int main(int argc, char **argv)
{
    uint8_t secret[32], priv[32], req[128] = {0}, resp[PLC_SECURE_HS_RESP_SIZE];
    plc_secure_guard_t guard = {0};
    plc_secure_keys_t keys;
    char text[300];
    unsigned long now;

    if (argc != 3 || unhex(argv[1], secret, 32) != 32 || unhex(argv[2], priv, 32) != 32) return 2;
    plc_secure_hs_config_t cfg = {secret, priv, 0x20};

    while (scanf("%lu %299s", &now, text) == 2) {
        size_t len = unhex(text, req, sizeof req);
        plc_secure_hs_result_t r = plc_secure_handshake(&cfg, &guard, (uint32_t)now, req, len, resp, &keys);
        printf("%d ", (int)r);
        hex(resp, sizeof resp);
        printf(" ");
        hex(&keys, sizeof keys);
        printf("\n");
        fflush(stdout);
    }
    return 0;
}