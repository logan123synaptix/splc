/* The 256-byte factory security block (SPLC-SPEC-SECURITY-001 section 6.2).
 * Hardware-free: the caller passes the block and the chip UID. */
#ifndef PLC_SECURE_BLOCK_H
#define PLC_SECURE_BLOCK_H

#include <stddef.h>
#include <stdint.h>
#include "splc_secure_wire.h"

typedef enum {
    PLC_SECURE_BLOCK_FAILSAFE = 0,   /* damaged or foreign: refuse Modbus (0 = safe default) */
    PLC_SECURE_BLOCK_UNPROVISIONED,  /* all 0xFF: plain Modbus */
    PLC_SECURE_BLOCK_VALID
} plc_secure_block_state_t;

typedef struct {
    plc_secure_block_state_t state;
    uint8_t strict;                  /* meaningful when VALID */
    /* Both point INTO the caller's block (no copy of the private key);
     * NULL unless VALID. */
    const uint8_t *device_privkey;   /* SPLC_PRIVKEY_SIZE bytes */
    const uint8_t *device_cert;      /* sizeof(SPLC_DeviceCert_t) bytes */
} plc_secure_block_t;

/* CRC-32/ISO-HDLC (reflected 0xEDB88320, init and xorout 0xFFFFFFFF). */
uint32_t plc_secure_crc32(const uint8_t *data, size_t len);

/* block: SPLC_FLASH_PART_SIZE bytes. uid: SPLC_UID_SIZE bytes, in the byte
 * order they are read from UID_BASE. A NULL argument gives FAILSAFE. */
plc_secure_block_t plc_secure_block_check(const uint8_t *block, const uint8_t *uid);

#endif