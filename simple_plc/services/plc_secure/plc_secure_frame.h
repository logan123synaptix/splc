/* One secure session, MCU side: SecureFrame = header(16) | ciphertext(1..216) | tag(16). */
#ifndef PLC_SECURE_FRAME_H
#define PLC_SECURE_FRAME_H

#include <stddef.h>
#include <stdint.h>
#include "plc_secure_kdf.h"

#define PLC_SECURE_HEADER_SIZE  sizeof(SPLC_SecureHeader_t)
#define PLC_SECURE_OVERHEAD     (PLC_SECURE_HEADER_SIZE + SPLC_AUTH_TAG_SIZE)
#define PLC_SECURE_FRAME_MAX    (PLC_SECURE_OVERHEAD + SPLC_MAX_PAYLOAD_SIZE)  /* 248 */

typedef struct {
    plc_secure_keys_t keys;
    uint64_t rx_expected;   /* lowest packet_counter still accepted */
    uint64_t tx_counter;    /* counter of the next frame we send */
    uint8_t  active;
} plc_secure_session_t;

/* Starts a session; both counters start at 0. */
void plc_secure_session_start(plc_secure_session_t *s, const plc_secure_keys_t *keys);

/* Wipes keys and counters (link lost, port closed, new handshake). */
void plc_secure_session_end(plc_secure_session_t *s);

/* Checks a received frame and decrypts it in place. Returns the plaintext
 * length (plaintext starts at frame + PLC_SECURE_HEADER_SIZE), or 0 = drop it
 * silently. The session changes only when the frame is accepted. */
size_t plc_secure_frame_open(plc_secure_session_t *s, uint8_t *frame, size_t frame_len);

/* The caller puts len plaintext bytes at frame + PLC_SECURE_HEADER_SIZE.
 * Builds the frame in place and returns its length, or 0 on error. */
size_t plc_secure_frame_seal(plc_secure_session_t *s, uint8_t *frame, size_t cap, size_t len);

#endif
