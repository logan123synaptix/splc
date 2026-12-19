/* V4 address generation formulas (SPLC_CONFIG_BLOCK_NEW.md, sections 3..6).
 * Board profile: build with -DSPLC_BOARD_PROFILE_H='"..."'. Parameters not declared use the defaults.
 * Generates compile-time constants only; the current firmware does not include this file yet. */
#ifndef SPLC_CONFIG_BLOCK_H
#define SPLC_CONFIG_BLOCK_H

#include "splc_locate_block_mapping.h"
#ifdef SPLC_BOARD_PROFILE_H
#include SPLC_BOARD_PROFILE_H
#endif

/* ---- parameters (default = value the code uses today) ---- */
/* SPLC_CFG_CHAIN_START has no default: when not declared no addresses (SPLC_BASE_*) are generated, the modules still
 * provide counts and offsets. splc_layout_table.h requires it. */
#ifndef SPLC_CFG_RULES
#define SPLC_CFG_RULES            100
#endif
#ifndef SPLC_CFG_PULSE_ENABLE      /* only used to size the Rule record; 1 = tighter ceiling */
#define SPLC_CFG_PULSE_ENABLE     1
#endif
#ifndef SPLC_CFG_TIMER_BLOCKS
#define SPLC_CFG_TIMER_BLOCKS     8
#endif
#ifndef SPLC_CFG_COUNTER_BLOCKS
#define SPLC_CFG_COUNTER_BLOCKS   8
#endif
#ifndef SPLC_CFG_MB_READ_BLOCKS
#define SPLC_CFG_MB_READ_BLOCKS   4
#endif
#ifndef SPLC_CFG_MB_WRITE_BLOCKS
#define SPLC_CFG_MB_WRITE_BLOCKS  4
#endif
#ifndef SPLC_CFG_PULSE_BLOCKS
#define SPLC_CFG_PULSE_BLOCKS     8
#endif
#ifndef SPLC_CFG_PULSE_WINDOW_REGS   /* Modbus window of PULSE; must be >= 16 * PULSE_BLOCKS (checked in plc_pulse.c) */
#define SPLC_CFG_PULSE_WINDOW_REGS 256
#endif
#ifndef SPLC_CFG_PORTS
#define SPLC_CFG_PORTS            4
#endif
#ifndef SPLC_CFG_PUB_SLOTS
#define SPLC_CFG_PUB_SLOTS        16
#endif
#ifndef SPLC_CFG_TMPL_BYTES
#define SPLC_CFG_TMPL_BYTES       512
#endif
#ifndef SPLC_CFG_HTTP_BODY_MAX
#define SPLC_CFG_HTTP_BODY_MAX     512
#endif
#ifndef SPLC_CFG_SUB_BLOCKS
#define SPLC_CFG_SUB_BLOCKS       8
#endif
#ifndef SPLC_CFG_HDR_SLOTS
#define SPLC_CFG_HDR_SLOTS        SPLC_CFG_PUB_SLOTS
#endif
#ifndef SPLC_CFG_HDR_CHARS
#define SPLC_CFG_HDR_CHARS        95
#endif
#ifndef SPLC_CFG_TCP_BLOCKS
#define SPLC_CFG_TCP_BLOCKS       2
#endif
#ifndef SPLC_CFG_TCP_TAGS
#define SPLC_CFG_TCP_TAGS         8
#endif
#ifndef SPLC_CFG_TCP_HOST_CHARS
#define SPLC_CFG_TCP_HOST_CHARS   63
#endif
#ifndef SPLC_CFG_TCP_HB_CHARS
#define SPLC_CFG_TCP_HB_CHARS     15
#endif
#ifndef SPLC_CFG_TCP_REG_CHARS
#define SPLC_CFG_TCP_REG_CHARS    31
#endif
#ifndef SPLC_CFG_TCP_TMPL_CHARS
#define SPLC_CFG_TCP_TMPL_CHARS   255
#endif

