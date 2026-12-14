#!/usr/bin/env python3
"""Host test of services/plc_config_flash (layout v2.2): every section on, fake Flash and fake modules."""
import os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")

# name, export, import, size, size macro of the module
MODS = [("mbm", "plc_mbm", 640, "PLC_MBM_FLASH_SIZE"), ("mbw", "plc_mbw", 512, "PLC_MBW_FLASH_SIZE"),
        ("tagtype", "plc_tagtype", 128, "PLC_TAGTYPE_FLASH_SIZE"), ("zigbee", "plc_zigbee", 64, "PLC_ZIGBEE_FLASH_SIZE"),
        ("will", "plc_mqtt_will", 64, "PLC_MQTT_WILL_FLASH_SIZE"), ("wifi", "plc_wifi", 114, "PLC_WIFI_FLASH_SIZE"),
        ("broker", "plc_mqtt_broker", 192, "PLC_MQTT_BROKER_FLASH_SIZE"), ("sub", "plc_mqtt_sub", 1408, "PLC_MQTT_SUB_FLASH_SIZE"),
        ("headers", "plc_mqtt_headers", 1536, "PLC_MQTT_HEADERS_FLASH_SIZE")]
HDR = {"mbm": "plc_mbm.h", "mbw": "plc_mbw.h", "tagtype": "plc_tagtype.h", "zigbee": "plc_zigbee.h",
       "will": "plc_mqtt.h", "wifi": "plc_wifi.h", "broker": "plc_mqtt.h", "sub": "plc_mqtt_sub.h", "headers": "plc_mqtt.h"}
FLAGS = ("MQTT", "MQTT_SUB", "MBM", "MBW", "REAL", "ZIGBEE", "WIFI")

stubs = {"stm32h5xx_hal.h": "#define FLASH_BASE 0x08000000UL\n", "plc_modbus_cfg.h": "#include <stdint.h>\nuint16_t crc16_modbus_update(uint16_t, uint8_t);\n",
         "sx_flash.h": """#include <stdint.h>
void sx_flash_read(uint32_t, void *, uint32_t); void sx_flash_write(uint32_t, const void *, uint32_t);
void sx_flash_erase(uint32_t, uint32_t); void sx_flash_unlock(void); void sx_flash_lock(void);\n""",
         "plc_retain.h": "static inline void retain_flash_op_begin(void){}\nstatic inline void retain_flash_op_end(void){}\n",
         "plc_wdt.h": "#define plc_wdt_grace(a,b) ((void)0)\n",
         "splc_log.h": "".join("#define log_%s(t,...) ((void)(t))\n" % n for n in ("debug", "info", "warn", "error"))}
funcs = ""
for i, (name, fn, size, macro) in enumerate(MODS):
    h = HDR[name]
    stubs[h] = stubs.get(h, "#include <stdint.h>\n#include <stdbool.h>\n") + \
        "#define %s %dU\nvoid %s_export(uint8_t *); bool %s_import(const uint8_t *);\n" % (macro, size, fn, fn)
    funcs += "void %s_export(uint8_t *o) { memset(o, %d, %d); }\n" % (fn, i + 1, size)
    funcs += "bool %s_import(const uint8_t *in) { got[%d] = in[0] == %d && in[%d] == %d; return true; }\n" % (fn, i, i + 1, size - 1, i + 1)
stubs["plc_mqtt.h"] += """#define PLC_MQTT_FLASH_SIZE 2048U
bool plc_mqtt_will_is_default(void);
void plc_mqtt_outbound_export(uint8_t *); bool plc_mqtt_outbound_import(const uint8_t *, const uint8_t *);\n"""

