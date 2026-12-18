/**
 * @file splc_tcp_wire.h
 * @brief SimplePLC Wire Profile - TCP Client blocks (Modbus register map, default 0x3C00..0x3D9F)
 *
 * Source of truth: the table the App team fixed on 15/12/2026 (docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md,
 * section 8). Strings are ASCII, two characters per register, first character in the HIGH byte.
 * The firmware reads REGISTER by REGISTER and never overlays the struct below on wire bytes; the struct
 * exists to pin the layout with _Static_asserts (size and every offset).
 *
 *   defaults: block 0 = 0x3C00..0x3CCF (208 registers, stride 0xD0), block 1 = 0x3CD0..0x3D9F
 */
#ifndef SPLC_TCP_WIRE_H
#define SPLC_TCP_WIRE_H

#include <stddef.h>
#include <stdint.h>

#include "splc_opt.h"            /* SPLC_BOARD_PROFILE_H may come from splcopts.h */
#include "splc_config_block.h"

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__) || defined(__clang__)
  #define SPLC_TCP_PACKED __attribute__((packed))
#else
  #define SPLC_TCP_PACKED
#endif

/* Số lượng, offset, stride dẫn xuất từ tham số của board (splc_config_block.h, mục 4.7). Mặc định:
 * 2 khối, 8 tag, stride 208. Địa chỉ đầu: theo chuỗi khi có board profile, không thì 0x3C00. */
#ifdef SPLC_BOARD_PROFILE_H
#define SPLC_MODBUS_REG_TCP_BASE        SPLC_BASE_TCP_CLIENT
#else
#define SPLC_MODBUS_REG_TCP_BASE        0x3C00
#endif
#define SPLC_TCP_BLOCKS                 SPLC_CFG_TCP_BLOCKS
#define SPLC_TCP_BLOCK_REGS             SPLC_TCP_STRIDE_CALC
#define SPLC_TCP_REGS                   (SPLC_TCP_BLOCKS * SPLC_TCP_BLOCK_REGS)
#define SPLC_TCP_TAG_NONE               0xFFFF                                /* "not used" for a tag index */

/* Register offsets inside a block. */
#define SPLC_TCP_OFF_CONTROL            0
#define SPLC_TCP_OFF_REMOTE_PORT        1
#define SPLC_TCP_OFF_RECONNECT_DELAY    2    /* seconds */
#define SPLC_TCP_OFF_HEARTBEAT_INTERVAL 3    /* seconds */
#define SPLC_TCP_OFF_INTERVAL           4    /* seconds */
#define SPLC_TCP_OFF_TRIG_TAG           5
#define SPLC_TCP_OFF_CONN_TAG           6
#define SPLC_TCP_OFF_BUSY_TAG           7
#define SPLC_TCP_OFF_DONE_TAG           8
#define SPLC_TCP_OFF_ERROR_TAG          9
#define SPLC_TCP_OFF_TAG_COUNT          10   /* 0..SPLC_TCP_MAX_TAGS */
#define SPLC_TCP_OFF_TAG_INDICES        SPLC_OFF_TCP_TAGS  /* tag_count = 0 -> every entry = 0xFFFF */
#define SPLC_TCP_MAX_TAGS               SPLC_CFG_TCP_TAGS
#define SPLC_TCP_OFF_RESERVED0          SPLC_OFF_TCP_RESERVED0   /* 1 register, must be 0 */
#define SPLC_TCP_OFF_REMOTE_HOST        SPLC_OFF_TCP_HOST
#define SPLC_TCP_HOST_CHARS             SPLC_CFG_TCP_HOST_CHARS
#define SPLC_TCP_HOST_REGS              SPLC_REGS_FOR_CHARS(SPLC_TCP_HOST_CHARS)
#define SPLC_TCP_OFF_HEARTBEAT          SPLC_OFF_TCP_HEARTBEAT
#define SPLC_TCP_HEARTBEAT_CHARS        SPLC_CFG_TCP_HB_CHARS
#define SPLC_TCP_HEARTBEAT_REGS         SPLC_REGS_FOR_CHARS(SPLC_TCP_HEARTBEAT_CHARS)
#define SPLC_TCP_OFF_REGISTRATION       SPLC_OFF_TCP_REGISTRATION
#define SPLC_TCP_REGISTRATION_CHARS     SPLC_CFG_TCP_REG_CHARS
#define SPLC_TCP_REGISTRATION_REGS      SPLC_REGS_FOR_CHARS(SPLC_TCP_REGISTRATION_CHARS)
#define SPLC_TCP_OFF_RESERVED1          SPLC_OFF_TCP_RESERVED1   /* must be 0 */
#define SPLC_TCP_RESERVED1_REGS         4
#define SPLC_TCP_OFF_TEMPLATE           SPLC_OFF_TCP_TEMPLATE
#define SPLC_TCP_TEMPLATE_CHARS         SPLC_CFG_TCP_TMPL_CHARS
#define SPLC_TCP_TEMPLATE_REGS          SPLC_REGS_FOR_CHARS(SPLC_TCP_TEMPLATE_CHARS)

