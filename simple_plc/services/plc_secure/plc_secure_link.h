/* Secure link: wraps one Modbus byte transport (USB-CDC, RS-485, TCP) with the SPLC secure tunnel
 * (ICD SPLC-SPEC-SECURITY-001). Sits on read/write/process, so the Modbus library is not touched.
 *
 *   App <-> [transport] <-> plc_secure_link <-> [Modbus library]
 *
 * Frames with FC 0x64 (SubFC 0x04 cert, 0x01 handshake, 0x03 encrypted data) are handled here.
 * Plain frames go to the library as before (policy OPEN). Decrypted data is always an RTU frame with CRC
 * (also on TCP: the link converts to/from MBAP). One session shared by all links: a good handshake
 * on any link replaces the old session.
 *
 * Tasks: plc_secure_link_read/write/process: the Modbus (engine) task only.
 *        plc_secure_link_hs_service(): a LOWER priority task (the crypto takes ~11 ms). */
#ifndef PLC_SECURE_LINK_H
#define PLC_SECURE_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "plc_secure_handshake.h"
#include "plc_secure_frame.h"

#ifndef PLC_SECURE_LINK_BUF_SIZE
#define PLC_SECURE_LINK_BUF_SIZE        260U   /* SPLC_MAX_TCP_ADU_SIZE: the biggest frame on any framing */
#endif
#ifndef PLC_SECURE_LINK_GAP_MS
#define PLC_SECURE_LINK_GAP_MS          5U     /* silence that ends a frame of unknown length (= MODBUS_BYTE_TIMEOUT_MS) */
#endif
#ifndef PLC_SECURE_LINK_STALL_MS
#define PLC_SECURE_LINK_STALL_MS        50U    /* a frame of known length stopped half way: give it up */
#endif
#ifndef PLC_SECURE_LINK_WRITE_TIMEOUT_MS
#define PLC_SECURE_LINK_WRITE_TIMEOUT_MS 100
#endif

typedef enum {
    PLC_SECURE_FRAMING_RTU = 0,   /* unit | FC | data | CRC  (USB-CDC, RS-485) */
    PLC_SECURE_FRAMING_TCP = 1    /* MBAP(7) | PDU, no CRC */
} plc_secure_framing_t;

typedef enum {
    PLC_SECURE_POLICY_OPEN = 0,   /* plain and secure frames both work (unprovisioned chip, or phase 1) */
    PLC_SECURE_POLICY_STRICT,     /* only secure frames; plain frames are dropped silently */
    PLC_SECURE_POLICY_REFUSE      /* damaged security block: answer nothing at all */
} plc_secure_policy_t;

/* Same contract as modbus_transport_t read/write/process. */
typedef struct {
    void   *ctx;
    int32_t (*read)(uint8_t *buf, uint16_t count, int32_t timeout_ms, void *ctx);
    int32_t (*write)(const uint8_t *buf, uint16_t count, int32_t timeout_ms, void *ctx);
    void    (*process)(void *ctx);   /* may be NULL */
} plc_secure_io_t;

typedef struct {
    const plc_secure_hs_config_t *hs;           /* NULL: secure frames are dropped */
    const uint8_t                *device_cert;  /* sizeof(SPLC_DeviceCert_t) bytes, NULL: GetCert is dropped */
    plc_secure_policy_t           policy;
    uint32_t                    (*now_ms)(void);   /* required */
} plc_secure_link_config_t;

typedef struct {
    uint32_t plain_frames;
    uint32_t secure_frames;
    uint32_t handshakes_ok;
    uint32_t dropped;      /* anything dropped without an answer */
    uint32_t reply_lost;   /* an answer that could not be built or written */
} plc_secure_link_stats_t;

/* State of one wrapped transport. Fill it only through plc_secure_link_attach(). */
typedef struct plc_secure_link {
    plc_secure_io_t      io;           /* the real transport */
    plc_secure_framing_t framing;
    uint8_t              unit_id;      /* RTU: the address of this device */

    uint8_t  rx[PLC_SECURE_LINK_BUF_SIZE];    /* frame being rebuilt from the byte stream */
    uint16_t rx_len;
    uint32_t rx_last_ms;
    uint8_t  skip;                            /* frame boundary lost: eat bytes until the line is silent */

    uint8_t  lib[PLC_SECURE_LINK_BUF_SIZE];   /* the frame the library is reading now */
    uint16_t lib_len;
    uint16_t lib_pos;

    uint8_t  rep[PLC_SECURE_LINK_BUF_SIZE];   /* the library's answer, before it is encrypted */
    uint16_t rep_len;
    uint8_t  rep_over;
    uint8_t  reply_secure;                    /* the request in progress came in encrypted */

    uint16_t req_tid;                         /* TCP: MBAP transaction id and unit of the outer frame */
    uint8_t  req_unit;
    uint16_t inner_tid;                       /* TCP: transaction id given to the library */
} plc_secure_link_t;

/* Once at boot, before any attach. Returns false on a bad argument. */
bool plc_secure_link_init(const plc_secure_link_config_t *cfg);

/* Wraps *inner. *outer is what the Modbus layer gets (same read/write/process shape as modbus_transport_t).
 * unit_id: RTU address, ignored for TCP. link must stay valid for as long as *outer is used. */
bool plc_secure_link_attach(plc_secure_link_t *link, const plc_secure_io_t *inner,
                            plc_secure_framing_t framing, uint8_t unit_id, plc_secure_io_t *outer);

int32_t plc_secure_link_read(uint8_t *buf, uint16_t count, int32_t timeout_ms, void *ctx);
int32_t plc_secure_link_write(const uint8_t *buf, uint16_t count, int32_t timeout_ms, void *ctx);
void    plc_secure_link_process(void *ctx);

/* Low priority task: runs one queued handshake. Returns true if it did crypto. now_ms: for the 5 s lockout. */
bool plc_secure_link_hs_service(uint32_t now_ms);

bool plc_secure_link_session_active(void);
void plc_secure_link_session_end(void);   /* link lost, port closed */
void plc_secure_link_get_stats(plc_secure_link_stats_t *out);

#endif