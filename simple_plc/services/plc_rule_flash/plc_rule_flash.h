#ifndef PLC_RULE_FLASH_H
#define PLC_RULE_FLASH_H

/*
 * plc_rule_flash.h - Layer 3 (PLC Application Services)
 *
 * Persists the Active Rule Table (core/plc_rule/plc_rule.c's
 * g_rule_table[]) across power loss, in ONE Flash region of rule_num sectors
 * (SPLC_FLASH_RULE_TABLE_ADDR, see platforms/stm32/stm32h5/flash_define/
 * splc_flash_define.h). Kept as its own file rather than folded into
 * plc_retain.c (different record format and purpose) or plc_modbus_cfg.c
 * (already large; this is one self-contained state machine).
 *
 * --- Single copy (flash layout v2.1: the Rule A/B pair is gone) -----------
 *
 * There is no backup: if the record is damaged the user reloads the rules.
 *
 * On plc_rule_flash_save() (called right after rule_table_commit() succeeds in
 * RAM, from plc_modbus_cfg.c's write_commit_command()):
 *   1. (MQTT builds) write the Payload sector when the templates changed.
 *   2. Erase the region and stream the new record into it, the 16-byte header
 *      (seq_num/rule_count/crc16) programmed LAST.
 *   3. Read it back: CRC valid AND seq_num == the new one, else the save is
 *      reported as failed (the seq_num check catches a write that was ignored
 *      while the old record survived).
 * A power cut during step 2 leaves the header erased or the CRC wrong: "no
 * valid record", never half-written data. At boot plc_rule_flash_load() then
 * starts with an empty rule table. The RAM table is unaffected by a failed save.
 *
 * --- Deploy order and the Config record (flash layout v2.1) ----------------
 *
 * plc_rule_flash_save() is the whole Deploy: Payload (when the templates changed), then THIS record, then
 * the Config record (plc_config_flash.h: MB_READ, MB_WRITE, tag types, Zigbee, Last Will). The Config
 * record carries deploy_id = this record's seq_num (the header has no extra field), so the two are tied
 * together; a false return means one of the three did not verify. New seq_num = 1 + max(this record's
 * seq_num, the Config's deploy_id now in Flash).
 * At boot plc_rule_flash_load() applies the Config sections only when the Config's deploy_id equals this
 * record's seq_num. Otherwise they stay at their defaults, MQTT and the MQTT Subscribe blocks stay
 * DISABLED, and the rules and FB run as usual. The MQTT BROKER stays in this record (plc_mqtt_export()
 * packs it with the publish headers).
 * Flag bits 12, 11, 9, 8 and 7 of the rule_count field belonged to the sections that moved to Config;
 * they now count as part of rule_count, so an old record that sets one is rejected (no migration).
 *
 * --- On-Flash record format (ONE copy) -
 *
 *   offset 0..3   uint32_t seq_num   (see below)
 *   offset 4..5   uint16_t rule_count  bit 15 = FB section present,
 *                                      bit 14 = FB section is the 128-byte
 *                                               V2 image (Step 8d; clear =
 *                                               legacy 112 bytes),
 *                                      bit 13 = MQTT section present (Step
 *                                               E.3; builds with
 *                                               SPLC_MQTT_ENABLE=0 do not
 *                                               know it, see below),
 *                                      bits 0..12 = the real rule count
 *   offset 6..7   uint16_t crc16
 *   offset 8..    rule_count x 32-byte WIRE image, via rule_record_to_wire()
 *                 (plc_modbus_cfg.c) -- the exact same per-record byte
 *                 layout ACTIVE_RULE_TABLE/STAGING_RULE_TABLE use over
 *                 Modbus, NOT the in-RAM SPLC_RuleRecord struct layout.
 *   then, only when the FB flag is set:
 *                 Function Block config image (plc_fb_export()): 128 bytes
 *                 with bit 14 set, 112 bytes (legacy, no Timer rule
 *                 binding) with it clear.
 *   then, only when the MQTT flag (bit 13) is set:
 *                 MQTT section, 708 bytes: payload_seq (4 B, big-endian) +
 *                 the plc_mqtt_export() image (704 B = the 32-register
 *                 header of the 8 publish blocks x 64 B + the broker image
 *                 192 B). It holds the broker PASSWORD in clear text. The
 *                 publish TEMPLATES are not here: they are in the Payload
 *                 sector (plc_payload_flash.h) and payload_seq names the
 *                 generation of it these headers belong to (0 = no template).
 *                 Record layout: header | rules | FB | MQTT; one crc16
 *                 covers all of it.
 *   plc_rule_flash_save() writes the Payload sector FIRST (only when the
 *   templates changed), then this record carrying its seq.
 *   plc_rule_flash_load() reads the Payload record only when its seq equals
 *   payload_seq; otherwise the MQTT config stays DISABLED.
 *
 * The FB section lives INSIDE the one record on purpose (Step 8b): one
 * crc16 covers rules and FB together, so after a power loss during a save
 * the device holds either the whole old record or the whole new one --
 * never new rules with old FB config. Every save writes the FB section
 * (flag set). A record without the flag (written by firmware older than
 * 8b) still loads; its FB config is DISABLED. A record with the FB flag
 * but without bit 14 (written by 8b/8c firmware) still loads too; its
 * Timers come back unbound. The flip side: firmware older than 8b reads the
 * flags as rule_count > MAX_RULES and treats the record as corrupt, and
 * 8b/8c firmware does the same for bit 14 (downgrading needs a fresh Deploy).
 *
 * A build with SPLC_MQTT_ENABLE=0 keeps the old 14-bit count (bit 13 stays
 * part of the count), so it rejects an MQTT-carrying record as corrupt
 * ("count > MAX_RULES") -- the same downgrade rule as for the FB flags; this
 * keeps that build the same size as before E.3. A record without the MQTT
 * flag (older firmware, or MQTT off) still loads in an MQTT build; its MQTT
 * config stays DISABLED.
 *
 * EXTENSION SECTION (PULSE only; NOT run on a board yet), the very last section of the record
 * (header | rules | FB | MQTT | SUB | EXT). It has no flag bit of its
 * own (none is left); it is announced by (bit 15, bit 14) = (0, 1) of the field, which before phase 2
 * was never written and was read as "no FB section":
 *     (1,0) FB legacy 112 B | (1,1) FB V2 128 B, no EXT (the 0xC000 every old record has)
 *     (0,1) FB V2 128 B + EXT section | (0,0) no FB section
 * EXT = 4-byte header (16 flag bits big-endian, 16 reserved bits = 0) + the segments whose bit is set, in
 * bit order: bit 0 PULSE 256 B (bits 1 and 2 were MQTT publish 4..7 / subscribe 2..7 of the old map and are
 * now unknown bits: such a record is rejected). The same crc16 covers it. It is written ONLY when the PULSE
 * block has content (not all registers 0), so a device that does not use it keeps writing records
 * byte-identical to the old ones. Reading: the record size is the old size plus the EXT size, which is found by reading the 4-byte
 * EXT header right after the SUB section; a record whose EXT header has no bit, an unknown bit, or
 * whose total size does not fit this build's buffer is rejected like any record this build does not
 * understand. DOWNGRADE: firmware without phase 2 reads (0,1) as "no FB section", sizes the record wrong
 * and rejects it by CRC; if the Rule record is such a record the rules are lost (a fresh Deploy is
 * needed).
 *
 * All code reading the field MUST split it first: field &
 * SPLC_RULE_FLASH_COUNT_MASK is the count (0x1FFF with MQTT, 0x3FFF without),
 * field & 0x8000 / 0x4000 / 0x2000 the flags (_FB_FLAG, _FB_V2_FLAG,
 * _MQTT_FLAG). Comparing the raw field against
 * MAX_RULES would reject every record that carries FB data.
 *
 * crc16 is a field-embedded CRC-16/MODBUS computed over the WHOLE record
 * above -- seq_num + rule_count + the rule_count x 32 wire bytes -- with
 * the crc16 field itself treated as 0 during the calculation (same
 * convention plc_retain.c already uses: zero the field, hash the buffer,
 * restore the field). This is a DELIBERATELY DIFFERENT scope from
 * rule_table_wire_crc16()'s own CRC (which only covers the rule_count x 32
 * data bytes, no header) -- both use the identical CRC-16/MODBUS
 * algorithm (same polynomial/init value, via plc_modbus_cfg.h's
 * crc16_modbus_update()), just over a different byte range, so this is
 * NOT a third CRC formula (docs/handoff.md section 1.4/4.2's warning is
 * about inventing a different algorithm, not about the range it's applied
 * to). The wider range here also protects rule_count itself: a header-only
 * corruption (e.g. rule_count flipped by a bit) would otherwise go
 * undetected by a CRC that only covers the data bytes, and a wrong
 * rule_count would then make this code read the wrong number of trailing
 * bytes as rule data.
 *
 * seq_num increments by 1 on every successful plc_rule_flash_save() (i.e.
 * once per successful Modbus commit). It is a monotonically increasing
 * counter for logging/diagnostics (e.g. cross-checking against
 * ACTIVE_RULE_VERSION over Modbus); validity is decided by the CRC alone.
 *
 * Record size varies with rule_count (8-byte header + rule_count x 32),
 * NOT a fixed 3208 bytes (the MAX_RULES=100 upper bound) -- this file
 * reads/writes exactly header_size + rule_count * 32 bytes, so a small
 * rule table does not need to scan a full sector's worth of (mostly
 * padding) data. sx_flash_write() itself still rounds the actual Flash
 * program operation up to the next 16-byte quad-word internally (padding
 * with 0xFF) -- that padding is never read back by this file, since reads
 * are always bounded by header.rule_count, not by the padded write size.
 *
 * This file may include Layer 0/1 headers (sx_flash.h) -- Layer 3 is not
 * required to build/test hardware-free, unlike Layer 2 (core/plc_rule/
 * plc_rule.c only ever receives an already-read, already-validated buffer
 * from this file; it must never itself call sx_flash_*()).
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Loads the Active Rule Table from the Rule region (no backup: an invalid
 * record means an empty table), then
 * calls rule_table_commit() (Layer 2) with what it finds so
 * g_rule_table[]/g_rule_runtime[] end up populated exactly as if the App
 * had just staged and committed that same data over Modbus.
 *
 * If NEITHER A nor B holds a record with a valid CRC (first boot ever, or
 * both sectors blank/corrupted), this leaves the rule table at whatever
 * rule_table_load_from_flash() (Layer 2, called just before this in
 * plc_engine_init()) already initialized it to -- an empty table
 * (rule_count = 0) -- rather than treating that as a fatal error. A
 * brand-new device with no rules ever configured is an expected,
 * non-error startup state.
 *
 * Called exactly once at boot, from plc_engine_init() (Layer 4), in place
 * of Layer 2's own now-Flash-free rule_table_load_from_flash() call --
 * see docs/architecture.md section 4's plc_engine_init() ordering and
 * docs/handoff.md section 1.3's file-by-file plan. Must run AFTER
 * rule_table_load_from_flash() (so g_rule_table[]/g_rule_runtime[] are
 * already in the defined empty state this function's own "not found"
 * path relies on) and AFTER tag_table_load_from_flash() (rule_table_
 * commit() itself has no tag-table dependency today, but this keeps the
 * same relative ordering Layer 2's rule/tag load calls already had).
 */
