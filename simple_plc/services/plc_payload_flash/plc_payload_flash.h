#ifndef PLC_PAYLOAD_FLASH_H
#define PLC_PAYLOAD_FLASH_H

/*
 * plc_payload_flash.h - Layer 3 (PLC Application Services)
 *
 * The Payload sector, flash layout v2.2: the outbound slots (MQTT publish or HTTP) x TMPL_BYTES (default 16 x 512 B = 8192 B),
 * registers +64..+319 of each slot. Raw data: NO header. Its generation number (payload_seq) and its
 * CRC-32/ISO-HDLC (payload_crc32) live in the Outbound section of the Config record.
 *
 * Order of a Deploy: Payload (only if it changed), Rule, Config. A power cut anywhere before Config is
 * written leaves a Payload whose CRC-32 does not match the old Config: load() says MISSING and the
 * caller keeps every outbound slot disabled until the next Deploy (no backup copy).
 * payload_seq = 0 means "the whole image is zero" (default 8192 bytes): nothing is read or written.
 */

#include <stdint.h>
#include <stdbool.h>
#include "splc_config_block.h"

#ifdef __cplusplus
extern "C" {
#endif

/* One image = every slot's template registers: slots x TMPL_BYTES (default 16 x 512 = 8192 B). It must fit
 * the Payload region (SPLC_FLASH_STORE_PAYLOAD_NUM sectors); plc_payload_flash.c asserts that. */
#define PLC_PAYLOAD_FLASH_IMAGE_SIZE    ((uint32_t)SPLC_CFG_PUB_SLOTS * (uint32_t)SPLC_CFG_TMPL_BYTES)

typedef enum {
    PLC_PAYLOAD_LOAD_OK = 0,   /* image_out holds the stored image */
    PLC_PAYLOAD_LOAD_EMPTY,    /* want_seq == 0: every slot is empty, image_out untouched */
    PLC_PAYLOAD_LOAD_MISSING   /* the sector does not match want_crc: image_out must not be used */
} plc_payload_load_t;

/* Makes sure Flash holds `image` (PLC_PAYLOAD_FLASH_IMAGE_SIZE bytes).
 * prev_seq = payload_seq of the Config record currently in Flash (0 if none).
 *   - image all zero        -> *seq_out = 0, *crc_out = 0, nothing is written
 *   - Flash already equal   -> nothing is written; *seq_out = prev_seq (1 if prev_seq is 0)
 *   - otherwise             -> erase, write, verify; *seq_out = prev_seq + 1 (never 0)
 * Returns false when the write did not verify; both outputs are then 0 and the caller must not write
 * a Config record that points at it. */
bool plc_payload_flash_save(const uint8_t *image, uint32_t prev_seq, uint32_t *seq_out, uint32_t *crc_out);

/* Reads the sector into `image_out` and checks it against want_crc. */
plc_payload_load_t plc_payload_flash_load(uint32_t want_seq, uint32_t want_crc, uint8_t *image_out);

/* FACTORY_RESET: erases the whole Payload region; true only when it reads blank afterwards. Main loop only. */
bool plc_payload_flash_erase(void);

#ifdef __cplusplus
}
#endif

#endif /* PLC_PAYLOAD_FLASH_H */