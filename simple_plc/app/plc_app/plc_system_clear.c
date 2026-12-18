#include "plc_system_clear.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "plc_tag.h"
#include "plc_rule.h"
#include "plc_rule_flash.h"
#include "plc_config_flash.h"
#if SPLC_MQTT_ENABLE
#include "plc_payload_flash.h"
#endif
#include "plc_retain.h"
#include "plc_fb.h"
#include "splc_opt.h"
#if SPLC_MQTT_ENABLE
#include "plc_mqtt.h"
#endif
#if SPLC_MBM_ENABLE
#include "plc_mbm.h"
#endif
#if SPLC_MBW_ENABLE
#include "plc_mbw.h"
#endif
#if SPLC_REAL_ENABLE
#include "plc_tagtype.h"
#endif
#if SPLC_MQTT_SUB_ENABLE
#include "plc_mqtt_sub.h"
#endif
#if SPLC_TCP_ENABLE
#include "plc_tcp_client.h"
#endif
#if SPLC_PULSE_ENABLE
#include "plc_pulse.h"
#endif
#include "plc_wifi.h"
#include "plc_mqtt_tls.h"
#if SPLC_ZIGBEE_ENABLE
#include "plc_zigbee.h"
#endif
#include "splc_log.h"

/*
 * plc_system_clear.c - Layer 4 (Engine & Application entry)
 *
 * See plc_system_clear.h for the scope, the "write an empty record instead
 * of erasing sectors" decision and the failure contract.
 *
 * Only Layer 2/3 APIs are used here (no sx_* calls), so this file builds
 * on a plain PC against stub plc_rule_flash_save()/retain_snapshot_write().
 *
 * The backups below are static (no heap, no big stack frames): about
 * 3.2 KB for the rule table, 0.5 KB for the tag values and, with MQTT, about 10.5 KB for the Outbound
 * headers, payloads, broker and Will. Only one
 * clear runs at a time (single-threaded scan loop), so sharing them
 * between the three entry points is safe.
 */

static const char *TAG = "PLC_SYS_CLEAR";

static SPLC_RuleRecord s_rules_backup[MAX_RULES];
static int32_t         s_retain_backup[MAX_TAGS];
static uint8_t         s_fb_backup[PLC_FB_FLASH_SIZE];
#if SPLC_MQTT_ENABLE
static uint8_t         s_mqtt_backup[PLC_MQTT_FLASH_SIZE];            /* the 16 Outbound slot headers (2 KB) */
static uint8_t         s_mqtt_tmpl_backup[PLC_MQTT_TMPL_FLASH_SIZE];  /* the slot payloads (SLOTS x TMPL_BYTES, default 8 KB): cleared with the rules too */
static uint8_t         s_broker_backup[PLC_MQTT_BROKER_FLASH_SIZE];   /* holds the broker password: cleared right after use */
static uint8_t         s_will_backup[PLC_MQTT_WILL_FLASH_SIZE];       /* the Last Will: cleared with the rest of the MQTT config */
static uint8_t         s_headers_backup[PLC_MQTT_HEADERS_FLASH_SIZE];  /* HTTP Custom Headers (may hold tokens) */
#endif
#if SPLC_MBM_ENABLE
static uint8_t         s_mb_backup[PLC_MBM_FLASH_SIZE];
#endif
#if SPLC_MBW_ENABLE
static uint8_t         s_mbw_backup[PLC_MBW_FLASH_SIZE];
#endif
#if SPLC_REAL_ENABLE
static uint8_t         s_types_backup[PLC_TAGTYPE_FLASH_SIZE];
#endif
#if SPLC_MQTT_SUB_ENABLE
static uint8_t         s_sub_backup[PLC_MQTT_SUB_FLASH_SIZE];
#endif
#if SPLC_TCP_ENABLE
static uint8_t         s_tcp_backup[PLC_TCP_FLASH_SIZE];
#endif
/* PULSE: cleared with the rules too, so a failed Flash save must be able to put it back. */
#if SPLC_PULSE_ENABLE
static uint8_t         s_pulse_backup[PLC_PULSE_FLASH_SIZE];
#endif

