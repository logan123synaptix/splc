#ifndef SPLC_FLASH_DEFINE_H
#define SPLC_FLASH_DEFINE_H

#include "sx_platform_config.h"

/*
 * splc_flash_define.h - Layer 0 (platforms/stm32/stm32h5/flash_define)
 *
 * Flash memory map of the persistent-storage regions, as a set of macros --
 * not a driver, not business logic. Defines WHERE each region lives; the
 * driver (platforms/stm32/stm32h5/flash/stm32h5_flash.c) knows HOW to erase/
 * program a sector and services/plc_retain, services/plc_rule_flash know WHAT
 * goes in each region.
 *
 * Hardware facts this file is built on (STM32H5, RM0481 / datasheets):
 *   - Sector size 8 KB on every STM32H5 part (FLASH_SECTOR_SIZE in CMSIS).
 *   - Two banks of equal size (SPLC_FLASH_SIZE_KB / 2 each), so the last
 *     sectors are always in bank 2 and the code running from bank 1 keeps
 *     executing while they are erased/programmed. ASSUMPTION to re-check
 *     against the datasheet of any part not yet used: that part is dual-bank
 *     with equal banks (the checks below only prove the data sectors fit in
 *     bank 2).
 *   - FLASH_BASE (0x08000000) comes from the CMSIS device header; the size
 *     macros of that header (FLASH_SIZE/FLASH_BANK_SIZE) read a register
 *     that Hard-Faults on STM32H5 and must NOT be used.
 *
 * ---------------------------------------------------------------------------
 * Layout (flash layout v2.1, docs/firmware/SPLC_PAYLOAD_STORAGE_DESIGN.md section 2)
 * ---------------------------------------------------------------------------
 * The product states how many sectors each region gets, in splcopts.h:
 *
 *   SPLC_FLASH_STORE_RULE_NUM     sectors of the Rule record (ONE copy, no backup)
 *   SPLC_FLASH_STORE_PAYLOAD_NUM  sectors of the MQTT/HTTP payload record (ONE copy, no backup)
 *   SPLC_FLASH_STORE_RETAIN_NUM   sectors of the Retain log (must be 1: plc_retain.c swaps two one-sector sides)
 *   SPLC_FLASH_STORE_CONFIG_NUM   sectors of the Config record (ONE copy)
 *
 * Besides those, the layout has two sectors that are not options: the Retain
 * backup (always exactly 1 sector, whatever RETAIN_NUM is) and the cert store (1).
 *   sectors = rule_num + payload_num + retain_num + 1 (retain backup) + 1 (cert) + config_num
 *
 * SPLC_FLASH_DATA_BASE_ADDR is the END of the data area: the address one byte
 * past the last data sector. By default it is the end of the chip's Flash
 * (SPLC_FLASH_END_ADDR); a host that owns the end of the Flash overrides it with
 * SPLC_FLASH_DATA_ADDR (config/splc_opt.h). The regions are laid out DOWNWARDS
 * from it. Each region address below is the LOWEST address of that region.
 *
 *   Order (from the end downwards)  | Size                | Address formula
 *   --------------------------------+---------------------+---------------------
 *   Rule                            | rule_num sectors    | BASE - R
 *   Payload                         | payload_num sectors | BASE - R - P
 *   Retain                          | retain_num sectors  | BASE - R - P - N
 *   Retain backup                   | 1 sector (fixed)    | BASE - R - P - N - S
 *   MQTT certificate store          | 1 sector (fixed)    | BASE - R - P - N - 2S
 *   Config                          | config_num sectors  | BASE - R - P - N - 2S - C
 *
 * (R, P, N, C are the NUM values times the sector size S.) Example, a 256 KB
 * chip (STM32H523CC, END = 0x08040000) with every NUM = 1:
 *
 *   Rule            0x0803E000     Cert store      0x08036000
 *   Payload         0x0803C000     Config          0x08034000
 *   Retain          0x0803A000     Security        0x08032000  (NOT a data region, see below)
 *   Retain backup   0x08038000     Firmware        0x08000000 .. 0x08031FFF (200 KB)
 *
 * MIGRATION from layout v2 (Rule A/B + Payload/backup): only the Rule region keeps
 * its address (0x0803E000); the old Rule B, Payload, Retain and cert sectors now
 * belong to other regions. A board holding the old layout must be erased (erase
 * full chip) before it runs this one -- there is no migration.
 *
 * The firmware image (.text/.data) must stay below SPLC_FLASH_FIRMWARE_LIMIT_ADDR (the
 * Security sector, which sits directly below Config): set the linker's FLASH LENGTH to
 * SPLC_FLASH_FIRMWARE_LIMIT_ADDR - FLASH_BASE at most (200 KB = 0x32000 on a 256 KB
 * chip). A host that keeps its own store below it must stay clear of it.
 *
 * Security sector (SPLC-SPEC-SECURITY-001 section 6.2): ONE 8 KB sector directly
 * below Config. It is deliberately NOT part of the data area (it is not counted in
 * SPLC_FLASH_DATA_SECTORS / SPLC_FLASH_DATA_SIZE and SPLC_FLASH_DATA_LOW_ADDR still
 * stops at Config), so no Rule/Config/Payload/Retain/FACTORY_RESET code has an
 * address through which it could erase or program it. Only the security reader
 * (read-only) uses the SPLC_FLASH_SECURITY_* macros.
 *
 * Rule region: ONE copy (no backup; a damaged record is reloaded by the user).
 * See services/plc_rule_flash/plc_rule_flash.h. The record is an 8-byte header
 * (seq_num/rule_count/crc16) plus the rules and the optional sections (worst case
 * SPLC_RULE_FLASH_RECORD_MAX_SIZE, defined further down, must fit in rule_num
 * sectors). plc_rule_flash.c writes and validates a record in chunks (header
 * programmed last), so rule_num > 1 is supported on the host test only.
 *
 * Payload region: the MQTT publish and HTTP payload templates, ONE copy.
 * Config region: ONE copy (no backup) of the Config record, see "Config record" at the end of this file
 * and services/plc_config_flash/plc_config_flash.h.
 *
 * Retain: ONE sector, an append-only log of 144-byte pages (see "Retain page
 * log" below). The scheme in docs/SimplePLC_RuleStruct_MCU_Spec_v0.1.md section 7
 * (periodic snapshot, EEPROM emulation) is kept; its record format is not. The
 * old 3-sector ring of 208-byte records no longer exists in the firmware: a
 * board that holds it must be erased (erase full chip) before it runs this
 * layout -- there is no migration.
 *
 * Endurance of the Retain sector, ESTIMATE ONLY (the ~10,000 erase-cycle figure
 * usually quoted for STM32H5 Flash is NOT yet checked against the datasheet of
 * the part in use): one page is written per save, and only when a retain value
 * changed, so at most 24 h / RETAIN_SNAPSHOT_PERIOD_MS saves a day. With the
 * 10 minute period set in the board's splcopts.h that is at most 144 pages a
 * day; the sector holds 54 main pages, so the sector is erased about once per
 * 54 saves = at most ~2.7 erases a day, ~3,700 days (~10 years) for 10,000
 * erases, and typically much longer because most periods save nothing. A
 * shorter RETAIN_SNAPSHOT_PERIOD_MS shrinks this budget in proportion; re-check
 * before allowing very short periods.
 */