#ifndef SPLC_CFG_MB_READ_PINS
#define SPLC_CFG_MB_READ_PINS     4
#endif
#ifndef SPLC_CFG_MB_WRITE_PINS
#define SPLC_CFG_MB_WRITE_PINS    4
#endif
#ifndef SPLC_CFG_SUB_PINS
#define SPLC_CFG_SUB_PINS         4
#endif
#ifndef SPLC_CFG_SUB_TOPIC_CHARS
#define SPLC_CFG_SUB_TOPIC_CHARS  32
#endif
#ifndef SPLC_CFG_SUB_KEY_CHARS
#define SPLC_CFG_SUB_KEY_CHARS    24
#endif
#ifndef SPLC_CFG_PUB_TAGS
#define SPLC_CFG_PUB_TAGS         8
#endif
#ifndef SPLC_CFG_PUB_TOPIC_CHARS
#define SPLC_CFG_PUB_TOPIC_CHARS  64
#endif
#ifndef SPLC_CFG_HTTP_URL_CHARS
#define SPLC_CFG_HTTP_URL_CHARS   87
#endif

/* Broker/Will cluster (section 4.8): four string lengths. TLS stays fixed at 71 registers. */
#ifndef SPLC_CFG_BROKER_HOST_CHARS
#define SPLC_CFG_BROKER_HOST_CHARS   64
#endif
#ifndef SPLC_CFG_BROKER_CRED_CHARS   /* shared by client_id, username, password */
#define SPLC_CFG_BROKER_CRED_CHARS   32
#endif
#ifndef SPLC_CFG_WILL_TOPIC_CHARS
#define SPLC_CFG_WILL_TOPIC_CHARS    32
#endif
#ifndef SPLC_CFG_WILL_PAYLOAD_CHARS
#define SPLC_CFG_WILL_PAYLOAD_CHARS  30
#endif

/* Wi-Fi block (plc_wifi): lengths of the configuration strings. Defaults give the V3 layout
 * (57 R/W registers, 256-register window). The scan table keeps 32-character SSIDs (802.11). */
#ifndef SPLC_CFG_WIFI_SSID_CHARS
#define SPLC_CFG_WIFI_SSID_CHARS     32
#endif
#ifndef SPLC_CFG_WIFI_PASS_CHARS
#define SPLC_CFG_WIFI_PASS_CHARS     64
#endif

/* ---- RSV: default 0 ---- */
#ifndef SPLC_RSV_RULE
#define SPLC_RSV_RULE 0
#endif
#ifndef SPLC_RSV_TIMER
#define SPLC_RSV_TIMER 0
#endif
#ifndef SPLC_RSV_COUNTER
#define SPLC_RSV_COUNTER 0
#endif
#ifndef SPLC_RSV_MB_READ
#define SPLC_RSV_MB_READ 0
#endif
#ifndef SPLC_RSV_MB_WRITE
#define SPLC_RSV_MB_WRITE 0
#endif
#ifndef SPLC_RSV_PULSE
#define SPLC_RSV_PULSE 0
#endif
#ifndef SPLC_RSV_WIFI
#define SPLC_RSV_WIFI 0
#endif
#ifndef SPLC_RSV_PORT_TABLE
#define SPLC_RSV_PORT_TABLE 0
#endif
#ifndef SPLC_RSV_ZIGBEE
#define SPLC_RSV_ZIGBEE 0
#endif
#ifndef SPLC_RSV_PUB_HTTP
#define SPLC_RSV_PUB_HTTP 0
#endif
#ifndef SPLC_RSV_SUB
#define SPLC_RSV_SUB 0
#endif
#ifndef SPLC_RSV_BROKER_CLUSTER
#define SPLC_RSV_BROKER_CLUSTER 0
#endif
#ifndef SPLC_RSV_HEADERS
#define SPLC_RSV_HEADERS 0
#endif
#ifndef SPLC_RSV_TCP_CLIENT
#define SPLC_RSV_TCP_CLIENT 0
#endif
#ifndef SPLC_RSV_RULE_XFER
#define SPLC_RSV_RULE_XFER 0
#endif

