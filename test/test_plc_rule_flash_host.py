#!/usr/bin/env python3
"""Host test of services/plc_rule_flash (flash layout v2.2): REAL plc_rule_flash.c + real splc_flash_define.h,
fake Flash and fake Payload / Config / FB / PULSE modules. Not a board test, not an ARM build.

Layout v2.2: the Rule record is header | rules | FB | [EXT]. Broker, Outbound and Subscribe are in the Config
record, the slot payloads in the Payload sector (referenced by payload_seq + payload_crc32).

Run from the repo root:  python3 test/test_plc_rule_flash_host.py
Exit code 0 = all PASS, 1 = a FAIL, 2 = could not build.
"""
import os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")

STUBS = {
    "stm32h5xx_hal.h": "#define FLASH_BASE 0x08000000UL\n",
    "sx_flash.h": """#include <stdint.h>
void sx_flash_read(uint32_t, void *, uint32_t); void sx_flash_write(uint32_t, const void *, uint32_t);
void sx_flash_erase(uint32_t, uint32_t); void sx_flash_unlock(void); void sx_flash_lock(void);\n""",
    "plc_rule.h": """#include <stdint.h>
#include <stdbool.h>
#include "sx_platform_config.h"
typedef struct { int32_t threshold_lo, threshold_hi; uint32_t for_ms; int32_t action_param;
  uint16_t trigger_tag, action_tag, guard_tag; uint8_t enabled, trigger_type, compare_op, action_type; uint8_t flags; uint8_t reserved[5]; } SPLC_RuleRecord;
typedef struct { uint16_t rule_count; } SPLC_RuleTableInfo;
extern SPLC_RuleRecord g_rule_table[MAX_RULES]; extern SPLC_RuleTableInfo g_rule_count;
bool rule_table_commit(const uint8_t *in, uint16_t count);
void rule_set_wire_reg13(SPLC_RuleRecord *, uint16_t); void rule_set_wire_reg14(SPLC_RuleRecord *, uint16_t); void rule_set_wire_reg15(SPLC_RuleRecord *, uint16_t);\n""",
    "plc_modbus_cfg.h": """#include "plc_rule.h"
void rule_record_to_wire(const SPLC_RuleRecord *r, uint8_t out[32]);
uint16_t crc16_modbus_update(uint16_t, uint8_t);\n""",
    "plc_fb.h": """#include <stdint.h>
#include <stdbool.h>
#define PLC_FB_FLASH_SIZE 128U
#define PLC_FB_FLASH_SIZE_V1 112U
void plc_fb_export(uint8_t *); bool plc_fb_import(const uint8_t *); bool plc_fb_import_v1(const uint8_t *);\n""",
    "plc_mqtt.h": """#include <stdint.h>
#define PLC_MQTT_TMPL_FLASH_SIZE @TMPL_FLASH@U
void plc_mqtt_tmpl_export(uint8_t *);\n""",
    "plc_pulse.h": """#include <stdint.h>
#include <stdbool.h>
#define PLC_PULSE_FLASH_SIZE @PULSE_FLASH@U
void plc_pulse_export(uint8_t *); bool plc_pulse_import(const uint8_t *); bool plc_pulse_is_default(void);\n""",
    "plc_retain.h": """#include <stdbool.h>
void retain_flash_op_begin(void); void retain_flash_op_end(void);
bool retain_has_unsaved_changes(void); bool retain_snapshot_write(void);\n""",
    "plc_wdt.h": "#define PLC_WDT_CH_PLC 0\n#define plc_wdt_grace(a,b) ((void)0)\n",
    "splc_log.h": "".join("#define log_%s(t,...) ((void)(t))\n" % n for n in ("debug", "info", "warn", "error")),
}

