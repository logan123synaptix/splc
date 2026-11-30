#!/usr/bin/env python3
"""
test_plc_rule_flash_host.py - HOST test (no board) of services/plc_rule_flash/plc_rule_flash.c
(flash layout v2: chunked write, header written last, rule_num >= 1).

What it does
  * Compiles the REAL plc_rule_flash.c and reads the REAL splc_flash_define.h into a shared library
    per configuration (gcc), with a small C glue that only forwards the Flash calls to Python and
    stands in for the config modules (FB / MQTT / MB / TYPES / SUB / MBW / Zigbee / PULSE): their
    export() writes a known byte pattern, their import() records what it was given.
  * The Flash itself (erase to 0xFF, 16-byte quad-word programming, never over a non-blank
    quad-word, only inside the Rule A/B regions) and every check are written in Python, with its
    own record builder and CRC-16/MODBUS, so the record format is verified independently of the C.
  * Optional --golden-c: the previous plc_rule_flash.c (e.g. `git show <old>:...`), built in the
    same harness; the new code must write BYTE-IDENTICAL records (on-Flash format unchanged).

NOT a board test and NOT an ARM build: a PASS here shows the LOGIC is right against a simulated
Flash. It says nothing about HAL timing, the PVD interrupt, linker placement or the real sx_flash
driver. The config modules are stubs: whether the REAL plc_*_export()/import() round-trip is not
tested here.

Configurations (each one is a separate build of the real C file)
  R1-base  rule_num=1, MAX_RULES=100, MQTT+SUB+PULSE      (the current firmware shape)
  R2-base  rule_num=2, MAX_RULES=100, MQTT+SUB+PULSE
  R2-full  rule_num=2, MAX_RULES=127, every section on: the record is 8620 bytes, so it crosses the
           first sector boundary (127 is the largest rule_count the count field can carry here)

Checks (per configuration)
  [1] region addresses / sizes from the real header against Python's own formula
  [2] blank Flash: load applies nothing and touches nothing
  [3] save -> Flash A and B hold exactly the bytes of the Python builder (16 state variants:
      0 / 1 / many rules, Last Will, PULSE / PUB / SUB EXT segments), rest of the region blank,
      load restores every section and every rule
  [4] a record built by Python (not by the C) is loaded; a following save increments seq_num
  [5] header-last: in each of the 3 phases of a save the quad-word at offset 0 is programmed last
  [6] corruption: one flipped byte anywhere in the record (header, CRC, first/last rule, section
      start, last byte, sector boundary) -> A rejected, B used and A restored; a flip past the
      record end is harmless; both copies corrupt -> empty table
  [7] power cut at every point of a save (exhaustive for a small record, sampled + all phase
      boundaries for a big one; erase cut cleanly and torn): afterwards the table is EXACTLY the old
      or EXACTLY the new one, never a mix; a following save works; no illegal Flash access
  [8] Flash refuses the write to A: save returns false, A keeps the old record (seq_num check)
  [9] no illegal Flash access anywhere (outside the A/B regions, unaligned, programming a non-blank
      quad-word, erase of anything but a whole A/B region, write while locked, unbalanced
      retain_flash_op_begin/end)
  [10] golden (only with --golden-c): byte-identical records to the previous implementation

Requires: Python 3.8+, gcc (or set CC=...). Windows: MinGW-w64 gcc works.

Run (from the repo root, the folder that holds test/ and simple_plc/):

    python3 test/test_plc_rule_flash_host.py
    python3 test/test_plc_rule_flash_host.py --golden-c <old plc_rule_flash.c>
    python3 test/test_plc_rule_flash_host.py --mutations      # self-test: breaks the C on purpose

Other locations:  --rule-flash-c <file>   --define-dir <dir with splc_flash_define.h>

Exit code 0 = all PASS, 1 = a FAIL, 2 = could not build (nothing was tested).
"""
import argparse
import ctypes
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

try:
    sys.stdout.reconfigure(encoding="utf-8")
except Exception:
    pass

FLASH_BASE = 0x08000000
SECTOR = 0x2000
QUAD = 16
REL_C = "simple_plc/services/plc_rule_flash/plc_rule_flash.c"
REL_SVC = "simple_plc/services/plc_rule_flash"
REL_DEFINE = "simple_plc/platforms/stm32/stm32h5/flash_define"

CONFIGS = {
    "R1-base": dict(rule_num=1, max_rules=100, mqtt=1, mbm=0, real=0, sub=1, mbw=0, zig=0, pulse=1),
    "R2-base": dict(rule_num=2, max_rules=100, mqtt=1, mbm=0, real=0, sub=1, mbw=0, zig=0, pulse=1),
    "R2-full": dict(rule_num=2, max_rules=127, mqtt=1, mbm=1, real=1, sub=1, mbw=1, zig=1, pulse=1),
}

# ---------------------------------------------------------------------------- C support files
STUBS_H = r'''
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "sx_platform_config.h"
#include "splc_flash_define.h"
void sx_flash_read(uint32_t a, uint8_t *d, uint32_t n);
void sx_flash_write(uint32_t a, const uint8_t *d, uint32_t n);
void sx_flash_unlock(void);
void sx_flash_lock(void);
void sx_flash_erase(uint32_t a, uint32_t n);
#define PLC_WDT_CH_PLC 0
void plc_wdt_grace(int ch, uint32_t ms);
void retain_flash_op_begin(void);
void retain_flash_op_end(void);
#define log_info(t, ...)  ((void)(t))
#define log_warn(t, ...)  ((void)(t))
#define log_error(t, ...) ((void)(t))
#define log_debug(t, ...) ((void)(t))
#define PLC_FB_FLASH_SIZE        SPLC_RULE_FLASH_FB_SIZE
#define PLC_FB_FLASH_SIZE_V1     SPLC_RULE_FLASH_FB_SIZE_V1
#define PLC_ZIGBEE_FLASH_SIZE    SPLC_RULE_FLASH_ZIGBEE_SIZE
#define PLC_MQTT_FLASH_SIZE      SPLC_RULE_FLASH_MQTT_SIZE
#define PLC_MQTT_WILL_FLASH_SIZE SPLC_RULE_FLASH_WILL_SIZE
#define PLC_MBM_FLASH_SIZE       SPLC_RULE_FLASH_MB_SIZE
#define PLC_TAGTYPE_FLASH_SIZE   SPLC_RULE_FLASH_TYPES_SIZE
#define PLC_MBW_FLASH_SIZE       SPLC_RULE_FLASH_MBW_SIZE
#define PLC_MQTT_SUB_FLASH_SIZE  SPLC_RULE_FLASH_SUB_SIZE
#define PLC_MQTT_EXT_FLASH_SIZE  SPLC_RULE_FLASH_EXT_PUB_SIZE
#define PLC_MQTT_SUB_EXT_FLASH_SIZE SPLC_RULE_FLASH_EXT_SUB_SIZE
#define PLC_PULSE_FLASH_SIZE     SPLC_RULE_FLASH_EXT_PULSE_SIZE
uint16_t crc16_modbus_update(uint16_t crc, uint8_t byte);
void plc_fb_export(uint8_t *out);
bool plc_fb_import(const uint8_t *in);
bool plc_fb_import_v1(const uint8_t *in);
#if SPLC_MQTT_ENABLE
void plc_mqtt_export(uint8_t *out);
bool plc_mqtt_import(const uint8_t *in);
void plc_mqtt_will_export(uint8_t *out);
bool plc_mqtt_will_import(const uint8_t *in);
bool plc_mqtt_will_is_default(void);
void plc_mqtt_ext_export(uint8_t *out);
bool plc_mqtt_ext_import(const uint8_t *in);
bool plc_mqtt_ext_is_default(void);
#endif
#if SPLC_MBM_ENABLE
void plc_mbm_export(uint8_t *out);
bool plc_mbm_import(const uint8_t *in);
#endif
#if SPLC_REAL_ENABLE
void plc_tagtype_export(uint8_t *out);
bool plc_tagtype_import(const uint8_t *in);
#endif
#if SPLC_MBW_ENABLE
void plc_mbw_export(uint8_t *out);
bool plc_mbw_import(const uint8_t *in);
#endif
#if SPLC_ZIGBEE_ENABLE
void plc_zigbee_export(uint8_t *out);
bool plc_zigbee_import(const uint8_t *in);
#endif
#if SPLC_PULSE_ENABLE
void plc_pulse_export(uint8_t *out);
bool plc_pulse_import(const uint8_t *in);
bool plc_pulse_is_default(void);
#endif
#if SPLC_MQTT_SUB_ENABLE
void plc_mqtt_sub_export(uint8_t *out);
bool plc_mqtt_sub_import(const uint8_t *in);
void plc_mqtt_sub_ext_export(uint8_t *out);
bool plc_mqtt_sub_ext_import(const uint8_t *in);
bool plc_mqtt_sub_ext_is_default(void);
#endif
'''

