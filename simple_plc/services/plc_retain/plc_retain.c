/*
 * plc_retain.c - Layer 3 (PLC Application Services)
 *
 * Implementation of the retain scheme declared in plc_retain.h. See that
 * file's header comment, splc_flash_define.h (Flash layout/size constants,
 * section "Retain page log") and docs/handoff.md.
 *
 * Format v1 ("page log") ran on a board before (docs/handoff.md section 102).
 * The role swap below (flash layout v2.1, docs/firmware/SPLC_PAYLOAD_STORAGE_DESIGN.md
 * section 6) has been tested on the host only: NOT built with the real toolchain,
 * NOT run on a board.
 *
 * ---------------------------------------------------------------------------
 * Format v1 ("page log") on TWO sectors that swap roles.
 * ---------------------------------------------------------------------------
 * Two sides, one sector each: side 0 = Retain (SPLC_FLASH_RETAIN_BASE_ADDR), side 1 =
 * Retain backup (SPLC_FLASH_RETAIN_BACKUP_ADDR). SPLC_FLASH_STORE_RETAIN_NUM must be 1
 * (checked in splc_flash_define.h); the backup is always one sector. The role of a
 * side is NOT stored: the side that holds the valid page with the highest seq_num is
 * the active side.
 *
 * Page layout (big-endian), SPLC_RETAIN_PAGE_SIZE = 144 bytes:
 *   offset 0..3     uint32_t seq_num   newer page = larger number
 *   offset 4..5     uint16_t fmt_count high byte SPLC_RETAIN_PAGE_FMT (0xA5),
 *                                      low byte = number of values that follow
 *   offset 6..7     uint16_t crc16     CRC-16/MODBUS over the WHOLE 144 bytes,
 *                                      this field taken as 0 (padding included)
 *   offset 8..135   int32_t value[32]  value i belongs to the i-th retain tag
 *                                      (tag_vreg_retain_base_index() + i)
 *   offset 136..143 padding, written as 0
 *
 * Page use inside each side (56 pages):
 *   pages 0..53   (SPLC_RETAIN_MAIN_PAGES)        main loop
 *   pages 54..55  (SPLC_RETAIN_PVD_RESERVE_PAGES) PVD interrupt only (the main loop
 *                                                 never uses them, so a side that is
 *                                                 active as the BACKUP has its own)
 * Pages are programmed in increasing order and each exactly once.
 *
 * Swap (main loop only). When the main loop needs a page and only the reserve is
 * left, or the PVD interrupt has used the reserve (fewer than
 * SPLC_RETAIN_PVD_RESERVE_PAGES blank pages left, checked in retain_service() and
 * at boot), it:
 *   1. makes sure the OTHER side is blank (erases it if not),
 *   2. programs the current values to page 0 of the other side, with the next seq_num,
 *   3. reads that page back and checks CRC + seq_num,
 *   4. only then makes the other side the active one and erases the old side.
 * There is therefore no moment without a valid page: the old side is erased only when
 * the new one holds a verified snapshot. If power is lost after 3 and before the erase
 * finishes, both sides hold valid pages and the higher seq_num wins. If the write in
 * 2/3 fails, the old side stays active and the other side is erased on the next try.
 * Each sector, backup included, is erased exactly once per full cycle.
 *
 * The PVD interrupt never erases and never starts a swap: it programs the first blank
 * page of the active side (reserve pages included); with no blank page it returns false
 * and the main loop retries.
 *
 * ---------------------------------------------------------------------------
 * Boot
 * ---------------------------------------------------------------------------
 *   1. Scan BOTH sides: the valid page with the highest seq_num wins; its side is
 *      active. A non-blank other side (interrupted swap, or a failed write) is erased:
 *      the active side holds the newest valid data.
 *   2. No valid page anywhere: first boot, every retain tag stays 0; any non-blank
 *      side is erased (garbage); side 0 is active.
 *   3. If the active side has fewer blank pages than the PVD reserve, swap now
 *      (retain_store_restore()).
 * There is no migration from the former 208-byte, 3-sector format: a board that holds
 * it must be erased (erase full chip) before it runs this firmware.
 */

#include "plc_retain.h"

#include <string.h>

