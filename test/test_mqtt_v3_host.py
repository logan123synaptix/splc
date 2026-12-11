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
#include "plc_rtc.h"
#include "plc_tagtype.h"
static int fail;
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
/* Referenced by the publish scan. MinGW keeps unused sections despite --gc-sections, so they must exist. */
int32_t tag_read(uint16_t i) { (void)i; return 0; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { (void)e; return false; }
#define CHECK(n, c) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", n); fail += !ok; } while (0)
static uint8_t hdr[PLC_MQTT_FLASH_SIZE], tmpl[PLC_MQTT_TMPL_FLASH_SIZE], brk[PLC_MQTT_BROKER_FLASH_SIZE];
static uint16_t rd(unsigned off) { uint16_t v; plc_mqtt_telemetry_read((uint16_t)off, 1, &v); return v; }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{
    for (unsigned i = 0; i < 64; i++) {
        size_t n = strlen(s), b = 2u * i;
        wr(off + i, (uint16_t)(((b < n ? (uint8_t)s[b] : 0) << 8) | (b + 1 < n ? (uint8_t)s[b + 1] : 0)));
    }
}
static int check(void) { return plc_mqtt_validate_draft() ? 0 : plc_mqtt_last_error(); }
static int http(unsigned base, uint16_t extra, const char *url, const char *hdr_text)
{
    plc_mqtt_discard_draft();
    wr(base, (uint16_t)(0x0103 | extra)); wr(base + 1, 0xFFFF); wr(base + 3, 5); wr(base + 6, 1);
    wr(base + 4, 0xFFFF); wr(base + 5, 0xFFFF); wr(base + 15, 0xFFFF); wr(base + 16, 0xFFFF);
    wr(base + 17, 1); wr(base + 224, 0x4100); wr(base + 235, 2);
    str(base + 32, url); str(base + 96, hdr_text);
    return check();
}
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
    plc_mqtt_clear_all();
    /* HTTP slot 0: POST, JSON, one field */
    CHECK("good HTTP slot", http(0, 0, "http://a.local:8080/x?y=1", "") == 0);
    plc_mqtt_commit_draft();
    plc_mqtt_commit_read(3, 1, &v); CHECK("ActivePub excludes HTTP", v == 0);
    plc_mqtt_commit_read(5, 1, &v); CHECK("ActiveHttp counts it", v == 1);
    CHECK("https refused 8", http(0, 0, "https://a.local/", "") == 8);
    CHECK("empty url 8", http(0, 0, "", "") == 8);
    CHECK("empty host 8", http(0, 0, "http:///x", "") == 8);
    CHECK("port 0 refused 8", http(0, 0, "http://a:0/", "") == 8);
    CHECK("port 65536 refused 8", http(0, 0, "http://a:65536/", "") == 8);
    CHECK("userinfo refused 8", http(0, 0, "http://u@a/", "") == 8);
    CHECK("mTLS 6", http(0, 0x40, "http://a/", "") == 6);
    CHECK("CaSource 6", http(0, 0x80, "http://a/", "") == 6);
    CHECK("reserved ctrl bit 6", http(0, 0x800, "http://a/", "") == 6);
    CHECK("headers ok", http(0, 0, "http://a/", "A: 1\r\n\nB:2") == 0);
    CHECK("header without colon 6", http(0, 0, "http://a/", "A 1") == 6);
    CHECK("header empty name 6", http(0, 0, "http://a/", " : 1") == 6);
    CHECK("reserved register 5", (http(0, 0, "http://a/", ""), wr(18, 1), check()) == 5);
    CHECK("unused 0xFFFF ok", (http(0, 0, "http://a/", ""), wr(7, 0xFFFF), check()) == 0);
    CHECK("timeout 31 -> 6", (http(0, 0, "http://a/", ""), wr(3, 31), check()) == 6);
    CHECK("cyclic interval 0 -> 6", http(0, 0x08, "http://a/", "") == 6);
    CHECK("empty key 3", (http(0, 0, "http://a/", ""), wr(224, 0), check()) == 3);
    CHECK("field tag out of range 6", (http(0, 0, "http://a/", ""), wr(235, 256), check()) == 6);
    CHECK("raw needs data tag", (http(0, 0x20, "http://a/", ""), wr(17, 0xFFFF), check()) == 6);
    CHECK("custom ok", (http(0, 0x10, "http://a/", ""), str(160, "{\"v\":{val}}"), check()) == 0);
    CHECK("custom bad token 3", (http(0, 0x10, "http://a/", ""), str(160, "{val2}"), check()) == 3);
    CHECK("kind 2 -> 6", (wr(0, 0x0201), check()) == 6);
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
           os.path.join(SVC, "plc_http", "plc_http.c"),
           os.path.join(LIB, "utils", "mqtt_fmt", "splc_mqtt_fmt.c"), "-lm", "-o", os.path.join(tmp, "t.exe")]
    if subprocess.run(cmd).returncode:
        sys.exit("BUILD FAILED")
    sys.exit(subprocess.run([os.path.join(tmp, "t.exe")]).returncode)