#if STM32H5_PLATFORM

#include <stdint.h>

/* FLASH_BASE (0x08000000) is a CMSIS device-header macro (Drivers/CMSIS/
 * Device/ST/STM32H5xx/Include/stm32h523xx.h), needed below. This file is
 * consumed from Layer 3 (services/plc_retain.c) as well as Layer 0
 * (platforms/stm32/stm32h5/), and Layer 3 has no reason to already have
 * included any HAL/CMSIS header itself before reaching for "where is
 * Flash laid out" -- unlike a stm32h5_*.h file, which always sits behind
 * `#if STM32H5_PLATFORM` and can assume stm32h5xx_hal.h is already
 * pulled in by the same guard. So this header includes it directly,
 * making itself self-contained rather than relying on whoever included
 * it to have done so first. Safe to include unconditionally (not gated
 * behind STM32H5_PLATFORM) because this file, by construction, only
 * ever describes the STM32H5's own Flash layout -- a build for a
 * different chip would use a different splc_flash_define.h entirely,
 * not this same file with a different platform branch inside it. */
#include "stm32h5xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --- Flash geometry (derived from SPLC_FLASH_SIZE_KB) ------------------ */
#define SPLC_FLASH_SECTOR_SIZE          0x2000U                                  /* 8 KB, all STM32H5 */
#define SPLC_FLASH_TOTAL_SIZE           ((uint32_t)SPLC_FLASH_SIZE_KB * 1024U)
#define SPLC_FLASH_BANK_SIZE            (SPLC_FLASH_TOTAL_SIZE / 2U)             /* two equal banks */
#define SPLC_FLASH_SECTOR_COUNT         (SPLC_FLASH_TOTAL_SIZE / SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_END_ADDR             (FLASH_BASE + SPLC_FLASH_TOTAL_SIZE)     /* one past the last byte */

/* --- Region sizes, in sectors (the product options) -------------------- */
#ifndef SPLC_FLASH_STORE_RULE_NUM
#error "SPLC_FLASH_STORE_RULE_NUM is not defined (default in config/splc_opt.h)"
#endif
#ifndef SPLC_FLASH_STORE_PAYLOAD_NUM
#error "SPLC_FLASH_STORE_PAYLOAD_NUM is not defined (default in config/splc_opt.h)"
#endif
#ifndef SPLC_FLASH_STORE_RETAIN_NUM
#error "SPLC_FLASH_STORE_RETAIN_NUM is not defined (default in config/splc_opt.h)"
#endif
#ifndef SPLC_FLASH_STORE_CONFIG_NUM
#error "SPLC_FLASH_STORE_CONFIG_NUM is not defined (default in config/splc_opt.h)"
#endif

#define SPLC_FLASH_RULE_TABLE_SECTORS   ((uint32_t)(SPLC_FLASH_STORE_RULE_NUM))
#define SPLC_FLASH_PAYLOAD_SECTORS      ((uint32_t)(SPLC_FLASH_STORE_PAYLOAD_NUM))
#define SPLC_FLASH_RETAIN_SECTORS       ((uint32_t)(SPLC_FLASH_STORE_RETAIN_NUM))
#define SPLC_FLASH_CONFIG_SECTORS       ((uint32_t)(SPLC_FLASH_STORE_CONFIG_NUM))
#define SPLC_FLASH_RETAIN_BACKUP_SECTORS 1U   /* fixed, whatever RETAIN_NUM is */
#define SPLC_FLASH_CERT_SECTORS         1U    /* fixed, not an option */

/* Sectors of the whole data area: rule + payload + retain + 1 retain backup + 1 cert + config. */
#define SPLC_FLASH_DATA_SECTORS         (SPLC_FLASH_RULE_TABLE_SECTORS + SPLC_FLASH_PAYLOAD_SECTORS + \
                                         SPLC_FLASH_RETAIN_SECTORS + SPLC_FLASH_RETAIN_BACKUP_SECTORS + \
                                         SPLC_FLASH_CERT_SECTORS + SPLC_FLASH_CONFIG_SECTORS)
