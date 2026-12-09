/* Board self-test of the hardware HASH (HMAC-SHA256 -> HKDF, vendor_token) and the TRNG.
 * Compiled ONLY when the CMake option SPLC_SECURE_SELFTEST is ON. Never part of a production build.
 *
 * What runs: a FreeRTOS task waits 3 s (time to open the terminal), runs the checks, writes one line per
 * check on LPUART1 (same port as the TEST_LED_RGB log), then repeats every 30 s. Read the last line of a run:
 *     [SEC] TOTAL FAIL = 0      -> pass
 * Golden vectors V1 and V3 are copied from ICD SPLC-SPEC-SECURITY-001 section 8.
 * sx_hash and sx_trng are single-task drivers: do not call them from another task while this build runs.
 * HAL_UART_Transmit on LPUART1 may lose a line if another task writes to LPUART1 at the same moment. */

#if defined(SPLC_SECURE_SELFTEST) && SPLC_SECURE_SELFTEST

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "stm32h5xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "usart.h"
#include "plc_secure_kdf.h"
#include "sx_hash.h"
#include "sx_trng.h"

#define SELFTEST_STACK_WORDS 768U
#define SELFTEST_FIRST_DELAY_MS 3000U
#define SELFTEST_PERIOD_MS 30000U

static void out(const char *text)
{
    char line[80];
    int n = snprintf(line, sizeof line, "[SEC] %s\r\n", text);
    if (n > (int)sizeof line - 1) {
        n = (int)sizeof line - 1;   /* snprintf returns the untruncated length */
    }
    if (n > 0) {
        (void)HAL_UART_Transmit(&hlpuart1, (uint8_t *)line, (uint16_t)n, 100U);
    }
}

static int check(const char *name, int ok)
{
    char line[64];
    (void)snprintf(line, sizeof line, "%s  %s", ok ? "PASS" : "FAIL", name);
    out(line);
    return ok ? 0 : 1;
}

static void seq(uint8_t *p, size_t n, uint8_t first)
{
    for (size_t i = 0; i < n; i++) {
        p[i] = (uint8_t)(first + i);
    }
}

/* HMAC-SHA256, RFC 4231 test case 1: key = 20 x 0x0B, data = "Hi There". */
static int test_rfc4231(void)
{
    static const uint8_t expect[SX_SHA256_SIZE] = {
        0xB0, 0x34, 0x4C, 0x61, 0xD8, 0xDB, 0x38, 0x53, 0x5C, 0xA8, 0xAF, 0xCE, 0xAF, 0x0B, 0xF1, 0x2B,
        0x88, 0x1D, 0xC2, 0x00, 0xC9, 0x83, 0x3D, 0xA7, 0x26, 0xE9, 0x37, 0x6C, 0x2E, 0x32, 0xCF, 0xF7};
    uint8_t key[20];
    uint8_t mac[SX_SHA256_SIZE];

    memset(key, 0x0B, sizeof key);
    int ok = sx_hmac_sha256(key, sizeof key, (const uint8_t *)"Hi There", 8U, mac);
    return check("RFC 4231 case 1", ok && memcmp(mac, expect, sizeof mac) == 0);
}

/* V1: HKDF-SHA256, OKM 68 B. */
static int test_v1(void)
{
    static const uint8_t k_app[32] = {
        0x4C, 0x7B, 0x1D, 0x29, 0xFD, 0x46, 0xF5, 0x99, 0x4D, 0x0E, 0x21, 0xD8, 0x13, 0xCE, 0x15, 0xBF,
        0x55, 0x13, 0xE9, 0x89, 0x6F, 0xA1, 0xB5, 0x51, 0x4D, 0xDE, 0x6A, 0xD0, 0x16, 0xA6, 0x46, 0x9D};
    static const uint8_t k_mcu[32] = {
        0xB5, 0x1B, 0xA5, 0x30, 0x13, 0x37, 0xE9, 0x3A, 0x9F, 0xF8, 0xDB, 0x3C, 0xC5, 0x36, 0x7E, 0x75,
        0x39, 0xE6, 0x5B, 0x77, 0xBB, 0x62, 0x0D, 0x35, 0xCF, 0x73, 0x4A, 0x8E, 0x34, 0x26, 0xA3, 0xA9};
    static const uint8_t sid[4] = {0x74, 0xAC, 0xFA, 0x01};
    uint8_t shared[PLC_SECURE_SHARED_SIZE];
    uint8_t app_salt[SPLC_SALT_SIZE];
    uint8_t mcu_salt[SPLC_SALT_SIZE];
    plc_secure_keys_t keys;

    seq(shared, sizeof shared, 0x00);       /* IKM 00..1F */
    seq(app_salt, sizeof app_salt, 0xA0);   /* A0..AF */
    seq(mcu_salt, sizeof mcu_salt, 0xB0);   /* B0..BF */

    int ok = plc_secure_derive_keys(shared, app_salt, mcu_salt, &keys);
    int fails = check("V1 derive_keys returns ok", ok);
    fails += check("V1 K_app_to_mcu", ok && memcmp(keys.k_app_to_mcu, k_app, 32) == 0);
    fails += check("V1 K_mcu_to_app", ok && memcmp(keys.k_mcu_to_app, k_mcu, 32) == 0);
    fails += check("V1 SessionID", ok && memcmp(keys.session_id, sid, 4) == 0);
    return fails;
}