MAIN = r"""
#include <stdio.h>
#include <string.h>
#include "plc_rule_flash.h"
#include "plc_config_flash.h"
#include "plc_payload_flash.h"
#include "plc_rule.h"
#include "plc_fb.h"
#include "plc_pulse.h"
#include "plc_mqtt.h"
#include "splc_flash_define.h"

#define CHECK(n, c) do { int ok_ = (c); printf("  %s  %s\n", ok_ ? "PASS" : "FAIL", n); fail += !ok_; } while (0)
static int fail;

/* ---- fake Flash: only the Rule region, 16-byte quad-word programming (padded like the driver), never over a non-blank quad-word ---- */
static uint8_t flash[SPLC_FLASH_RULE_TABLE_SIZE];
static int bad_access, unlocked, guard, refuse_write;
static uint32_t last_write_off = 0xFFFFFFFFu;
static uint8_t *at(uint32_t a, uint32_t n) {
    if (a < SPLC_FLASH_RULE_TABLE_ADDR || a + n > SPLC_FLASH_RULE_TABLE_ADDR + SPLC_FLASH_RULE_TABLE_SIZE) { bad_access++; return flash; }
    return flash + (a - SPLC_FLASH_RULE_TABLE_ADDR);
}
void sx_flash_read(uint32_t a, void *d, uint32_t n) { memcpy(d, at(a, n), n); }
void sx_flash_write(uint32_t a, const void *s, uint32_t n) {   /* like the real driver: a final partial quad-word is padded with 0xFF */
    const uint32_t padded = (n + 15u) & ~15u;
    if (!unlocked || (a % 16)) bad_access++;
    uint8_t *p = at(a, padded);
    if (refuse_write) return;
    for (uint32_t i = 0; i < padded; i++) if (p[i] != 0xFF) { bad_access++; break; }
    memcpy(p, s, n); last_write_off = a - SPLC_FLASH_RULE_TABLE_ADDR;
}
void sx_flash_erase(uint32_t a, uint32_t n) {
    if (!unlocked || a != SPLC_FLASH_RULE_TABLE_ADDR || n != SPLC_FLASH_RULE_TABLE_SIZE) bad_access++;
    if (!refuse_write) memset(at(a, 0), 0xFF, SPLC_FLASH_RULE_TABLE_SIZE);
}
void sx_flash_unlock(void) { unlocked = 1; } void sx_flash_lock(void) { unlocked = 0; }
void retain_flash_op_begin(void) { guard++; } void retain_flash_op_end(void) { guard--; }
bool retain_has_unsaved_changes(void) { return false; } bool retain_snapshot_write(void) { return true; }
uint16_t crc16_modbus_update(uint16_t c, uint8_t b) { c ^= b; for (int i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; return c; }

/* ---- rules ---- */
SPLC_RuleRecord g_rule_table[MAX_RULES]; SPLC_RuleTableInfo g_rule_count;
static int commits;
bool rule_table_commit(const uint8_t *in, uint16_t n) { memcpy(g_rule_table, in, (size_t)n * sizeof(SPLC_RuleRecord)); g_rule_count.rule_count = n; commits++; return true; }
void rule_record_to_wire(const SPLC_RuleRecord *r, uint8_t o[32]) { memset(o, 0, 32); o[16] = (uint8_t)(r->trigger_tag >> 8); o[17] = (uint8_t)r->trigger_tag; o[18] = (uint8_t)(r->action_tag >> 8); o[19] = (uint8_t)r->action_tag; o[22] = r->enabled; }
void rule_set_wire_reg13(SPLC_RuleRecord *r, uint16_t v) { (void)r; (void)v; }
void rule_set_wire_reg14(SPLC_RuleRecord *r, uint16_t v) { (void)r; (void)v; }
void rule_set_wire_reg15(SPLC_RuleRecord *r, uint16_t v) { (void)r; (void)v; }
/* ---- config sections that stay in the Rule record ---- */
void plc_fb_export(uint8_t *o) { memset(o, 0xB1, PLC_FB_FLASH_SIZE); }
bool plc_fb_import(const uint8_t *i) { return i[0] == 0xB1; } bool plc_fb_import_v1(const uint8_t *i) { return i[0] == 0xB1; }
static int pulse_default = 1;
void plc_pulse_export(uint8_t *o) { memset(o, 0xC3, PLC_PULSE_FLASH_SIZE); }
bool plc_pulse_import(const uint8_t *i) { return i[0] == 0xC3; } bool plc_pulse_is_default(void) { return pulse_default; }
void plc_mqtt_tmpl_export(uint8_t *o) { memset(o, 0x7E, PLC_MQTT_TMPL_FLASH_SIZE); }

/* ---- Payload sector and Config record: fakes that log what the Rule record code asks of them ---- */
static int order[8], norder, pay_save_ok = 1, cfg_save_ok = 1;
static uint32_t pay_prev_seen, pay_seq_ret = 5, pay_crc_ret = 0xCAFEF00D;
static uint32_t cfg_deploy, cfg_pseq, cfg_pcrc, cfg_flash_deploy = 0, ref_seq = 0, ref_crc = 0; static int ref_ok;
static plc_config_status_t cfg_status = PLC_CONFIG_OK; static int cfg_hdr_present;
static plc_payload_load_t load_ret = PLC_PAYLOAD_LOAD_OK; static int load_calls, apply_calls; static const uint8_t *apply_arg; static uint32_t load_seq, load_crc;
bool plc_payload_flash_save(const uint8_t *img, uint32_t prev, uint32_t *s, uint32_t *c) {
    order[norder++] = 1; pay_prev_seen = prev; *s = pay_save_ok ? pay_seq_ret : 0; *c = pay_save_ok ? pay_crc_ret : 0;
    return pay_save_ok && img[0] == 0x7E && img[PLC_MQTT_TMPL_FLASH_SIZE - 1] == 0x7E; }
plc_payload_load_t plc_payload_flash_load(uint32_t s, uint32_t c, uint8_t *out) { load_calls++; load_seq = s; load_crc = c; if (load_ret == PLC_PAYLOAD_LOAD_OK) memset(out, 0x7E, PLC_MQTT_TMPL_FLASH_SIZE); return load_ret; }
bool plc_payload_flash_erase(void) { return true; }
plc_config_status_t plc_config_flash_check(uint32_t want, uint32_t *id) { if (id) *id = cfg_flash_deploy; if (!want) return PLC_CONFIG_OK; return cfg_status; }
bool plc_config_flash_payload_ref(uint32_t *s, uint32_t *c) { *s = ref_seq; *c = ref_crc; return ref_ok; }
void plc_config_flash_apply(const uint8_t *p) { apply_calls++; apply_arg = p; }
bool plc_config_flash_save(uint32_t d, uint32_t s, uint32_t c) {
    order[norder++] = 3; cfg_deploy = d; cfg_pseq = s; cfg_pcrc = c; cfg_hdr_present = flash[0] != 0xFF || flash[1] != 0xFF; return cfg_save_ok; }
bool plc_config_flash_erase(void) { return true; }
bool plc_cert_flash_erase(void) { return true; }

static uint16_t crc16(const uint8_t *p, uint32_t n, int zero_crc) {
    uint16_t c = 0xFFFF; for (uint32_t i = 0; i < n; i++) c = crc16_modbus_update(c, (zero_crc && (i == 6 || i == 7)) ? 0 : p[i]); return c; }
static void reset(void) {
    memset(flash, 0xFF, sizeof flash); memset(g_rule_table, 0, sizeof g_rule_table); g_rule_count.rule_count = 0;
    norder = 0; commits = 0; load_calls = 0; apply_calls = 0; apply_arg = (const uint8_t *)1; bad_access = 0; refuse_write = 0;
    pay_save_ok = cfg_save_ok = 1; cfg_status = PLC_CONFIG_OK; load_ret = PLC_PAYLOAD_LOAD_OK; ref_ok = 1; ref_seq = 5; ref_crc = 0xCAFEF00D; cfg_flash_deploy = 0; }
static void set_rules(int n) { for (int i = 0; i < n; i++) { g_rule_table[i].trigger_tag = (uint16_t)(100 + i); g_rule_table[i].action_tag = (uint16_t)(200 + i); g_rule_table[i].enabled = 1; } g_rule_count.rule_count = (uint16_t)n; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t be32(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }

int main(void) {
    printf("[1] sizes\n");
    CHECK("Rule record max = 8 + 100x32 + 128 + 4 + PULSE image", SPLC_RULE_FLASH_RECORD_MAX_SIZE == 8 + 100 * 32 + 128 + 4 + PLC_PULSE_FLASH_SIZE);
    CHECK("count mask 0x3FFF", SPLC_RULE_FLASH_COUNT_MASK == 0x3FFF);
    CHECK("record fits the Rule region", SPLC_RULE_FLASH_RECORD_MAX_SIZE <= SPLC_FLASH_RULE_TABLE_SIZE);

    printf("[2] blank Flash\n");
    reset(); plc_rule_flash_load();
    CHECK("nothing committed, Config not applied", commits == 0 && apply_calls == 0 && load_calls == 0);

    printf("[3] save: Payload, then Rule, then Config\n");
    reset(); set_rules(3); cfg_flash_deploy = 0; ref_seq = 4; ref_crc = 0x11111111;
    CHECK("save ok", plc_rule_flash_save());
    CHECK("order Payload -> Config", norder == 2 && order[0] == 1 && order[1] == 3);
    CHECK("Payload save got the Config's payload_seq as prev", pay_prev_seen == 4);
    CHECK("Config save: deploy_id = new seq 1, payload ref passed on", cfg_deploy == 1 && cfg_pseq == 5 && cfg_pcrc == 0xCAFEF00D);
    CHECK("Rule record was complete before Config was written", cfg_hdr_present);
    CHECK("seq_num 1", be32(flash) == 1);
    CHECK("field = 3 rules | FB flags, no MQTT/SUB bit", be16(flash + 4) == (0xC000 | 3));
    CHECK("size = 8 + 3x32 + 128 (no EXT)", be32((const uint8_t *)"\0\0\0\0") == 0 && flash[8 + 96 + 128 - 1] == 0xB1 && flash[8 + 96 + 128] == 0xFF);
    CHECK("crc16 over the record", be16(flash + 6) == crc16(flash, 8 + 96 + 128, 1));
    CHECK("header programmed last", last_write_off == 0);
    CHECK("no illegal Flash access, locked, guard balanced", bad_access == 0 && !unlocked && guard == 0);

    printf("[4] EXT section only when PULSE has content\n");
    reset(); set_rules(1); pulse_default = 0; cfg_flash_deploy = 0;
    CHECK("save ok", plc_rule_flash_save());
    CHECK("field (0,1) = FB V2 + EXT", be16(flash + 4) == (0x4000 | 1));
    CHECK("EXT header bit 0, PULSE segment, record 8+32+128+4+PULSE", be16(flash + 8 + 32 + 128) == 1 && flash[8 + 32 + 128 + 4] == 0xC3 && flash[8 + 32 + 128 + 4 + PLC_PULSE_FLASH_SIZE - 1] == 0xC3 && flash[8 + 32 + 128 + 4 + PLC_PULSE_FLASH_SIZE] == 0xFF);
    CHECK("crc16", be16(flash + 6) == crc16(flash, 8 + 32 + 128 + 4 + PLC_PULSE_FLASH_SIZE, 1));
    pulse_default = 1;

    printf("[5] seq_num = 1 + max(Rule seq, Config deploy_id)\n");
    reset(); set_rules(1); CHECK("first save", plc_rule_flash_save() && be32(flash) == 1);
    cfg_flash_deploy = 1; norder = 0; CHECK("second save", plc_rule_flash_save() && be32(flash) == 2 && cfg_deploy == 2);
    cfg_flash_deploy = 9; norder = 0; CHECK("Config ahead of Rule", plc_rule_flash_save() && be32(flash) == 10 && cfg_deploy == 10);

    printf("[6] failures\n");
    reset(); set_rules(2); pay_save_ok = 0;
    CHECK("Payload write fails: save false, Rule region untouched, Config not written", !plc_rule_flash_save() && flash[0] == 0xFF && norder == 1);
    reset(); set_rules(2); cfg_save_ok = 0;
    CHECK("Config write fails: save false", !plc_rule_flash_save());
    reset(); set_rules(2); refuse_write = 1;
    CHECK("Flash refuses the Rule record: save false, Config not written", !plc_rule_flash_save() && norder == 1);

    printf("[7] load\n");
    reset(); set_rules(3); cfg_flash_deploy = 0; plc_rule_flash_save();
    memset(g_rule_table, 0, sizeof g_rule_table); g_rule_count.rule_count = 0;
    ref_seq = 5; ref_crc = 0xCAFEF00D; cfg_flash_deploy = 1; commits = 0;
    plc_rule_flash_load();
    CHECK("3 rules restored", commits == 1 && g_rule_count.rule_count == 3 && g_rule_table[2].trigger_tag == 102 && g_rule_table[2].action_tag == 202);
    CHECK("Payload loaded with the Config's seq and crc, then Config applied with it", load_calls == 1 && load_seq == 5 && load_crc == 0xCAFEF00D && apply_calls == 1 && apply_arg != NULL);
    load_calls = apply_calls = 0; load_ret = PLC_PAYLOAD_LOAD_MISSING; plc_rule_flash_load();
    CHECK("Payload missing: Config still applied, with NULL (only Outbound slots go)", apply_calls == 1 && apply_arg == NULL);
    load_calls = apply_calls = 0; load_ret = PLC_PAYLOAD_LOAD_OK; ref_seq = 0; ref_crc = 0; plc_rule_flash_load();
    CHECK("payload_seq 0: Payload not read, Config applied with NULL", load_calls == 0 && apply_calls == 1 && apply_arg == NULL);
    load_calls = apply_calls = 0; ref_seq = 5; ref_ok = 0; plc_rule_flash_load();
    CHECK("no Outbound section: Payload not read", load_calls == 0 && apply_calls == 1);
    ref_ok = 1; load_calls = apply_calls = 0; commits = 0; cfg_status = PLC_CONFIG_MISMATCH; plc_rule_flash_load();
    CHECK("Config of another Deploy: rules run, Config not applied, Payload not read", commits == 1 && apply_calls == 0 && load_calls == 0);
    load_calls = apply_calls = 0; commits = 0; cfg_status = PLC_CONFIG_ABSENT; plc_rule_flash_load();
    CHECK("Config blank or damaged: same", commits == 1 && apply_calls == 0 && load_calls == 0);

    printf("[8] corrupt or old records are rejected\n");
    cfg_status = PLC_CONFIG_OK; commits = 0; flash[10] ^= 0x01; plc_rule_flash_load();
    CHECK("one flipped byte: no rules, Config not applied", commits == 0 && apply_calls == 0); flash[10] ^= 0x01;
    {   /* a v2.1 record with the MQTT flag (bit 13) set, valid CRC: bit 13 now counts as rule count */
        uint8_t save[SPLC_FLASH_RULE_TABLE_SIZE]; memcpy(save, flash, sizeof save);
        flash[4] |= 0x20; uint16_t c = crc16(flash, 8 + 96 + 128, 1); flash[6] = (uint8_t)(c >> 8); flash[7] = (uint8_t)c;
        commits = 0; apply_calls = 0; plc_rule_flash_load();
        CHECK("MQTT flag set (old v2.1 record): rejected, no migration", commits == 0 && apply_calls == 0);
        memcpy(flash, save, sizeof save);
        flash[4] |= 0x04; c = crc16(flash, 8 + 96 + 128, 1); flash[6] = (uint8_t)(c >> 8); flash[7] = (uint8_t)c;
        commits = 0; apply_calls = 0; plc_rule_flash_load();
        CHECK("Subscribe flag set (old v2.1 record): rejected", commits == 0 && apply_calls == 0);
    }

    printf("[9] erase\n");
    reset(); set_rules(1); plc_rule_flash_save(); CHECK("erase reads blank", plc_rule_flash_erase() && flash[0] == 0xFF && bad_access == 0);

    printf("\nTOTAL FAIL = %d\n", fail);
    return fail != 0;
}
"""

