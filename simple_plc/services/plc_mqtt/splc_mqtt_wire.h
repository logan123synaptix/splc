/**
 * @file splc_mqtt_wire.h
 * @brief SimplePLC Wire Profile V2 - MQTT IIoT & Telemetry Modbus Wire Specifications
 * @standard SPLC-SPEC-MQTT-001 / IEC 61131-3 Coexistence
 * @copyright (c) 2026 SynaptiX Company. All rights reserved.
 *
 * All multi-byte integers are serialized in Network Byte Order (Big-Endian)
 * across Modbus Holding Registers (16-bit).
 *
 * All structures strictly comply with SPLC_DeviceDescriptor_t packing standards:
 * - Packed using SPLC_PACKED and #pragma pack(push, 1)
 * - PascalCase typedef naming: SPLC_MqttTelemetryBlock_t, SPLC_MqttBrokerConfig_t
 * - Static assertion size checks at compile-time.
 */

#ifndef SPLC_MQTT_WIRE_H
#define SPLC_MQTT_WIRE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "splc_opt.h"            /* SPLC_BOARD_PROFILE_H may come from splcopts.h */
#include "splc_config_block.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__) || defined(__clang__)
  #define SPLC_PACKED __attribute__((packed))
#elif defined(_MSC_VER)
  #define SPLC_PACKED
#else
  #define SPLC_PACKED
#endif

#pragma pack(push, 1)

/* =========================================================================
 * 1. MODBUS HOLDING REGISTER MAP ADDRESSES & LIMITS  (map V3, 0x2000..0x38E5)
 *
 *   0x2000..0x33FF  5120  Outbound 16 slots x 320 (header 64 + payload 256), stride 0x140
 *   0x3400..0x37FF  1024  Subscribe 8 blocks x 128 (88 used + 40 reserved, must be 0), stride 0x80
 *   0x3800..0x385F    96  Broker    84 config + 12 read-only status (0x3854..0x385F)
 *   0x3860..0x387F    32  Last Will
 *   0x3880..0x38BF    64  TLS staging (one SPLC_CertChunk_t, 128 B)
 *   0x38C0..0x38C6     7  TLS: Ack +0, Status +1, Commit +2 (0xA5A5), ActiveMask +3, CRC Root/Cert/Key +4..+6
 *   0x38C7..0x38DF    25  not mapped (FC03/FC16 -> ILLEGAL DATA ADDRESS)
 *   0x38E0..0x38E5     6  Commit & Status Control: +0 Magic 0xA5A5 (WO), +1 Status, +2 Error,
 *                         +3 active pub slots (RO), +4 active sub blocks (RO), +5 active HTTP slots (RO)
 *   0x38E6             1  (only a build with SPLC_TCP_ENABLE = 1) +6 active TCP blocks (RO), 0..TCP_BLOCKS (default 2); otherwise 0x38E6 is
 *                         not mapped (ILLEGAL DATA ADDRESS), exactly as before
 *
 * The map V2 windows (0x2000..0x2EE5 layout) are gone: there is no compatibility with them.
 * ========================================================================= */
#define SPLC_MQTT_MAX_TELEMETRY_BLOCKS        16

/* Publish blocks. A block is the 64-register header (topic: 32 registers = 64 chars) followed by the payload template (256 registers = 512 chars). */
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_MQTT_PUB_BASE         SPLC_BASE_PUB_HTTP
#else
#define SPLC_MODBUS_REG_MQTT_PUB_BASE         0x2000
#endif
#define SPLC_MQTT_PUB_HEADER_REGS             SPLC_PUB_HEADER_REGS              /* mặc định 64 */
#define SPLC_MQTT_PUB_HEADER_BYTES            (SPLC_MQTT_PUB_HEADER_REGS * 2)
#define SPLC_MQTT_PUB_TEMPLATE_REGS           (SPLC_CFG_TMPL_BYTES / 2)   /* default 256 */
#define SPLC_MQTT_REGS_PER_BLOCK              (SPLC_MQTT_PUB_HEADER_REGS + SPLC_MQTT_PUB_TEMPLATE_REGS)  /* 320 = 0x140 */
#define SPLC_MQTT_BYTES_PER_BLOCK             (SPLC_MQTT_REGS_PER_BLOCK * 2)                             /* 640 */
#define SPLC_MQTT_PUB_REGS                    (SPLC_MQTT_MAX_TELEMETRY_BLOCKS * SPLC_MQTT_REGS_PER_BLOCK) /* 5120 */
#define SPLC_MQTT_MAX_TOPIC_CHARS             SPLC_CFG_PUB_TOPIC_CHARS   /* mặc định 64 */
#define SPLC_MQTT_MAX_TEMPLATE_CHARS          SPLC_CFG_TMPL_BYTES   /* default 512; fills all registers: NOT NUL-terminated when full */
#define SPLC_MQTT_MAX_TAGS_PER_BLOCK          SPLC_CFG_PUB_TAGS