#define SPLC_FLASH_DATA_SIZE            (SPLC_FLASH_DATA_SECTORS * SPLC_FLASH_SECTOR_SIZE)

/* End of the data area (one byte past its last sector). Default: the end of the
 * chip. A host that owns the end of the Flash declares where the data area ends
 * with SPLC_FLASH_DATA_ADDR (config/splc_opt.h). NOTE: before layout v2 this macro
 * was the LOWEST address of a 40 KB hole; it is now the END address. */
#ifdef SPLC_FLASH_DATA_ADDR
#define SPLC_FLASH_DATA_BASE_ADDR       ((uint32_t)(SPLC_FLASH_DATA_ADDR))
#else
#define SPLC_FLASH_DATA_BASE_ADDR       (SPLC_FLASH_END_ADDR)
#endif

/* Lowest address of the data area (= the Config region); the firmware must end below it. */
#define SPLC_FLASH_DATA_LOW_ADDR        (SPLC_FLASH_DATA_BASE_ADDR - SPLC_FLASH_DATA_SIZE)

/* A bad SPLC_FLASH_SIZE_KB or region size must stop the build, not erase code at run time. */
#ifndef __cplusplus
_Static_assert((SPLC_FLASH_SIZE_KB) % 16 == 0,
               "SPLC_FLASH_SIZE_KB must be a multiple of 16 (two banks of whole 8 KB sectors)");
_Static_assert((SPLC_FLASH_SIZE_KB) >= 128 && (SPLC_FLASH_SIZE_KB) <= 2048,
               "SPLC_FLASH_SIZE_KB outside the 128..2048 KB range of the STM32H5 family");
_Static_assert(SPLC_FLASH_RULE_TABLE_SECTORS >= 1U && SPLC_FLASH_PAYLOAD_SECTORS >= 1U && SPLC_FLASH_RETAIN_SECTORS >= 1U && SPLC_FLASH_CONFIG_SECTORS >= 1U,
               "SPLC_FLASH_STORE_RULE_NUM / _PAYLOAD_NUM / _RETAIN_NUM / _CONFIG_NUM must each be at least 1");
_Static_assert(SPLC_FLASH_RETAIN_SECTORS == 1U,
               "plc_retain.c implements the one-sector page log only (two one-sector sides swap roles): SPLC_FLASH_STORE_RETAIN_NUM must be 1");
_Static_assert(SPLC_FLASH_DATA_SIZE <= SPLC_FLASH_BANK_SIZE,
               "the data sectors do not fit in bank 2 of this Flash size");
_Static_assert(SPLC_FLASH_DATA_BASE_ADDR % SPLC_FLASH_SECTOR_SIZE == 0U,
               "SPLC_FLASH_DATA_ADDR must be 8 KB (sector) aligned");
_Static_assert(SPLC_FLASH_DATA_BASE_ADDR <= SPLC_FLASH_END_ADDR,
               "SPLC_FLASH_DATA_ADDR lies beyond the end of the Flash");
_Static_assert(SPLC_FLASH_DATA_LOW_ADDR >= FLASH_BASE + SPLC_FLASH_BANK_SIZE,
               "the data sectors must lie entirely inside bank 2 of the Flash");
#endif

/* --- Region addresses (lowest address of each region) ------------------
 * Laid out downwards from SPLC_FLASH_DATA_BASE_ADDR, see the table at the top. */
#define SPLC_FLASH_RULE_TABLE_ADDR      (SPLC_FLASH_DATA_BASE_ADDR - SPLC_FLASH_RULE_TABLE_SIZE)
#define SPLC_FLASH_PAYLOAD_ADDR         (SPLC_FLASH_RULE_TABLE_ADDR - SPLC_FLASH_PAYLOAD_SIZE)
#define SPLC_FLASH_RETAIN_BASE_ADDR     (SPLC_FLASH_PAYLOAD_ADDR - SPLC_FLASH_RETAIN_TOTAL_SIZE)
#define SPLC_FLASH_RETAIN_BACKUP_ADDR   (SPLC_FLASH_RETAIN_BASE_ADDR - SPLC_FLASH_RETAIN_BACKUP_SECTORS * SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_CERT_ADDR            (SPLC_FLASH_RETAIN_BACKUP_ADDR - SPLC_FLASH_CERT_SECTORS * SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_CONFIG_ADDR          (SPLC_FLASH_CERT_ADDR - SPLC_FLASH_CONFIG_SIZE)

/* Size in bytes of each region (one copy each). */
#define SPLC_FLASH_RULE_TABLE_SIZE      (SPLC_FLASH_RULE_TABLE_SECTORS * SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_PAYLOAD_SIZE         (SPLC_FLASH_PAYLOAD_SECTORS * SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_RETAIN_TOTAL_SIZE    (SPLC_FLASH_RETAIN_SECTORS * SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_CONFIG_SIZE          (SPLC_FLASH_CONFIG_SECTORS * SPLC_FLASH_SECTOR_SIZE)

#ifndef __cplusplus
_Static_assert(SPLC_FLASH_CONFIG_ADDR == SPLC_FLASH_DATA_LOW_ADDR,
               "the Config region must be the lowest region of the data area");
#endif

/* --- Security sector (not a data region; see the comment at the top) ---- */
#define SPLC_FLASH_SECURITY_SECTORS     1U    /* fixed, not an option */
#define SPLC_FLASH_SECURITY_SIZE        (SPLC_FLASH_SECURITY_SECTORS * SPLC_FLASH_SECTOR_SIZE)
#define SPLC_FLASH_SECURITY_ADDR        (SPLC_FLASH_DATA_LOW_ADDR - SPLC_FLASH_SECURITY_SIZE)
#define SPLC_FLASH_SECURITY_BLOCK_SIZE  256U  /* the factory block at the start of the sector */

