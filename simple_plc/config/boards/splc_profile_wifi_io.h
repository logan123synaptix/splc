/* Board profile wifi-io (V4). Số lượng và RSV cho ra đúng địa chỉ V3. */
#ifndef SPLC_PROFILE_WIFI_IO_H
#define SPLC_PROFILE_WIFI_IO_H

/* WireProfile báo ra: giữ 3 tới khi App xác nhận profile 4 (mục 5.7, đề xuất). */
#ifndef SPLC_CFG_WIRE_PROFILE
#define SPLC_CFG_WIRE_PROFILE     3
#endif

#ifndef SPLC_CFG_CHAIN_START
#define SPLC_CFG_CHAIN_START      0x0100
#endif
#ifndef SPLC_CFG_RULES
#define SPLC_CFG_RULES            100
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
#ifndef SPLC_CFG_HDR_CHARS
#define SPLC_CFG_HDR_CHARS        95
#endif
#ifndef SPLC_CFG_TCP_BLOCKS
#define SPLC_CFG_TCP_BLOCKS       2
#endif
#ifndef SPLC_CFG_TCP_TAGS
#define SPLC_CFG_TCP_TAGS         8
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

#ifndef SPLC_RSV_RULE
#define SPLC_RSV_RULE             0x300
#endif
#define SPLC_RSV_COUNTER          0x400
#define SPLC_RSV_PORT_TABLE       0x200
#define SPLC_RSV_ZIGBEE           0x800
#define SPLC_RSV_TCP_CLIENT       0x5200

#endif