/* Subscribe blocks. */
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_MQTT_SUB_BASE         SPLC_BASE_SUB
#else
#define SPLC_MODBUS_REG_MQTT_SUB_BASE         0x3400
#endif
/* Số khối, stride, độ dài topic/key, số pin: công thức trong splc_config_block.h (board khai tham số). */
#define SPLC_MQTT_SUB_BLOCKS                  SPLC_CFG_SUB_BLOCKS
#define SPLC_MQTT_SUB_BLOCK_REGS              SPLC_STRIDE_SUB                                         /* làm tròn lên bội 64 */
#define SPLC_MQTT_SUB_USED_REGS               SPLC_SUB_USED_REGS                                      /* offset 0..USED-1 */
#define SPLC_MQTT_SUB_RESERVED_REGS           (SPLC_MQTT_SUB_BLOCK_REGS - SPLC_MQTT_SUB_USED_REGS)    /* phải bằng 0 */
#define SPLC_MQTT_SUB_REGS                    (SPLC_MQTT_SUB_BLOCKS * SPLC_MQTT_SUB_BLOCK_REGS)
#define SPLC_MQTT_SUB_TOPIC_CHARS             SPLC_CFG_SUB_TOPIC_CHARS
#define SPLC_MQTT_SUB_TOPIC_REGS              SPLC_REGS(SPLC_CFG_SUB_TOPIC_CHARS)
#define SPLC_MQTT_SUB_PIN_REGS                SPLC_SUB_PIN_REGS                                       /* tag, type, default (2), key */
#define SPLC_MQTT_SUB_KEY_REGS                SPLC_REGS(SPLC_CFG_SUB_KEY_CHARS)
#define SPLC_MQTT_SUB_KEY_CHARS               SPLC_CFG_SUB_KEY_CHARS
#define SPLC_MQTT_SUB_MAX_PINS                SPLC_CFG_SUB_PINS

/* Broker + Last Will. */
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_MQTT_BROKER_BASE      SPLC_BASE_BROKER_CLUSTER
#else
#define SPLC_MODBUS_REG_MQTT_BROKER_BASE      0x3800
#endif
/* Độ dài chuỗi và kích thước cụm theo công thức (SPLC_CONFIG_BLOCK_NEW.md mục 4.8); mặc định 96 / 192 / 64 / 32. */
#define SPLC_MQTT_BROKER_CONFIG_REGS          SPLC_BK_REGS
#define SPLC_MQTT_BROKER_CONFIG_BYTES         (2 * SPLC_BK_REGS)
#define SPLC_MQTT_BROKER_HOST_MAX_CHARS       SPLC_CFG_BROKER_HOST_CHARS
#define SPLC_MQTT_BROKER_CRED_MAX_CHARS       SPLC_CFG_BROKER_CRED_CHARS
/* Cả bốn tham số chuỗi của cụm bằng giá trị V3 (wifi-io): chỉ khi đó các hằng địa chỉ/kích thước cố định có hiệu lực. */
/* Hình học slot Pub/HTTP bằng V3 (8 tag, topic 64, URL 87, template 512): chỉ khi đó struct và các hằng địa chỉ cố định của slot có hiệu lực. */
#define SPLC_MQTT_PUB_GEOM_DEFAULT            (SPLC_CFG_PUB_TAGS == 8 && SPLC_CFG_PUB_TOPIC_CHARS == 64 && SPLC_CFG_HTTP_URL_CHARS == 87 && SPLC_CFG_TMPL_BYTES == 512)
#define SPLC_MQTT_CLUSTER_DEFAULT             (SPLC_CFG_BROKER_HOST_CHARS == 64 && SPLC_CFG_BROKER_CRED_CHARS == 32 && \
                                               SPLC_CFG_WILL_TOPIC_CHARS == 32 && SPLC_CFG_WILL_PAYLOAD_CHARS == 30)
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_MQTT_WILL_BASE        (SPLC_BASE_BROKER_CLUSTER + SPLC_OFF_CL_WILL)
#else
#define SPLC_MODBUS_REG_MQTT_WILL_BASE        0x3860
#endif
#define SPLC_MQTT_WILL_REGS                   SPLC_WL_REGS   /* mặc định 32 */

