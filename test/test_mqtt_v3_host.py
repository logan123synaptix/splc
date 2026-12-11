#!/usr/bin/env python3
"""Host test of plc_mqtt.c: 16 Outbound slots, map V3, split Flash images. No ARM toolchain."""
import glob, os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
SVC = os.path.join(LIB, "services")
MAIN = r"""
#include <stdio.h>
#include <string.h>
#include "plc_mqtt.h"
static int fail;
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
#define CHECK(n, c) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", n); fail += !ok; } while (0)
static uint8_t hdr[PLC_MQTT_FLASH_SIZE], tmpl[PLC_MQTT_TMPL_FLASH_SIZE], brk[PLC_MQTT_BROKER_FLASH_SIZE];
static uint16_t rd(unsigned off) { uint16_t v; plc_mqtt_telemetry_read((uint16_t)off, 1, &v); return v; }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
int main(void)
{
    const unsigned last = 15u * 320u;
    uint16_t v;
    plc_mqtt_init();
    CHECK("map V3 bases", PLC_MQTT_BROKER_BASE == 0x3800 && PLC_MQTT_WILL_BASE == 0x3860 && PLC_MQTT_COMMIT_BASE == 0x38E0);
    CHECK("window is 5120 registers", PLC_MQTT_TELEMETRY_REGS == 5120);
    wr(last + 64, 0x4142);
    CHECK("write stays in draft", rd(last + 64) == 0);
    CHECK("commit slot 15", plc_mqtt_validate_draft());
    plc_mqtt_commit_draft();
    CHECK("slot 15 applied", rd(last + 64) == 0x4142);
    v = 1; plc_mqtt_broker_write(1, 1, &v);
    plc_mqtt_commit_draft();
    plc_mqtt_broker_read(1, 1, &v);
    CHECK("broker draft bit 16 does not clash with slots", v == 1 && rd(last + 64) == 0x4142);
    plc_mqtt_outbound_export(hdr); plc_mqtt_tmpl_export(tmpl); plc_mqtt_broker_export(brk);
    CHECK("payload offset of slot 15", tmpl[15 * 512] == 0x41 && tmpl[15 * 512 + 1] == 0x42);
    CHECK("broker image", brk[2] == 0 && brk[3] == 1);
    plc_mqtt_clear_all();
    CHECK("cleared", rd(last + 64) == 0);
    CHECK("outbound import", plc_mqtt_outbound_import(hdr, tmpl) && rd(last + 64) == 0x4142);
    CHECK("broker import", plc_mqtt_broker_import(brk));
    plc_mqtt_broker_read(1, 1, &v);
    CHECK("broker restored", v == 1);
    brk[191] = 1;
    CHECK("non-zero reserved broker byte refused", !plc_mqtt_broker_import(brk));
    wr(0, 0x0101);                          /* enabled, BlockKind 1 */
    CHECK("HTTP slot refused with code 6 for now", !plc_mqtt_validate_draft() && plc_mqtt_last_error() == 6);
    plc_mqtt_discard_draft();
    printf("\nTOTAL FAIL = %d\n", fail);
    return fail != 0;
}
"""
inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})
with tempfile.TemporaryDirectory() as tmp:
    open(os.path.join(tmp, "main.c"), "w").write(MAIN)
    open(os.path.join(tmp, "splcopts.h"), "w").write("#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 0\n")
    open(os.path.join(tmp, "board_tag_define.h"), "w").write("#define MAX_TAGS 256\n")
    open(os.path.join(tmp, "splc_log.h"), "w").write("".join(
        "#define log_%s(t,...) ((void)(t))\n" % n for n in ("debug", "info", "warn", "error")))
    cmd = ["gcc", "-std=gnu11", "-Wall", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
           "-I" + tmp] + ["-I" + d for d in inc] + [os.path.join(tmp, "main.c"),
           os.path.join(SVC, "plc_mqtt", "plc_mqtt.c"),
           os.path.join(LIB, "utils", "mqtt_fmt", "splc_mqtt_fmt.c"), "-lm", "-o", os.path.join(tmp, "t.exe")]
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED")
    sys.exit(subprocess.run([os.path.join(tmp, "t.exe")]).returncode)