MAIN = r"""
#include <stdio.h>
#include <string.h>
#include "plc_config_flash.h"
#include "splc_flash_define.h"
static uint8_t flash[SPLC_FLASH_CONFIG_SIZE], payload[8192];
static int fail, got[10], out_calls;
static const uint8_t *out_tmpl;
static uint8_t *at(uint32_t a) { return flash + (a - SPLC_FLASH_CONFIG_ADDR); }
void sx_flash_read(uint32_t a, void *d, uint32_t n) { memcpy(d, at(a), n); }
void sx_flash_write(uint32_t a, const void *s, uint32_t n) { memcpy(at(a), s, n); }
void sx_flash_erase(uint32_t a, uint32_t n) { memset(at(a), 0xFF, n); }
void sx_flash_unlock(void) {} void sx_flash_lock(void) {}
uint16_t crc16_modbus_update(uint16_t c, uint8_t b) { c ^= b; for (int i = 0; i < 8; i++) c = (c & 1) ? (c >> 1) ^ 0xA001 : c >> 1; return c; }
bool plc_mqtt_will_is_default(void) { return false; }
void plc_mqtt_outbound_export(uint8_t *o) { memset(o, 0x5A, 2048); }
bool plc_mqtt_outbound_import(const uint8_t *h, const uint8_t *t) { out_calls++; out_tmpl = t; got[9] = h[0] == 0x5A && h[2047] == 0x5A; return true; }
@FUNCS@
#define CHECK(n, c) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", n); fail += !ok; } while (0)
static int all(void) { for (int i = 0; i < 10; i++) if (!got[i]) return 0; return 1; }
int main(void)
{
    uint32_t seq, crc;
    memset(flash, 0xFF, sizeof flash);
    CHECK("blank: no payload ref", !plc_config_flash_payload_ref(&seq, &crc) && !seq && !crc);
    CHECK("record max = 6730", SPLC_CONFIG_FLASH_RECORD_MAX_SIZE == 6730);
    CHECK("save", plc_config_flash_save(7, 3, 0x11223344));
    CHECK("version 3, flags 0x03FF", flash[9] == 3 && flash[10] == 0x03 && flash[11] == 0xFF);
    CHECK("body length 6714", ((flash[12] << 8) | flash[13]) == 6714);
    CHECK("broker at 1538, outbound at 1730, sub at 3786, headers at 5194", flash[1538] == 7 && flash[1729] == 7 && flash[1733] == 3 && flash[1738] == 0x5A && flash[3786] == 8 && flash[5194] == 9);
    CHECK("payload ref", plc_config_flash_payload_ref(&seq, &crc) && seq == 3 && crc == 0x11223344);
    plc_config_flash_apply(payload);
    CHECK("every section restored", all() && out_tmpl == payload);
    memset(got, 0, sizeof got); out_calls = 0;
    plc_config_flash_apply(NULL);
    CHECK("payload missing: slots not applied, rest restored", out_calls == 0 && got[6] && got[7] && got[8]);
    CHECK("save with empty payload", plc_config_flash_save(8, 0, 0));
    out_calls = 0;
    plc_config_flash_apply(payload);
    CHECK("seq 0: slots applied with empty payload", out_calls == 1 && out_tmpl == NULL);
    CHECK("other deploy_id", plc_config_flash_check(9, NULL) == PLC_CONFIG_MISMATCH);
    flash[9] = 2;
    CHECK("version 2 refused", plc_config_flash_check(8, NULL) == PLC_CONFIG_ABSENT);
    printf("\nTOTAL FAIL = %d\n", fail);
    return fail != 0;
}
""".replace("@FUNCS@", funcs)
inc = [os.path.join(ROOT, p) for p in ("splc_config", "simple_plc/app", "simple_plc/config",
       "simple_plc/platforms/stm32/stm32h5/flash_define", "simple_plc/docs/firmware",
       "simple_plc/services/plc_config_flash")]
with tempfile.TemporaryDirectory() as tmp:
    for n, t in stubs.items():
        open(os.path.join(tmp, n), "w").write(t)
    open(os.path.join(tmp, "main.c"), "w").write(MAIN)
    exe = os.path.join(tmp, "t.exe")
    cmd = ["gcc", "-std=gnu11", "-Wall", "-I" + tmp] + ["-I" + d for d in inc]
    cmd += ["-DSPLC_%s_ENABLE=1" % f for f in FLAGS]
    cmd += [os.path.join(tmp, "main.c"), os.path.join(LIB, "services", "plc_config_flash", "plc_config_flash.c"), "-o", exe]
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED")
    sys.exit(subprocess.run([exe]).returncode)