/*
 * plc_payload_flash.c - Layer 3 (PLC Application Services)
 *
 * The Payload sector (outbound slot data), layout v2.2. See plc_payload_flash.h.
 */
#include "plc_payload_flash.h"

#include <string.h>

#include "splc_flash_define.h"
#include "sx_flash.h"
#include "plc_secure_block.h" /* plc_secure_crc32(): CRC-32/ISO-HDLC */
#include "plc_retain.h"       /* retain_flash_op_begin()/end(): keeps the PVD write off the Flash during this one */
#include "splc_log.h"
#include "plc_wdt.h"          /* plc_wdt_grace(): erase + write of a sector is slow */

static const char *TAG = "PLC_PAYLOAD_FLASH";

#define PAYLOAD_CHUNK         256U

_Static_assert(PLC_PAYLOAD_FLASH_IMAGE_SIZE <= SPLC_FLASH_PAYLOAD_SIZE, "the image must fit the Payload region");
_Static_assert(PLC_PAYLOAD_FLASH_IMAGE_SIZE % PAYLOAD_CHUNK == 0U && PAYLOAD_CHUNK % 16U == 0U,
               "the image is written in whole chunks of whole quad-words");

static bool image_is_zero(const uint8_t *image)
{
    for (uint32_t i = 0U; i < PLC_PAYLOAD_FLASH_IMAGE_SIZE; i++) {
        if (image[i] != 0U) { return false; }
    }
    return true;
}

static bool flash_equals_image(const uint8_t *image)
{
    uint8_t chunk[PAYLOAD_CHUNK];
    for (uint32_t off = 0U; off < PLC_PAYLOAD_FLASH_IMAGE_SIZE; off += PAYLOAD_CHUNK) {
        sx_flash_read(SPLC_FLASH_PAYLOAD_ADDR + off, chunk, PAYLOAD_CHUNK);
        if (memcmp(chunk, &image[off], PAYLOAD_CHUNK) != 0) { return false; }
    }
    return true;
}

static void payload_write(const uint8_t *image)
{
    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(SPLC_FLASH_PAYLOAD_ADDR, SPLC_FLASH_PAYLOAD_SIZE);
    for (uint32_t off = 0U; off < PLC_PAYLOAD_FLASH_IMAGE_SIZE; off += PAYLOAD_CHUNK) {
        sx_flash_write(SPLC_FLASH_PAYLOAD_ADDR + off, &image[off], PAYLOAD_CHUNK);
    }
    sx_flash_lock();
    retain_flash_op_end();
}

bool plc_payload_flash_save(const uint8_t *image, uint32_t prev_seq, uint32_t *seq_out, uint32_t *crc_out)
{
    *seq_out = 0U;
    *crc_out = 0U;
    if (image_is_zero(image)) {
        return true;
    }
    uint32_t seq = (prev_seq != 0U) ? prev_seq : 1U;
    if (!flash_equals_image(image)) {                  /* unchanged: no erase, no wear */
        seq = prev_seq + 1U;
        if (seq == 0U) { seq = 1U; }                   /* wrapped: 0 is reserved for "empty" */
        payload_write(image);
        if (!flash_equals_image(image)) {
            log_warn(TAG, "Payload write did not verify -- slot data NOT saved");
            return false;
        }
        log_info(TAG, "slot data saved to the Payload sector (seq=%lu)", (unsigned long)seq);
    }
    *seq_out = seq;
    *crc_out = plc_secure_crc32(image, PLC_PAYLOAD_FLASH_IMAGE_SIZE);
    return true;
}

plc_payload_load_t plc_payload_flash_load(uint32_t want_seq, uint32_t want_crc, uint8_t *image_out)
{
    if (want_seq == 0U) {
        return PLC_PAYLOAD_LOAD_EMPTY;
    }
    sx_flash_read(SPLC_FLASH_PAYLOAD_ADDR, image_out, PLC_PAYLOAD_FLASH_IMAGE_SIZE);
    if (plc_secure_crc32(image_out, PLC_PAYLOAD_FLASH_IMAGE_SIZE) == want_crc) {
        return PLC_PAYLOAD_LOAD_OK;
    }
    log_warn(TAG, "Payload CRC-32 mismatch (seq=%lu) -- slot data missing", (unsigned long)want_seq);
    return PLC_PAYLOAD_LOAD_MISSING;
}

/* FACTORY_RESET: erases the whole Payload region and checks that it reads blank. Main loop only. */
bool plc_payload_flash_erase(void)
{
    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    retain_flash_op_begin();
    sx_flash_unlock();
    sx_flash_erase(SPLC_FLASH_PAYLOAD_ADDR, SPLC_FLASH_PAYLOAD_SIZE);
    sx_flash_lock();
    retain_flash_op_end();

    uint8_t blk[16];
    for (uint32_t off = 0U; off < SPLC_FLASH_PAYLOAD_SIZE; off += (uint32_t)sizeof(blk)) {
        sx_flash_read(SPLC_FLASH_PAYLOAD_ADDR + off, blk, (uint32_t)sizeof(blk));
        for (uint32_t i = 0U; i < (uint32_t)sizeof(blk); i++) {
            if (blk[i] != 0xFFU) {
                log_warn(TAG, "Payload region not blank after the erase (0x%08lX)", (unsigned long)(SPLC_FLASH_PAYLOAD_ADDR + off + i));
                return false;
            }
        }
    }
    return true;
}