#include "plc_secure_handshake.h"
#include <string.h>
#include "plc_secure_util.h"
#include "sx_hash.h"
#include "sx_trng.h"
#include "uECC.h"

#define REQ(f)   offsetof(SPLC_HandshakeReq_t, f)
#define RESP(f)  offsetof(SPLC_HandshakeResp_t, f)

static int rng(uint8_t *dest, unsigned size)
{
    return sx_trng_read(dest, size) ? 1 : 0;
}

int plc_secure_guard_locked(plc_secure_guard_t *g, uint32_t now_ms)
{
    if (g->locked && (uint32_t)(now_ms - g->locked_at) >= PLC_SECURE_HS_LOCK_TIME) {
        g->locked = 0U;
    }
    return g->locked;
}

/* Locks when PLC_SECURE_HS_MAX_FAILS failures in a row fall inside the window. */
static void guard_fail(plc_secure_guard_t *g, uint32_t now_ms)
{
    const unsigned last = PLC_SECURE_HS_MAX_FAILS - 2U;

    if (g->fails > last && (uint32_t)(now_ms - g->fail_ms[last]) <= PLC_SECURE_HS_FAIL_WINDOW) {
        g->locked = 1U;
        g->locked_at = now_ms;
        g->fails = 0U;
        return;
    }
    for (unsigned i = last; i > 0U; i--) {
        g->fail_ms[i] = g->fail_ms[i - 1U];
    }
    g->fail_ms[0] = now_ms;
    if (g->fails <= last) {
        g->fails++;
    }
}

/* Builds the response into a zeroed resp. Returns 1 on success. */
static int respond(const plc_secure_hs_config_t *cfg, const uint8_t *req,
                   uint8_t *resp, plc_secure_keys_t *keys)
{
    const uint8_t *app_pub = req + REQ(app_pubkey_xy);
    const uint8_t *app_salt = req + REQ(app_salt);
    uint8_t *mcu_pub = resp + RESP(mcu_pubkey_xy);
    uint8_t *mcu_salt = resp + RESP(mcu_salt);
    uECC_Curve curve = uECC_secp256r1();
    uint8_t eph_priv[32];
    uint8_t shared[PLC_SECURE_SHARED_SIZE];
    uint8_t msg[SPLC_CHALLENGE_INPUT_SIZE];
    uint8_t hash[SX_SHA256_SIZE];
    uint8_t *p = msg;

    int ok = sx_trng_read(mcu_salt, SPLC_SALT_SIZE) &&
             uECC_make_key(mcu_pub, eph_priv, curve) &&
             uECC_shared_secret(app_pub, eph_priv, shared, curve) &&
             plc_secure_derive_keys(shared, app_salt, mcu_salt, keys);

    plc_secure_wipe(eph_priv, sizeof eph_priv);
    plc_secure_wipe(shared, sizeof shared);
    if (!ok) {
        return 0;
    }

    resp[0] = (uint8_t)(SPLC_SOF_HANDSHAKE_RESP & 0xFFU);
    resp[1] = (uint8_t)(SPLC_SOF_HANDSHAKE_RESP >> 8);
    resp[RESP(status_code)] = SPLC_STATUS_OK;
    resp[RESP(mcu_hw_revision)] = cfg->hw_revision;

    /* ICD 6.3: app_salt | mcu_salt | mcu_pub | app_pub | status | version */
    memcpy(p, app_salt, SPLC_SALT_SIZE);     p += SPLC_SALT_SIZE;
    memcpy(p, mcu_salt, SPLC_SALT_SIZE);     p += SPLC_SALT_SIZE;
    memcpy(p, mcu_pub, SPLC_PUBKEY_XY_SIZE); p += SPLC_PUBKEY_XY_SIZE;
    memcpy(p, app_pub, SPLC_PUBKEY_XY_SIZE); p += SPLC_PUBKEY_XY_SIZE;
    *p++ = SPLC_STATUS_OK;
    *p = SPLC_SECURE_PROTO_V2;

    return sx_sha256(msg, sizeof msg, hash) &&
           uECC_sign(cfg->device_privkey, hash, sizeof hash,
                     resp + RESP(mcu_challenge_sig_rs), curve);
}

plc_secure_hs_result_t plc_secure_handshake(const plc_secure_hs_config_t *cfg,
                                            plc_secure_guard_t *g, uint32_t now_ms,
                                            const uint8_t *req, size_t req_len,
                                            uint8_t resp[PLC_SECURE_HS_RESP_SIZE],
                                            plc_secure_keys_t *keys)
{
    memset(resp, 0, PLC_SECURE_HS_RESP_SIZE);
    plc_secure_wipe(keys, sizeof *keys);

    if (plc_secure_guard_locked(g, now_ms)) {
        return PLC_SECURE_HS_LOCKED;
    }
    uECC_set_rng(rng);

    /* Cheap checks first; the public key must be a point of the curve. */
    if (req_len != PLC_SECURE_HS_REQ_SIZE ||
        req[0] != (uint8_t)(SPLC_SOF_HANDSHAKE_REQ & 0xFFU) ||
        req[1] != (uint8_t)(SPLC_SOF_HANDSHAKE_REQ >> 8) ||
        req[REQ(protocol_version)] != SPLC_SECURE_PROTO_V2 ||
        !plc_secure_check_vendor_token(cfg->vendor_secret, req + REQ(app_salt),
                                       req + REQ(app_pubkey_xy), req + REQ(vendor_token)) ||
        !uECC_valid_public_key(req + REQ(app_pubkey_xy), uECC_secp256r1())) {
        guard_fail(g, now_ms);
        return PLC_SECURE_HS_DROP;
    }

    if (!respond(cfg, req, resp, keys)) {
        memset(resp, 0, PLC_SECURE_HS_RESP_SIZE);
        plc_secure_wipe(keys, sizeof *keys);
        return PLC_SECURE_HS_ERROR;
    }
    g->fails = 0U;
    return PLC_SECURE_HS_OK;
}