/* ---- block counts and stride (registers) ---- */
#define SPLC_REGS(chars)           (((chars) + 1) / 2)          /* without NUL */
#define SPLC_REGS_FOR_CHARS(c)     SPLC_REGS((c) + 1)           /* c characters + NUL */
#define SPLC_MAX2(a, b)            ((a) > (b) ? (a) : (b))

/* ---- offsets inside a block ---- */
/* MB_READ, MB_WRITE: header 16, 12 per pin */
/* Wi-Fi configuration registers: control 1 + SSID + password + IP/subnet/gateway/DNS (2 each). */
#define SPLC_WIFI_SSID_REGS        SPLC_REGS(SPLC_CFG_WIFI_SSID_CHARS)
#define SPLC_WIFI_PASS_REGS        SPLC_REGS(SPLC_CFG_WIFI_PASS_CHARS)
#define SPLC_WIFI_CFG_RW_REGS      (1 + SPLC_WIFI_SSID_REGS + SPLC_WIFI_PASS_REGS + 8)
#define SPLC_MB_HEADER_REGS        16
#define SPLC_MB_PIN_REGS           12
#define SPLC_OFF_MB_PIN(i)         (SPLC_MB_HEADER_REGS + (i) * SPLC_MB_PIN_REGS)

/* Sub */
#define SPLC_OFF_SUB_TOPIC         8
#define SPLC_SUB_PIN_REGS          (4 + SPLC_REGS(SPLC_CFG_SUB_KEY_CHARS))
#define SPLC_OFF_SUB_PIN(i)        (SPLC_OFF_SUB_TOPIC                      \
    + SPLC_REGS(SPLC_CFG_SUB_TOPIC_CHARS) + (i) * SPLC_SUB_PIN_REGS)
#define SPLC_SUB_USED_REGS         SPLC_OFF_SUB_PIN(SPLC_CFG_SUB_PINS)

/* Pub / HTTP (shared slot) */
#define SPLC_PUB_DEC_REGS          ((SPLC_CFG_PUB_TAGS + 7) / 8)
#define SPLC_OFF_PUB_TAGS          7
#define SPLC_OFF_PUB_DONE          (7 + SPLC_CFG_PUB_TAGS)
#define SPLC_OFF_PUB_ERROR         (8 + SPLC_CFG_PUB_TAGS)
#define SPLC_OFF_PUB_DECIMALS      (9 + SPLC_CFG_PUB_TAGS)
#define SPLC_OFF_HTTP_URL          (11 + SPLC_CFG_PUB_TAGS + SPLC_PUB_DEC_REGS)
#define SPLC_PUB_HEADER_REGS       SPLC_MAX2(                              \
    SPLC_OFF_PUB_DECIMALS + SPLC_PUB_DEC_REGS + SPLC_REGS(SPLC_CFG_PUB_TOPIC_CHARS), \
    SPLC_OFF_HTTP_URL + SPLC_REGS_FOR_CHARS(SPLC_CFG_HTTP_URL_CHARS))
#define SPLC_OFF_PUB_TOPIC         (SPLC_PUB_HEADER_REGS - SPLC_REGS(SPLC_CFG_PUB_TOPIC_CHARS))
#define SPLC_OFF_PUB_TEMPLATE      SPLC_PUB_HEADER_REGS

