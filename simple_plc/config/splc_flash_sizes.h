/* Size of each section of the Flash config record, derived from the board parameters by formula (D1).
 *
 * Macros only, no HAL/platform dependency, so it can be tested on a host. splc_flash_define.h takes
 * the SPLC_CONFIG_FLASH_*_SIZE values from here; plc_config_flash.c cross-checks each one against the
 * *_FLASH_SIZE macro of the service itself (a second, independent source), so a mismatch on either
 * side fails the build.
 *
 * Default values (wifi-io, equal to V3): MB 640, MBW 512, TYPES 128, ZIGBEE 64, WILL 64, WIFI 114,
 * BROKER 192, PAYREF 8, OUTBOUND 2056, SUB 1408, HEADERS 1536, TCP 832. The record format is unchanged. */
#ifndef SPLC_FLASH_SIZES_H
#define SPLC_FLASH_SIZES_H

#include "splc_config_block.h"

/* MB_READ: blocks x stride + RS-485 port table (ports x 16 registers); 2 bytes per register */
#define SPLC_FSZ_MB        (2U * ((unsigned)SPLC_CFG_MB_READ_BLOCKS * (unsigned)SPLC_STRIDE_MB_READ + \
                                  (unsigned)SPLC_CFG_PORTS * (unsigned)SPLC_STRIDE_PORT_TABLE))
#define SPLC_FSZ_MBW       (2U * (unsigned)SPLC_CFG_MB_WRITE_BLOCKS * (unsigned)SPLC_STRIDE_MB_WRITE)
#define SPLC_FSZ_TYPES     128U   /* one byte per tag (not a parameter yet) */
#define SPLC_FSZ_ZIGBEE    64U    /* 32 registers 0x1700..0x171F (not a parameter yet) */
#define SPLC_FSZ_WILL      (2U * (unsigned)SPLC_WL_REGS)
#define SPLC_FSZ_WIFI      (2U * (unsigned)SPLC_STRIDE_WIFI)
#define SPLC_FSZ_BROKER    (2U * (unsigned)SPLC_BK_REGS)
#define SPLC_FSZ_PAYREF    8U     /* payload_seq 4 B + payload_crc32 4 B */
/* Outbound: PAYREF + the header part of every Pub/HTTP slot (without the template, which lives in the Payload sector) */
#define SPLC_FSZ_OUTBOUND  (SPLC_FSZ_PAYREF + 2U * (unsigned)SPLC_CFG_PUB_SLOTS * (unsigned)SPLC_PUB_HEADER_REGS)
/* Sub: only the used part of each block (not the reserve up to the stride) */
#define SPLC_FSZ_SUB       (2U * (unsigned)SPLC_CFG_SUB_BLOCKS * (unsigned)SPLC_SUB_USED_REGS)
#define SPLC_FSZ_HEADERS   (2U * (unsigned)SPLC_CFG_HDR_SLOTS * (unsigned)SPLC_STRIDE_HEADERS)
#define SPLC_FSZ_FB        (8U * (SPLC_CFG_TIMER_BLOCKS + SPLC_CFG_COUNTER_BLOCKS))     /* Timer + Counter records, 8 B each (default 128) */
#define SPLC_FSZ_FB_V1     (6U * SPLC_CFG_TIMER_BLOCKS + 8U * SPLC_CFG_COUNTER_BLOCKS)   /* legacy image: Timer 6 B (default 112) */
#define SPLC_FSZ_PULSE    (2U * (unsigned)SPLC_CFG_PULSE_BLOCKS * (unsigned)SPLC_STRIDE_PULSE)   /* PULSE blocks, 16 registers each (default 256) */
#define SPLC_FSZ_TCP       (2U * (unsigned)SPLC_CFG_TCP_BLOCKS * (unsigned)SPLC_TCP_STRIDE_CALC)

/* One-section scratch buffer of plc_config_flash.c: the largest section, rounded up to 16 bytes (one quad-word), floor 2048 (V3). */
#define SPLC_FSZ_MAX3(a, b, c)   SPLC_MAX2(SPLC_MAX2((a), (b)), (c))
#define SPLC_FSZ_LARGEST                                                                                      \
    SPLC_FSZ_MAX3(SPLC_FSZ_MAX3(SPLC_FSZ_MB, SPLC_FSZ_MBW, SPLC_FSZ_TYPES),                                   \
                  SPLC_FSZ_MAX3(SPLC_FSZ_ZIGBEE, SPLC_FSZ_WILL, SPLC_FSZ_WIFI),                               \
                  SPLC_FSZ_MAX3(SPLC_FSZ_BROKER, SPLC_FSZ_OUTBOUND - SPLC_FSZ_PAYREF,                         \
                                SPLC_FSZ_MAX3(SPLC_FSZ_SUB, SPLC_FSZ_HEADERS, SPLC_FSZ_TCP)))
#define SPLC_FSZ_SCRATCH   ((SPLC_MAX2(SPLC_FSZ_LARGEST, 2048U) + 15U) / 16U * 16U)

#endif /* SPLC_FLASH_SIZES_H */