/* TLS certificate transfer (ICD SPLC-SPEC-MQTT-003): offsets inside the block are unchanged. */
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_MQTT_TLS_BASE         (SPLC_BASE_BROKER_CLUSTER + SPLC_OFF_CL_TLS)
#else
#define SPLC_MODBUS_REG_MQTT_TLS_BASE         0x3880
#endif
#define SPLC_MQTT_TLS_STAGING_REGS            64
#define SPLC_MQTT_TLS_READ_REGS               71    /* 0x3880..0x38C6 */

/* MQTT Commit & Status Control. */
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_MQTT_COMMIT_BASE      (SPLC_BASE_BROKER_CLUSTER + SPLC_OFF_CL_COMMIT)
#else
#define SPLC_MODBUS_REG_MQTT_COMMIT_BASE      0x38E0
#endif
#define SPLC_MQTT_COMMIT_REGS                 6
#define SPLC_MQTT_COMMIT_REG_MAGIC            0
#define SPLC_MQTT_COMMIT_REG_STATUS           1
#define SPLC_MQTT_COMMIT_REG_ERROR            2
#define SPLC_MQTT_COMMIT_REG_ACTIVE_PUB       3     /* read-only: valid enabled publish slots, 0..16 */
#define SPLC_MQTT_COMMIT_REG_ACTIVE_SUB       4     /* read-only: valid enabled subscribe blocks, 0..8 */
#define SPLC_MQTT_COMMIT_REG_ACTIVE_HTTP      5     /* read-only: valid enabled HTTP slots, 0..16 */
#define SPLC_MQTT_COMMIT_REGS_TCP             7     /* the window of a build with SPLC_TCP_ENABLE = 1 (SPLC_MQTT_COMMIT_REGS stays the V3 value) */
#define SPLC_MQTT_COMMIT_REG_ACTIVE_TCP       6     /* read-only: valid enabled TCP Client blocks, 0..TCP_BLOCKS (default 2) */
#define SPLC_MQTT_COMMIT_MAGIC                0xA5A5

/* Status (+1) and error code (+2) of the MQTT commit. The numbers are the ones the App listed in its reply
 * of 30/11/2026; they are NOT the numbers of CONFIG_STATUS at 0x9000 (2 VERIFYING, 3 READY, 4 ERROR) and the
 * error codes are NOT SPLC_ErrorCode. The commit is synchronous, so VERIFYING is never seen by a poll. */
#define SPLC_MQTT_COMMIT_STATUS_IDLE          0
#define SPLC_MQTT_COMMIT_STATUS_VERIFYING     1
#define SPLC_MQTT_COMMIT_STATUS_SUCCESS       2
#define SPLC_MQTT_COMMIT_STATUS_ERROR         3
#define SPLC_MQTT_COMMIT_ERR_NONE             0
#define SPLC_MQTT_COMMIT_ERR_TOPIC_EMPTY      1     /* an enabled publish/subscribe block has no topic */
#define SPLC_MQTT_COMMIT_ERR_BROKER_INVALID   2     /* broker or Last Will refused */
#define SPLC_MQTT_COMMIT_ERR_JSON_SYNTAX      3     /* publish template refused (bad token / syntax) */
#define SPLC_MQTT_COMMIT_ERR_TOO_LONG         4     /* publish template worst case > render buffer (default 512 bytes) */
#define SPLC_MQTT_COMMIT_ERR_RESERVED_NONZERO 5     /* a reserved subscribe register is not 0 (not in the App's list) */
#define SPLC_MQTT_COMMIT_ERR_INVALID_FIELD    6     /* any other field out of range (not in the App's list) */
#define SPLC_MQTT_COMMIT_ERR_FLASH            7     /* applied and running, but the Flash save failed (status stays SUCCESS) */
#define SPLC_MQTT_COMMIT_ERR_URL_INVALID      8     /* Url of an HTTP slot is empty or not accepted */