/* TCP client */
#define SPLC_OFF_TCP_TAGS          11
#define SPLC_OFF_TCP_RESERVED0     (SPLC_OFF_TCP_TAGS + SPLC_CFG_TCP_TAGS)
#define SPLC_OFF_TCP_HOST          (SPLC_OFF_TCP_RESERVED0 + 1)
#define SPLC_OFF_TCP_HEARTBEAT     (SPLC_OFF_TCP_HOST + SPLC_REGS_FOR_CHARS(SPLC_CFG_TCP_HOST_CHARS))
#define SPLC_OFF_TCP_REGISTRATION  (SPLC_OFF_TCP_HEARTBEAT + SPLC_REGS_FOR_CHARS(SPLC_CFG_TCP_HB_CHARS))
#define SPLC_OFF_TCP_RESERVED1     (SPLC_OFF_TCP_REGISTRATION + SPLC_REGS_FOR_CHARS(SPLC_CFG_TCP_REG_CHARS))
#define SPLC_OFF_TCP_TEMPLATE      (SPLC_OFF_TCP_RESERVED1 + 4)
#define SPLC_TCP_STRIDE_CALC       (SPLC_OFF_TCP_TEMPLATE + SPLC_REGS_FOR_CHARS(SPLC_CFG_TCP_TMPL_CHARS))

/* Broker / Will / TLS / Commit cluster (section 4.8). SPLC_REGS = ceil(c/2), without NUL. */
#define SPLC_OFF_BK_HOST           4
#define SPLC_OFF_BK_CLIENT_ID      (4 + SPLC_REGS(SPLC_CFG_BROKER_HOST_CHARS))
#define SPLC_OFF_BK_USERNAME       (SPLC_OFF_BK_CLIENT_ID + SPLC_REGS(SPLC_CFG_BROKER_CRED_CHARS))
#define SPLC_OFF_BK_PASSWORD       (SPLC_OFF_BK_USERNAME  + SPLC_REGS(SPLC_CFG_BROKER_CRED_CHARS))
#define SPLC_OFF_BK_STATUS         (SPLC_OFF_BK_PASSWORD  + SPLC_REGS(SPLC_CFG_BROKER_CRED_CHARS))
#define SPLC_BK_REGS               (SPLC_OFF_BK_STATUS + 12)          /* BK: Broker + status */
#define SPLC_OFF_WL_TOPIC          1
#define SPLC_OFF_WL_PAYLOAD        (1 + SPLC_REGS(SPLC_CFG_WILL_TOPIC_CHARS))
#define SPLC_WL_REGS               (SPLC_OFF_WL_PAYLOAD + SPLC_REGS(SPLC_CFG_WILL_PAYLOAD_CHARS))
#define SPLC_TLS_REGS              71                                  /* fixed (ICD-003) */
#define SPLC_COMMIT_REGS           7
#define SPLC_OFF_CL_WILL           SPLC_BK_REGS
#define SPLC_OFF_CL_TLS            (SPLC_BK_REGS + SPLC_WL_REGS)
#define SPLC_OFF_CL_COMMIT         ((SPLC_OFF_CL_TLS + SPLC_TLS_REGS + 31) / 32 * 32)
#define SPLC_CLUSTER_STRIDE_CALC   (SPLC_OFF_CL_COMMIT + SPLC_COMMIT_REGS)
#define SPLC_BROKER_FLASH_BYTES    (2 * SPLC_BK_REGS)
#define SPLC_WILL_FLASH_BYTES      (2 * SPLC_WL_REGS)

