#ifndef PLC_CONFIG_FLASH_H
#define PLC_CONFIG_FLASH_H

/*
 * plc_config_flash.h - Layer 3 (PLC Application Services)
 *
 * The Config record: the configuration that is NOT part of the rule logic, in its own Flash region
 * (SPLC_FLASH_CONFIG_ADDR, SPLC_FLASH_STORE_CONFIG_NUM sectors, ONE copy, no backup; flash layout
 * v2.2, docs/firmware/SPLC_PAYLOAD_STORAGE_DESIGN.md sections 3, 5, 8). Byte layout: see "Config
 * record" in platforms/stm32/stm32h5/flash_define/splc_flash_define.h.
 *
 * Sections: MB_READ, MB_WRITE, tag types, Zigbee, MQTT Last Will, Wi-Fi, MQTT broker, Outbound slot
 * headers (with the reference to the Payload sector), MQTT Subscribe, HTTP Custom Headers. Each is the image its module's
 * plc_*_export() produces and plc_*_import() accepts, so this file only moves bytes. This file does
 * not read or write the Payload sector: the caller (plc_rule_flash.c) does.
 *
 * Wi-Fi: there is no default Wi-Fi, everything comes from the App. The section (registers
 * 0x1300..0x1338, 114 B at the default SSID/password lengths) is written on EVERY Deploy of a build with SPLC_WIFI_ENABLE=1, also when the
 * App left Enable = 0, and it is the only place Wi-Fi is written to Flash (not after GOT_IP, not by
 * the host). A record without the section, or a section that fails plc_wifi_import(), leaves Wi-Fi at
 * the empty default (disabled, no SSID).
 *
 * --- Tie to the Rule record: deploy_id ---------------------------------------------------------
 * deploy_id is the seq_num of the Rule record saved by the same Deploy; the Rule header has no extra
 * field. A Deploy writes Payload, then Rule, then Config (this record is the LAST one, its header the
 * last quad-word of it), so after any power cut the Config either belongs to the Rule record next to it
 * (deploy_id equal) or it does not. At boot (plc_rule_flash_load()):
 *     plc_config_flash_check(rule seq_num) == PLC_CONFIG_OK        -> the sections are applied
 *     anything else (blank, bad CRC, deploy_id differs)            -> NONE of them is applied: every
 *         section stays at the default its init left (MB/MBW blocks disabled, tags INT32, Zigbee off,
 *         no Last Will, Wi-Fi empty, no broker, Outbound slots and Subscribe blocks disabled).
 *         The rule logic still runs.
 *
 * --- Writing -------------------------------------------------------------------------------------
 * plc_config_flash_save() erases the region, streams the body in 256-byte chunks, then programs the
 * 16-byte header LAST (a power cut before that leaves the header blank, so the record never validates),
 * then reads the record back: magic, CRC and deploy_id must match, otherwise it returns false. The
 * whole operation is bracketed by retain_flash_op_begin()/end() (the PVD interrupt must not start its
 * own Flash operation meanwhile, plc_retain.h) and extends the watchdog (plc_wdt_grace()).
 *
 * The exports come from the RUNNING configuration (never a draft), like in plc_rule_flash.c. Nothing
 * here calls Layer 2 and nothing holds the whole record in RAM (a 2048-byte scratch buffer for one
 * section at a time).
 *
 * plc_config_flash_apply() may run BEFORE the host registered its Wi-Fi functions (the host calls
 * plc_engine_init() first): plc_wifi_import() only fills the library's RAM copy, and the connect
 * after registration is plc_wifi_service()'s job.
 */

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PLC_CONFIG_OK = 0,        /* valid record, deploy_id equal to the one asked for */
    PLC_CONFIG_ABSENT,        /* blank region, wrong magic/ver/flags/length, or CRC mismatch */
    PLC_CONFIG_MISMATCH       /* valid record but saved by another Deploy (deploy_id differs) */
} plc_config_status_t;

/* Reads the record only far enough to judge it: validates it (CRC over the whole record) and, when
 * `want_deploy_id` != 0, compares its deploy_id. `deploy_id_out` (may be NULL) receives the record's
 * deploy_id whenever it is valid (OK or MISMATCH), else 0. Changes nothing. */
plc_config_status_t plc_config_flash_check(uint32_t want_deploy_id, uint32_t *deploy_id_out);

/* The Payload reference of a VALID record: returns false (and zeroes both) when the record is not
 * valid or has no Outbound section. *seq_out == 0 means every slot payload is empty. The caller uses
 * it to load the Payload sector before plc_config_flash_apply(). */
bool plc_config_flash_payload_ref(uint32_t *seq_out, uint32_t *crc_out);

/* Applies a record that plc_config_flash_check() just returned PLC_CONFIG_OK for (it does not check
 * again): reads each section into the scratch buffer and calls its plc_*_import(). An absent or
 * rejected section leaves that module at its default and is logged; it does not stop the others.
 * Call after the modules' init (boot order of plc_engine_init()).
 * `payload` = the verified Payload image the record refers to (`PLC_PAYLOAD_FLASH_IMAGE_SIZE` = slots x TMPL_BYTES; 8192 bytes at the defaults), or NULL. With
 * payload_seq != 0 and NULL (sector missing or CRC differs) NO Outbound slot is applied. */
void plc_config_flash_apply(const uint8_t *payload);

/* Persists the RUNNING configuration with `deploy_id` (the seq_num of the Rule record just written;
 * must not be 0). `payload_seq` / `payload_crc32` come from the Payload save of the same Deploy. Returns true only when the record read back valid with that deploy_id. The RAM
 * configuration is unaffected by a false return. */
bool plc_config_flash_save(uint32_t deploy_id, uint32_t payload_seq, uint32_t payload_crc32);

/* FACTORY_RESET: erases the whole Config region (every record in it is gone) and returns true only when
 * the region reads blank afterwards. Bracketed by retain_flash_op_begin()/end() and plc_wdt_grace() like
 * every other Flash write of this module. Main loop only. */
bool plc_config_flash_erase(void);

/* FACTORY_RESET: erases the Cert sector (SPLC_FLASH_CERT_ADDR, TLS certificates owned by the host) and
 * returns true only when it reads blank afterwards. Same bracket as plc_config_flash_erase(). Main loop only. */
bool plc_cert_flash_erase(void);

#ifdef __cplusplus
}
#endif

#endif /* PLC_CONFIG_FLASH_H */