/* =========================================================================
 * 2. MQTT TELEMETRY BLOCK BITMASKS & ENUMS (Offset +0 in Block)
 * ========================================================================= */
#define SPLC_MQTT_CTRL_ENABLED_BIT            0x0001
#define SPLC_MQTT_CTRL_MODE_MASK              0x0006
#define SPLC_MQTT_CTRL_MODE_SHIFT             1
#define SPLC_MQTT_CTRL_QOS_MASK               0x0018
#define SPLC_MQTT_CTRL_QOS_SHIFT              3
#define SPLC_MQTT_CTRL_RETAIN_BIT             0x0020
#define SPLC_MQTT_CTRL_PAYLOAD_MASK           0x00C0
#define SPLC_MQTT_CTRL_PAYLOAD_SHIFT          6
/* Bits 8..10 of +0: what the Outbound slot is. */
#define SPLC_OUTBOUND_KIND_MASK               0x0700
#define SPLC_OUTBOUND_KIND_SHIFT              8
#define SPLC_OUTBOUND_KIND_MQTT_PUB           0
#define SPLC_OUTBOUND_KIND_HTTP_CLIENT        1

typedef enum {
    SPLC_MQTT_MODE_ON_CHANGE = 0,
    SPLC_MQTT_MODE_COV       = 1,
    SPLC_MQTT_MODE_PERIODIC  = 2
} SPLC_MqttPublishMode_t;

typedef enum {
    SPLC_MQTT_QOS_0 = 0,
    SPLC_MQTT_QOS_1 = 1,
    SPLC_MQTT_QOS_2 = 2
} SPLC_MqttQos_t;

typedef enum {
    SPLC_MQTT_PAYLOAD_COMPACT_JSON = 0,
    SPLC_MQTT_PAYLOAD_RAW_VALUE    = 1,
    SPLC_MQTT_PAYLOAD_CUSTOM       = 2
} SPLC_MqttPayloadMode_t;

typedef enum {
    SPLC_MQTT_ERR_NONE            = 0,
    SPLC_MQTT_ERR_DNS_FAIL        = 1,
    SPLC_MQTT_ERR_TCP_RESET       = 2,
    SPLC_MQTT_ERR_AUTH_FAIL       = 3,
    SPLC_MQTT_ERR_TIMEOUT         = 4
} SPLC_MqttBrokerErrorCode_t;

/* Backwards compatibility aliases */
typedef SPLC_MqttPublishMode_t  splc_mqtt_publish_mode_t;
typedef SPLC_MqttQos_t          splc_mqtt_qos_t;
typedef SPLC_MqttPayloadMode_t  splc_mqtt_payload_mode_t;

/* Struct chỉ mô tả bố cục MẶC ĐỊNH; firmware dùng offset SPLC_OFF_PUB_* (splc_config_block.h). */
#if SPLC_CFG_PUB_TAGS == 8 && SPLC_CFG_PUB_TOPIC_CHARS == 64 && SPLC_CFG_HTTP_URL_CHARS == 87
/* =========================================================================
 * 3. MQTT TELEMETRY BLOCK WIRE STRUCTURE (640 Bytes = 320 Holding Registers)
 * ========================================================================= */