#define SPLC_COUNT_RULE            SPLC_CFG_RULES
#define SPLC_STRIDE_RULE           16
#define SPLC_COUNT_TIMER           SPLC_CFG_TIMER_BLOCKS
#define SPLC_STRIDE_TIMER          8
#define SPLC_COUNT_COUNTER         SPLC_CFG_COUNTER_BLOCKS
#define SPLC_STRIDE_COUNTER        8
#define SPLC_COUNT_MB_READ         SPLC_CFG_MB_READ_BLOCKS
#define SPLC_STRIDE_MB_READ       SPLC_OFF_MB_PIN(SPLC_CFG_MB_READ_PINS)
#define SPLC_COUNT_MB_WRITE        SPLC_CFG_MB_WRITE_BLOCKS
#define SPLC_STRIDE_MB_WRITE      SPLC_OFF_MB_PIN(SPLC_CFG_MB_WRITE_PINS)
#define SPLC_COUNT_PULSE           SPLC_CFG_PULSE_BLOCKS
#define SPLC_STRIDE_PULSE          16
#define SPLC_COUNT_WIFI            1
#define SPLC_STRIDE_WIFI           SPLC_WIFI_CFG_RW_REGS   /* config only; the window (PLC_WIFI_REGS) is larger, see SPLC_RSV_WIFI */
#define SPLC_COUNT_PORT_TABLE      SPLC_CFG_PORTS
#define SPLC_STRIDE_PORT_TABLE     16
#define SPLC_COUNT_ZIGBEE          1
#define SPLC_STRIDE_ZIGBEE         64
#define SPLC_COUNT_PUB_HTTP        SPLC_CFG_PUB_SLOTS
#define SPLC_STRIDE_PUB_HTTP       (SPLC_PUB_HEADER_REGS + SPLC_CFG_TMPL_BYTES / 2)
#define SPLC_COUNT_SUB             SPLC_CFG_SUB_BLOCKS
#define SPLC_STRIDE_SUB            ((SPLC_SUB_USED_REGS + 63) / 64 * 64)
#define SPLC_COUNT_BROKER_CLUSTER  1
#define SPLC_STRIDE_BROKER_CLUSTER SPLC_CLUSTER_STRIDE_CALC
#define SPLC_COUNT_HEADERS         SPLC_CFG_HDR_SLOTS
#define SPLC_STRIDE_HEADERS        SPLC_REGS_FOR_CHARS(SPLC_CFG_HDR_CHARS)
#define SPLC_COUNT_TCP_CLIENT      SPLC_CFG_TCP_BLOCKS
#define SPLC_STRIDE_TCP_CLIENT     SPLC_TCP_STRIDE_CALC
#define SPLC_COUNT_RULE_XFER       1
#define SPLC_STRIDE_RULE_XFER      (0x10 + 16 * SPLC_CFG_RULES)

#ifdef SPLC_CFG_CHAIN_START
/* ---- chain layout ----
 * Because RSV is a multiple of 0x100 and every ALIGN divides 0x100 (both asserted):
 * ALIGN(previous end) + RSV == ALIGN(previous end + RSV). */
#define SPLC_ALIGN_UP(v, a)  ((((v) + (a) - 1) / (a)) * (a))

#define SPLC_X_CHAIN(n, id, al)                                              \
    SPLC_CUR_##n##_,                                                         \
    SPLC_BASE_##n = SPLC_ALIGN_UP(SPLC_CUR_##n##_ - 1, al),                  \
    SPLC_SPAN_##n = (SPLC_COUNT_##n) * (SPLC_STRIDE_##n),                    \
    SPLC_NEXT_##n##_ = SPLC_BASE_##n + SPLC_SPAN_##n + (SPLC_RSV_##n),
enum {
    SPLC_CHAIN_SEED_ = SPLC_CFG_CHAIN_START,
    SPLC_BLOCK_MAPPING(SPLC_X_CHAIN)
    SPLC_CHAIN_END_PLUS1_
};
#define SPLC_CHAIN_END   (SPLC_CHAIN_END_PLUS1_ - 1)   /* includes the RSV of the last entry */

#define SPLC_BLOCK_ADDR(n, k)  (SPLC_BASE_##n + (k) * (SPLC_STRIDE_##n))

/* ---- checks ---- */
#define SPLC_X_IDX(n, id, al)  SPLC_IDX_##n,
enum { SPLC_BLOCK_MAPPING(SPLC_X_IDX) SPLC_BLOCK_KIND_COUNT };

