#include "plc_secure_frame.h"
#include <string.h>
#include "plc_secure_aead.h"
#include "plc_secure_util.h"

/* Header offsets; all integers little-endian. */
#define OFF_MAGIC    offsetof(SPLC_SecureHeader_t, magic_sof)
#define OFF_LEN      offsetof(SPLC_SecureHeader_t, payload_len)
#define OFF_SESSION  offsetof(SPLC_SecureHeader_t, session_id)
#define OFF_COUNTER  offsetof(SPLC_SecureHeader_t, packet_counter)

static uint64_t load_le(const uint8_t *p, int n)
{
    uint64_t v = 0U;
    while (n--) v = (v << 8) | p[n];
    return v;
}

static void store_le(uint8_t *p, uint64_t v, int n)
{
    for (int i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i));
}

/* nonce = SessionID (4) || packet_counter (8, LE) */
static void make_nonce(uint8_t nonce[12], const uint8_t session_id[4], uint64_t counter)
{
    memcpy(nonce, session_id, 4);
    store_le(nonce + 4, counter, 8);
}

void plc_secure_session_start(plc_secure_session_t *s, const plc_secure_keys_t *keys)
{
    plc_secure_session_end(s);
    s->keys = *keys;
    s->active = 1U;
}

void plc_secure_session_end(plc_secure_session_t *s)
{
    plc_secure_wipe(s, sizeof *s);
}

size_t plc_secure_frame_open(plc_secure_session_t *s, uint8_t *frame, size_t frame_len)
{
    uint8_t nonce[12];

    if (!s->active || frame_len <= PLC_SECURE_OVERHEAD || frame_len > PLC_SECURE_FRAME_MAX) {
        return 0U;
    }
    size_t len = frame_len - PLC_SECURE_OVERHEAD;
    uint64_t counter = load_le(frame + OFF_COUNTER, 8);

    /* UINT64_MAX is refused so that counter + 1 cannot wrap back to 0. */
    if (load_le(frame + OFF_MAGIC, 2) != SPLC_SOF_SECURE_DATA ||
        load_le(frame + OFF_LEN, 2) != len ||
        memcmp(frame + OFF_SESSION, s->keys.session_id, 4) != 0 ||
        counter < s->rx_expected || counter == UINT64_MAX) {
        return 0U;
    }

    make_nonce(nonce, s->keys.session_id, counter);
    uint8_t *body = frame + PLC_SECURE_HEADER_SIZE;
    if (!plc_secure_aead_open(s->keys.k_app_to_mcu, nonce, frame, PLC_SECURE_HEADER_SIZE,
                              body, len, body + len)) {
        return 0U;
    }
    s->rx_expected = counter + 1U;
    return len;
}

size_t plc_secure_frame_seal(plc_secure_session_t *s, uint8_t *frame, size_t cap, size_t len)
{
    uint8_t nonce[12];

    if (!s->active || len == 0U || len > SPLC_MAX_PAYLOAD_SIZE ||
        cap < len + PLC_SECURE_OVERHEAD || s->tx_counter == UINT64_MAX) {
        return 0U;
    }
    store_le(frame + OFF_MAGIC, SPLC_SOF_SECURE_DATA, 2);
    store_le(frame + OFF_LEN, len, 2);
    memcpy(frame + OFF_SESSION, s->keys.session_id, 4);
    store_le(frame + OFF_COUNTER, s->tx_counter, 8);

    make_nonce(nonce, s->keys.session_id, s->tx_counter);
    s->tx_counter++;   /* used up, whatever happens to the frame */
    uint8_t *body = frame + PLC_SECURE_HEADER_SIZE;
    plc_secure_aead_seal(s->keys.k_mcu_to_app, nonce, frame, PLC_SECURE_HEADER_SIZE,
                         body, len, body + len);
    return len + PLC_SECURE_OVERHEAD;
}