PLC_RULE_H = r'''
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "sx_platform_config.h"
typedef struct {
    int32_t  threshold_lo;
    int32_t  threshold_hi;
    uint32_t for_ms;
    int32_t  action_param;
    uint16_t trigger_tag;
    uint16_t action_tag;
    uint16_t guard_tag;
    uint8_t  enabled;
    uint8_t  trigger_type;
    uint8_t  compare_op;
    uint8_t  action_type;
#if SPLC_REAL_ENABLE
    uint8_t  flags;
    uint8_t  reserved[5];
#else
    uint8_t  reserved[6];
#endif
} SPLC_RuleRecord;
typedef struct { uint16_t rule_count; } SPLC_RuleTableInfo;
extern SPLC_RuleRecord g_rule_table[MAX_RULES];
extern SPLC_RuleTableInfo g_rule_count;
void rule_table_commit(const uint8_t *in, uint16_t count);
void rule_record_to_wire(const SPLC_RuleRecord *r, uint8_t out[32]);
'''

GLUE_C = r'''
#include <string.h>
#include "stubs.h"
#include "plc_rule.h"

typedef void (*read_cb)(uint32_t addr, void *buf, uint32_t n);
typedef int  (*write_cb)(uint32_t addr, const void *buf, uint32_t n);
typedef void (*erase_cb)(uint32_t addr, uint32_t n);
static read_cb g_r; static write_cb g_w; static erase_cb g_e;
static int g_unlocked, g_bad_lock, g_guard;
static uint32_t g_seed;
static int g_will_def = 1, g_pulse_def = 1, g_pub_def = 1, g_sub_def = 1;
static uint8_t g_cap[11][1024];
static uint32_t g_cap_len[11];
static int g_cap_calls[11];
static int g_imp_ok[11] = {1,1,1,1,1,1,1,1,1,1,1};
static int g_commits;

SPLC_RuleRecord g_rule_table[MAX_RULES];
SPLC_RuleTableInfo g_rule_count;

void glue_set(read_cb r, write_cb w, erase_cb e) { g_r = r; g_w = w; g_e = e; }
void glue_set_seed(uint32_t s) { g_seed = s; }
void glue_set_flags(int will_def, int pulse_def, int pub_def, int sub_def)
{ g_will_def = will_def; g_pulse_def = pulse_def; g_pub_def = pub_def; g_sub_def = sub_def; }
void glue_set_import_ok(int sid, int v) { g_imp_ok[sid] = v; }
int  glue_bad_lock(void) { return g_bad_lock; }
int  glue_guard(void) { return g_guard; }
int  glue_commits(void) { return g_commits; }
int  glue_cap_calls(int sid) { return g_cap_calls[sid]; }
uint32_t glue_cap_len(int sid) { return g_cap_len[sid]; }
void glue_cap(int sid, uint8_t *out) { memcpy(out, g_cap[sid], g_cap_len[sid]); }

void glue_clear_state(void)
{
    memset(g_rule_table, 0, sizeof(g_rule_table));
    g_rule_count.rule_count = 0;
    memset(g_cap, 0, sizeof(g_cap));
    memset(g_cap_len, 0, sizeof(g_cap_len));
    memset(g_cap_calls, 0, sizeof(g_cap_calls));
    g_commits = 0;
}

/* wire (Modbus register image, 16 big-endian words) <-> RAM record. Independent of the code under
 * test: same layout, written here on purpose. */
static void dec(const uint8_t in[32], SPLC_RuleRecord *r)
{
    uint16_t w[16];
    for (int i = 0; i < 16; i++) w[i] = (uint16_t)((in[2*i] << 8) | in[2*i+1]);
    memset(r, 0, sizeof(*r));
    r->threshold_lo = (int32_t)(((uint32_t)w[0] << 16) | w[1]);
    r->threshold_hi = (int32_t)(((uint32_t)w[2] << 16) | w[3]);
    r->for_ms       = ((uint32_t)w[4] << 16) | w[5];
    r->action_param = (int32_t)(((uint32_t)w[6] << 16) | w[7]);
    r->trigger_tag = w[8]; r->action_tag = w[9]; r->guard_tag = w[10];
    r->enabled = (uint8_t)(w[11] >> 8); r->trigger_type = (uint8_t)w[11];
    r->compare_op = (uint8_t)(w[12] >> 8); r->action_type = (uint8_t)w[12];
#if SPLC_REAL_ENABLE
    r->flags = (uint8_t)(w[13] >> 8);
#endif
}
static void enc(const SPLC_RuleRecord *r, uint8_t out[32])
{
    uint16_t w[16] = {0};
    w[0] = (uint16_t)((uint32_t)r->threshold_lo >> 16); w[1] = (uint16_t)r->threshold_lo;
    w[2] = (uint16_t)((uint32_t)r->threshold_hi >> 16); w[3] = (uint16_t)r->threshold_hi;
    w[4] = (uint16_t)(r->for_ms >> 16); w[5] = (uint16_t)r->for_ms;
    w[6] = (uint16_t)((uint32_t)r->action_param >> 16); w[7] = (uint16_t)r->action_param;
    w[8] = r->trigger_tag; w[9] = r->action_tag; w[10] = r->guard_tag;
    w[11] = (uint16_t)((r->enabled << 8) | r->trigger_type);
    w[12] = (uint16_t)((r->compare_op << 8) | r->action_type);
#if SPLC_REAL_ENABLE
    w[13] = (uint16_t)(r->flags << 8);
#endif
    for (int i = 0; i < 16; i++) { out[2*i] = (uint8_t)(w[i] >> 8); out[2*i+1] = (uint8_t)w[i]; }
}
void glue_set_rule(int i, const uint8_t *wire) { dec(wire, &g_rule_table[i]); }
void glue_set_rule_count(int n) { g_rule_count.rule_count = (uint16_t)n; }
int  glue_get_rule_count(void) { return g_rule_count.rule_count; }
void glue_get_rule(int i, uint8_t *out) { enc(&g_rule_table[i], out); }

/* ---- externals the file under test calls ---- */
void rule_table_commit(const uint8_t *in, uint16_t count)
{
    memcpy(g_rule_table, in, (size_t)count * sizeof(SPLC_RuleRecord));
    g_rule_count.rule_count = count;
    g_commits++;
}
void rule_record_to_wire(const SPLC_RuleRecord *r, uint8_t out[32]) { enc(r, out); }
uint16_t crc16_modbus_update(uint16_t crc, uint8_t byte)
{
    crc ^= byte;
    for (int b = 0; b < 8; b++) crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0xA001) : (uint16_t)(crc >> 1);
    return crc;
}
void sx_flash_read(uint32_t a, uint8_t *d, uint32_t n) { g_r(a, d, n); }
void sx_flash_write(uint32_t a, const uint8_t *d, uint32_t n)
{ if (!g_unlocked) g_bad_lock++; (void)g_w(a, d, n); }
void sx_flash_erase(uint32_t a, uint32_t n) { if (!g_unlocked) g_bad_lock++; g_e(a, n); }
void sx_flash_unlock(void) { g_unlocked = 1; }
void sx_flash_lock(void) { g_unlocked = 0; }
void plc_wdt_grace(int ch, uint32_t ms) { (void)ch; (void)ms; }
void retain_flash_op_begin(void) { g_guard++; }
void retain_flash_op_end(void) { g_guard--; }

static void fill(uint8_t *o, int sid, uint32_t n)
{ for (uint32_t i = 0; i < n; i++) o[i] = (uint8_t)(g_seed * 13u + (uint32_t)sid * 37u + i * 5u + (i >> 8)); }
static void capture(int sid, const uint8_t *in, uint32_t n)
{ memcpy(g_cap[sid], in, n); g_cap_len[sid] = n; g_cap_calls[sid]++; }
#define EXP(name, sid, size) void name(uint8_t *out) { fill(out, sid, size); }
#define IMP(name, sid, size) bool name(const uint8_t *in) { capture(sid, in, size); return g_imp_ok[sid] != 0; }

EXP(plc_fb_export, 0, SPLC_RULE_FLASH_FB_SIZE)
IMP(plc_fb_import, 0, SPLC_RULE_FLASH_FB_SIZE)
IMP(plc_fb_import_v1, 0, SPLC_RULE_FLASH_FB_SIZE_V1)
#if SPLC_MQTT_ENABLE
EXP(plc_mqtt_export, 1, SPLC_RULE_FLASH_MQTT_SIZE)
IMP(plc_mqtt_import, 1, SPLC_RULE_FLASH_MQTT_SIZE)
EXP(plc_mqtt_will_export, 7, SPLC_RULE_FLASH_WILL_SIZE)
IMP(plc_mqtt_will_import, 7, SPLC_RULE_FLASH_WILL_SIZE)
bool plc_mqtt_will_is_default(void) { return g_will_def != 0; }
EXP(plc_mqtt_ext_export, 9, SPLC_RULE_FLASH_EXT_PUB_SIZE)
IMP(plc_mqtt_ext_import, 9, SPLC_RULE_FLASH_EXT_PUB_SIZE)
bool plc_mqtt_ext_is_default(void) { return g_pub_def != 0; }
#endif
#if SPLC_MBM_ENABLE
EXP(plc_mbm_export, 2, SPLC_RULE_FLASH_MB_SIZE)
IMP(plc_mbm_import, 2, SPLC_RULE_FLASH_MB_SIZE)
#endif
#if SPLC_REAL_ENABLE
EXP(plc_tagtype_export, 3, SPLC_RULE_FLASH_TYPES_SIZE)
IMP(plc_tagtype_import, 3, SPLC_RULE_FLASH_TYPES_SIZE)
#endif
#if SPLC_MQTT_SUB_ENABLE
EXP(plc_mqtt_sub_export, 4, SPLC_RULE_FLASH_SUB_SIZE)
IMP(plc_mqtt_sub_import, 4, SPLC_RULE_FLASH_SUB_SIZE)
EXP(plc_mqtt_sub_ext_export, 10, SPLC_RULE_FLASH_EXT_SUB_SIZE)
IMP(plc_mqtt_sub_ext_import, 10, SPLC_RULE_FLASH_EXT_SUB_SIZE)
bool plc_mqtt_sub_ext_is_default(void) { return g_sub_def != 0; }
#endif
#if SPLC_MBW_ENABLE
EXP(plc_mbw_export, 5, SPLC_RULE_FLASH_MBW_SIZE)
IMP(plc_mbw_import, 5, SPLC_RULE_FLASH_MBW_SIZE)
#endif
#if SPLC_ZIGBEE_ENABLE
EXP(plc_zigbee_export, 6, SPLC_RULE_FLASH_ZIGBEE_SIZE)
IMP(plc_zigbee_import, 6, SPLC_RULE_FLASH_ZIGBEE_SIZE)
#endif
#if SPLC_PULSE_ENABLE
EXP(plc_pulse_export, 8, SPLC_RULE_FLASH_EXT_PULSE_SIZE)
IMP(plc_pulse_import, 8, SPLC_RULE_FLASH_EXT_PULSE_SIZE)
bool plc_pulse_is_default(void) { return g_pulse_def != 0; }
#endif

uint32_t glue_const(int i)
{
    switch (i) {
    case 0: return SPLC_FLASH_RULE_TABLE_A_ADDR;
    case 1: return SPLC_FLASH_RULE_TABLE_B_ADDR;
    case 2: return SPLC_FLASH_RULE_TABLE_SIZE;
    case 3: return SPLC_FLASH_SECTOR_SIZE;
    case 4: return SPLC_RULE_FLASH_FB_FLAG;
    case 5: return SPLC_RULE_FLASH_FB_V2_FLAG;
    case 6: return SPLC_RULE_FLASH_MQTT_OWNED_FLAG;
    case 7: return SPLC_RULE_FLASH_MB_OWNED_FLAG;
    case 8: return SPLC_RULE_FLASH_TYPES_OWNED_FLAG;
    case 9: return SPLC_RULE_FLASH_SUB_OWNED_FLAG;
    case 10: return SPLC_RULE_FLASH_MBW_OWNED_FLAG;
    case 11: return SPLC_RULE_FLASH_ZIGBEE_OWNED_FLAG;
    case 12: return SPLC_RULE_FLASH_WILL_OWNED_FLAG;
    case 13: return SPLC_RULE_FLASH_EXT_FLAG_MASK;
    case 14: return SPLC_RULE_FLASH_EXT_FLAG_VALUE;
    case 15: return SPLC_RULE_FLASH_EXT_BIT_PULSE;
    case 16: return SPLC_RULE_FLASH_EXT_BIT_PUB;
    case 17: return SPLC_RULE_FLASH_EXT_BIT_SUB;
    case 18: return SPLC_RULE_FLASH_COUNT_MASK;
    case 19: return SPLC_RULE_FLASH_EXT_HDR_SIZE;
    case 20: return SPLC_RULE_FLASH_FB_SIZE;
    case 21: return SPLC_RULE_FLASH_MQTT_RESERVE;
    case 22: return SPLC_RULE_FLASH_MB_RESERVE;
    case 23: return SPLC_RULE_FLASH_TYPES_RESERVE;
    case 24: return SPLC_RULE_FLASH_SUB_RESERVE;
    case 25: return SPLC_RULE_FLASH_MBW_RESERVE;
    case 26: return SPLC_RULE_FLASH_ZIGBEE_RESERVE;
#if SPLC_MQTT_ENABLE
    case 27: return SPLC_RULE_FLASH_WILL_SIZE;
    case 29: return SPLC_RULE_FLASH_EXT_PUB_SIZE;
#endif
#if SPLC_PULSE_ENABLE
    case 28: return SPLC_RULE_FLASH_EXT_PULSE_SIZE;
#endif
#if SPLC_MQTT_SUB_ENABLE
    case 30: return SPLC_RULE_FLASH_EXT_SUB_SIZE;
#endif
    case 31: return SPLC_FLASH_RULE_TABLE_SECTORS;
    case 32: return SPLC_FLASH_TOTAL_SIZE;
    case 33: return SPLC_FLASH_DATA_BASE_ADDR;
    case 34: return MAX_RULES;
    default: return 0;
    }
}
'''