/* ControlFlags (+0). */
#define SPLC_TCP_CTRL_ENABLE_BIT        0x0001
#define SPLC_TCP_CTRL_TRIGGER_BIT       0x0002   /* [CHƯA XÁC MINH] meaning of the value: 0 = Event, 1 = Cyclic is assumed from the App's "Event/Cyclic" order */
#define SPLC_TCP_CTRL_REG_MASK          0x000C   /* bits 2..3: Registration */
#define SPLC_TCP_CTRL_REG_SHIFT         2
#define SPLC_TCP_REG_NONE               0
#define SPLC_TCP_REG_ON_CONNECT         1        /* 2 and 3 are not defined */
#define SPLC_TCP_CTRL_PAYLOAD_MASK      0x0030   /* bits 4..5: PayloadMode, only code 2 (Custom) exists */
#define SPLC_TCP_CTRL_PAYLOAD_SHIFT     4
#define SPLC_TCP_PAYLOAD_CUSTOM         2
#define SPLC_TCP_CTRL_RESERVED_MASK     0xFFC0   /* bits 6..15 must be 0 */

#pragma pack(push, 1)
typedef struct SPLC_TCP_PACKED {
    uint16_t control_flags;
    uint16_t remote_port;
    uint16_t reconnect_delay_sec;
    uint16_t heartbeat_interval_sec;
    uint16_t interval_sec;
    uint16_t trig_tag;
    uint16_t conn_tag;
    uint16_t busy_tag;
    uint16_t done_tag;
    uint16_t error_tag;
    uint16_t tag_count;
    uint16_t tag_indices[SPLC_TCP_MAX_TAGS];
    uint16_t reserved0;
    uint16_t remote_host[SPLC_TCP_HOST_REGS];
    uint16_t heartbeat_payload[SPLC_TCP_HEARTBEAT_REGS];
    uint16_t registration_payload[SPLC_TCP_REGISTRATION_REGS];
    uint16_t reserved1[SPLC_TCP_RESERVED1_REGS];
    uint16_t custom_template[SPLC_TCP_TEMPLATE_REGS];
} SPLC_TcpClientBlock_t;
#pragma pack(pop)

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(SPLC_TcpClientBlock_t) == SPLC_TCP_BLOCK_REGS * 2, "TCP block struct = stride");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, remote_port) == 2U * SPLC_TCP_OFF_REMOTE_PORT, "remote_port at +1");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, interval_sec) == 2U * SPLC_TCP_OFF_INTERVAL, "interval_sec at +4");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, trig_tag) == 2U * SPLC_TCP_OFF_TRIG_TAG, "trig_tag at +5");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, tag_count) == 2U * SPLC_TCP_OFF_TAG_COUNT, "tag_count at +10");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, tag_indices) == 2U * SPLC_TCP_OFF_TAG_INDICES, "tag_indices at +11");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, reserved0) == 2U * SPLC_TCP_OFF_RESERVED0, "reserved0 at +19");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, remote_host) == 2U * SPLC_TCP_OFF_REMOTE_HOST, "remote_host at +20");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, heartbeat_payload) == 2U * SPLC_TCP_OFF_HEARTBEAT, "heartbeat at +52");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, registration_payload) == 2U * SPLC_TCP_OFF_REGISTRATION, "registration at +60");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, reserved1) == 2U * SPLC_TCP_OFF_RESERVED1, "reserved1 at +76");
_Static_assert(offsetof(SPLC_TcpClientBlock_t, custom_template) == 2U * SPLC_TCP_OFF_TEMPLATE, "template at +80");
_Static_assert(SPLC_TCP_MAX_TAGS >= 1 && SPLC_TCP_MAX_TAGS <= 99, "TCP: 1..99 tag ({valK} toi da 2 chu so)");
#if SPLC_CFG_TCP_TAGS == 8 && SPLC_CFG_TCP_HOST_CHARS == 63 && SPLC_CFG_TCP_HB_CHARS == 15 && \
    SPLC_CFG_TCP_REG_CHARS == 31 && SPLC_CFG_TCP_TMPL_CHARS == 255
/* Tham số mặc định: đúng từng offset của struct cũ. */
_Static_assert(SPLC_TCP_OFF_TAG_INDICES == 11 && SPLC_TCP_OFF_RESERVED0 == 19 && SPLC_TCP_OFF_REMOTE_HOST == 20
               && SPLC_TCP_OFF_HEARTBEAT == 52 && SPLC_TCP_OFF_REGISTRATION == 60 && SPLC_TCP_OFF_RESERVED1 == 76
               && SPLC_TCP_OFF_TEMPLATE == 80 && SPLC_TCP_BLOCK_REGS == 208, "bo cuc TCP mac dinh bi doi");
#endif
#endif

#ifdef __cplusplus
}
#endif

#endif /* SPLC_TCP_WIRE_H */