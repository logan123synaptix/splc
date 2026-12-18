#ifndef SPLC_HTTP_WIRE_H
#define SPLC_HTTP_WIRE_H

/* HTTP_CLIENT Outbound slot (BlockKind = 1): the 320 registers of the slot.
 * docs/firmware/SPLC_LAYOUT_HTTP.md sections 3 and 4.
 * Every member is a register (uint16_t). Strings hold two characters per register, the FIRST one in
 * the HIGH byte, so they cannot be read as a char array on this little-endian MCU.
 * Custom Headers are NOT in the slot: they live in their own window (0x3900 + 0x30 x slot, 48
 * registers, plc_mqtt.h) and in their own Config section. */

#include <stddef.h>
#include <stdint.h>

#include "splc_opt.h"
#include "splc_config_block.h"

enum {
    SPLC_HTTP_URL_REGS      = SPLC_REGS_FOR_CHARS(SPLC_CFG_HTTP_URL_CHARS),   /* URL_CHARS characters + NUL; default 44 (+20..+63) */
    SPLC_HTTP_URL_MAX_CHARS = SPLC_CFG_HTTP_URL_CHARS,                       /* default 87 */
    SPLC_HTTP_TMPL_REGS     = SPLC_CFG_TMPL_BYTES / 2,   /* after the header: TMPL_BYTES characters (default 256 regs, +64..+319), NOT NUL-terminated when full */
    SPLC_HTTP_TMPL_CHARS    = SPLC_CFG_TMPL_BYTES,
    SPLC_HTTP_BODY_MAX      = SPLC_CFG_HTTP_BODY_MAX,   /* render buffer characters, default 512 */
    SPLC_HTTP_MAX_TAGS      = SPLC_CFG_PUB_TAGS,
    SPLC_HTTP_HEADERS_REGS  = SPLC_STRIDE_HEADERS,   /* per slot: HDR_CHARS characters + NUL (default 48) */
    SPLC_HTTP_HEADERS_CHARS = SPLC_CFG_HDR_CHARS     /* default 95 */
};

/* Control register (+0). */
enum {
    SPLC_HTTP_CTRL_ENABLED       = 0x0001,
    SPLC_HTTP_CTRL_METHOD_MASK   = 0x0006,
    SPLC_HTTP_CTRL_CYCLIC        = 0x0008,
    SPLC_HTTP_CTRL_PAYLOAD_MASK  = 0x0030,
    SPLC_HTTP_CTRL_MTLS          = 0x0040,
    SPLC_HTTP_CTRL_CA_SOURCE     = 0x0080,
    SPLC_HTTP_CTRL_RESERVED_MASK = 0xF800
};

typedef enum {
    SPLC_HTTP_METHOD_POST = 1,
    SPLC_HTTP_METHOD_PUT  = 2
} splc_http_method_t;

/* Only Custom is accepted; 0, 1 and 3 are refused with code 6. Bits 4-5 keep their place. */
typedef enum {
    SPLC_HTTP_PAYLOAD_CUSTOM = 2
} splc_http_payload_t;

static inline unsigned splc_http_method(uint16_t control)  { return (control & SPLC_HTTP_CTRL_METHOD_MASK) >> 1; }
static inline unsigned splc_http_payload(uint16_t control) { return (control & SPLC_HTTP_CTRL_PAYLOAD_MASK) >> 4; }

typedef struct {
    uint16_t control;                               /* +0 */
    uint16_t trig_tag;                              /* +1 */
    uint16_t interval_sec;                          /* +2 */
    uint16_t timeout_sec;                           /* +3 */
    uint16_t busy_tag;                              /* +4 */
    uint16_t status_tag;                            /* +5 */
    uint16_t tag_count;                             /* +6: 0..MAX_TAGS (0 = static webhook) */
    uint16_t tag_indices[SPLC_HTTP_MAX_TAGS];       /* +7..+14: 0xFFFF when not used */
    uint16_t done_tag;                              /* SPLC_OFF_PUB_DONE (mặc định +15) */
    uint16_t error_tag;
    uint16_t tag_decimals[SPLC_PUB_DEC_REGS];       /* 2 bits per tag, 8 tags per register; the App writes 0 */
    uint16_t reserved[2];                           /* 0 */
    uint16_t url[SPLC_PUB_HEADER_REGS - SPLC_OFF_HTTP_URL]; /* URL + phần đệm tới template (mặc định +20..+63) */
    uint16_t body_template[SPLC_HTTP_TMPL_REGS];    /* SPLC_PUB_HEADER_REGS (mặc định +64) */
} splc_http_slot_t;

_Static_assert(offsetof(splc_http_slot_t, tag_indices) == 2U * SPLC_OFF_PUB_TAGS, "tag_indices: cong thuc khac struct");
_Static_assert(offsetof(splc_http_slot_t, done_tag) == 2U * SPLC_OFF_PUB_DONE, "done_tag: cong thuc khac struct");
_Static_assert(offsetof(splc_http_slot_t, error_tag) == 2U * SPLC_OFF_PUB_ERROR, "error_tag: cong thuc khac struct");
_Static_assert(offsetof(splc_http_slot_t, tag_decimals) == 2U * SPLC_OFF_PUB_DECIMALS, "tag_decimals: cong thuc khac struct");
_Static_assert(offsetof(splc_http_slot_t, url) == 2U * SPLC_OFF_HTTP_URL, "url: cong thuc khac struct");
_Static_assert(offsetof(splc_http_slot_t, body_template) == 2U * SPLC_OFF_PUB_TEMPLATE, "body_template: cong thuc khac struct");
#if SPLC_CFG_PUB_TAGS == 8 && SPLC_CFG_PUB_TOPIC_CHARS == 64 && SPLC_CFG_HTTP_URL_CHARS == 87
_Static_assert(SPLC_OFF_PUB_DONE == 15 && SPLC_OFF_PUB_DECIMALS == 17 && SPLC_OFF_HTTP_URL == 20 &&
               SPLC_PUB_HEADER_REGS == 64, "bo cuc HTTP mac dinh bi doi");
#endif
_Static_assert(SPLC_HTTP_URL_MAX_CHARS + 1 <= SPLC_HTTP_URL_REGS * 2 && SPLC_HTTP_URL_MAX_CHARS + 1 > (SPLC_HTTP_URL_REGS - 1) * 2,
               "url: URL_CHARS characters + NUL fill the registers (rounded up to 2 bytes per register)");
_Static_assert(SPLC_HTTP_URL_REGS <= sizeof(((splc_http_slot_t *)0)->url) / 2, "url: URL_CHARS does not fit the slot header");
#if SPLC_CFG_HTTP_URL_CHARS == 87
_Static_assert(SPLC_HTTP_URL_REGS == 44, "URL mac dinh: 87 ky tu = 44 thanh ghi (V3)");
#endif
_Static_assert(SPLC_HTTP_HEADERS_CHARS + 1 <= SPLC_HTTP_HEADERS_REGS * 2 &&
               SPLC_HTTP_HEADERS_CHARS + 1 > (SPLC_HTTP_HEADERS_REGS - 1) * 2,
               "headers: HDR_CHARS characters + NUL fill the registers (rounded up to 2 bytes per register)");
#if SPLC_CFG_HDR_CHARS == 95
_Static_assert(SPLC_HTTP_HEADERS_REGS == 48, "Headers mac dinh: 95 ky tu = 48 thanh ghi (V3)");
#endif

#endif /* SPLC_HTTP_WIRE_H */