def platform_config(cfg):
    return """
#pragma once
#define STM32H5_PLATFORM 1
#define SPLC_FLASH_SIZE_KB 256
#define SPLC_FLASH_STORE_RULE_NUM %(rule_num)d
#define SPLC_FLASH_STORE_PAYLOAD_NUM 1
#define SPLC_FLASH_STORE_RETAIN_NUM 1
#define MAX_RULES %(max_rules)d
#define SPLC_MQTT_ENABLE %(mqtt)d
#define SPLC_MBM_ENABLE %(mbm)d
#define SPLC_REAL_ENABLE %(real)d
#define SPLC_MQTT_SUB_ENABLE %(sub)d
#define SPLC_MBW_ENABLE %(mbw)d
#define SPLC_ZIGBEE_ENABLE %(zig)d
#define SPLC_PULSE_ENABLE %(pulse)d
#define SPLC_MATH_ENABLE 0
""" % cfg

OPT_H = "#pragma once\n#define SPLC_WDG_FLASH_GRACE_MS 3000U\n"

# ---------------------------------------------------------------------------- build
def build_lib(c_file, svc_dir, define_dir, cfg, workdir, tag):
    w = Path(workdir) / tag
    w.mkdir(parents=True, exist_ok=True)
    (w / "stubs.h").write_text(STUBS_H)
    (w / "plc_rule.h").write_text(PLC_RULE_H)
    for h in ("sx_flash.h", "plc_modbus_cfg.h", "plc_fb.h", "plc_mqtt.h", "plc_mbm.h", "plc_tagtype.h",
              "plc_mbw.h", "plc_pulse.h", "plc_mqtt_sub.h", "plc_zigbee.h", "plc_retain.h", "plc_wdt.h",
              "splc_log.h"):
        # the real plc_wdt.h includes splc_opt.h (SPLC_WDG_FLASH_GRACE_MS); keep that in the stub
        (w / h).write_text('#include "stubs.h"\n' + ('#include "splc_opt.h"\n' if h == "plc_wdt.h" else ''))
    (w / "sx_platform_config.h").write_text(platform_config(cfg))
    (w / "stm32h5xx_hal.h").write_text("#define FLASH_BASE 0x08000000UL\n")
    (w / "splc_opt.h").write_text(OPT_H)
    (w / "glue.c").write_text(GLUE_C)
    ext = {"win32": ".dll", "darwin": ".dylib"}.get(sys.platform, ".so")
    out = w / ("librf" + ext)
    cc = os.environ.get("CC", "gcc")
    if shutil.which(cc) is None:
        print("SKIP: host C compiler '%s' not found in PATH (set CC=...). Nothing was tested." % cc)
        sys.exit(2)
    inc = ["-I", str(w), "-I", str(svc_dir), "-I", str(define_dir)]
    pic = [] if sys.platform == "win32" else ["-fPIC"]

    def run(step, cmd):
        r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
        if r.returncode == 0:
            return r.stderr
        print("BUILD FAILED at step '%s' (exit %s)\ncommand: %s\n--- stdout ---\n%s\n--- stderr ---\n%s"
              % (step, r.returncode, " ".join(cmd), r.stdout, r.stderr))
        if not (r.stdout or r.stderr):
            v = subprocess.run(cmd + ["-v"], capture_output=True, text=True, errors="replace")
            print("The compiler printed nothing. Same step with -v, last lines:\n%s"
                  % "\n".join((v.stdout + v.stderr).strip().splitlines()[-40:]))
        sys.exit(1)

    flags = ["-c", "-std=gnu11", "-O1", "-Wall", "-Wextra"] + pic + inc
    run("compile glue.c", [cc] + flags + [str(w / "glue.c"), "-o", str(w / "glue.o")])
    warn = run("compile %s" % Path(c_file).name, [cc] + flags + [str(c_file), "-o", str(w / "rf.o")])
    run("link", [cc, "-shared", str(w / "rf.o"), str(w / "glue.o"), "-o", str(out)])
    if not out.is_file():
        print("BUILD FAILED: link reported success but %s does not exist" % out)
        sys.exit(1)
    return out, warn