/* The firmware image must end at or below this address. */
#define SPLC_FLASH_FIRMWARE_LIMIT_ADDR  SPLC_FLASH_SECURITY_ADDR

#ifndef __cplusplus
_Static_assert(SPLC_FLASH_SECURITY_ADDR % SPLC_FLASH_SECTOR_SIZE == 0U,
               "the Security sector must be 8 KB (sector) aligned");
_Static_assert(SPLC_FLASH_SECURITY_ADDR >= FLASH_BASE + SPLC_FLASH_BANK_SIZE,
               "the Security sector must lie inside bank 2 of the Flash");
_Static_assert(SPLC_FLASH_SECURITY_BLOCK_SIZE <= SPLC_FLASH_SECURITY_SIZE,
               "the Security block must fit in its sector");
_Static_assert(SPLC_FLASH_DATA_SIZE + SPLC_FLASH_SECURITY_SIZE <= SPLC_FLASH_BANK_SIZE,
               "the data sectors plus the Security sector do not fit in bank 2");
#endif

/*
 * Retain page log (format v1): ONE sector, append-only, 144-byte pages.
 * (Format v1 was run on a board: check_flash_layout.py / test_retain_1sector.py PASS,
 * see docs/handoff.md section 102. The 3-sector layout around it is gone.)
 *
 * Page layout (big-endian, like every other record in this project):
 *   offset 0..3     uint32_t seq_num   newer page = larger number
 *   offset 4..5     uint16_t fmt_count high byte SPLC_RETAIN_PAGE_FMT (0xA5),
 *                                      low byte = number of values that follow
 *   offset 6..7     uint16_t crc16     CRC-16/MODBUS over the WHOLE page, with
 *                                      this field taken as 0 (padding included)
 *   offset 8..135   32 x int32_t value value i belongs to the i-th retain tag
 *                                      (tag_vreg_retain_base_index() + i)
 *   offset 136..143 padding            written as 0, inside the CRC
 *
 * 144 = 9 x 16, so every page starts on a 16-byte (quad-word) boundary and the
 * H5 driver can program it (each quad-word is programmed once between erases).
 * (STM32H5 programs 16-byte quad-words only; a record size that is not a multiple
 * of 16 makes every other slot misaligned and HAL_FLASH_Program() rejects it --
 * found on real hardware with the former 200-byte record, hence the round-up.)
 *
 * Sector use: pages are written in increasing order. The main loop uses pages
 * 0..SPLC_RETAIN_MAIN_PAGES-1. The last SPLC_RETAIN_PVD_RESERVE_PAGES pages are
 * kept for the low-voltage (PVD) emergency write, which never erases. When the
 * main loop needs a page and only the reserve is left, it erases the sector and
 * writes the current values to page 0.
 */
#define SPLC_RETAIN_TAG_COUNT           32U   /* v1.9 VREG_RETAIN range size */
#define SPLC_RETAIN_PAGE_HEADER_SIZE    8U    /* seq_num(4) + fmt_count(2) + crc16(2) */
#define SPLC_RETAIN_PAGE_VALUE_SIZE     4U    /* int32 value, no tag_index */
#define SPLC_RETAIN_PAGE_FMT            0xA5U /* high byte of fmt_count: marks the format */
#define SPLC_RETAIN_PAGE_SIZE           ((SPLC_RETAIN_PAGE_HEADER_SIZE + SPLC_RETAIN_PAGE_VALUE_SIZE * SPLC_RETAIN_TAG_COUNT + 15U) & ~15U) /* 144 bytes (136 rounded up to a 16-byte multiple) */
#define SPLC_RETAIN_PAGES_PER_SECTOR    (SPLC_FLASH_SECTOR_SIZE / SPLC_RETAIN_PAGE_SIZE) /* 56 */
#define SPLC_RETAIN_PVD_RESERVE_PAGES   2U    /* last pages, for the PVD interrupt write only */
#define SPLC_RETAIN_MAIN_PAGES          (SPLC_RETAIN_PAGES_PER_SECTOR - SPLC_RETAIN_PVD_RESERVE_PAGES) /* 54 */

#ifndef __cplusplus
_Static_assert(SPLC_RETAIN_PAGE_SIZE % 16U == 0U,
               "a retain page must be a whole number of 16-byte quad-words");
_Static_assert(SPLC_RETAIN_PAGE_SIZE >= SPLC_RETAIN_PAGE_HEADER_SIZE + SPLC_RETAIN_PAGE_VALUE_SIZE * SPLC_RETAIN_TAG_COUNT,
               "a retain page must hold the header and every tag value");
_Static_assert(SPLC_RETAIN_TAG_COUNT <= 255U,
               "the tag count is stored in one byte of fmt_count");
_Static_assert(SPLC_RETAIN_PVD_RESERVE_PAGES >= 1U && SPLC_RETAIN_PAGES_PER_SECTOR > SPLC_RETAIN_PVD_RESERVE_PAGES + 1U,
               "the retain sector must hold more pages than the PVD reserve");
_Static_assert(SPLC_RETAIN_PAGE_SIZE * SPLC_RETAIN_PAGES_PER_SECTOR <= SPLC_FLASH_RETAIN_TOTAL_SIZE,
               "the retain pages must fit in the retain region");
#endif

