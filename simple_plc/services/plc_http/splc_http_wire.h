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

enum {
    SPLC_HTTP_URL_REGS      = 44,      /* +20..+63: 87 characters + NUL */
    SPLC_HTTP_URL_MAX_CHARS = 87,
    SPLC_HTTP_TMPL_REGS     = 256,     /* +64..+319: 512 characters, NOT NUL-terminated when full */
    SPLC_HTTP_TMPL_CHARS    = 512,
    SPLC_HTTP_BODY_MAX      = 512,
    SPLC_HTTP_MAX_TAGS      = 8,
    SPLC_HTTP_HEADERS_REGS  = 48,      /* per slot, 95 characters + NUL */
    SPLC_HTTP_HEADERS_CHARS = 95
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
    uint16_t tag_count;                             /* +6: 0..8 (0 = static webhook) */
    uint16_t tag_indices[SPLC_HTTP_MAX_TAGS];       /* +7..+14: 0xFFFF when not used */
    uint16_t done_tag;                              /* +15 */
    uint16_t error_tag;                             /* +16 */
    uint16_t tag_decimals;                          /* +17: 2 bits per tag, the App writes 0 */
    uint16_t reserved[2];                           /* +18..+19: 0 */
    uint16_t url[SPLC_HTTP_URL_REGS];               /* +20 */
    uint16_t body_template[SPLC_HTTP_TMPL_REGS];    /* +64 */
} splc_http_slot_t;

_Static_assert(offsetof(splc_http_slot_t, tag_count) == 6U * 2U, "tag_count at +6");
_Static_assert(offsetof(splc_http_slot_t, tag_indices) == 7U * 2U, "tag_indices at +7");
_Static_assert(offsetof(splc_http_slot_t, done_tag) == 15U * 2U, "done_tag at +15");
_Static_assert(offsetof(splc_http_slot_t, tag_decimals) == 17U * 2U, "tag_decimals at +17");
_Static_assert(offsetof(splc_http_slot_t, reserved) == 18U * 2U, "reserved at +18");
_Static_assert(offsetof(splc_http_slot_t, url) == 20U * 2U, "url at +20");
_Static_assert(offsetof(splc_http_slot_t, body_template) == 64U * 2U, "template at +64");
_Static_assert(sizeof(splc_http_slot_t) == 320U * 2U, "slot = 320 registers");
_Static_assert(SPLC_HTTP_URL_MAX_CHARS + 1 == SPLC_HTTP_URL_REGS * 2, "url: 87 characters + NUL in 88 bytes");
_Static_assert(SPLC_HTTP_HEADERS_CHARS + 1 == SPLC_HTTP_HEADERS_REGS * 2, "headers: 95 characters + NUL in 96 bytes");

#endif /* SPLC_HTTP_WIRE_H */