#include "splc_flash_define.h"
#include "sx_flash.h"
#include "sx_time.h"
#include "plc_wdt.h"    /* plc_wdt_grace(): a sector erase is slow (main loop only) */
#include "splc_nmbs.h"
#include "plc_tag.h"
#include "splc_log.h"

static const char *TAG = "PLC_RETAIN";

#define RETAIN_SEQ_OFFSET        0U
#define RETAIN_CRC_OFFSET        6U

/* page */
#define RETAIN_PAGE_FMTCNT_OFFSET 4U
#define RETAIN_PAGE_VALUES_OFFSET SPLC_RETAIN_PAGE_HEADER_SIZE

#ifndef __cplusplus
_Static_assert(SPLC_FLASH_RETAIN_SECTORS == 1U && SPLC_FLASH_RETAIN_BACKUP_SECTORS == 1U,
               "plc_retain.c swaps two one-sector sides: RETAIN_NUM must be 1 (the backup is always 1)");
_Static_assert(SPLC_RETAIN_PAGE_SIZE * SPLC_RETAIN_PAGES_PER_SECTOR <= SPLC_FLASH_SECTOR_SIZE,
               "the retain pages must fit in one sector");
_Static_assert(SPLC_RETAIN_MAIN_PAGES >= 1U,
               "the main loop needs at least one page");
#endif

static uint32_t s_next_seq_num      = 0;     /* seq_num for the NEXT page */
static uint32_t s_active_side       = 0;     /* 0 = Retain sector, 1 = Retain backup sector; holds the newest page */
static uint32_t s_write_page        = 0;     /* page index on the active side for the NEXT write (0..SPLC_RETAIN_PAGES_PER_SECTOR) */
static bool     s_write_pos_known   = false; /* true once boot has established where to write next */
static volatile bool s_frozen       = false; /* retain_erase_all() ran: no further write until the next reset */

static uint32_t s_last_snapshot_tick_ms = 0;

/*
 * Flash-operation guard, shared by every main-loop Flash operation (this
 * file's own writes/erases and plc_rule_flash.c's save, which brackets its
 * erase+write with retain_flash_op_begin()/end()). The PVD interrupt can
 * fire at any instruction; if it fired while the main loop was inside
 * HAL_FLASH_Program()/HAL_FLASHEx_Erase(), the HAL's process lock would
 * make the interrupt's own call fail with BUSY -- and the interrupt must
 * not touch s_write_page while the main loop is part-way through updating
 * it. While the depth is non-zero the interrupt does nothing except raise
 * s_emergency_pending; retain_service() then does the write from the main
 * loop once the Flash is free.
 *
 * A plain volatile counter is enough on this single-core MCU: the
 * interrupt never changes the depth by a net amount (it only runs when the
 * depth is 0 and leaves it 0), so the main loop's non-atomic increment
 * cannot be corrupted by it.
 */
static volatile uint32_t s_flash_op_depth         = 0U;
static volatile bool     s_emergency_pending      = false;
static volatile bool     s_emergency_seen         = false; /* an emergency write has been attempted since boot */
static volatile uint32_t s_last_emergency_tick_ms = 0U;

/*
 * Values of the 32 retain tags as stored in the newest valid Flash page
 * (or as loaded at boot). Lets the periodic and emergency paths skip a
 * write -- and the Flash wear -- when nothing changed since the last save.
 */
static int32_t s_saved_values[SPLC_RETAIN_TAG_COUNT];
static bool    s_saved_valid = false;

/*
 * A board's VREG_RETAIN group starts at a board-dependent offset (see
 * tag_vreg_retain_base_index(), plc_tag.h), so the tag indices are computed
 * once, lazily, on first use.
 */
static uint16_t s_retain_tag_indices[SPLC_RETAIN_TAG_COUNT];
static bool     s_retain_tag_indices_ready = false;

static void retain_tag_indices_init(void)
{
    if (s_retain_tag_indices_ready) {
        return;
    }
    uint16_t base = tag_vreg_retain_base_index();
    for (uint16_t i = 0; i < SPLC_RETAIN_TAG_COUNT; i++) {
        s_retain_tag_indices[i] = (uint16_t)(base + i);
    }
    s_retain_tag_indices_ready = true;
}

/* ---------------------------------------------------------------- helpers */