/*
 * Rule record (ONE copy) on-Flash layout, per
 * services/plc_rule_flash/plc_rule_flash.h:
 *
 *   struct {
 *       uint32_t seq_num;
 *       uint16_t rule_count; // bit 15 = "FB section present" flag,
 *                             // bit 14 = "FB section is the V2 128-byte
 *                             //   image" (only meaningful with bit 15;
 *                             //   clear = the legacy 112-byte image),
 *                             // bits 0..13 = the real rule count
 *       uint16_t crc16;      // field-embedded CRC-16/MODBUS over the
 *                             // whole record (this field itself zeroed
 *                             // during calculation), NOT the same scope
 *                             // as rule_table_wire_crc16()'s own CRC --
 *                             // see plc_rule_flash.h for why.
 *       // followed by: rule_count x 32-byte wire image, via
 *       // rule_record_to_wire() (plc_modbus_cfg.h)
 *       // then, only if the FB flag is set: the Function Block config
 *       // image (plc_fb_export(): 128 bytes, or 112 bytes in a record
 *       // written before Step 8d), covered by the same crc16.
 *       // then, only if the MQTT flag (bit 13) is set: the MQTT config
 *       // section (SPLC_RULE_FLASH_MQTT_SIZE = 1220 bytes: payload_seq(4) + the
 *       // plc_mqtt_export() image, 1216 bytes), covered by the same crc16.
 *   };
 *
 * As with the Retain record layout above, this file intentionally does
 * not declare the actual struct -- only size constants -- to stay a pure
 * "where and how big" memory-map header. SPLC_RULE_FLASH_RECORD_MAX_SIZE
 * is the upper bound at MAX_RULES rules (100 by default); actual on-Flash records
 * are usually smaller (SPLC_RULE_FLASH_HEADER_SIZE + rule_count * 32
 * [+ the FB image size if the FB flag is set]) and
 * services/plc_rule_flash/plc_rule_flash.c reads/writes exactly that
 * many bytes, not this fixed maximum.
 */
#define SPLC_RULE_FLASH_HEADER_SIZE       8U    /* seq_num(4) + rule_count(2) + crc16(2) */
#define SPLC_RULE_FLASH_RECORD_WIRE_SIZE  32U   /* one rule's wire image, matches SPLC_RuleRecord's Modbus layout */
/* MAX_RULES is the product option from config/splc_opt.h (reached through
 * sx_platform_config.h, which this file already includes), not from Layer 2:
 * a Flash memory map still needs nothing from core/. plc_rule_flash.c
 * cross-checks the resulting size with a compile-time static assertion. */
#define SPLC_RULE_FLASH_FB_SIZE           128U  /* FB config image written by Step 8d firmware (plc_fb.h PLC_FB_FLASH_SIZE), cross-checked in plc_rule_flash.c */
#define SPLC_RULE_FLASH_FB_SIZE_V1        112U  /* Legacy image (before Step 8d: no Timer rule binding), read-only (plc_fb.h PLC_FB_FLASH_SIZE_V1) */
#define SPLC_RULE_FLASH_FB_FLAG           0x8000U /* bit 15 of the rule_count field: FB section present */
#define SPLC_RULE_FLASH_FB_V2_FLAG        0x4000U /* bit 14 of the rule_count field: the FB section is the 128-byte image (else 112) */
/* Bit 13 of the rule_count field: an MQTT section (SPLC_RULE_FLASH_MQTT_SIZE
 * bytes, docs/plc_mqtt_design.md section 6) follows the FB section. Only a
 * build with SPLC_MQTT_ENABLE=1 knows this flag. A build with it 0 keeps the
 * old 14-bit count mask, so it reads such a record as "count > MAX_RULES" and
 * rejects it exactly like any other record it does not understand (the same
 * downgrade rule as for the FB flags: a fresh Deploy is needed). That keeps
 * the MQTT=0 build byte-for-byte the same size as before.
 *
 * MQTT section (MQTT map v2) = payload_seq (4 B, big-endian) followed by the plc_mqtt_export() image
 * (1216 B): the 64-register HEADER of the 8 publish blocks (8 x 128 B = 1024 B: topic, tags, interval,
 * ...) and the broker image (96 registers = 192 B). The publish TEMPLATES (8 x 512 B) are NOT in the
 * record: they live in the Payload sector (services/plc_payload_flash), and `payload_seq` names the
 * generation of that sector these headers belong to (0 = every template empty). */
#define SPLC_RULE_FLASH_MQTT_FLAG         0x2000U /* bit 13 of the rule_count field: MQTT section present */
#define SPLC_RULE_FLASH_MQTT_SEQ_SIZE     4U      /* payload_seq at the start of the MQTT section */
#define SPLC_RULE_FLASH_MQTT_SIZE         1220U    /* payload_seq 4 B + 8 publish headers x 128 B + broker 192 B; cross-checked against PLC_MQTT_FLASH_SIZE in plc_rule_flash.c */

/* Flag bits 12, 11, 9, 8 and 7 of the rule_count field (MB_READ, tag types, MB_WRITE, Zigbee, Last Will)
 * were the flags of sections that now live in the Config record (see "Config record" at the end of this
 * file). They are no longer flags: the count mask below includes them, so a record that still has one set
 * reads as "count > MAX_RULES" and is rejected (flash layout v2.1 has no migration: erase the chip). */

/* Bit 10 of the rule_count field: an MQTT Subscribe section (SPLC_RULE_FLASH_SUB_SIZE
 * bytes = 8 blocks x 88 used registers, big-endian as on the wire, the 40 reserved registers of a
 * block are not stored; plc_mqtt_sub.h) follows
 * the tag-type section -- the LAST section, so a build with SPLC_MQTT_SUB_ENABLE=0
 * moves no offset (layout: header | rules | FB | MQTT | SUB | EXT). Only a
 * build with SPLC_MQTT_SUB_ENABLE=1 knows this flag; a build with it 0 keeps bit 10
 * in its count mask (same downgrade rule as the other flags). */
