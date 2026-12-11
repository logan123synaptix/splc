#ifndef SPLC_HTTP_WIRE_H
#define SPLC_HTTP_WIRE_H

/* HTTP_CLIENT Outbound slot (BlockKind = 1): the 320 registers of the slot.
 * docs/firmware/SPLC_LAYOUT_HTTP.md sections 3 and 4.
 * Every member is a register (uint16_t). Strings hold two characters per register, the FIRST one in
 * the HIGH byte, so they cannot be read as a char array on this little-endian MCU. */

#include <stddef.h>
#include <stdint.h>

enum {
    SPLC_HTTP_STR_REGS       = 64,     /* Url, headers, template: 127 bytes + NUL */
    SPLC_HTTP_MAX_FIELDS     = 8,
    SPLC_HTTP_FIELD_KEY_REGS = 8,
    SPLC_HTTP_BODY_MAX       = 512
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

typedef enum {
    SPLC_HTTP_PAYLOAD_JSON   = 0,
    SPLC_HTTP_PAYLOAD_CUSTOM = 1,
    SPLC_HTTP_PAYLOAD_RAW    = 2
} splc_http_payload_t;

static inline unsigned splc_http_method(uint16_t control)  { return (control & SPLC_HTTP_CTRL_METHOD_MASK) >> 1; }
static inline unsigned splc_http_payload(uint16_t control) { return (control & SPLC_HTTP_CTRL_PAYLOAD_MASK) >> 4; }

typedef struct {
    uint16_t key[SPLC_HTTP_FIELD_KEY_REGS];
    uint16_t unit[3];
    uint16_t tag_index;
} splc_http_field_t;

typedef struct {
    uint16_t control;                           /* +0 */
    uint16_t trig_tag;                          /* +1 */
    uint16_t interval_sec;                      /* +2 */
    uint16_t timeout_sec;                       /* +3 */
    uint16_t busy_tag;                          /* +4 */
    uint16_t status_tag;                        /* +5 */
    uint16_t field_count;                       /* +6 */
    uint16_t unused[8];                         /* +7..+14: 0 or 0xFFFF */
    uint16_t done_tag;                          /* +15 */
    uint16_t error_tag;                         /* +16 */
    uint16_t data_tag;                          /* +17: Raw and Custom */
    uint16_t reserved[14];                      /* +18..+31: 0 */
    uint16_t url[SPLC_HTTP_STR_REGS];           /* +32 */
    uint16_t headers[SPLC_HTTP_STR_REGS];       /* +96 */
    uint16_t body_template[SPLC_HTTP_STR_REGS]; /* +160 */
    splc_http_field_t fields[SPLC_HTTP_MAX_FIELDS]; /* +224 */
} splc_http_slot_t;

_Static_assert(sizeof(splc_http_field_t) == 12U * 2U, "field = 12 registers");
_Static_assert(offsetof(splc_http_slot_t, done_tag) == 15U * 2U, "done_tag at +15");
_Static_assert(offsetof(splc_http_slot_t, url) == 32U * 2U, "url at +32");
_Static_assert(offsetof(splc_http_slot_t, fields) == 224U * 2U, "fields at +224");
_Static_assert(sizeof(splc_http_slot_t) == 320U * 2U, "slot = 320 registers");

#endif /* SPLC_HTTP_WIRE_H */