void plc_rule_flash_load(void);

/*
 * Persists the CURRENT in-RAM Active Rule Table (g_rule_table[] /
 * g_rule_count.rule_count, core/plc_rule/plc_rule.c) to the Rule region,
 * following the single-copy mechanism above.
 *
 * Called from plc_modbus_cfg.c's write_commit_command(), immediately
 * after rule_table_commit() (Layer 2) has already applied the new table
 * to RAM successfully -- per docs/handoff.md section 1.1: Flash is
 * written as part of the SAME commit, not a separate SYSTEM_COMMAND step,
 * matching the original spec's step 4 ("atomic-swap + save Flash +
 * increment version" as one step). Must be called BEFORE
 * write_commit_command() sets CONFIG_STATUS/increments ACTIVE_RULE_VERSION
 * / logs the result, so the App's single post-commit CONFIG_STATUS read
 * only ever observes a fully-finished state (RAM and Flash both done,
 * with no App-visible "RAM done, Flash pending" intermediate state) -- see
 * docs/handoff.md section 1.1 point 4.
 *
 * Returns true ONLY if A ends up holding a verified-good copy of the NEW
 * table written by THIS call. Returns false in two distinct failure
 * cases, both meaning "the new table did not survive to Flash, but A is
 * not necessarily broken":
 *   - The direct write to A failed its read-back CRC check, but restoring
 *     A from B (the previous good table) succeeded -- A now holds the
 *     PREVIOUS table again, not the new one.
 *   - Both the direct write to A and the B->A restore failed to produce a
 *     valid CRC on read-back (extremely unlikely short of a failing/worn
 *     Flash sector) -- A's on-Flash state is now unknown/unreliable.
 * The rule table ALREADY RUNNING in RAM is unaffected by this function's
 * return value in either case -- rule_table_commit() has already
 * succeeded by the time this is called, so the device keeps running the
 * NEW rules regardless of what happened to Flash; a false return means
 * only that they failed to survive a future reset (the device would boot
 * back into either the previous table or, in the second case, whatever
 * plc_rule_flash_load() can still recover, possibly an empty table).
 *
 * Caller contract on failure (per docs/handoff.md section 1.1 point 5):
 * the caller must still report CONFIG_STATUS = READY (the rule table IS
 * running) together with CONFIG_ERROR_CODE = SPLC_ERROR_FLASH (it did NOT
 * survive being saved) -- never CONFIG_STATUS = ERROR for this case, since
 * that would incorrectly tell the App the commit itself failed and the
 * old rules are still active.
 */
bool plc_rule_flash_save(void);

/* FACTORY_RESET: erases the whole Rule region (every record in it is gone) and returns true only when
 * the region reads blank afterwards. Bracketed by retain_flash_op_begin()/end() and plc_wdt_grace() like
 * every other Flash write of this module. Main loop only. */
bool plc_rule_flash_erase(void);

#ifdef __cplusplus
}
#endif

#endif /* PLC_RULE_FLASH_H */