#define SPLC_RULE_FLASH_SUB_FLAG          0x0400U /* bit 10 of the rule_count field: MQTT Subscribe section present */
#define SPLC_RULE_FLASH_SUB_SIZE          1408U   /* 8 x 88 registers x 2 B; cross-checked against PLC_MQTT_SUB_FLASH_SIZE in plc_rule_flash.c */

/* Phase 2 EXTENSION section (NOT built, NOT run on a board yet). It sits after the SUB section, i.e. at
 * the very end of the record (layout: header | rules | FB | MQTT | SUB | EXT). It has no flag bit of its own: the rule_count field has none left. It is announced by the
 * combination (bit 15, bit 14) = (0, 1) of the rule_count field:
 *     (1,0)  FB present, legacy 112-byte image     (old records)
 *     (1,1)  FB present, V2 128-byte image         (every record written so far, 0xC000)
 *     (0,1)  FB V2 128-byte image present AND an EXT section follows   <-- new, phase 2
 *     (0,0)  no FB section
 * Before phase 2 the combination (0,1) was never written; rule_flash_split_field() used to read bit 15 = 0
 * as "no FB section", so a firmware without phase 2 reads such a record with a wrong size and rejects it
 * (CRC) -- downgrade to an older firmware loses the rules (see docs/handoff.md). The EXT section is written
 * ONLY when at least one phase-2 block has content, so a device that does not use them keeps writing
 * records byte-identical to the old ones (bit 15 and bit 14 both set, 0xC000).
 *
 * EXT section = header SPLC_RULE_FLASH_EXT_HDR_SIZE (4 B, big-endian: 16 extension flag bits, then 16
 * reserved bits written as 0) followed by the segments whose flag is set, in bit order:
 *     bit 0  PULSE        SPLC_RULE_FLASH_EXT_PULSE_SIZE  256 B  (8 blocks x 32 B, plc_pulse.h)
 * (bits 1 and 2 were the MQTT publish 4..7 and subscribe 2..7 segments of the old map: gone with MQTT
 * map v2, which has 8 + 8 blocks in the MQTT and Subscribe sections; a record that sets them is rejected.)
 * All of it is covered by the same crc16 as the rest of the record. */
#define SPLC_RULE_FLASH_EXT_FLAG_VALUE    0x4000U /* (bit 15, bit 14) = (0, 1): FB V2 present + EXT section follows */
#define SPLC_RULE_FLASH_EXT_FLAG_MASK     0xC000U /* the two bits that carry that combination */
#define SPLC_RULE_FLASH_EXT_HDR_SIZE      4U      /* 16 extension flag bits + 16 reserved bits */
#define SPLC_RULE_FLASH_EXT_BIT_PULSE     0x0001U /* header flag bit 0: PULSE segment present */
#define SPLC_RULE_FLASH_EXT_KNOWN_BITS    (SPLC_RULE_FLASH_EXT_BIT_PULSE)
#define SPLC_RULE_FLASH_EXT_PULSE_SIZE    256U    /* 8 x 32 B; cross-checked against PLC_PULSE_FLASH_SIZE in plc_rule_flash.c */

/* The flag bits THIS build owns (0 for a feature that is compiled out): they are
 * taken out of the count mask. */
#if SPLC_MQTT_ENABLE
#define SPLC_RULE_FLASH_MQTT_RESERVE      SPLC_RULE_FLASH_MQTT_SIZE
#define SPLC_RULE_FLASH_MQTT_OWNED_FLAG   SPLC_RULE_FLASH_MQTT_FLAG
#else
#define SPLC_RULE_FLASH_MQTT_RESERVE      0U
#define SPLC_RULE_FLASH_MQTT_OWNED_FLAG   0U
#endif
#if SPLC_MQTT_SUB_ENABLE
#define SPLC_RULE_FLASH_SUB_RESERVE       SPLC_RULE_FLASH_SUB_SIZE
#define SPLC_RULE_FLASH_SUB_OWNED_FLAG    SPLC_RULE_FLASH_SUB_FLAG
#else
#define SPLC_RULE_FLASH_SUB_RESERVE       0U
#define SPLC_RULE_FLASH_SUB_OWNED_FLAG    0U
#endif
/* Worst-case bytes of the EXT section for THIS build: the header plus every segment whose feature is
 * compiled in (0 when none is: then the build has no EXT section at all). The section itself is optional
 * per record. It owns no bit of the count mask (it uses the bit 15/14 combination, see above). */
#if SPLC_PULSE_ENABLE
#define SPLC_RULE_FLASH_EXT_PULSE_RESERVE SPLC_RULE_FLASH_EXT_PULSE_SIZE
#else
#define SPLC_RULE_FLASH_EXT_PULSE_RESERVE 0U
#endif
#define SPLC_RULE_FLASH_EXT_SEGS_RESERVE  (SPLC_RULE_FLASH_EXT_PULSE_RESERVE)
#define SPLC_RULE_FLASH_EXT_RESERVE       ((SPLC_RULE_FLASH_EXT_SEGS_RESERVE) != 0U ? (SPLC_RULE_FLASH_EXT_HDR_SIZE + SPLC_RULE_FLASH_EXT_SEGS_RESERVE) : 0U)
/* The real rule count: bits 0..13 minus the flags this build owns (0x3FFF; minus bit 13 with MQTT, bit 10 with
 * MQTT SUB; 0x1BFF at most, MAX_RULES is at most 100). */