bool plc_clear_rules(void)
{
    /* Keep the current table so a failed Flash write can be rolled back. */
    const uint16_t old_count = g_rule_count.rule_count;
    memcpy(s_rules_backup, g_rule_table, sizeof(s_rules_backup));
    plc_fb_export(s_fb_backup);   /* FB config is part of the program being cleared */
#if SPLC_MQTT_ENABLE
    plc_mqtt_outbound_export(s_mqtt_backup);    /* so is the MQTT config: Outbound slot headers, */
    plc_mqtt_tmpl_export(s_mqtt_tmpl_backup);   /* ... their payloads, */
    plc_mqtt_broker_export(s_broker_backup);    /* ... the broker */
    plc_mqtt_will_export(s_will_backup);        /* ... and the Last Will */
    plc_mqtt_headers_export(s_headers_backup);  /* ... and the HTTP Headers */
#endif
#if SPLC_MBM_ENABLE
    plc_mbm_export(s_mb_backup);          /* and the MB_READ blocks */
#endif
#if SPLC_MBW_ENABLE
    plc_mbw_export(s_mbw_backup);         /* and the MB_WRITE blocks */
#endif
#if SPLC_REAL_ENABLE
    plc_tagtype_export(s_types_backup);   /* and the tag-type table */
#endif
#if SPLC_MQTT_SUB_ENABLE
    plc_mqtt_sub_export(s_sub_backup);    /* and the MQTT Subscribe blocks */
#endif
#if SPLC_TCP_ENABLE
    plc_tcp_client_export(s_tcp_backup);  /* and the TCP Client blocks */
#endif
#if SPLC_PULSE_ENABLE
    plc_pulse_export(s_pulse_backup);             /* PULSE configuration */
#endif

    /*
     * rule_table_commit() rejects raw_data == NULL, so pass a real pointer
     * with rule_count = 0 (memcpy of 0 bytes; the rest of the table is
     * zeroed and all rule runtime state is reset by the function itself).
     */
    if (!rule_table_commit((const uint8_t *)g_rule_table, 0U)) {
        log_error(TAG, "CLEAR_RULES: rule_table_commit(0) rejected, nothing changed");
        return false;
    }

    /* The Function Block config goes with the rules: left behind it would
     * show Timers/Counters that no rule uses. This also drops any FB draft.
     * It runs BEFORE the save so the empty record carries a DISABLED FB
     * image. */
    plc_fb_clear_all();
#if SPLC_MQTT_ENABLE
    plc_mqtt_clear_all();   /* also drops any MQTT draft; runs BEFORE the save like the FB clear */
#endif
#if SPLC_MBM_ENABLE
    plc_mbm_clear_all();       /* every block disabled, draft dropped; BEFORE the save like the others */
#endif
#if SPLC_MBW_ENABLE
    plc_mbw_clear_all();       /* every block disabled, draft dropped; BEFORE the save like the others */
#endif
#if SPLC_REAL_ENABLE
    plc_tagtype_clear_all();   /* every tag undeclared, draft dropped; BEFORE the save like the others */
#endif
#if SPLC_MQTT_SUB_ENABLE
    plc_mqtt_sub_clear_all();  /* every block disabled, draft and queues dropped; BEFORE the save like the others */
#endif
#if SPLC_TCP_ENABLE
    plc_tcp_client_clear_all(); /* both TCP blocks disabled, draft dropped; BEFORE the save like the others */
#endif
#if SPLC_PULSE_ENABLE
    plc_pulse_clear_all();     /* phase 2: every PULSE block empty, draft dropped; BEFORE the save like the others */
#endif
#if SPLC_ZIGBEE_ENABLE
    /* Decision 98: CLEAR_RULES does NOT wipe the Zigbee configuration (it belongs to the device,
     * not to the program); only a stale draft is dropped. The save below writes the running
     * block as it is. */
    plc_zigbee_discard_draft();
#endif

    if (plc_rule_flash_save()) {
        log_info(TAG, "CLEAR_RULES done: empty rule table and FB config saved to Flash (was %u rule(s))",
                 (unsigned)old_count);
#if SPLC_MQTT_ENABLE
        memset(s_broker_backup, 0, sizeof(s_broker_backup));
        memset(s_headers_backup, 0, sizeof(s_headers_backup));
#endif
        return true;
    }

    /* Flash did not take the empty table: after the next reboot the OLD
     * table would come back from Flash. Put RAM back too, so RAM and
     * Flash agree and the reported ERROR really means "not cleared". */
    log_error(TAG, "CLEAR_RULES FAILED: Flash save not verified, restoring %u rule(s) and FB config in RAM",
              (unsigned)old_count);
    (void)rule_table_commit((const uint8_t *)s_rules_backup, old_count);
    (void)plc_fb_import(s_fb_backup);   /* valid before, tag layout unchanged */
#if SPLC_MQTT_ENABLE
    (void)plc_mqtt_outbound_import(s_mqtt_backup, s_mqtt_tmpl_backup);   /* valid before */
    (void)plc_mqtt_headers_import(s_headers_backup);                     /* after the slots */
    memset(s_headers_backup, 0, sizeof(s_headers_backup));
    (void)plc_mqtt_broker_import(s_broker_backup);
    (void)plc_mqtt_will_import(s_will_backup);
    memset(s_broker_backup, 0, sizeof(s_broker_backup));
#endif
#if SPLC_MBM_ENABLE
    (void)plc_mbm_import(s_mb_backup);          /* valid before, tag layout unchanged */
#endif
#if SPLC_MBW_ENABLE
    (void)plc_mbw_import(s_mbw_backup);         /* valid before, tag layout unchanged */
#endif
#if SPLC_REAL_ENABLE
    (void)plc_tagtype_import(s_types_backup);   /* valid before, tag layout unchanged */
#endif
#if SPLC_MQTT_SUB_ENABLE
    (void)plc_mqtt_sub_import(s_sub_backup);    /* valid before, tag layout unchanged */
#endif
#if SPLC_TCP_ENABLE
    (void)plc_tcp_client_import(s_tcp_backup);  /* valid before */
#endif
#if SPLC_PULSE_ENABLE
    (void)plc_pulse_import(s_pulse_backup);             /* valid before */
#endif
    return false;
}