inc = [os.path.join(ROOT, p) for p in ("splc_config", "simple_plc/app", "simple_plc/config",
       "simple_plc/platforms/stm32/stm32h5/flash_define", "simple_plc/docs/firmware",
       "simple_plc/services/plc_rule_flash", "simple_plc/services/plc_config_flash", "simple_plc/services/plc_payload_flash")]
# (TMPL_BYTES, Pub/HTTP slots, value of PLC_MQTT_TMPL_FLASH_SIZE the fake MQTT module reports, PULSE blocks).
# The fake PULSE module reports 32 x blocks, computed here: plc_rule_flash.c asserts SPLC_RULE_FLASH_EXT_PULSE_SIZE against it.
# The size is computed here, independently of the library, so plc_rule_flash.c's own
# _Static_assert (PLC_PAYLOAD_FLASH_IMAGE_SIZE == PLC_MQTT_TMPL_FLASH_SIZE) is a real cross-check.
CASES = [(512, 16, 8192, 8), (256, 16, 4096, 8), (1024, 16, 16384, 8), (2048, 16, 32768, 8), (512, 20, 10240, 8),
         (512, 16, 8192, 4), (512, 16, 8192, 1)]
if os.environ.get("RF_MUTANT_FIXED_8192"):          # mutation: the fake module keeps reporting 8192
    CASES = [(t, n, 8192, p) for t, n, _, p in CASES]