#define SPLC_RULE_FLASH_COUNT_MASK        ((uint16_t)(0x3FFFU & ~(SPLC_RULE_FLASH_MQTT_OWNED_FLAG | SPLC_RULE_FLASH_SUB_OWNED_FLAG)))
#define SPLC_RULE_FLASH_RECORD_MAX_SIZE   (SPLC_RULE_FLASH_HEADER_SIZE + (uint32_t)MAX_RULES * SPLC_RULE_FLASH_RECORD_WIRE_SIZE + SPLC_RULE_FLASH_FB_SIZE + SPLC_RULE_FLASH_MQTT_RESERVE + SPLC_RULE_FLASH_SUB_RESERVE + SPLC_RULE_FLASH_EXT_RESERVE) /* 3336 bytes at MAX_RULES = 100 (+1220 with SPLC_MQTT_ENABLE=1, +1408 with SPLC_MQTT_SUB_ENABLE=1, +260 for the optional EXT section with SPLC_PULSE_ENABLE=1: 4 B header + 256 PULSE; 6224 with everything on) */
_Static_assert(SPLC_RULE_FLASH_RECORD_MAX_SIZE <= SPLC_FLASH_RULE_TABLE_SIZE,
               "a rule record must fit in SPLC_FLASH_STORE_RULE_NUM sectors");

/*
 * Config record (flash layout v2.2; services/plc_config_flash/plc_config_flash.h)
 * ---------------------------------------------------------------------------
 * ONE copy in the Config region (SPLC_FLASH_CONFIG_ADDR, config_num sectors). It is written LAST of a
 * Deploy (Payload, then Rule, then Config) and is tied to the Rule record by deploy_id = the Rule
 * record's seq_num. Layout, big-endian, header = ONE 16-byte quad-word programmed LAST:
 *
 *   offset 0..3    uint32_t deploy_id  seq_num of the Rule record it was saved with (never 0)
 *   offset 4..5    uint16_t magic      SPLC_CONFIG_FLASH_MAGIC
 *   offset 6..7    uint16_t crc16      CRC-16/MODBUS over header + body, this field counted as 0
 *   offset 8..9    uint16_t ver        SPLC_CONFIG_FLASH_VER
 *   offset 10..11  uint16_t flags      SPLC_CONFIG_FLASH_BIT_*: which sections follow
 *   offset 12..13  uint16_t body_len   bytes after the header (sum of the sections present)
 *   offset 14..15  reserved            written as 0, inside the CRC
 *   offset 16..    sections in flag-bit order: MB_READ | MB_WRITE | TYPES | ZIGBEE | WILL | WIFI |
 *                  BROKER | OUTBOUND | SUB
 *
 * Sections hold the plc_*_export() images. BROKER (192 B) = plc_mqtt_broker_export(). OUTBOUND
 * (2056 B) = payload_seq (4 B) + payload_crc32 (4 B, CRC-32/ISO-HDLC of the whole Payload sector;
 * both 0 when every slot payload is empty) + plc_mqtt_outbound_export() (16 x 128 B). SUB (1408 B)
 * = plc_mqtt_sub_export(). The Last Will section
 * is written only when a Will is configured (plc_mqtt_will_is_default() == false). A flag bit this
 * build does not know, a ver it does not know, or a body_len that disagrees with the flags makes
 * the record invalid. A section whose feature is compiled out of the build that READS the record
 * is stepped over (its size is known from the bit).
 *
 * The Wi-Fi section (bit 0x0020, 114 B) is the image of registers 0x1300..0x1338 (57 registers,
 * big-endian, same mould as the Zigbee and Last Will images) written by plc_wifi_export() and
 * restored by plc_wifi_import(). There is NO default Wi-Fi: everything comes from the App, so the
 * section is written on every Deploy of a build with SPLC_WIFI_ENABLE=1 (also with Enable = 0).
 * A record of version 1 (layout v2.1) is rejected: there is no migration. */
#define SPLC_CONFIG_FLASH_HEADER_SIZE     16U
#define SPLC_CONFIG_FLASH_MAGIC           0x4346U /* 'C' 'F' */
#define SPLC_CONFIG_FLASH_VER             2U

#define SPLC_CONFIG_FLASH_BIT_MB          0x0001U /* MB_READ section (plc_mbm.h) */
#define SPLC_CONFIG_FLASH_BIT_MBW         0x0002U /* MB_WRITE section (plc_mbw.h) */
#define SPLC_CONFIG_FLASH_BIT_TYPES       0x0004U /* tag-type table (plc_tagtype.h) */
#define SPLC_CONFIG_FLASH_BIT_ZIGBEE      0x0008U /* Zigbee port configuration (plc_zigbee.h) */
#define SPLC_CONFIG_FLASH_BIT_WILL        0x0010U /* MQTT Last Will (plc_mqtt.h) */
#define SPLC_CONFIG_FLASH_BIT_WIFI        0x0020U /* Wi-Fi configuration (plc_wifi.h), registers 0x1300..0x1338 */
#define SPLC_CONFIG_FLASH_BIT_BROKER      0x0040U /* MQTT broker (plc_mqtt.h) */
#define SPLC_CONFIG_FLASH_BIT_OUTBOUND    0x0080U /* Payload reference + 16 Outbound slot headers (plc_mqtt.h) */
#define SPLC_CONFIG_FLASH_BIT_SUB         0x0100U /* MQTT Subscribe blocks (plc_mqtt_sub.h) */
#define SPLC_CONFIG_FLASH_KNOWN_BITS      (SPLC_CONFIG_FLASH_BIT_MB | SPLC_CONFIG_FLASH_BIT_MBW | \
                                           SPLC_CONFIG_FLASH_BIT_TYPES | SPLC_CONFIG_FLASH_BIT_ZIGBEE | \
                                           SPLC_CONFIG_FLASH_BIT_WILL | SPLC_CONFIG_FLASH_BIT_WIFI | \
                                           SPLC_CONFIG_FLASH_BIT_BROKER | SPLC_CONFIG_FLASH_BIT_OUTBOUND | \
                                           SPLC_CONFIG_FLASH_BIT_SUB)

