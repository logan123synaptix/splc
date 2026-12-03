#ifndef PLC_SYSTEM_CLEAR_H
#define PLC_SYSTEM_CLEAR_H

/*
 * plc_system_clear.h - Layer 4 (Engine & Application entry)
 *
 * Data-clearing half of SYSTEM_COMMAND (0x0A00): CLEAR_RULES, CLEAR_RETAIN
 * and FACTORY_RESET. Split out of plc_system_cmd_service.c on purpose: that
 * file calls sx_system_reset() (Layer 0/1) and can only be built for the
 * ARM target, while everything here goes through Layer 2/3 APIs only
 * (plc_rule.h, plc_tag.h, plc_rule_flash.h, plc_retain.h), so it can be
 * compiled and tested on a plain PC with stub Flash functions.
 *
 * Scope: CLEAR_RULES = empty Active Rule Table (and the config that goes with it), CLEAR_RETAIN = all retain
 * tags to 0. FACTORY_RESET: erases the Rule, Config, Payload, Cert, Retain and Retain backup sectors,
 * resets the RAM configuration and the tags and, in plc_system_cmd_service.c, resets the MCU, so the device
 * comes up as if no rule had ever been loaded (only the firmware stays). The Cert sector is erased directly;
 * the host's clear() callback for the TLS certificates is still called as well.
 *
 * Mechanism of CLEAR_RULES / CLEAR_RETAIN: NOT a raw sector erase and NO reset. Each store is cleared by
 * writing a NEW, valid, empty record through the existing, verified save path (plc_rule_flash_save() /
 * retain_snapshot_write()), which reads the record back and checks its CRC itself. There is one region per
 * store (flash layout v2.1, no A/B copies). The old values stay physically in the erased-and-rewritten
 * region only until that rewrite; the firmware only ever reads the one valid record.
 * FACTORY_RESET does not write an empty record: its regions are erased and read back blank.
 *
 * Failure contract: if the Flash write (CLEAR_RULES / CLEAR_RETAIN) cannot be verified, RAM is put back to
 * what it was before the call and false is returned, so "ERROR" means "not cleared" in RAM. Because a
 * region is erased before it is rewritten, a failed or interrupted save can leave that region blank or
 * torn; a reboot then finds no valid record there. For FACTORY_RESET a false return means at least one
 * erase did not read back blank: the MCU is not reset and the command can be sent again.
 */

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Empties the Active Rule Table in RAM and persists the empty table to
 * the Rule region (and the Config that goes with it). Runtime state of all rules is reset (rule_table_commit()
 * does that). Returns true only if the empty table is verified in Flash.
 */
bool plc_clear_rules(void);

/*
 * Sets every TAG_VREG_RETAIN tag to 0 and persists a new all-zero retain
 * record. Returns true only if that record is verified in Flash.
 */
bool plc_clear_retain(void);

/*
 * Erases the Retain + Retain backup sectors (retain store frozen until the reset), resets RAM and tags,
 * erases the Rule, Config and Payload sectors (no empty record is written: the sectors are blank), erases
 * the Cert sector directly and clears the Wi-Fi credentials and the host's TLS certificate callback. Every step is attempted even if one fails. Returns true only
 * if every erase read back blank. The caller resets the MCU after a true return.
 */
bool plc_factory_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* PLC_SYSTEM_CLEAR_H */