typedef struct SPLC_PACKED {
    /* Offset +0: Control Flags */
    uint16_t control_flags;

    /* Offset +1: Enable Tag Index (0xFFFF = Always enabled) */
    uint16_t en_tag_index;

    /* Offset +2..3: Periodic Interval (ms), 32-bit Big-Endian (High Word first) */
    uint32_t interval_ms;

    /* Offset +4..5: COV Deadband (IEEE 754 Float32, High Word first) */
    float    deadband;

    /* Offset +6: Tag count bound to this block (1..8) */
    uint16_t tag_count;

    /* Offset +7..14: Tag Binding List (Up to 8 Tag Indices, 0xFFFF if unused) */
    uint16_t bound_tags[SPLC_MQTT_MAX_TAGS_PER_BLOCK];

    /* Offset +15: DONE_TAG_INDEX. Pulsed to 1 for one scan cycle after a successful publish (0xFFFF = not used) */
    uint16_t done_tag_index;

    /* Offset +16: ERR_TAG_INDEX. Pulsed to 1 for one scan cycle after a failed publish attempt (0xFFFF = not used) */
    uint16_t err_tag_index;

    /* Offset +17: Decimal digits of bound tag k, 2 bits each, LSB first (the App writes 0) */
    uint16_t tag_decimals;

    /* Offset +18..31: Reserved, must be 0 */
    uint16_t reserved[14];

    /* Offset +32..63: MQTT Topic (64 bytes ASCII null-padded, 2 chars/reg Big-Endian; no NUL when all 64 are used) */
    char     topic[SPLC_MQTT_MAX_TOPIC_CHARS];

    /* Offset +64..319: Custom Payload Template (512 bytes ASCII null-padded; no NUL when all 512 are used) */
    char     payload_template[SPLC_MQTT_MAX_TEMPLATE_CHARS];
} SPLC_MqttTelemetryBlock_t;

/* Backwards compatibility alias */
typedef SPLC_MqttTelemetryBlock_t splc_mqtt_telemetry_block_t;
#endif

/* =========================================================================
 * 4. MQTT BROKER CONFIGURATION BITMASKS (Offset +0 at 0x3800)
 * ========================================================================= */
#define SPLC_BROKER_CTRL_ENABLED_BIT          0x0001
#define SPLC_BROKER_CTRL_USE_TLS_BIT          0x0002
#define SPLC_BROKER_CTRL_CLEAN_SESSION_BIT    0x0004
#define SPLC_BROKER_CTRL_VERSION_MASK         0x0018
#define SPLC_BROKER_CTRL_VERSION_SHIFT        3
#define SPLC_BROKER_CTRL_USE_MTLS_BIT         0x0020   /* bit 5: mutual TLS: needs USE_TLS; client cert + key are required */
#define SPLC_BROKER_CTRL_IGNORE_HOSTNAME_BIT  0x0040   /* bit 6: skip the host name / SAN check (host decides if it can) */
#define SPLC_BROKER_CTRL_ALLOW_SELF_SIGNED_BIT 0x0080  /* bit 7: accept a self-signed server certificate (host decides if it can) */

/* =========================================================================
 * 5. MQTT BROKER CONFIGURATION WIRE STRUCTURE (192 Bytes = 96 Holding Registers)
 * ========================================================================= */
typedef struct SPLC_PACKED {
    /* Offset +0: Broker Control Flags */
    uint16_t broker_control;

    /* Offset +1: Broker Port (e.g. 1883 or 8883) */
    uint16_t broker_port;

    /* Offset +2: Keep-Alive interval (seconds, default 60) */
    uint16_t keepalive_sec;

    /* Offset +3: Reserved (Always 0x0000) */
    uint16_t reserved_0;

    /* Offset +4..35: Broker Hostname or IPv4/IPv6 (64 bytes ASCII null-padded) */
    char     broker_host[2 * SPLC_REGS(SPLC_MQTT_BROKER_HOST_MAX_CHARS)];   /* làm tròn lên thanh ghi */

    /* Offset +36..51: MQTT Client Identifier (32 bytes ASCII null-padded) */
    char     client_id[2 * SPLC_REGS(SPLC_MQTT_BROKER_CRED_MAX_CHARS)];

    /* Offset +52..67: MQTT Username (32 bytes ASCII null-padded) */
    char     username[2 * SPLC_REGS(SPLC_MQTT_BROKER_CRED_MAX_CHARS)];

    /* Offset +68..83: MQTT Password (32 bytes ASCII null-padded) */
    char     password[2 * SPLC_REGS(SPLC_MQTT_BROKER_CRED_MAX_CHARS)];

    /* Offset +84..95: Live Diagnostic & Status Reflection (Read-Only updated by MCU) */
    uint16_t status_flags;        /* +84: Bit 0: Connected, Bit 1: TLS Active, Bit 2: Auth OK */
    uint16_t connection_latency;  /* +85: Round-trip Ping in ms */
    uint32_t tx_message_count;    /* +86..87: Total telemetry messages sent (High Word first) */
    uint32_t tx_byte_count;       /* +88..89: Total payload bytes transmitted (High Word first) */
    uint16_t last_error_code;     /* +90: SPLC_MqttBrokerErrorCode_t */
    uint16_t reserved_status[5];  /* +91..95: Reserved */
} SPLC_MqttBrokerConfig_t;