# ---------------------------------------------------------------------------- Python model
def crc16_modbus(data):
    c = 0xFFFF
    for b in data:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c

def pat(seed, sid, n):
    return bytes(((seed * 13 + sid * 37 + i * 5 + (i >> 8)) & 0xFF) for i in range(n))

READ_CB = ctypes.CFUNCTYPE(None, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32)
WRITE_CB = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_uint32, ctypes.c_void_p, ctypes.c_uint32)
ERASE_CB = ctypes.CFUNCTYPE(None, ctypes.c_uint32, ctypes.c_uint32)


class Board:
    """Simulated Flash. Rule A/B regions are the only place the code may touch."""

    def __init__(self, a, b, ts, total):
        self.a, self.b, self.ts, self.total = a, b, ts, total
        self.mem = bytearray(b"\xFF" * total)
        self.viol = []
        self.log = []
        self.ops = 0
        self.cut = None          # None = no power cut; k = first k operations complete
        self.lost = False        # power is gone: everything is dropped
        self.torn = False
        self.ignore = None       # (lo, hi): the Flash silently refuses operations in this range
        self.rng = random.Random(99)

    def restore(self, snap):
        self.mem[:] = snap
        self.viol = []
        self.log = []
        self.ops = 0
        self.cut = None
        self.lost = False
        self.torn = False
        self.ignore = None
        self.rng = random.Random(99)

    def in_region(self, addr, n):
        for lo in (self.a, self.b):
            if lo <= addr and addr + n <= lo + self.ts:
                return True
        return False

    def _ignored(self, addr):
        return self.ignore is not None and self.ignore[0] <= addr < self.ignore[1]

    def read(self, addr, ptr, n):
        if not self.in_region(addr, n):
            self.viol.append("read outside the rule regions: 0x%08X +%d" % (addr, n))
            ctypes.memset(ptr, 0, n)
            return
        off = addr - FLASH_BASE
        ctypes.memmove(ptr, bytes(self.mem[off:off + n]), n)

    def write(self, addr, ptr, n):
        data = ctypes.string_at(ptr, n)
        if self.lost or self._ignored(addr):
            return 1
        if addr % QUAD:
            self.viol.append("unaligned program at 0x%08X" % addr)
            return 1
        data += b"\xFF" * (-len(data) % QUAD)
        if not self.in_region(addr, len(data)):
            self.viol.append("program outside the rule regions: 0x%08X +%d" % (addr, len(data)))
            return 1
        for q in range(0, len(data), QUAD):
            qa = addr + q
            if self.cut is not None and self.ops >= self.cut:
                self.lost = True
                return 1
            off = qa - FLASH_BASE
            if self.mem[off:off + QUAD] != b"\xFF" * QUAD:
                self.viol.append("program over a non-blank quad-word at 0x%08X" % qa)
                continue
            self.mem[off:off + QUAD] = data[q:q + QUAD]
            self.ops += 1
            self.log.append(("W", qa))
        return 1

    def erase(self, addr, n):
        if self.lost or self._ignored(addr):
            return
        if not ((addr == self.a or addr == self.b) and n == self.ts):
            self.viol.append("erase of 0x%08X +0x%X (only a whole A/B region 0x%X is allowed)" % (addr, n, self.ts))
            return
        off = addr - FLASH_BASE
        if self.cut is not None and self.ops >= self.cut:
            self.lost = True
            if self.torn:   # interrupted erase: first half erased, second half garbage
                h = self.ts // 2
                self.mem[off:off + h] = b"\xFF" * h
                self.mem[off + h:off + self.ts] = bytes(self.rng.randrange(256) for _ in range(self.ts - h))
            return
        self.mem[off:off + self.ts] = b"\xFF" * self.ts
        self.ops += 1
        self.log.append(("E", addr))

    def region(self, lo):
        off = lo - FLASH_BASE
        return bytes(self.mem[off:off + self.ts])


