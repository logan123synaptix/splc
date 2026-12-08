/* Host check of the flash layout macros (no ARM build). Run via test_flash_layout_host.py. */
#include <stdio.h>
#include <stdint.h>
#include "splc_flash_define.h"
#include "98-splc_secure_wire.h"

#ifndef __cplusplus
_Static_assert(SPLC_FLASH_SECURITY_BLOCK_SIZE == SPLC_FLASH_PART_SIZE,
               "security block size differs between splc_flash_define.h and 98-splc_secure_wire.h");
#endif

#define P(name, v) printf("%s %08lX\n", name, (unsigned long)(v))
int main(void)
{
    P("RULE",      SPLC_FLASH_RULE_TABLE_ADDR);
    P("PAYLOAD",   SPLC_FLASH_PAYLOAD_ADDR);
    P("RETAIN",    SPLC_FLASH_RETAIN_BASE_ADDR);
    P("RETAIN_BK", SPLC_FLASH_RETAIN_BACKUP_ADDR);
    P("CERT",      SPLC_FLASH_CERT_ADDR);
    P("CONFIG",    SPLC_FLASH_CONFIG_ADDR);
    P("DATA_LOW",  SPLC_FLASH_DATA_LOW_ADDR);
    P("SECURITY",  SPLC_FLASH_SECURITY_ADDR);
    P("FW_LIMIT",  SPLC_FLASH_FIRMWARE_LIMIT_ADDR);
    return 0;
}