/* V3: vendor_token = HMAC-SHA256(VendorSecret, app_salt || app_pubkey_xy)[0..7]. */
static int test_v3(void)
{
    static const uint8_t token[SPLC_VENDOR_TOKEN_SIZE] = {0xED, 0xE8, 0x31, 0xC9, 0x0E, 0x1B, 0xDC, 0x62};
    uint8_t secret[PLC_SECURE_VENDOR_SECRET_SIZE];
    uint8_t app_salt[SPLC_SALT_SIZE];
    uint8_t pub[SPLC_PUBKEY_XY_SIZE];
    uint8_t bad[SPLC_VENDOR_TOKEN_SIZE];

    seq(secret, sizeof secret, 0x10);       /* 10..2F */
    seq(app_salt, sizeof app_salt, 0xA0);   /* A0..AF */
    seq(pub, sizeof pub, 0x01);             /* 01..40 */

    int fails = check("V3 vendor_token accepted",
                      plc_secure_check_vendor_token(secret, app_salt, pub, token) != 0);
    memcpy(bad, token, sizeof bad);
    bad[0] ^= 0x01U;
    fails += check("V3 one wrong bit rejected",
                   plc_secure_check_vendor_token(secret, app_salt, pub, bad) == 0);
    return fails;
}

static int test_trng(void)
{
    enum { N = 64, LEN = 32 };
    static uint8_t buf[N][LEN];
    int all_ok = 1;
    int zero_block = 0;
    int dup = 0;
    uint32_t ones = 0U;

    for (int i = 0; i < N; i++) {
        if (!sx_trng_read(buf[i], LEN)) {
            all_ok = 0;
            break;
        }
    }
    int fails = check("TRNG 64 x 32 B read ok", all_ok);
    if (all_ok) {
        for (int i = 0; i < N; i++) {
            uint8_t acc = 0U;
            for (int j = 0; j < LEN; j++) {
                acc |= buf[i][j];
                for (int b = 0; b < 8; b++) {
                    ones += (uint32_t)((buf[i][j] >> b) & 1U);
                }
            }
            zero_block |= (acc == 0U);
            for (int k = 0; k < i; k++) {
                dup |= (memcmp(buf[i], buf[k], LEN) == 0);
            }
        }
        /* 16384 bits in total; a healthy source gives about 8192 ones (+-5 sigma = +-320). */
        fails += check("TRNG no all-zero block", !zero_block);
        fails += check("TRNG no duplicate block", !dup);
        fails += check("TRNG ones count 7872..8512", ones >= 7872U && ones <= 8512U);
    }
    fails += check("TRNG NULL refused", !sx_trng_read(NULL, 4U));
    memset(buf, 0, sizeof buf);
    return fails;
}

static void report_time(void)
{
    enum { LOOPS = 100 };
    uint8_t shared[PLC_SECURE_SHARED_SIZE] = {0};
    uint8_t salt_a[SPLC_SALT_SIZE] = {0};
    uint8_t salt_m[SPLC_SALT_SIZE] = {0};
    plc_secure_keys_t keys;
    char line[64];

    uint32_t t0 = HAL_GetTick();
    for (int i = 0; i < LOOPS; i++) {
        (void)plc_secure_derive_keys(shared, salt_a, salt_m, &keys);
    }
    uint32_t ms = HAL_GetTick() - t0;
    (void)snprintf(line, sizeof line, "INFO HKDF x%d = %lu ms (tick, +-1 ms)", LOOPS, (unsigned long)ms);
    out(line);
}

static void secure_selftest_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(SELFTEST_FIRST_DELAY_MS));
    for (unsigned run = 1U;; run++) {
        char line[40];
        int fails = 0;

        (void)snprintf(line, sizeof line, "begin run %u", run);
        out(line);
        fails += test_rfc4231();
        fails += test_v1();
        fails += test_v3();
        fails += test_trng();
        report_time();
        (void)snprintf(line, sizeof line, "TOTAL FAIL = %d", fails);
        out(line);
        vTaskDelay(pdMS_TO_TICKS(SELFTEST_PERIOD_MS));
    }
}

/* Call once from main(), before the scheduler starts (see USER CODE BEGIN 2). */
void secure_selftest_start(void)
{
    (void)xTaskCreate(secure_selftest_task, "sectest", SELFTEST_STACK_WORDS, NULL, tskIDLE_PRIORITY + 1U, NULL);
}

#endif /* SPLC_SECURE_SELFTEST */