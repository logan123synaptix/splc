#ifndef PLC_PAYLOAD_FLASH_H
#define PLC_PAYLOAD_FLASH_H

/*
 * plc_payload_flash.h - Layer 3 (PLC Application Services)
 *
 * The Payload sector: where the 8 MQTT publish TEMPLATES (8 x 512 B = 4096 B) live. The block
 * configuration (topic, tags, interval, ...) is NOT here: it is in the MQTT section of the Rule
 * Table record. Session 6 decision: the Payload sector holds templates only; Sub has no template.
 *
 * Two copies: SPLC_FLASH_PAYLOAD_ADDR (the running copy) and SPLC_FLASH_PAYLOAD_BACKUP_ADDR.
 * Each is one self-checking record:
 *
 *   offset  0..3   uint32_t seq    generation number, never 0 in a record
 *   offset  4..5   uint16_t magic  PLC_PAYLOAD_FLASH_MAGIC
 *   offset  6..7   uint16_t crc16  CRC-16/MODBUS of the whole record, this field counted as zero
 *   offset  8..11  uint32_t length PLC_PAYLOAD_FLASH_IMAGE_SIZE
 *   offset 12..15  reserved, 0
 *   offset 16..    the template image (plc_mqtt_tmpl_export()), 4096 bytes
 *
 * The 16-byte header is programmed LAST (like the Rule Table record), so a power cut while a record
 * is being written leaves the header erased and the record can never validate.
 *
 * --- Link with the Rule Table record ---------------------------------------------------------
 * The MQTT section of the Rule Table record carries `payload_seq`: the seq of the templates its block
 * configuration belongs to. plc_rule_flash_save() does, in this order:
 *     1. plc_payload_flash_save(image, &seq)   writes a NEW record only if the templates changed
 *     2. the Rule Table record, carrying payload_seq = seq        (A/B as before)
 *     3. plc_payload_flash_sync_backup()       copies the running copy to the backup
 * At boot plc_payload_flash_load(payload_seq) takes the copy (running, else backup) whose seq equals
 * the record's. A power cut at any point leaves one pair that matches:
 *     cut during 1: record has the old seq, the backup still holds the old templates
 *     cut between 1 and 2: same (the running copy is newer, but the record asks for the old seq)
 *     cut during 3: the running copy matches the new record
 * payload_seq = 0 means "every template is empty": no Payload record is needed or read.
 * If no copy matches, plc_payload_flash_load() says MISSING and the caller leaves the MQTT
 * configuration DISABLED (fail-safe: a block is never started with another block's template).
 */

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PLC_PAYLOAD_FLASH_IMAGE_SIZE    4096U   /* 8 templates x 512 B; plc_rule_flash.c cross-checks PLC_MQTT_TMPL_FLASH_SIZE */
#define PLC_PAYLOAD_FLASH_HEADER_SIZE   16U
#define PLC_PAYLOAD_FLASH_MAGIC         0x5059U /* 'P' 'Y' */

typedef enum {
    PLC_PAYLOAD_LOAD_OK = 0,   /* image_out holds the templates of `want_seq` */
    PLC_PAYLOAD_LOAD_EMPTY,    /* want_seq == 0: every template is empty, image_out untouched */
    PLC_PAYLOAD_LOAD_MISSING   /* no copy with that seq: image_out untouched */
} plc_payload_load_t;

/* Makes sure Flash holds `image` (PLC_PAYLOAD_FLASH_IMAGE_SIZE bytes) and returns its seq.
 *   - image all zero             -> *seq_out = 0, nothing is read or written
 *   - running copy already equal -> *seq_out = its seq, NOTHING is written (no wear)
 *   - otherwise                  -> erases the running copy, writes a record with
 *                                   seq = max(seq of both copies) + 1, verifies it
 * Returns false when the new record did not verify; *seq_out is then 0 and the caller must not write
 * a Rule Table record that points at it. The backup is never touched here. */
bool plc_payload_flash_save(const uint8_t *image, uint32_t *seq_out);

/* Copies the running copy to the backup when the backup is not already the same record. Call after the
 * Rule Table record carrying the running copy's seq has been verified. Returns true when the backup
 * holds the running copy's record afterwards (false also when there is no valid running copy). */
bool plc_payload_flash_sync_backup(void);

/* Reads the templates of generation `want_seq` into `image_out` (PLC_PAYLOAD_FLASH_IMAGE_SIZE bytes).
 * *from_backup (may be NULL) tells which copy was used. */
plc_payload_load_t plc_payload_flash_load(uint32_t want_seq, uint8_t *image_out, bool *from_backup);

#ifdef __cplusplus
}
#endif

#endif /* PLC_PAYLOAD_FLASH_H */