#ifndef PLC_TCP_CLIENT_H
#define PLC_TCP_CLIENT_H

/*
 * plc_tcp_client.h - Layer 3 (PLC Application Services)
 *
 * TCP Client blocks: 2 persistent connections the host keeps open (Registration, Heartbeat, Cyclic or
 * Event payload from a template). Layout: splc_tcp_wire.h and docs/firmware/SPLC_LAYOUT_TCP_CLIENT.md.
 * Like plc_mqtt_sub it only holds the LOGIC and the data: there is no network client in this library.
 *
 * STEP 2 of the TCP work (this file): the RUNNING blocks, the Config-record image (export / import)
 * and the validation that import needs. NOT here yet (step 3): the Modbus window 0x3C00..0x3D9F, the
 * draft / COMMIT path, Active Count, clear, capability, splc_tcp_register().
 *
 * Config image (Config section bit SPLC_CONFIG_FLASH_BIT_TCP = 0x0400): both blocks, all 208
 * registers of each, big-endian, block 0 then block 1 = PLC_TCP_FLASH_SIZE (832) bytes.
 *
 * Compiled only with SPLC_TCP_ENABLE = 1 (needs SPLC_MQTT_ENABLE = 1: the commit window lives in
 * plc_mqtt), so a build with it 0 keeps its exact baseline size.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "splc_opt.h"

#if SPLC_TCP_ENABLE

#include "splc_tcp_wire.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PLC_TCP_BASE         ((unsigned)SPLC_MODBUS_REG_TCP_BASE)   /* 0x3C00 */
#define PLC_TCP_BLOCKS       ((unsigned)SPLC_TCP_BLOCKS)            /* 2 */
#define PLC_TCP_BLOCK_REGS   ((unsigned)SPLC_TCP_BLOCK_REGS)        /* 208, stride 0xD0 */
#define PLC_TCP_REGS         ((unsigned)SPLC_TCP_REGS)              /* 416 */
#define PLC_TCP_FLASH_SIZE   (PLC_TCP_BLOCKS * PLC_TCP_BLOCK_REGS * 2U) /* 832 */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(PLC_TCP_FLASH_SIZE == 832U, "TCP Flash image is 2 x 208 x 2 = 832 bytes");
#endif

/* Boot: both blocks disabled (all registers 0). Call once, before plc_rule_flash_load(). */
void plc_tcp_client_init(void);

/* FC03 of `quantity` registers at `offset` (0..415): the RUNNING blocks. Returns false (and writes
 * nothing) when the request runs past offset 415. */
bool plc_tcp_client_read(uint16_t offset, uint16_t quantity, uint16_t *registers_out);

/* Flash image: PLC_TCP_FLASH_SIZE bytes, all registers of the RUNNING blocks, big-endian. */
void plc_tcp_client_export(uint8_t *out);

/* Load an image written by plc_tcp_client_export(). Both blocks are checked with the COMMIT rules; if
 * either fails NOTHING is applied and false is returned. */
bool plc_tcp_client_import(const uint8_t *in);

/* Why the last validation refused (SPLC_MQTT_COMMIT_ERR_*, 0 = it did not). */
uint8_t plc_tcp_client_last_error(void);

#ifdef __cplusplus
}
#endif

#endif /* SPLC_TCP_ENABLE */

#endif /* PLC_TCP_CLIENT_H */