bool plc_clear_retain(void)
{
    uint16_t n = 0U;

    for (uint16_t idx = 0U; idx < MAX_TAGS; idx++) {
        if (tag_get_kind(idx) == TAG_VREG_RETAIN) {
            s_retain_backup[idx] = tag_read(idx);
            tag_write(idx, 0);
            n++;
        }
    }

    /* retain_snapshot_write() reads the live tag values, so the zeros
     * written above are what gets saved. It reads the record back and
     * checks CRC + seq_num itself. */
    if (retain_snapshot_write()) {
        log_info(TAG, "CLEAR_RETAIN done: %u retain tag(s) set to 0 and saved to Flash", (unsigned)n);
        return true;
    }

    /* The zero record is not valid in Flash; the previous newest record
     * is still the one a reboot would restore. Restore the live values to
     * match it instead of leaving zeros that exist only in RAM. */
    log_error(TAG, "CLEAR_RETAIN FAILED: Flash write not verified, restoring %u retain tag(s) in RAM",
              (unsigned)n);
    for (uint16_t idx = 0U; idx < MAX_TAGS; idx++) {
        if (tag_get_kind(idx) == TAG_VREG_RETAIN) {
            tag_write(idx, s_retain_backup[idx]);
        }
    }
    return false;
}

bool plc_factory_reset(void)
{
    /*
     * FACTORY_RESET = the device as it was before any rule was loaded: only the firmware stays. The caller
     * (plc_system_cmd_service.c) resets the MCU right after this returns true.
     *
     * 1. Retain sector + Retain backup are erased FIRST and the retain store is frozen, so nothing written
     *    below (tag values set to 0, a PVD interrupt) can put a retain page back before the reset.
     * 2. RAM: rule table, FB, MQTT, MB_READ/MB_WRITE, tag types, Subscribe, PULSE, Zigbee back to their
     *    defaults and the tags a rule or the host can set back to 0, so the I/O is idle until the reset.
     * 3. Rule, Config and Payload regions are erased. No empty record is written: the regions are blank.
     * 4. Cert sector erased directly (blank, verified); the Wi-Fi image is gone with the Config region (step 2) and plc_wifi_factory_reset() only clears its RAM copy; the host's TLS clear() callback as before.
     * Every step is attempted even if an earlier one failed; the result is true only if all erases verified
     * blank. A power cut in the middle leaves a partly reset device: send FACTORY_RESET again.
     */
    const bool retain_ok = retain_erase_all();

    (void)rule_table_commit((const uint8_t *)g_rule_table, 0U);   /* empty table, rule runtime state reset */
    plc_fb_clear_all();
#if SPLC_MQTT_ENABLE
    plc_mqtt_clear_all();
#endif
#if SPLC_MBM_ENABLE
    plc_mbm_clear_all();
#endif
#if SPLC_MBW_ENABLE
    plc_mbw_clear_all();
#endif
#if SPLC_REAL_ENABLE
    plc_tagtype_clear_all();
#endif
#if SPLC_MQTT_SUB_ENABLE
    plc_mqtt_sub_clear_all();
#endif
#if SPLC_TCP_ENABLE
    plc_tcp_client_clear_all();
#endif
#if SPLC_PULSE_ENABLE
    plc_pulse_clear_all();
#endif
#if SPLC_ZIGBEE_ENABLE
    plc_zigbee_factory_reset();   /* configuration and network key */
#endif
    /* Tag values back to 0. Only kinds this firmware itself owns: DI/AI are rewritten by the input scan, and
     * MB_COIL/MB_HOLDING are not written here because a write could start a Modbus write to a remote device. */
    for (uint16_t idx = 0U; idx < MAX_TAGS; idx++) {
        switch (tag_get_kind(idx)) {
            case TAG_DO:
            case TAG_VFLAG:
            case TAG_VREG:
            case TAG_VREG_RETAIN:
            case TAG_COUNTER:
                tag_write(idx, 0);
                break;
            default:
                break;
        }
    }

    const bool rule_ok    = plc_rule_flash_erase();
    const bool config_ok  = plc_config_flash_erase();
#if SPLC_MQTT_ENABLE
    const bool payload_ok = plc_payload_flash_erase();
#else
    const bool payload_ok = true;
#endif

    plc_wifi_factory_reset();    /* RAM copy only (the Flash image went with the Config region); CLEAR_RULES alone never touches it */
    plc_mqtt_tls_factory_reset();/* host clear() callback (RAM/host state); CLEAR_RULES alone never touches it */
    const bool cert_ok = plc_cert_flash_erase();   /* the Cert sector itself, whatever the host callback did */

    const bool all_ok = retain_ok && rule_ok && config_ok && payload_ok && cert_ok;
    if (all_ok) {
        log_info(TAG, "FACTORY_RESET done: Retain, Retain backup, Rule, Config, Payload and Cert erased");
    } else {
        log_error(TAG, "FACTORY_RESET incomplete: retain=%s rule=%s config=%s payload=%s cert=%s",
                  retain_ok ? "ok" : "FAILED", rule_ok ? "ok" : "FAILED",
                  config_ok ? "ok" : "FAILED", payload_ok ? "ok" : "FAILED", cert_ok ? "ok" : "FAILED");
    }
    return all_ok;
}