static uint32_t read_u32_be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static void write_u32_be(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint16_t read_u16_be(const uint8_t *p)
{
    return (uint16_t)(((uint16_t)p[0] << 8) | (uint16_t)p[1]);
}

static void write_u16_be(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static int32_t read_i32_be(const uint8_t *p)
{
    return (int32_t)read_u32_be(p);
}

static void write_i32_be(uint8_t *p, int32_t v)
{
    write_u32_be(p, (uint32_t)v);
}

/*
 * CRC-16/MODBUS over a whole page with the crc16 field (offset 6..7)
 * taken as 0. nanoMODBUS's nmbs_crc_calc() returns the result byte-swapped
 * for RTU wire order; this swaps it back to a plain arithmetic uint16_t.
 * raw[6..7] is zeroed temporarily and restored; the rest is read-only.
 */
static uint16_t retain_crc(uint8_t *raw, uint32_t len)
{
    uint8_t saved0 = raw[RETAIN_CRC_OFFSET];
    uint8_t saved1 = raw[RETAIN_CRC_OFFSET + 1U];

    raw[RETAIN_CRC_OFFSET]      = 0;
    raw[RETAIN_CRC_OFFSET + 1U] = 0;

    uint16_t wire_order_crc = nmbs_crc_calc(raw, len, NULL);
    uint16_t crc = (uint16_t)((wire_order_crc << 8) | (wire_order_crc >> 8));

    raw[RETAIN_CRC_OFFSET]      = saved0;
    raw[RETAIN_CRC_OFFSET + 1U] = saved1;

    return crc;
}

/* side 0 = Retain sector, side 1 = Retain backup sector (RETAIN_NUM == 1) */
static uint32_t retain_sector_addr(uint32_t side)
{
    return (side == 0U) ? SPLC_FLASH_RETAIN_BASE_ADDR : SPLC_FLASH_RETAIN_BACKUP_ADDR;
}

/* page `page` of the sector of `side` */
static uint32_t retain_page_addr(uint32_t side, uint32_t page)
{
    return retain_sector_addr(side) + page * SPLC_RETAIN_PAGE_SIZE;
}

/* True if [addr, addr+len) reads as erased (all 0xFF). Reads through
 * sx_flash_read() (plain loads, safe from the PVD interrupt), 16 bytes at a
 * time to keep the interrupt's stack use small. */
static bool retain_range_is_blank(uint32_t addr, uint32_t len)
{
    uint8_t chunk[16];

    for (uint32_t off = 0; off < len; off += sizeof(chunk)) {
        sx_flash_read(addr + off, chunk, sizeof(chunk));
        for (uint32_t i = 0; i < sizeof(chunk); i++) {
            if (chunk[i] != 0xFFU) {
                return false;
            }
        }
    }
    return true;
}

static bool retain_page_is_blank(uint32_t side, uint32_t page)
{
    return retain_range_is_blank(retain_page_addr(side, page), SPLC_RETAIN_PAGE_SIZE);
}

static bool retain_sector_is_blank(uint32_t side)
{
    return retain_range_is_blank(retain_sector_addr(side), SPLC_FLASH_SECTOR_SIZE);
}

/* Erases the sector of `side`. Flash must be unlocked for an erase exactly as
 * for a program (plc_rule_flash.c does unlock -> erase -> write -> lock).
 * Main loop only. */
static void retain_erase_sector(uint32_t side)
{
    plc_wdt_grace(PLC_WDT_CH_PLC, SPLC_WDG_FLASH_GRACE_MS);
    sx_flash_unlock();
    sx_flash_erase(retain_sector_addr(side), SPLC_FLASH_SECTOR_SIZE);
    sx_flash_lock();
}

void retain_flash_op_begin(void)
{
    s_flash_op_depth++;
}

void retain_flash_op_end(void)
{
    if (s_flash_op_depth != 0U) {
        s_flash_op_depth--;
    }
}

/* ----------------------------------------------------------------- pages */

/*
 * Reads and validates page `page`: matching CRC, format byte 0xA5 and a value
 * count that fits. Blank flash (0xFF) and partly programmed pages fail.
 */
static bool retain_page_is_valid(uint32_t side, uint32_t page, uint32_t *seq_out, uint8_t *count_out)
{
    uint8_t raw[SPLC_RETAIN_PAGE_SIZE];
    sx_flash_read(retain_page_addr(side, page), raw, SPLC_RETAIN_PAGE_SIZE);

    if (raw[RETAIN_PAGE_FMTCNT_OFFSET] != SPLC_RETAIN_PAGE_FMT) {
        return false;
    }
    if (raw[RETAIN_PAGE_FMTCNT_OFFSET + 1U] > SPLC_RETAIN_TAG_COUNT) {
        return false;
    }
    if (read_u16_be(&raw[RETAIN_CRC_OFFSET]) != retain_crc(raw, SPLC_RETAIN_PAGE_SIZE)) {
        return false;
    }

    if (seq_out != NULL) {
        *seq_out = read_u32_be(&raw[RETAIN_SEQ_OFFSET]);
    }
    if (count_out != NULL) {
        *count_out = raw[RETAIN_PAGE_FMTCNT_OFFSET + 1U];
    }
    return true;
}

static void retain_build_page(uint8_t *raw, uint32_t seq, const int32_t *vals)
{
    memset(raw, 0, SPLC_RETAIN_PAGE_SIZE);
    write_u32_be(&raw[RETAIN_SEQ_OFFSET], seq);
    raw[RETAIN_PAGE_FMTCNT_OFFSET]      = (uint8_t)SPLC_RETAIN_PAGE_FMT;
    raw[RETAIN_PAGE_FMTCNT_OFFSET + 1U] = (uint8_t)SPLC_RETAIN_TAG_COUNT;
    for (uint32_t i = 0; i < SPLC_RETAIN_TAG_COUNT; i++) {
        write_i32_be(&raw[RETAIN_PAGE_VALUES_OFFSET + i * SPLC_RETAIN_PAGE_VALUE_SIZE], vals[i]);
    }
    write_u16_be(&raw[RETAIN_CRC_OFFSET], retain_crc(raw, SPLC_RETAIN_PAGE_SIZE));
}

/* Programs one page (the page must be blank). in_isr: quiet write, no log. */
static void retain_program_page(uint32_t side, uint32_t page, uint32_t seq, const int32_t *vals, bool in_isr)
{
    uint8_t raw[SPLC_RETAIN_PAGE_SIZE];
    retain_build_page(raw, seq, vals);

    sx_flash_unlock();
    if (in_isr) {
        (void)sx_flash_write_quiet(retain_page_addr(side, page), raw, SPLC_RETAIN_PAGE_SIZE);
    } else {
        sx_flash_write(retain_page_addr(side, page), raw, SPLC_RETAIN_PAGE_SIZE);
    }
    sx_flash_lock();
}

/* Newest valid page of BOTH sides (highest seq_num). */
static bool retain_scan_pages(uint32_t *seq_out, uint32_t *side_out, uint32_t *page_out)
{
    bool     found = false;
    uint32_t best_seq = 0U;
    uint32_t best_side = 0U;
    uint32_t best_page = 0U;

    for (uint32_t side = 0; side < 2U; side++) {
        for (uint32_t page = 0; page < SPLC_RETAIN_PAGES_PER_SECTOR; page++) {
            uint32_t seq;
            if (!retain_page_is_valid(side, page, &seq, NULL)) {
                continue;
            }
            if (!found || seq > best_seq) {
                found = true;
                best_seq = seq;
                best_side = side;
                best_page = page;
            }
        }
    }
    *seq_out = best_seq;
    *side_out = best_side;
    *page_out = best_page;
    return found;
}

/* Blank pages left on the active side. The PVD interrupt needs at least
 * SPLC_RETAIN_PVD_RESERVE_PAGES of them, without having to erase. */
static uint32_t retain_free_pages(void)
{
    return (s_write_page >= SPLC_RETAIN_PAGES_PER_SECTOR) ? 0U : (SPLC_RETAIN_PAGES_PER_SECTOR - s_write_page);
}

static bool retain_reserve_low(void)
{
    return s_write_pos_known && retain_free_pages() < SPLC_RETAIN_PVD_RESERVE_PAGES;
}

/* ------------------------------------------------------ change detection */

static bool retain_values_changed(void)
{
    if (!s_saved_valid) {
        return true;
    }
    retain_tag_indices_init();
    for (uint16_t i = 0; i < SPLC_RETAIN_TAG_COUNT; i++) {
        if (tag_read(s_retain_tag_indices[i]) != s_saved_values[i]) {
            return true;
        }
    }
    return false;
}

bool retain_has_unsaved_changes(void)
{
    return retain_values_changed();
}

static void retain_saved_from_tags(void)
{
    for (uint16_t i = 0; i < SPLC_RETAIN_TAG_COUNT; i++) {
        s_saved_values[i] = tag_read(s_retain_tag_indices[i]);
    }
    s_saved_valid = true;
}

/* ------------------------------------------------------------------ boot */

/*
 * Establishes the write position and loads the tags from the newest valid
 * page. Called once, from retain_store_restore(). Main loop only.
 */
static void retain_boot_init(void)
{
    retain_tag_indices_init();
    retain_flash_op_begin();

    uint32_t seq = 0U, side = 0U, page = 0U;

    if (retain_scan_pages(&seq, &side, &page)) {
        /* Pages present: the newest one (either side) wins. */
        uint8_t raw[SPLC_RETAIN_PAGE_SIZE];
        sx_flash_read(retain_page_addr(side, page), raw, SPLC_RETAIN_PAGE_SIZE);

        uint32_t count = raw[RETAIN_PAGE_FMTCNT_OFFSET + 1U];
        int32_t  page_vals[SPLC_RETAIN_TAG_COUNT];
        memset(page_vals, 0, sizeof(page_vals));
        for (uint32_t i = 0; i < count; i++) {
            page_vals[i] = read_i32_be(&raw[RETAIN_PAGE_VALUES_OFFSET + i * SPLC_RETAIN_PAGE_VALUE_SIZE]);
        }

        for (uint32_t i = 0; i < count; i++) {
            uint16_t idx = s_retain_tag_indices[i];
            if (tag_get_kind(idx) == TAG_VREG_RETAIN) {
                tag_write(idx, page_vals[i]);
            }
        }
        retain_saved_from_tags();

        s_active_side       = side;
        s_next_seq_num      = seq + 1U;
        s_write_page        = page + 1U;
        s_write_pos_known   = true;

        /* A partly programmed page (power lost mid-write) is not blank: skip. */
        while (s_write_page < SPLC_RETAIN_PAGES_PER_SECTOR && !retain_page_is_blank(side, s_write_page)) {
            s_write_page++;
        }
        log_info(TAG, "restored: side %lu page %lu seq=%lu next page %lu",
                 (unsigned long)side, (unsigned long)page, (unsigned long)seq, (unsigned long)s_write_page);

        /* The other side is stale when it is not blank (a swap was interrupted before the old side
         * was erased, or a write to it did not verify). The active side holds the newest valid page,
         * so erasing it loses nothing. */
        if (!retain_sector_is_blank(1U - side)) {
            log_info(TAG, "erasing the stale retain side %lu", (unsigned long)(1U - side));
            retain_erase_sector(1U - side);
        }
    } else {
        /* First boot, or nothing readable. Tags keep their power-on value (0). */
        for (uint32_t sd = 0; sd < 2U; sd++) {
            if (!retain_sector_is_blank(sd)) {
                log_info(TAG, "no valid retain data, erasing the unreadable retain side %lu", (unsigned long)sd);
                retain_erase_sector(sd);
            }
        }
        retain_saved_from_tags();
        s_active_side     = 0U;
        s_next_seq_num    = 0U;
        s_write_page      = 0U;
        s_write_pos_known = true;
        log_info(TAG, "no retain data in Flash (first boot or cleared)");
    }

    retain_flash_op_end();
}

/* --------------------------------------------------------------- writing */

/*
 * Swap to the other side (main loop only, inside retain_flash_op_begin()/end()): programs `snap` as
 * page 0 of the other side, verifies it, and only then makes that side the active one and erases the
 * old side. See the header comment. Returns true only if the new page verified.
 */
static bool retain_swap_sides(const int32_t *snap)
{
    const uint32_t from = s_active_side;
    const uint32_t to   = 1U - from;

    log_info(TAG, "swap: side %lu -> %lu (active side has %lu blank page(s) left)",
             (unsigned long)from, (unsigned long)to, (unsigned long)retain_free_pages());

    if (!retain_sector_is_blank(to)) {
        retain_erase_sector(to);
        if (!retain_sector_is_blank(to)) {
            log_error(TAG, "swap: side %lu is not blank after erase", (unsigned long)to);
            return false;                          /* the old side stays active, nothing was lost */
        }
    }

    const uint32_t seq = s_next_seq_num;
    retain_program_page(to, 0U, seq, snap, false);
    s_next_seq_num++;                              /* the seq is consumed even if the write failed */

    uint32_t seq_back = 0U;
    if (!(retain_page_is_valid(to, 0U, &seq_back, NULL) && seq_back == seq)) {
        log_error(TAG, "swap: page 0 of side %lu seq=%lu did not verify -- old side stays active",
                  (unsigned long)to, (unsigned long)seq);
        return false;                              /* `to` is not blank: it is erased on the next swap or boot */
    }

    s_active_side = to;
    s_write_page  = 1U;
    retain_erase_sector(from);                     /* the new side holds a verified snapshot: safe */
    if (!retain_sector_is_blank(from)) {
        log_warn(TAG, "swap: old side %lu not blank after erase (erased again at the next boot)",
                 (unsigned long)from);
    }
    return true;
}

/*
 * Writes one page with the current retain tag values. Shared by the
 * main-loop paths (in_isr == false) and the PVD interrupt (in_isr == true);
 * the caller has already made sure no other Flash operation is running
 * (retain_flash_op_begin(), or depth 0 for the interrupt).
 *
 * Main loop: uses pages 0..SPLC_RETAIN_MAIN_PAGES-1 of the active side; with none left, or with
 * force_swap, it swaps to the other side (see retain_swap_sides()).
 * Interrupt: may also use the reserve pages; never erases, never swaps, never logs; with
 * no blank page it returns false and the caller defers to the main loop.
 *
 * Returns true only if the page was read back with a valid CRC and the
 * expected seq_num.
 */
static bool retain_write_record(bool in_isr, bool force_swap)
{
    if (s_frozen) {
        return false;   /* FACTORY_RESET erased the store: nothing may be written until the reset */
    }
    if (!s_write_pos_known) {
        /* Defensive: boot must run first (plc_engine_init() guarantees this).
         * Refusing to write with an unknown position avoids clobbering data
         * whose validity is not established. */
        return false;
    }

    retain_tag_indices_init();

    const uint32_t limit = in_isr ? SPLC_RETAIN_PAGES_PER_SECTOR : SPLC_RETAIN_MAIN_PAGES;

    /* Skip pages that are not blank (earlier failed or interrupted write). */
    while (s_write_page < limit && !retain_page_is_blank(s_active_side, s_write_page)) {
        s_write_page++;
    }

    int32_t snap[SPLC_RETAIN_TAG_COUNT];
    for (uint16_t i = 0; i < SPLC_RETAIN_TAG_COUNT; i++) {
        snap[i] = tag_read(s_retain_tag_indices[i]);
    }

    bool verified;

    if (!in_isr && (force_swap || s_write_page >= limit)) {
        verified = retain_swap_sides(snap);
    } else if (s_write_page >= limit) {
        return false;                              /* interrupt: no blank page, the main loop swaps */
    } else {
        const uint32_t written_seq  = s_next_seq_num;
        const uint32_t written_page = s_write_page;

        retain_program_page(s_active_side, written_page, written_seq, snap, in_isr);

        /* The page is consumed even if the write failed: a partly programmed
         * page cannot be reused. */
        s_next_seq_num++;
        s_write_page++;

        /* Read back and verify (Wire Contract section 7, step 3). */
        uint32_t seq_back = 0U;
        verified = retain_page_is_valid(s_active_side, written_page, &seq_back, NULL) &&
                   (seq_back == written_seq);
        if (verified) {
            if (!in_isr) {
                log_debug(TAG, "page %lu seq=%lu written",
                          (unsigned long)written_page, (unsigned long)written_seq);
            }
        } else if (!in_isr) {
            log_error(TAG, "page %lu seq=%lu did not verify",
                      (unsigned long)written_page, (unsigned long)written_seq);
        }
    }

    if (verified) {
        memcpy(s_saved_values, snap, sizeof(s_saved_values));
        s_saved_valid = true;
    }
    return verified;
}

void retain_store_restore(void)
{
    /* Must run after tag_table_load_from_flash() (plc_engine_init()'s call
     * order guarantees this) so tag_vreg_retain_base_index() already
     * reflects this board's real layout. */
    s_write_pos_known   = false;
    s_saved_valid       = false;

    retain_boot_init();

    /* Fewer blank pages than the PVD reserve: swap now (main loop), so the interrupt always has
     * room to write without an erase. Safe: a swap never leaves the Flash without a valid page.
     * With enough blank pages nothing is written or erased here (the swap is lazy), so a boot with
     * unchanged values stays quiet. */
    if (retain_reserve_low()) {
        retain_flash_op_begin();
        (void)retain_write_record(false, true);
        retain_flash_op_end();
    }

    s_last_snapshot_tick_ms = sx_get_tick_ms();
}

bool retain_snapshot_write(void)
{
    retain_flash_op_begin();
    bool ok = retain_write_record(false, false);
    retain_flash_op_end();
    return ok;
}

void retain_emergency_snapshot(void)
{
    /* Interrupt context. No logging, no erase, no blocking beyond the
     * quad-word programming of one page. */
    if (s_frozen || !s_write_pos_known) {
        return;
    }

    uint32_t now = sx_get_tick_ms();

    /* The detector can chatter around its threshold; one emergency write
     * per interval is enough and bounds the Flash wear. */
    if (s_emergency_seen &&
        (now - s_last_emergency_tick_ms) < RETAIN_EMERGENCY_MIN_INTERVAL_MS) {
        return;
    }

    if (s_flash_op_depth != 0U) {
        /* The main loop is inside a Flash operation: do not touch Flash or
         * the write position. retain_service() writes once it is free. */
        s_emergency_pending = true;
        return;
    }

    if (!retain_values_changed()) {
        return;
    }

    s_flash_op_depth++;
    bool ok = retain_write_record(true, false);
    s_flash_op_depth--;

    s_emergency_seen         = true;
    s_last_emergency_tick_ms = now;

    if (!ok) {
        /* No blank page left (needs an erase) or the write did not verify:
         * let the main loop retry, where an erase is allowed. */
        s_emergency_pending = true;
    }
}

void retain_service(void)
{
    if (s_frozen) {
        return;
    }
    uint32_t now = sx_get_tick_ms();

    if (s_emergency_pending && s_flash_op_depth == 0U) {
        s_emergency_pending = false;
        if (retain_values_changed()) {
            (void)retain_snapshot_write();
            s_last_snapshot_tick_ms = now;
        }
    }

    /* P1: the PVD interrupt used up the reserve pages (fewer blank pages than the reserve left):
     * swap now rather than at the next write, so the next power loss still finds blank pages. */
    if (s_flash_op_depth == 0U && retain_reserve_low()) {
        retain_flash_op_begin();
        (void)retain_write_record(false, true);
        retain_flash_op_end();
        s_last_snapshot_tick_ms = now;
    }

    /* Unsigned subtraction handles tick wraparound correctly as long as
     * the actual elapsed time never exceeds UINT32_MAX ms (~49.7 days) --
     * true for any period this project uses. Safety net only: the PVD
     * interrupt is the primary power-loss path, so a period with no change
     * costs no Flash write. */
    if ((now - s_last_snapshot_tick_ms) >= RETAIN_SNAPSHOT_PERIOD_MS) {
        if (retain_values_changed()) {
            (void)retain_snapshot_write();
        }
        s_last_snapshot_tick_ms = now;
    }
}

bool retain_erase_all(void)
{
    /* Frozen FIRST: from here on neither the main loop nor the PVD interrupt may write a page. */
    s_frozen            = true;
    s_write_pos_known   = false;
    s_emergency_pending = false;
    s_saved_valid       = false;

    retain_flash_op_begin();
    retain_erase_sector(0U);   /* Retain sector       (each call extends the watchdog first) */
    retain_erase_sector(1U);   /* Retain backup sector */
    retain_flash_op_end();

    const bool ok = retain_sector_is_blank(0U) && retain_sector_is_blank(1U);
    if (!ok) {
        log_warn(TAG, "retain erase: a sector is not blank after the erase");
    }
    return ok;
}