/**
 * @file splc_tcp_wire.h
 * @brief SimplePLC Wire Profile - TCP Client blocks (Modbus register map, 0x3C00..0x3D9F)
 *
 * Source of truth: the table the App team fixed on 15/12/2026 (docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md,
 * section 8). Strings are ASCII, two characters per register, first character in the HIGH byte.
 * The firmware reads REGISTER by REGISTER and never overlays the struct below on wire bytes; the struct
 * exists to pin the layout with _Static_asserts (size and every offset).
 *
 *   0x3C00..0x3CCF  block 0   (208 registers, stride 0xD0)
 *   0x3CD0..0x3D9F  block 1
 */
#ifndef SPLC_TCP_WIRE_H
#define SPLC_TCP_WIRE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(__GNUC__) || defined(__clang__)
  #define SPLC_TCP_PACKED __attribute__((packed))
#else
  #define SPLC_TCP_PACKED
#endif

#define SPLC_MODBUS_REG_TCP_BASE        0x3C00
#define SPLC_TCP_BLOCKS                 2
#define SPLC_TCP_BLOCK_REGS             208                                   /* stride 0xD0 */
#define SPLC_TCP_REGS                   (SPLC_TCP_BLOCKS * SPLC_TCP_BLOCK_REGS) /* 416 = 0x1A0 */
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
#define SPLC_TCP_OFF_TAG_COUNT          10   /* 0..8 */
#define SPLC_TCP_OFF_TAG_INDICES        11   /* 8 registers; tag_count = 0 -> all 8 = 0xFFFF */
#define SPLC_TCP_MAX_TAGS               8
#define SPLC_TCP_OFF_RESERVED0          19   /* 1 register, must be 0 */
#define SPLC_TCP_OFF_REMOTE_HOST        20
#define SPLC_TCP_HOST_REGS              32   /* 63 characters + NUL */
#define SPLC_TCP_HOST_CHARS             63
#define SPLC_TCP_OFF_HEARTBEAT          52
#define SPLC_TCP_HEARTBEAT_REGS         8    /* 15 characters + NUL */
#define SPLC_TCP_HEARTBEAT_CHARS        15
#define SPLC_TCP_OFF_REGISTRATION       60
#define SPLC_TCP_REGISTRATION_REGS      16   /* 31 characters + NUL */
#define SPLC_TCP_REGISTRATION_CHARS     31
#define SPLC_TCP_OFF_RESERVED1          76   /* 4 registers, must be 0 */
#define SPLC_TCP_RESERVED1_REGS         4
#define SPLC_TCP_OFF_TEMPLATE           80
#define SPLC_TCP_TEMPLATE_REGS          128  /* 255 characters + NUL */
#define SPLC_TCP_TEMPLATE_CHARS         255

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
    uint16_t control_flags;                                   /* +0 */
    uint16_t remote_port;                                     /* +1 */
    uint16_t reconnect_delay_sec;                             /* +2 */
    uint16_t heartbeat_interval_sec;                          /* +3 */
    uint16_t interval_sec;                                    /* +4 */
    uint16_t trig_tag;                                        /* +5 */
    uint16_t conn_tag;                                        /* +6 */
    uint16_t busy_tag;                                        /* +7 */
    uint16_t done_tag;                                        /* +8 */
    uint16_t error_tag;                                       /* +9 */
    uint16_t tag_count;                                       /* +10 */
    uint16_t tag_indices[SPLC_TCP_MAX_TAGS];                  /* +11..+18 */
    uint16_t reserved0;                                       /* +19 */
    uint16_t remote_host[SPLC_TCP_HOST_REGS];                 /* +20..+51 */
    uint16_t heartbeat_payload[SPLC_TCP_HEARTBEAT_REGS];      /* +52..+59 */
    uint16_t registration_payload[SPLC_TCP_REGISTRATION_REGS];/* +60..+75 */
    uint16_t reserved1[SPLC_TCP_RESERVED1_REGS];              /* +76..+79 */
    uint16_t custom_template[SPLC_TCP_TEMPLATE_REGS];         /* +80..+207 */
} SPLC_TcpClientBlock_t;
#pragma pack(pop)

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(SPLC_TcpClientBlock_t) == SPLC_TCP_BLOCK_REGS * 2, "TCP block = 208 registers = 416 bytes");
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
_Static_assert(SPLC_TCP_HOST_REGS * 2 == SPLC_TCP_HOST_CHARS + 1, "host: 63 characters + NUL");
_Static_assert(SPLC_TCP_HEARTBEAT_REGS * 2 == SPLC_TCP_HEARTBEAT_CHARS + 1, "heartbeat: 15 characters + NUL");
_Static_assert(SPLC_TCP_REGISTRATION_REGS * 2 == SPLC_TCP_REGISTRATION_CHARS + 1, "registration: 31 characters + NUL");
_Static_assert(SPLC_TCP_TEMPLATE_REGS * 2 == SPLC_TCP_TEMPLATE_CHARS + 1, "template: 255 characters + NUL");
_Static_assert(SPLC_TCP_REGS == 416 && SPLC_MODBUS_REG_TCP_BASE + SPLC_TCP_REGS - 1 == 0x3D9F, "map = 0x3C00..0x3D9F");
#endif

#ifdef __cplusplus
}
#endif

#endif /* SPLC_TCP_WIRE_H */