#include "plc_secure_block.h"
#include <string.h>

#define OFF(field)  offsetof(SPLC_FlashSecurityPartition_t, field)

uint32_t plc_secure_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFUL;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320UL & (0UL - (crc & 1UL)));
        }
    }
    return crc ^ 0xFFFFFFFFUL;
}

static uint32_t load_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

plc_secure_block_t plc_secure_block_check(const uint8_t *block, const uint8_t *uid)
{
    plc_secure_block_t r = { PLC_SECURE_BLOCK_FAILSAFE, 0U, NULL, NULL };

    if (block == NULL || uid == NULL) {
        return r;
    }

    size_t i = 0;
    while (i < SPLC_FLASH_PART_SIZE && block[i] == 0xFFU) {
        i++;
    }
    if (i == SPLC_FLASH_PART_SIZE) {
        r.state = PLC_SECURE_BLOCK_UNPROVISIONED;
        return r;
    }

    if (load_le32(block + OFF(magic_provisioned)) != SPLC_FLASH_PART_MAGIC ||
        load_le32(block + OFF(crc32)) != plc_secure_crc32(block, OFF(crc32)) ||
        memcmp(block + OFF(device_cert) + offsetof(SPLC_DeviceCert_t, uid_96bit),
               uid, SPLC_UID_SIZE) != 0) {
        return r;
    }

    r.state = PLC_SECURE_BLOCK_VALID;
    /* The ICD defines 0x01 = strict; any other non-zero value is also taken as strict. */
    r.strict = (block[OFF(strict_security_enforced)] != 0U) ? 1U : 0U;
    r.device_privkey = block + OFF(device_privkey);
    r.device_cert = block + OFF(device_cert);
    return r;
}