/* Backwards compatibility alias */
typedef SPLC_MqttBrokerConfig_t splc_mqtt_broker_config_t;

#pragma pack(pop)

/* Compile-time static assertions for exact memory layout */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#if SPLC_MQTT_PUB_GEOM_DEFAULT
_Static_assert(sizeof(SPLC_MqttTelemetryBlock_t) == 640, "SPLC_MqttTelemetryBlock_t must be 640 bytes (320 regs)");
_Static_assert(sizeof(SPLC_MqttTelemetryBlock_t) == SPLC_MQTT_BYTES_PER_BLOCK, "block size out of sync with SPLC_MQTT_BYTES_PER_BLOCK");
_Static_assert(offsetof(SPLC_MqttTelemetryBlock_t, bound_tags) == 2U * SPLC_OFF_PUB_TAGS, "bound_tags: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttTelemetryBlock_t, done_tag_index) == 2U * SPLC_OFF_PUB_DONE, "done_tag_index: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttTelemetryBlock_t, err_tag_index) == 2U * SPLC_OFF_PUB_ERROR, "err_tag_index: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttTelemetryBlock_t, tag_decimals) == 2U * SPLC_OFF_PUB_DECIMALS, "tag_decimals: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttTelemetryBlock_t, topic) == 2U * SPLC_OFF_PUB_TOPIC, "topic: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttTelemetryBlock_t, payload_template) == 2U * SPLC_OFF_PUB_TEMPLATE, "payload_template: cong thuc khac struct");
#endif
_Static_assert(SPLC_CFG_PUB_TAGS >= 1 && SPLC_CFG_PUB_TAGS <= 99, "Pub/HTTP: 1..99 tag ({valK} toi da 2 chu so)");
_Static_assert(sizeof(SPLC_MqttBrokerConfig_t) == 2 * SPLC_BK_REGS, "SPLC_MqttBrokerConfig_t: kich thuoc cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttBrokerConfig_t, broker_host)  == 2U * SPLC_OFF_BK_HOST,      "broker_host: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttBrokerConfig_t, client_id)    == 2U * SPLC_OFF_BK_CLIENT_ID, "client_id: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttBrokerConfig_t, username)     == 2U * SPLC_OFF_BK_USERNAME,  "username: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttBrokerConfig_t, password)     == 2U * SPLC_OFF_BK_PASSWORD,  "password: cong thuc khac struct");
_Static_assert(offsetof(SPLC_MqttBrokerConfig_t, status_flags) == 2U * SPLC_OFF_BK_STATUS,    "status_flags: cong thuc khac struct");
#if SPLC_MQTT_CLUSTER_DEFAULT
_Static_assert(sizeof(SPLC_MqttBrokerConfig_t) == 192 && SPLC_MQTT_WILL_REGS == 32 && SPLC_OFF_CL_TLS == 128,
               "cum Broker/Will mac dinh phai bang V3: 192 byte, Will 32 thanh ghi, TLS o +128");