class K:
    pass


class Rig:
    def __init__(self, lib_path, cfg):
        self.lib = ctypes.CDLL(str(lib_path))
        L = self.lib
        L.glue_const.restype = ctypes.c_uint32
        L.glue_const.argtypes = [ctypes.c_int]
        L.glue_set.argtypes = [READ_CB, WRITE_CB, ERASE_CB]
        L.glue_set_seed.argtypes = [ctypes.c_uint32]
        L.glue_set_flags.argtypes = [ctypes.c_int] * 4
        L.glue_set_import_ok.argtypes = [ctypes.c_int, ctypes.c_int]
        L.glue_set_rule.argtypes = [ctypes.c_int, ctypes.c_char_p]
        L.glue_set_rule_count.argtypes = [ctypes.c_int]
        L.glue_get_rule.argtypes = [ctypes.c_int, ctypes.c_void_p]
        L.glue_cap.argtypes = [ctypes.c_int, ctypes.c_void_p]
        L.glue_cap_calls.argtypes = [ctypes.c_int]
        L.glue_cap_len.argtypes = [ctypes.c_int]
        L.glue_cap_len.restype = ctypes.c_uint32
        L.plc_rule_flash_save.restype = ctypes.c_bool
        self.cfg = cfg
        c = L.glue_const
        k = K()
        k.a, k.b, k.ts, k.sector = c(0), c(1), c(2), c(3)
        k.fb, k.fbv2 = c(4), c(5)
        k.mqtt, k.mb, k.types, k.sub, k.mbw, k.zig, k.will = (c(i) for i in range(6, 13))
        k.extmask, k.extval = c(13), c(14)
        k.bit_pulse, k.bit_pub, k.bit_sub = c(15), c(16), c(17)
        k.countmask, k.exthdr = c(18), c(19)
        k.sz_fb, k.sz_mqtt, k.sz_mb, k.sz_types, k.sz_sub, k.sz_mbw, k.sz_zig = (c(i) for i in range(20, 27))
        k.sz_will, k.sz_pulse, k.sz_pub, k.sz_subext = c(27), c(28), c(29), c(30)
        k.sectors, k.total, k.data_base, k.max_rules = c(31), c(32), c(33), c(34)
        self.K = k
        self.board = None
        self._cbs = None
        self.fresh()

    def fresh(self):
        k = self.K
        self.board = Board(k.a, k.b, k.ts, k.total)
        bd = self.board
        self._cbs = (READ_CB(bd.read), WRITE_CB(bd.write), ERASE_CB(bd.erase))
        self.lib.glue_set(*self._cbs)
        self.lib.glue_clear_state()

    # --- state helpers
    def apply_state(self, st):
        L = self.lib
        L.glue_clear_state()
        L.glue_set_seed(st["seed"])
        L.glue_set_flags(0 if st["will"] else 1, 0 if st["pulse"] else 1, 0 if st["pub"] else 1,
                         0 if st["sub"] else 1)
        for i, wire in enumerate(st["rules"]):
            L.glue_set_rule(i, wire)
        L.glue_set_rule_count(len(st["rules"]))

    def save(self):
        return bool(self.lib.plc_rule_flash_save())

    def load(self):
        self.lib.glue_clear_state()
        self.lib.plc_rule_flash_load()

    def loaded(self):
        L = self.lib
        n = L.glue_get_rule_count()
        rules = []
        for i in range(n):
            buf = ctypes.create_string_buffer(32)
            L.glue_get_rule(i, buf)
            rules.append(bytes(buf.raw))
        caps = {}
        for sid in range(11):
            calls = L.glue_cap_calls(sid)
            if calls:
                ln = L.glue_cap_len(sid)
                buf = ctypes.create_string_buffer(max(ln, 1))
                L.glue_cap(sid, buf)
                caps[sid] = (calls, bytes(buf.raw[:ln]))
        return n, rules, caps

    def expected_caps(self, st):
        k, cfg = self.K, self.cfg
        caps = {0: pat(st["seed"], 0, k.sz_fb)}
        for sid, sz in ((1, k.sz_mqtt), (2, k.sz_mb), (3, k.sz_types), (4, k.sz_sub), (5, k.sz_mbw), (6, k.sz_zig)):
            if sz:
                caps[sid] = pat(st["seed"], sid, sz)
        if st["will"]:
            caps[7] = pat(st["seed"], 7, k.sz_will)
        if st["pulse"]:
            caps[8] = pat(st["seed"], 8, k.sz_pulse)
        if st["pub"]:
            caps[9] = pat(st["seed"], 9, k.sz_pub)
        if st["sub"]:
            caps[10] = pat(st["seed"], 10, k.sz_subext)
        return caps

    def matches(self, st):
        """True when the table the load just applied is EXACTLY state `st`."""
        n, rules, caps = self.loaded()
        if st is None:
            return n == 0 and not caps and self.lib.glue_commits() == 0
        if n != len(st["rules"]) or rules != list(st["rules"]):
            return False
        exp = self.expected_caps(st)
        if set(caps) != set(exp):
            return False
        return all(caps[s] == (1, exp[s]) for s in exp)

    # --- record format, independent of the C
    def build_record(self, seq, st):
        k = self.K
        count = len(st["rules"])
        field = count | k.fb | k.fbv2
        ext_bits = ((k.bit_pulse if st["pulse"] else 0) | (k.bit_pub if st["pub"] else 0) |
                    (k.bit_sub if st["sub"] else 0))
        if ext_bits:
            field = (field & ~k.extmask & 0xFFFF) | k.extval
        field |= k.mqtt | k.mb | k.types | k.sub | k.mbw | k.zig
        if st["will"]:
            field |= k.will
        rec = bytearray(struct.pack(">IHH", seq & 0xFFFFFFFF, field, 0))
        for wire in st["rules"]:
            rec += wire
        s = st["seed"]
        rec += pat(s, 0, k.sz_fb)
        for sid, sz in ((1, k.sz_mqtt), (2, k.sz_mb), (3, k.sz_types), (4, k.sz_sub), (5, k.sz_mbw), (6, k.sz_zig)):
            rec += pat(s, sid, sz)
        if st["will"]:
            rec += pat(s, 7, k.sz_will)
        if ext_bits:
            rec += struct.pack(">HH", ext_bits, 0)
            if st["pulse"]:
                rec += pat(s, 8, k.sz_pulse)
            if st["pub"]:
                rec += pat(s, 9, k.sz_pub)
            if st["sub"]:
                rec += pat(s, 10, k.sz_subext)
        struct.pack_into(">H", rec, 6, crc16_modbus(bytes(rec)))
        return bytes(rec)

    def write_flash_direct(self, lo, data):
        off = lo - FLASH_BASE
        self.board.mem[off:off + self.K.ts] = b"\xFF" * self.K.ts
        self.board.mem[off:off + len(data)] = data