#define SPLC_OVERLAPS(n, lo, hi) \
    (SPLC_SPAN_##n > 0 && SPLC_BASE_##n <= (hi) && SPLC_BASE_##n + SPLC_SPAN_##n > (lo))

#define SPLC_X_CHECK(n, id, al)                                              \
    _Static_assert((id) == SPLC_IDX_##n + 1, "kind_id sai thu tu: " #n);     \
    _Static_assert(0x100 % (al) == 0, "ALIGN phai la uoc cua 0x100: " #n);   \
    _Static_assert((SPLC_RSV_##n) >= 0 && (SPLC_RSV_##n) % 0x100 == 0,       \
                   "RSV phai la boi cua 0x100: " #n);                        \
    _Static_assert((SPLC_COUNT_##n) >= 0, "so khoi am: " #n);                \
    _Static_assert(!SPLC_OVERLAPS(n, 0x0000, 0x00FF), "de len 0x0000: " #n); \
    _Static_assert(!SPLC_OVERLAPS(n, 0x0800, 0x0AFF), "de len 0x0800: " #n); \
    _Static_assert(!SPLC_OVERLAPS(n, 0xA000, 0xA001), "de len 0xA000: " #n);
SPLC_BLOCK_MAPPING(SPLC_X_CHECK)

_Static_assert(SPLC_CFG_MB_READ_PINS >= 1 && SPLC_CFG_MB_WRITE_PINS >= 1
               && SPLC_CFG_SUB_PINS >= 1, "so pin phai >= 1");
_Static_assert(SPLC_CFG_CHAIN_START >= 0x0100 && SPLC_CFG_CHAIN_START % 0x100 == 0,
               "CHAIN_START khong hop le");
_Static_assert(SPLC_CHAIN_END <= 0xA000, "chuoi vuot 0xA000");
#endif /* SPLC_CFG_CHAIN_START */
/* The template is whole registers and the Payload image is written in 256-byte chunks, so TMPL_BYTES is a
 * multiple of 256. The image (SLOTS x TMPL_BYTES) must fit the Payload region: that depends on
 * SPLC_FLASH_STORE_PAYLOAD_NUM and is asserted in plc_payload_flash.c. */
_Static_assert(SPLC_CFG_TMPL_BYTES > 0 && SPLC_CFG_TMPL_BYTES % 256 == 0,
               "TMPL_BYTES must be a multiple of 256");
/* HTTP render buffer characters; no upper bound here (test_tmpl_bytes_host.py builds 768..2048). */
_Static_assert(SPLC_CFG_HTTP_BODY_MAX > 0, "HTTP_BODY_MAX must be positive");
_Static_assert(8 + 32 * SPLC_CFG_RULES + 8 * (SPLC_CFG_TIMER_BLOCKS + SPLC_CFG_COUNTER_BLOCKS)
               + (SPLC_CFG_PULSE_ENABLE ? 4 + 32 * SPLC_CFG_PULSE_BLOCKS : 0) <= 8192,
               "ban ghi Rule vuot sector");
_Static_assert(SPLC_CFG_PUB_SLOTS + 2 < 32, "mat na nhap MQTT thieu bit");
_Static_assert(SPLC_CFG_BROKER_HOST_CHARS >= 1 && SPLC_CFG_BROKER_CRED_CHARS >= 1
               && SPLC_CFG_WILL_TOPIC_CHARS >= 1 && SPLC_CFG_WILL_PAYLOAD_CHARS >= 1,
               "do dai chuoi Broker/Will phai >= 1");
_Static_assert(SPLC_CFG_WIFI_SSID_CHARS >= 1 && SPLC_CFG_WIFI_PASS_CHARS >= 1, "WIFI SSID/PASS chars must be >= 1");
_Static_assert(SPLC_CFG_SUB_BLOCKS <= 8, "mat na nhap Sub thieu bit");
_Static_assert(SPLC_CFG_TCP_BLOCKS <= 8, "mat na nhap TCP thieu bit");

/* RS-485 port records on the wire. The MB_READ / MB_WRITE port field is 4 bits wide (App-confirmed),
 * RS-485 ports are 0..PORTS-1 and the Zigbee pipe takes index PORTS, so PORTS <= 15. */
#define SPLC_PORT_INDEX_ZIGBEE    SPLC_CFG_PORTS
_Static_assert(SPLC_CFG_PORTS >= 1 && SPLC_CFG_PORTS <= 15, "PORTS must be 1..15 (4-bit port field)");

#endif