#define SPLC_CONFIG_FLASH_MB_SIZE         640U    /* 4 x 128 B blocks + 128 B RS-485 port table; = PLC_MBM_FLASH_SIZE */
#define SPLC_CONFIG_FLASH_MBW_SIZE        512U    /* 4 x 128 B blocks; = PLC_MBW_FLASH_SIZE */
#define SPLC_CONFIG_FLASH_TYPES_SIZE      128U    /* one byte per tag; = PLC_TAGTYPE_FLASH_SIZE */
#define SPLC_CONFIG_FLASH_ZIGBEE_SIZE     64U     /* 32 registers 0x1700..0x171F; = PLC_ZIGBEE_FLASH_SIZE */
#define SPLC_CONFIG_FLASH_WILL_SIZE       64U     /* 32 registers 0x3860..0x387F; = PLC_MQTT_WILL_FLASH_SIZE */
#define SPLC_CONFIG_FLASH_WIFI_SIZE       114U    /* 57 registers 0x1300..0x1338; = PLC_WIFI_FLASH_SIZE (cross-checked in plc_config_flash.c) */
#define SPLC_CONFIG_FLASH_BROKER_SIZE     192U    /* = PLC_MQTT_BROKER_FLASH_SIZE */
#define SPLC_CONFIG_FLASH_PAYREF_SIZE     8U      /* payload_seq 4 B + payload_crc32 4 B */
#define SPLC_CONFIG_FLASH_OUTBOUND_SIZE   2056U   /* PAYREF + PLC_MQTT_FLASH_SIZE (16 x 128 B) */
#define SPLC_CONFIG_FLASH_SUB_SIZE        1408U   /* = PLC_MQTT_SUB_FLASH_SIZE */

/* Worst-case body bytes of THIS build: the sections of every feature that is compiled in. */
#if SPLC_MBM_ENABLE
#define SPLC_CONFIG_FLASH_MB_RESERVE      SPLC_CONFIG_FLASH_MB_SIZE
#else
#define SPLC_CONFIG_FLASH_MB_RESERVE      0U
#endif
#if SPLC_MBW_ENABLE
#define SPLC_CONFIG_FLASH_MBW_RESERVE     SPLC_CONFIG_FLASH_MBW_SIZE
#else
#define SPLC_CONFIG_FLASH_MBW_RESERVE     0U
#endif
#if SPLC_REAL_ENABLE
#define SPLC_CONFIG_FLASH_TYPES_RESERVE   SPLC_CONFIG_FLASH_TYPES_SIZE
#else
#define SPLC_CONFIG_FLASH_TYPES_RESERVE   0U
#endif
#if SPLC_ZIGBEE_ENABLE
#define SPLC_CONFIG_FLASH_ZIGBEE_RESERVE  SPLC_CONFIG_FLASH_ZIGBEE_SIZE
#else
#define SPLC_CONFIG_FLASH_ZIGBEE_RESERVE  0U
#endif
#if SPLC_MQTT_ENABLE
#define SPLC_CONFIG_FLASH_WILL_RESERVE    SPLC_CONFIG_FLASH_WILL_SIZE
#else
#define SPLC_CONFIG_FLASH_WILL_RESERVE    0U
#endif
#if SPLC_WIFI_ENABLE
#define SPLC_CONFIG_FLASH_WIFI_RESERVE    SPLC_CONFIG_FLASH_WIFI_SIZE
#else
#define SPLC_CONFIG_FLASH_WIFI_RESERVE    0U
#endif
#if SPLC_MQTT_ENABLE
#define SPLC_CONFIG_FLASH_MQTT_CONN_RESERVE (SPLC_CONFIG_FLASH_BROKER_SIZE + SPLC_CONFIG_FLASH_OUTBOUND_SIZE)
#else
#define SPLC_CONFIG_FLASH_MQTT_CONN_RESERVE 0U
#endif
#if SPLC_MQTT_SUB_ENABLE
#define SPLC_CONFIG_FLASH_SUB_RESERVE     SPLC_CONFIG_FLASH_SUB_SIZE
#else
#define SPLC_CONFIG_FLASH_SUB_RESERVE     0U
#endif
#define SPLC_CONFIG_FLASH_RECORD_MAX_SIZE (SPLC_CONFIG_FLASH_HEADER_SIZE + SPLC_CONFIG_FLASH_MB_RESERVE + \
                                           SPLC_CONFIG_FLASH_MBW_RESERVE + SPLC_CONFIG_FLASH_TYPES_RESERVE + \
                                           SPLC_CONFIG_FLASH_ZIGBEE_RESERVE + SPLC_CONFIG_FLASH_WILL_RESERVE + \
                                           SPLC_CONFIG_FLASH_WIFI_RESERVE + SPLC_CONFIG_FLASH_MQTT_CONN_RESERVE + \
                                           SPLC_CONFIG_FLASH_SUB_RESERVE) /* 5194 with everything on (5080 without Wi-Fi) */
_Static_assert(SPLC_CONFIG_FLASH_RECORD_MAX_SIZE <= SPLC_FLASH_CONFIG_SIZE,
               "a config record must fit in SPLC_FLASH_STORE_CONFIG_NUM sectors");

#endif // STM32H5_PLATFORM

#ifdef __cplusplus
}
#endif

#endif /* SPLC_FLASH_DEFINE_H */