/* Handshake, MCU side (SPLC-SPEC-SECURITY-001 sections 4 and 6). Transport independent.
 * Crypto takes about 11 ms on STM32H523: call it from a low priority task, not from the PLC scan.
 * It uses sx_hash and sx_trng, which are single-task drivers: that task must be their only user.
 * It also sets the micro-ecc global RNG. */
#ifndef PLC_SECURE_HANDSHAKE_H
#define PLC_SECURE_HANDSHAKE_H

#include <stddef.h>
#include <stdint.h>
#include "plc_secure_kdf.h"

#define PLC_SECURE_HS_REQ_SIZE   sizeof(SPLC_HandshakeReq_t)    /* 92 */
#define PLC_SECURE_HS_RESP_SIZE  sizeof(SPLC_HandshakeResp_t)   /* 148 */

#define PLC_SECURE_HS_MAX_FAILS    3U
#define PLC_SECURE_HS_FAIL_WINDOW  10000U  /* ms */
#define PLC_SECURE_HS_LOCK_TIME    5000U   /* ms */

typedef enum {
    PLC_SECURE_HS_OK = 0,   /* send resp, start a session with keys */
    PLC_SECURE_HS_DROP,     /* bad request: send nothing */
    PLC_SECURE_HS_LOCKED,   /* locked out: send nothing */
    PLC_SECURE_HS_ERROR     /* TRNG/HASH/ECC failure on our side: send nothing */
} plc_secure_hs_result_t;

/* Failed attempt counter. Zero it once at boot. */
typedef struct {
    uint32_t fail_ms[PLC_SECURE_HS_MAX_FAILS - 1U];  /* earlier failures, newest first */
    uint32_t locked_at;
    uint8_t  fails;
    uint8_t  locked;
} plc_secure_guard_t;

typedef struct {
    const uint8_t *vendor_secret;   /* PLC_SECURE_VENDOR_SECRET_SIZE bytes */
    const uint8_t *device_privkey;  /* SPLC_PRIVKEY_SIZE bytes, from the security block */
    uint8_t        hw_revision;     /* mcu_hw_revision of the response */
} plc_secure_hs_config_t;

/* 1 while the lockout runs (the TCP layer may use it to refuse clients). */
int plc_secure_guard_locked(plc_secure_guard_t *g, uint32_t now_ms);

/* resp and keys are zeroed unless the result is PLC_SECURE_HS_OK. */
plc_secure_hs_result_t plc_secure_handshake(const plc_secure_hs_config_t *cfg,
                                            plc_secure_guard_t *g, uint32_t now_ms,
                                            const uint8_t *req, size_t req_len,
                                            uint8_t resp[PLC_SECURE_HS_RESP_SIZE],
                                            plc_secure_keys_t *keys);

#endif