#endif
_Static_assert(SPLC_MQTT_PUB_HEADER_BYTES + SPLC_MQTT_MAX_TEMPLATE_CHARS == SPLC_MQTT_BYTES_PER_BLOCK, "header + template = block");
_Static_assert(SPLC_MQTT_PUB_TEMPLATE_REGS * 2 == SPLC_MQTT_MAX_TEMPLATE_CHARS, "template regs vs chars");
/* The map is contiguous from 0x2000 to 0x387F and every window starts where the previous one ends. */
_Static_assert(SPLC_MODBUS_REG_MQTT_PUB_BASE + SPLC_MQTT_PUB_REGS <= SPLC_MODBUS_REG_MQTT_SUB_BASE, "pub window ends at 0x33FF");
_Static_assert(SPLC_MODBUS_REG_MQTT_SUB_BASE + SPLC_MQTT_SUB_REGS == SPLC_MODBUS_REG_MQTT_BROKER_BASE, "sub window ends at 0x37FF");
_Static_assert(SPLC_MODBUS_REG_MQTT_BROKER_BASE + SPLC_MQTT_BROKER_CONFIG_REGS == SPLC_MODBUS_REG_MQTT_WILL_BASE, "broker ends at 0x385F");
_Static_assert(SPLC_MODBUS_REG_MQTT_WILL_BASE + SPLC_MQTT_WILL_REGS == SPLC_MODBUS_REG_MQTT_TLS_BASE, "will ends at 0x387F");
_Static_assert(SPLC_MODBUS_REG_MQTT_TLS_BASE == SPLC_MODBUS_REG_MQTT_BROKER_BASE + SPLC_OFF_CL_TLS, "TLS starts at the cluster offset");
_Static_assert(SPLC_MODBUS_REG_MQTT_TLS_BASE + SPLC_MQTT_TLS_READ_REGS <= SPLC_MODBUS_REG_MQTT_BROKER_BASE + SPLC_OFF_CL_COMMIT, "TLS read window ends before the commit window");
#if SPLC_MQTT_CLUSTER_DEFAULT
_Static_assert(SPLC_MODBUS_REG_MQTT_TLS_BASE + SPLC_MQTT_TLS_READ_REGS == SPLC_MODBUS_REG_MQTT_BROKER_BASE + 0xC7, "TLS ends at broker +0xC6");
#endif
_Static_assert(SPLC_MQTT_SUB_USED_REGS == 8 + SPLC_MQTT_SUB_TOPIC_REGS + SPLC_MQTT_SUB_MAX_PINS * SPLC_MQTT_SUB_PIN_REGS,
               "sub block: 8 header regs + topic + pin x PIN_REGS");
_Static_assert(SPLC_MQTT_SUB_PIN_REGS == 4 + SPLC_MQTT_SUB_KEY_REGS, "pin: tag, type, default x2, key");
_Static_assert(SPLC_MQTT_SUB_KEY_REGS == (SPLC_MQTT_SUB_KEY_CHARS + 1) / 2, "key chars vs regs");
_Static_assert(SPLC_MQTT_SUB_KEY_CHARS >= 1 && SPLC_MQTT_SUB_TOPIC_CHARS >= 1, "Sub: topic va key >= 1 ky tu");
_Static_assert(SPLC_MQTT_SUB_MAX_PINS >= 1, "Sub: so pin >= 1");
_Static_assert(SPLC_MQTT_SUB_BLOCKS >= 1 && SPLC_MQTT_SUB_BLOCKS <= 8, "Sub: mat na nhap 8 bit, toi da 8 khoi");
_Static_assert(SPLC_MQTT_SUB_RESERVED_REGS >= 0, "Sub: stride nho hon so thanh ghi dung");
#if SPLC_CFG_SUB_BLOCKS == 8 && SPLC_CFG_SUB_PINS == 4 && SPLC_CFG_SUB_TOPIC_CHARS == 32 && SPLC_CFG_SUB_KEY_CHARS == 24
_Static_assert(SPLC_MQTT_SUB_BLOCK_REGS == 128 && SPLC_MQTT_SUB_USED_REGS == 88 && SPLC_MQTT_SUB_RESERVED_REGS == 40 &&
               SPLC_MQTT_SUB_REGS == 1024 && SPLC_MQTT_SUB_TOPIC_REGS == 16 && SPLC_MQTT_SUB_PIN_REGS == 16 &&
               SPLC_MQTT_SUB_KEY_REGS == 12, "Sub mac dinh phai bang gia tri cu (V3)");
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* SPLC_MQTT_WIRE_H */