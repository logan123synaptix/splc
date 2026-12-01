/*
 * plc_payload_flash.c - Layer 3 (PLC Application Services)
 *
 * The Payload sector (MQTT publish templates). See plc_payload_flash.h for the record format and the
 * order of operations that keeps it consistent with the Rule Table record.
 */
#include "plc_payload_flash.h"

#include <string.h>

#include "splc_flash_define.h"
#include "sx_flash.h"
#include "plc_modbus_cfg.h"   /* crc16_modbus_update(): the CRC-16/MODBUS the Rule Table record uses */
#include "plc_retain.h"       /* retain_flash_op_begin()/end(): keeps the PVD write off the Flash during this one */
#include "splc_log.h"
#include "plc_wdt.h"          /* plc_wdt_grace(): erase + write of a sector is slow */

static const char *TAG = "PLC_PAYLOAD_FLASH";

#define PAYLOAD_SEQ_OFFSET    0U
#define PAYLOAD_MAGIC_OFFSET  4U
#define PAYLOAD_CRC_OFFSET    6U
#define PAYLOAD_LEN_OFFSET    8U
#define PAYLOAD_QUAD          16U
#define PAYLOAD_CHUNK         256U

_Static_assert(PLC_PAYLOAD_FLASH_HEADER_SIZE == PAYLOAD_QUAD, "the header is one Flash quad-word, programmed last");
_Static_assert(PLC_PAYLOAD_FLASH_HEADER_SIZE + PLC_PAYLOAD_FLASH_IMAGE_SIZE <= SPLC_FLASH_PAYLOAD_SIZE,
               "header + template image must fit one Payload copy");
_Static_assert(PLC_PAYLOAD_FLASH_IMAGE_SIZE % PAYLOAD_CHUNK == 0U && PAYLOAD_CHUNK % PAYLOAD_QUAD == 0U,
               "the image is written in whole chunks of whole quad-words");

static uint8_t s_chunk[PAYLOAD_CHUNK];   /* flash-to-flash compare / copy; one operation at a time */

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}
static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}
static uint16_t be16(const uint8_t *p) { return (uint16_t)(((uint16_t)p[0] << 8) | p[1]); }

typedef struct { bool valid; uint32_t seq; uint16_t crc; } payload_info_t;

static uint16_t crc_head(uint16_t c, const uint8_t head[PAYLOAD_QUAD])
{
    for (uint32_t i = 0U; i < PAYLOAD_QUAD; i++) {
        const uint8_t b = (i == PAYLOAD_CRC_OFFSET || i == PAYLOAD_CRC_OFFSET + 1U) ? 0U : head[i];
        c = crc16_modbus_update(c, b);
    }
    return c;
}

/* CRC-16/MODBUS over header + image where the header's crc field counts as zero. */
static uint16_t payload_crc_ram(const uint8_t head[PAYLOAD_QUAD], const uint8_t *image)
{
    uint16_t c = crc_head(0xFFFFU, head);
    for (uint32_t i = 0U; i < PLC_PAYLOAD_FLASH_IMAGE_SIZE; i++) {
        c = crc16_modbus_update(c, image[i]);
    }
    return c;
}

/* Reads the record at `addr` and checks magic, length, seq != 0 and CRC. */
static payload_info_t payload_inspect(uint32_t addr)
{
    payload_info_t r = { false, 0U, 0U };
    uint8_t head[PAYLOAD_QUAD];
    sx_flash_read(addr, head, PAYLOAD_QUAD);
    if (be16(&head[PAYLOAD_MAGIC_OFFSET]) != PLC_PAYLOAD_FLASH_MAGIC ||
        be32(&head[PAYLOAD_LEN_OFFSET]) != PLC_PAYLOAD_FLASH_IMAGE_SIZE ||
        be32(&head[PAYLOAD_SEQ_OFFSET]) == 0U) {
        return r;
    }
    uint16_t c = crc_head(0xFFFFU, head);
    for (uint32_t off = 0U; off < PLC_PAYLOAD_FLASH_IMAGE_SIZE; off += PAYLOAD_CHUNK) {
        sx_flash_read(addr + PAYLOAD_QUAD + off, s_chunk, PAYLOAD_CHUNK);
        for (uint32_t i = 0U; i < PAYLOAD_CHUNK; i++) { c = crc16_modbus_update(c, s_chunk[i]); }
    }
    r.crc   = be16(&head[PAYLOAD_CRC_OFFSET]);
    r.seq   = be32(&head[PAYLOAD_SEQ_OFFSET]);
    r.valid = (c == r.crc);
    return r;
}

static bool image_is_zero(const uint8_t *image)
{
    for (uint32_t i = 0U; i < PLC_PAYLOAD_FLASH_IMAGE_SIZE; i++) {
        if (image[i] != 0U) { return false; }
    }
    return true;
}

static bool flash_equals_image(uint32_t addr, const uint8_t *image)
{
    for (uint32_t off = 0U; off < PLC_PAYLOAD_FLASH_IMAGE_SIZE; off += PAYLOAD_CHUNK) {
        sx_flash_read(addr + PAYLOAD_QUAD + off, s_chunk, PAYLOAD_CHUNK);
        if (memcmp(s_chunk, &image[off], PAYLOAD_CHUNK) != 0) { return false; }
    }
    return true;
}