def mkstate(rig, rng, nrules, will=False, pulse=False, pub=False, sub=False, seed=1):
    cfg = rig.cfg
    rules = []
    for _ in range(nrules):
        w = bytearray(rng.randrange(256) for _ in range(32))
        w[27:32] = b"\0" * 5                       # wire regs 13 (low byte), 14, 15 are reserved
        if not cfg["real"]:
            w[26] = 0                              # wire reg 13 high byte (rule flags) only with REAL
        rules.append(bytes(w))
    return dict(seed=seed, rules=rules, will=bool(will and cfg["mqtt"]), pulse=bool(pulse and cfg["pulse"]),
                pub=bool(pub and cfg["mqtt"]), sub=bool(sub and cfg["sub"]))


class Results:
    def __init__(self):
        self.p = 0
        self.f = 0
        self.fails = []

    def check(self, name, cond, detail=""):
        if cond:
            self.p += 1
        else:
            self.f += 1
            self.fails.append("%s %s" % (name, detail))
            if self.f <= 40:
                print("  FAIL %s %s" % (name, detail))


def no_viol(R, rig, name):
    bd = rig.board
    R.check(name + ": no illegal Flash access", not bd.viol, "; ".join(bd.viol[:3]))
    R.check(name + ": every unlock locked again", rig.lib.glue_bad_lock() == 0)
    R.check(name + ": flash-op guard balanced", rig.lib.glue_guard() == 0, "guard=%d" % rig.lib.glue_guard())