def run_case(T, slots, tmpl_flash, pulse=8):
    with tempfile.TemporaryDirectory() as tmp:
        for n, t in STUBS.items():
            open(os.path.join(tmp, n), "w").write("#pragma once\n" + t.replace("@TMPL_FLASH@", str(tmpl_flash)).replace("@PULSE_FLASH@", str(32 * pulse)))
        open(os.path.join(tmp, "main.c"), "w").write(MAIN)
        exe = os.path.join(tmp, "t.exe")
        cmd = ["gcc", "-std=gnu11", "-Wall", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-I" + tmp] + ["-I" + d for d in inc]
        cmd += ["-DSPLC_MQTT_ENABLE=1", "-DSPLC_PULSE_ENABLE=1", "-DSPLC_CFG_TMPL_BYTES=%d" % T, "-DSPLC_CFG_PUB_SLOTS=%d" % slots, "-DSPLC_CFG_PULSE_BLOCKS=%d" % pulse]
        cmd += [os.path.join(tmp, "main.c"), os.path.join(LIB, "services", "plc_rule_flash", "plc_rule_flash.c"), "-o", exe]
        if subprocess.run(cmd).returncode:
            print("BUILD FAIL TMPL_BYTES=%d SLOTS=%d PULSE=%d" % (T, slots, pulse))
            return 2
        r = subprocess.run([exe], capture_output=True, text=True)
        last = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else "(no output)"
        if r.returncode and "TOTAL FAIL" not in last:
            last = "CRASH: " + (r.stderr.strip().splitlines() or ["?"])[0][:120]   # sanitizer abort
        print("== TMPL_BYTES=%d SLOTS=%d image=%d PULSE=%d: %s" % (T, slots, tmpl_flash, pulse, last))
        return r.returncode

rc = 0
for T, slots, size, pulse in CASES:
    rc |= run_case(T, slots, size, pulse)
print("KẾT QUẢ:", "OK" if rc == 0 else "LỖI")
sys.exit(1 if rc else 0)