/* Erases the whole copy at `addr`, programs the body, then the header LAST. */
static void payload_write(uint32_t addr, const uint8_t *image, uint32_t seq)
{
    uint8_t head[PAYLOAD_QUAD];
    memset(head, 0, sizeof(head));
    put_be32(&head[PAYLOAD_SEQ_OFFSET], seq);
    head[PAYLOAD_MAGIC_OFFSET]     = (uint8_t)(PLC_PAYLOAD_FLASH_MAGIC >> 8);
    head[PAYLOAD_MAGIC_OFFSET + 1] = (uint8_t)PLC_PAYLOAD_FLASH_MAGIC;
    put_be32(&head[PAYLOAD_LEN_OFFSET], PLC_PAYLOAD_FLASH_IMAGE_SIZE);
    const uint16_t crc = payload_crc_ram(head, image);
    head[PAYLOAD_CRC_OFFSET]     = (uint8_t)(crc >> 8);
    head[PAYLOAD_CRC_OFFSET + 1] = (uint8_t)crc;

    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(addr, SPLC_FLASH_PAYLOAD_SIZE);
    for (uint32_t off = 0U; off < PLC_PAYLOAD_FLASH_IMAGE_SIZE; off += PAYLOAD_CHUNK) {
        sx_flash_write(addr + PAYLOAD_QUAD + off, &image[off], PAYLOAD_CHUNK);
    }
    sx_flash_write(addr, head, PAYLOAD_QUAD);
    sx_flash_lock();
    retain_flash_op_end();
}

bool plc_payload_flash_save(const uint8_t *image, uint32_t *seq_out)
{
    *seq_out = 0U;
    if (image_is_zero(image)) {
        return true;                                   /* seq 0: every template empty, nothing stored */
    }
    const payload_info_t run = payload_inspect(SPLC_FLASH_PAYLOAD_ADDR);
    if (run.valid && flash_equals_image(SPLC_FLASH_PAYLOAD_ADDR, image)) {
        *seq_out = run.seq;                            /* unchanged: no erase, no wear */
        return true;
    }
    const payload_info_t bak = payload_inspect(SPLC_FLASH_PAYLOAD_BACKUP_ADDR);
    uint32_t next = 0U;
    if (run.valid && run.seq > next) { next = run.seq; }
    if (bak.valid && bak.seq > next) { next = bak.seq; }
    next++;
    if (next == 0U) { next = 1U; }                     /* seq wrapped: 0 is reserved for "empty" */

    payload_write(SPLC_FLASH_PAYLOAD_ADDR, image, next);

    const payload_info_t chk = payload_inspect(SPLC_FLASH_PAYLOAD_ADDR);
    if (chk.valid && chk.seq == next && flash_equals_image(SPLC_FLASH_PAYLOAD_ADDR, image)) {
        *seq_out = next;
        log_info(TAG, "templates saved to the Payload sector (seq=%lu)", (unsigned long)next);
        return true;
    }
    log_warn(TAG, "Payload write did not verify (seq=%lu) -- templates NOT saved", (unsigned long)next);
    return false;
}

bool plc_payload_flash_sync_backup(void)
{
    const payload_info_t run = payload_inspect(SPLC_FLASH_PAYLOAD_ADDR);
    if (!run.valid) { return false; }
    const payload_info_t bak = payload_inspect(SPLC_FLASH_PAYLOAD_BACKUP_ADDR);
    if (bak.valid && bak.seq == run.seq && bak.crc == run.crc) {
        return true;                                   /* already the same record */
    }
    uint8_t head[PAYLOAD_QUAD];
    sx_flash_read(SPLC_FLASH_PAYLOAD_ADDR, head, PAYLOAD_QUAD);

    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(SPLC_FLASH_PAYLOAD_BACKUP_ADDR, SPLC_FLASH_PAYLOAD_SIZE);
    for (uint32_t off = 0U; off < PLC_PAYLOAD_FLASH_IMAGE_SIZE; off += PAYLOAD_CHUNK) {
        sx_flash_read(SPLC_FLASH_PAYLOAD_ADDR + PAYLOAD_QUAD + off, s_chunk, PAYLOAD_CHUNK);
        sx_flash_write(SPLC_FLASH_PAYLOAD_BACKUP_ADDR + PAYLOAD_QUAD + off, s_chunk, PAYLOAD_CHUNK);
    }
    sx_flash_write(SPLC_FLASH_PAYLOAD_BACKUP_ADDR, head, PAYLOAD_QUAD);
    sx_flash_lock();
    retain_flash_op_end();

    const payload_info_t chk = payload_inspect(SPLC_FLASH_PAYLOAD_BACKUP_ADDR);
    if (chk.valid && chk.seq == run.seq && chk.crc == run.crc) { return true; }
    log_warn(TAG, "Payload backup copy did not verify (seq=%lu)", (unsigned long)run.seq);
    return false;
}

plc_payload_load_t plc_payload_flash_load(uint32_t want_seq, uint8_t *image_out, bool *from_backup)
{
    if (from_backup != NULL) { *from_backup = false; }
    if (want_seq == 0U) { return PLC_PAYLOAD_LOAD_EMPTY; }
    const uint32_t addrs[2] = { SPLC_FLASH_PAYLOAD_ADDR, SPLC_FLASH_PAYLOAD_BACKUP_ADDR };
    for (uint32_t k = 0U; k < 2U; k++) {
        const payload_info_t p = payload_inspect(addrs[k]);
        if (p.valid && p.seq == want_seq) {
            sx_flash_read(addrs[k] + PAYLOAD_QUAD, image_out, PLC_PAYLOAD_FLASH_IMAGE_SIZE);
            if (from_backup != NULL) { *from_backup = (k == 1U); }
            return PLC_PAYLOAD_LOAD_OK;
        }
    }
    log_warn(TAG, "no Payload copy with seq=%lu -- templates missing", (unsigned long)want_seq);
    return PLC_PAYLOAD_LOAD_MISSING;
}