# ---------------------------------------------------------------------------- tests
def run_tests(rig, R, quick, gold=None):
    k = rig.K
    bd = lambda: rig.board
    cfg = rig.cfg
    rng = random.Random(2026)

    # [1] layout
    rule_bytes = k.sectors * SECTOR
    R.check("[1] region size = rule_num sectors", k.ts == rule_bytes and k.sectors == cfg["rule_num"])
    R.check("[1] A directly below the data end, B below A", k.a == k.data_base - rule_bytes and k.b == k.a - rule_bytes,
            "A=0x%08X B=0x%08X base=0x%08X" % (k.a, k.b, k.data_base))
    R.check("[1] regions sector aligned and in bank 2", k.a % SECTOR == 0 and k.b % SECTOR == 0 and
            k.b >= FLASH_BASE + k.total // 2)

    # [2] blank flash
    rig.fresh()
    snap_blank = bytes(rig.board.mem)
    rig.load()
    R.check("[2] blank Flash: nothing applied", rig.matches(None))
    R.check("[2] blank Flash: nothing written or erased", rig.board.ops == 0 and bytes(rig.board.mem) == snap_blank)
    no_viol(R, rig, "[2]")

    # [3] save -> exact bytes; load -> exact table
    combos = []
    for will in (0, 1):
        for pulse in (0, 1):
            for pub in (0, 1):
                for sub in (0, 1):
                    combos.append((will, pulse, pub, sub))
    counts = [0, 1, 37, k.max_rules]
    ci = 0
    for (will, pulse, pub, sub) in combos:
        cnt = counts[ci % len(counts)]
        ci += 1
        st = mkstate(rig, rng, cnt, will, pulse, pub, sub, seed=3 + ci)
        rig.fresh()
        rig.apply_state(st)
        ok = rig.save()
        rec = rig.build_record(0, st)             # first save on blank Flash: seq 0xFFFFFFFF + 1 = 0
        tag = "[3] n=%d will=%d pulse=%d pub=%d sub=%d" % (cnt, will, pulse, pub, sub)
        R.check(tag + ": save returns true", ok)
        for nm, lo in (("A", k.a), ("B", k.b)):
            reg = rig.board.region(lo)
            R.check(tag + ": %s holds the exact record" % nm, reg[:len(rec)] == rec,
                    "len=%d first diff at %s" % (len(rec), next((i for i in range(len(rec)) if reg[i] != rec[i]), None)))
            R.check(tag + ": %s rest of the region blank" % nm, reg[len(rec):].count(0xFF) == len(reg) - len(rec) or
                    reg[len(rec):len(rec) + (-len(rec) % QUAD)] == b"\xFF" * (-len(rec) % QUAD) and
                    set(reg[len(rec) + (-len(rec) % QUAD):]) <= {0xFF})
        rig.load()
        R.check(tag + ": load restores every rule and section", rig.matches(st))
        no_viol(R, rig, tag)
    # a second save increments seq_num
    st1 = mkstate(rig, rng, 5, 1, 1, 1, 1, seed=50)
    st2 = mkstate(rig, rng, 6, 0, 1, 0, 1, seed=51)
    rig.fresh()
    rig.apply_state(st1)
    rig.save()
    rig.apply_state(st2)
    R.check("[3] second save returns true", rig.save())
    rec2 = rig.build_record(1, st2)
    R.check("[3] second save: seq_num 1, A and B hold the new record",
            rig.board.region(k.a)[:len(rec2)] == rec2 and rig.board.region(k.b)[:len(rec2)] == rec2)
    big = len(rig.build_record(0, mkstate(rig, rng, k.max_rules, 1, 1, 1, 1)))
    if cfg["rule_num"] > 1 and big > SECTOR:
        R.check("[3] biggest record crosses the first sector boundary (%d > %d)" % (big, SECTOR), True)
        st = mkstate(rig, rng, k.max_rules, 1, 1, 1, 1, seed=9)
        rig.fresh()
        rig.apply_state(st)
        rig.save()
        rec = rig.build_record(0, st)
        R.check("[3] bytes on both sides of the sector boundary exact",
                rig.board.region(k.a)[SECTOR - 32:SECTOR + 32] == rec[SECTOR - 32:SECTOR + 32] and
                rig.board.region(k.b)[SECTOR - 32:SECTOR + 32] == rec[SECTOR - 32:SECTOR + 32])
    elif cfg["rule_num"] > 1:
        R.check("[3] (info) biggest record %d <= %d: crossing not exercised in this config" % (big, SECTOR), True)

    # [4] a record built by Python loads; save after it increments
    st = mkstate(rig, rng, 20, 1, 1, 1, 1, seed=70)
    rig.fresh()
    rec = rig.build_record(7, st)
    rig.write_flash_direct(k.a, rec)
    rig.write_flash_direct(k.b, rec)
    rig.load()
    R.check("[4] Python-built record (A) loads", rig.matches(st))
    R.check("[4] a valid A is not rewritten at boot", rig.board.ops == 0)
    st_b = mkstate(rig, rng, 3, 0, 0, 1, 0, seed=71)
    rig.apply_state(st_b)
    R.check("[4] save after load", rig.save())
    rec8 = rig.build_record(8, st_b)
    R.check("[4] seq_num continues from the loaded record (8)", rig.board.region(k.a)[:len(rec8)] == rec8)
    no_viol(R, rig, "[4]")

    # [5] header last, per phase
    st = mkstate(rig, rng, k.max_rules, 1, 1, 1, 1, seed=80)
    st_old = mkstate(rig, rng, 10, 0, 0, 0, 0, seed=81)
    rig.fresh()
    rig.apply_state(st_old)
    rig.save()
    rig.board.log = []
    rig.apply_state(st)
    rig.save()
    log = rig.board.log
    phases, cur = [], None
    for op, addr in log:
        if op == "E":
            cur = (addr, [])
            phases.append(cur)
        else:
            cur[1].append(addr)
    R.check("[5] a save is 3 phases (copy A->B, write A, copy A->B)",
            [p[0] for p in phases] == [k.b, k.a, k.b], str([hex(p[0]) for p in phases]))
    for i, (lo, addrs) in enumerate(phases):
        offs = [a - lo for a in addrs]
        R.check("[5] phase %d: quad-word 0 programmed exactly once, and last" % (i + 1),
                offs.count(0) == 1 and offs[-1] == 0, "offs tail=%s" % offs[-3:])
        R.check("[5] phase %d: body quad-words in ascending order" % (i + 1), offs[:-1] == sorted(offs[:-1]))
    no_viol(R, rig, "[5]")

    # [6] corruption
    st = mkstate(rig, rng, min(60, k.max_rules), 1, 1, 1, 1, seed=90)
    rec = rig.build_record(4, st)
    R_ = len(rec)
    cnt = len(st["rules"])
    offs = [0, 3, 4, 6, 7, 8, 8 + 32 * cnt - 1, 8 + 32 * cnt, R_ - 1]
    if R_ > SECTOR:
        offs += [SECTOR - 1, SECTOR]
    for off in offs:
        rig.fresh()
        rig.write_flash_direct(k.a, rec)
        rig.write_flash_direct(k.b, rec)
        rig.board.mem[k.a - FLASH_BASE + off] ^= 0x01
        rig.load()
        R.check("[6] flip at offset %d: B used" % off, rig.matches(st))
        R.check("[6] flip at offset %d: A restored from B" % off,
                rig.board.region(k.a)[:R_] == rec and rig.board.region(k.b)[:R_] == rec)
        no_viol(R, rig, "[6] offset %d" % off)
    rig.fresh()
    rig.write_flash_direct(k.a, rec)
    rig.write_flash_direct(k.b, rec)
    rig.board.mem[k.a - FLASH_BASE + R_] ^= 0x01        # one byte past the record: not part of it
    rig.load()
    R.check("[6] flip past the record end is harmless", rig.matches(st) and rig.board.ops == 0)
    rig.fresh()
    rig.write_flash_direct(k.a, rec)
    rig.write_flash_direct(k.b, rec)
    rig.board.mem[k.a - FLASH_BASE + 100] ^= 0x01
    rig.board.mem[k.b - FLASH_BASE + R_ - 2] ^= 0x01
    rig.load()
    R.check("[6] both copies corrupt: empty table, nothing written", rig.matches(None) and rig.board.ops == 0)
    rig.fresh()
    rig.write_flash_direct(k.a, rec)
    rig.write_flash_direct(k.b, rec)
    rig.board.mem[k.b - FLASH_BASE + 100] ^= 0x01        # only the backup is bad: A is used as is
    rig.load()
    R.check("[6] bad B, good A: A used, nothing written", rig.matches(st) and rig.board.ops == 0)

    # [7] power cut sweep
    def sweep(label, s_old, s_new, target, torn):
        rig.fresh()
        rig.apply_state(s_old)
        rig.save()
        snap = bytes(rig.board.mem)
        rig.board.restore(snap)
        rig.apply_state(s_new)
        rig.save()
        total, log = rig.board.ops, list(rig.board.log)
        marks = set()
        for i, (op, _a) in enumerate(log):
            if op == "E":
                marks.update((i - 1, i, i + 1))
        for i in range(len(log) - 1):
            if log[i + 1][0] == "E":
                marks.update((i - 1, i, i + 1))
        marks.update((total - 2, total - 1))
        step = max(1, total // target)
        ks = sorted(k_ for k_ in (set(range(0, total, step)) | marks) if 0 <= k_ < total)
        bad = 0
        for n, kcut in enumerate(ks):
            rig.board.restore(snap)
            rig.board.cut = kcut
            rig.board.torn = torn
            rig.apply_state(s_new)
            rig.save()
            rig.board.cut = None
            rig.board.lost = False
            rig.board.torn = False
            rig.load()
            ok = rig.matches(s_old) or rig.matches(s_new)
            if not ok or rig.board.viol:
                bad += 1
                R.check("%s cut %d/%d%s" % (label, kcut, total, " torn" if torn else ""), False,
                        "table is neither the old nor the new one; viol=%s" % rig.board.viol[:2])
                continue
            if n % 5 == 0:                           # recovery must leave a working system
                rig.apply_state(s_new)
                good = rig.save()
                rec_new = rig.build_record(0, s_new)
                a_ok = rig.board.region(k.a)[8:len(rec_new)] == rec_new[8:]   # body (seq/count/crc are bytes 0..7)
                if not a_ok:
                    bad += 1
                    R.check("%s cut %d/%d follow-up save: A body == Python builder" % (label, kcut, total), False,
                            "A differs from the independently built record")
                rig.load()
                if not (good and rig.matches(s_new) and not rig.board.viol):
                    bad += 1
                    R.check("%s cut %d/%d follow-up save" % (label, kcut, total), False,
                            "save=%s viol=%s" % (good, rig.board.viol[:2]))
        R.check("%s: %d cut points%s, always old-or-new" % (label, len(ks), " (torn erase)" if torn else ""), bad == 0)

    s_small_old = mkstate(rig, rng, 2, 0, 0, 0, 0, seed=100)
    s_small_new = mkstate(rig, rng, 3, 1, 1, 0, 1, seed=101)
    s_big_old = mkstate(rig, rng, k.max_rules, 1, 1, 1, 1, seed=102)
    s_big_new = mkstate(rig, rng, k.max_rules - 1, 1, 1, 1, 1, seed=103)
    s_blank_new = s_small_new
    for torn in (False, True):
        sweep("[7] small record", s_small_old, s_small_new, 60 if quick else 400, torn)
        sweep("[7] big record", s_big_old, s_big_new, 25 if quick else 140, torn)
    # first save on blank Flash
    rig.fresh()
    snap = bytes(rig.board.mem)
    rig.apply_state(s_blank_new)
    rig.save()
    total = rig.board.ops
    bad = 0
    ks = range(0, total, max(1, total // (30 if quick else 150)))
    for kcut in ks:
        rig.board.restore(snap)
        rig.board.cut = kcut
        rig.apply_state(s_blank_new)
        rig.save()
        rig.board.cut = None
        rig.board.lost = False
        rig.load()
        if not (rig.matches(None) or rig.matches(s_blank_new)) or rig.board.viol:
            bad += 1
    R.check("[7] first save on blank Flash: always empty-or-new (%d cut points)" % len(list(ks)), bad == 0)

    # [8] the Flash refuses the write to A
    s1 = mkstate(rig, rng, 8, 1, 1, 0, 1, seed=120)
    s2 = mkstate(rig, rng, 9, 0, 0, 1, 0, seed=121)
    rig.fresh()
    rig.apply_state(s1)
    rig.save()
    rig.board.ignore = (k.a, k.a + k.ts)
    rig.apply_state(s2)
    res = rig.save()
    rig.board.ignore = None
    R.check("[8] save returns false when the new record never reached A", res is False)
    rig.load()
    R.check("[8] the old table is still what loads", rig.matches(s1))
    no_viol(R, rig, "[8]")

    # [9] summary of illegal access is checked after each block above; nothing more here

    # [10] golden
    if gold is not None:
        for (will, pulse, pub, sub, cnt) in ((0, 0, 0, 0, 0), (1, 1, 1, 1, 1), (1, 0, 1, 0, 37), (0, 1, 0, 1, k.max_rules),
                                             (1, 1, 1, 1, k.max_rules)):
            st = mkstate(rig, rng, cnt, will, pulse, pub, sub, seed=140 + cnt)
            tag = "[10] golden n=%d will=%d pulse=%d pub=%d sub=%d" % (cnt, will, pulse, pub, sub)
            outs = []
            for g in (rig, gold):
                g.fresh()
                g.apply_state(st)
                g.save()
                g.apply_state(mkstate(rig, random.Random(5), 4, 1, 1, 1, 1, seed=150))
                g.save()
                outs.append((g.board.region(k.a), g.board.region(k.b)))
            R.check(tag + ": two saves, A and B byte-identical to the previous implementation",
                    outs[0] == outs[1])


# ---------------------------------------------------------------------------- mutations
MUTATIONS = [
    ("header programmed before the last chunk",
     [("    rule_wr_flush(w);\n    write_u16_be(&w->head[RULE_FLASH_CRC_OFFSET], w->crc);\n    sx_flash_write(w->base, w->head, RULE_FLASH_QUAD);\n    return w->total;",
       "    write_u16_be(&w->head[RULE_FLASH_CRC_OFFSET], w->crc);\n    sx_flash_write(w->base, w->head, RULE_FLASH_QUAD);\n    rule_wr_flush(w);\n    return w->total;")]),
    ("CRC not accumulated while streaming",
     [("        w->crc = crc16_modbus_update(w->crc, b);\n        if (w->total < RULE_FLASH_QUAD) {",
       "        if (w->total < RULE_FLASH_QUAD) {")]),
    ("validate skips the last byte",
     [("    for (uint32_t pos = 0U; pos < record_size; ) {\n        uint32_t n = record_size - pos;",
       "    for (uint32_t pos = 0U; pos < record_size - 1U; ) {\n        uint32_t n = record_size - 1U - pos;")]),
    ("copy erases only one sector",
     [("    sx_flash_erase(dst_addr, SPLC_FLASH_RULE_TABLE_SIZE);\n    for (uint32_t off = RULE_FLASH_QUAD;",
       "    sx_flash_erase(dst_addr, SPLC_FLASH_SECTOR_SIZE);\n    for (uint32_t off = RULE_FLASH_QUAD;")]),
    ("apply does not advance the section offset",
     [("    *off += size;\n    return s_rule_flash_buf;", "    return s_rule_flash_buf;")]),
    ("save does not check the seq_num of the read-back",
     [("written_seq_num == new_seq_num", "1")]),
    ("chunk programmed at the wrong address",
     [("sx_flash_write(w->base + RULE_FLASH_QUAD + w->flashed, w->chunk, w->fill);",
       "sx_flash_write(w->base + w->flashed, w->chunk, w->fill);")]),
    ("validate does not zero the CRC field",
     [("                stored_crc = (uint16_t)((uint16_t)b << 8);\n                b = 0U;",
       "                stored_crc = (uint16_t)((uint16_t)b << 8);")]),
    ("copy stops after one chunk",
     [("        off += n;\n    }\n    sx_flash_write(dst_addr, head, RULE_FLASH_QUAD);",
       "        off += n;\n        break;\n    }\n    sx_flash_write(dst_addr, head, RULE_FLASH_QUAD);")]),
    ("validate rejects a record longer than one sector",
     [("if (record_size > SPLC_FLASH_RULE_TABLE_SIZE) {", "if (record_size > SPLC_FLASH_SECTOR_SIZE) {")]),
    ("save erases only the first sector",
     [("    sx_flash_erase(dst_addr, SPLC_FLASH_RULE_TABLE_SIZE);\n    const uint32_t size",
       "    sx_flash_erase(dst_addr, SPLC_FLASH_SECTOR_SIZE);\n    const uint32_t size")]),
    ("CRC never patched into the header",
     [("    write_u16_be(&w->head[RULE_FLASH_CRC_OFFSET], w->crc);\n", "")]),
]


def run_mutations(c_file, svc_dir, define_dir, work):
    cfg = CONFIGS["R2-full"]
    src = Path(c_file).read_text(encoding="utf-8")
    caught = 0
    for i, (name, reps) in enumerate(MUTATIONS):
        m = src
        for old, new in reps:
            if m.count(old) != 1:
                print("  MUTATION %-48s NOT APPLICABLE (pattern found %d times) - the C file changed?" % (name, m.count(old)))
                return None
            m = m.replace(old, new)
        mf = Path(work) / ("mut%d.c" % i)
        mf.write_text(m, encoding="utf-8")
        lib, _ = build_lib(mf, svc_dir, define_dir, cfg, work, "mut%d" % i)
        rig = Rig(lib, cfg)
        R = Results()
        import io, contextlib
        with contextlib.redirect_stdout(io.StringIO()):
            try:
                run_tests(rig, R, quick=True)
            except Exception as e:                       # a crash also counts as caught
                R.f += 1
                R.fails.append("exception %r" % (e,))
        status = "CAUGHT (%d failing checks)" % R.f if R.f else "NOT CAUGHT  <-- the test is too weak"
        print("  MUTATION %-48s %s" % (name, status))
        caught += 1 if R.f else 0
    print("mutations caught: %d/%d" % (caught, len(MUTATIONS)))
    return caught == len(MUTATIONS)


# ---------------------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--repo-root", default=".")
    ap.add_argument("--rule-flash-c")
    ap.add_argument("--define-dir")
    ap.add_argument("--golden-c")
    ap.add_argument("--mutations", action="store_true")
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--configs", default=",".join(CONFIGS))
    a = ap.parse_args()
    root = Path(a.repo_root)
    c_file = Path(a.rule_flash_c) if a.rule_flash_c else root / REL_C
    svc = root / REL_SVC
    define_dir = Path(a.define_dir) if a.define_dir else root / REL_DEFINE
    for f in (c_file, svc / "plc_rule_flash.h", define_dir / "splc_flash_define.h"):
        if not Path(f).is_file():
            print("MISSING FILE: %s\nUse --repo-root / --rule-flash-c / --define-dir. Nothing was tested." % f)
            return 2
    work = tempfile.mkdtemp(prefix="rfhost_")
    total_f = 0
    try:
        for name in a.configs.split(","):
            cfg = CONFIGS[name]
            print("== %s: %s" % (name, " ".join("%s=%s" % kv for kv in cfg.items())))
            lib, warn = build_lib(c_file, svc, define_dir, cfg, work, name)
            if warn.strip():
                print("  compiler warnings in the C file:\n" + "\n".join("    " + l for l in warn.strip().splitlines()[:20]))
            rig = Rig(lib, cfg)
            gold = None
            if a.golden_c:
                glib, _ = build_lib(a.golden_c, svc, define_dir, cfg, work, name + "-gold")
                gold = Rig(glib, cfg)
            R = Results()
            run_tests(rig, R, a.quick, gold)
            print("  %s: %d PASS, %d FAIL" % (name, R.p, R.f))
            total_f += R.f
        if a.mutations:
            print("== mutation self-test (R2-full)")
            r = run_mutations(c_file, svc, define_dir, work)
            if r is None:
                return 1
            if not r:
                total_f += 1
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("ALL PASS" if total_f == 0 else "FAILED")
    return 0 if total_f == 0 else 1


if __name__ == "__main__":
    sys.exit(main())