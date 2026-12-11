#!/usr/bin/env python3
"""Host test of plc_http.c with a fake host. No ARM toolchain."""
import glob, os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
SVC = os.path.join(LIB, "services")
MAIN = r"""
#include <stdio.h>
#include <string.h>
#include "plc_http.h"
#include "plc_mqtt.h"
#include "plc_rtc.h"
#include "plc_tagtype.h"
static int fail;
static int32_t tags[256];
void tag_write(uint16_t i, int32_t v) { tags[i] = v; }
int32_t tag_read(uint16_t i) { return tags[i]; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { return i == 3 ? PLC_TAGTYPE_REAL : (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 1000; return true; }
#define CHECK(n, c) do { int ok = (c); printf("  %s  %s\n", ok ? "PASS" : "FAIL", n); fail += !ok; } while (0)
static int sent, refuse; static splc_http_request_t last; static char url[128], hdr[256], body[513];
static int host(const splc_http_request_t *r, void *c)
{
    (void)c; if (refuse) return -1;
    sent++; last = *r; strcpy(url, r->url); strcpy(hdr, r->headers); strcpy(body, r->body); return 0;
}
static void done(unsigned s, uint16_t st, bool te) { splc_http_complete((uint8_t)s, last.req_id, st, te); }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{
    size_t n = strlen(s);
    for (unsigned i = 0; i < 64; i++) {
        size_t b = 2u * i;
        wr(off + i, (uint16_t)(((b < n ? (uint8_t)s[b] : 0) << 8) | (b + 1 < n ? (uint8_t)s[b + 1] : 0)));
    }
}
/* trigger tag 10+k, busy 20+k, status 30+k, done 40+k, error 50+k */
static void slot(unsigned k, uint16_t extra, const char *u, const char *h)
{
    unsigned b = k * 320u;
    wr(b, (uint16_t)(0x0103 | extra)); wr(b + 1, 10 + k); wr(b + 2, 2); wr(b + 3, 5); wr(b + 4, 20 + k);
    wr(b + 5, 30 + k); wr(b + 6, 2); wr(b + 15, 40 + k); wr(b + 16, 50 + k); wr(b + 17, 2);
    str(b + 32, u); str(b + 96, h);
    wr(b + 224, 0x4100); wr(b + 235, 2); wr(b + 236, 0x4200); wr(b + 247, 3);
}
static void commit(void) { CHECK("commit", plc_mqtt_validate_draft()); plc_mqtt_commit_draft(); }
int main(void)
{
    float f = 24.5f;
    tags[2] = -7; memcpy(&tags[3], &f, 4);
    plc_mqtt_init();
    slot(0, 0, "http://a/x", "  X-K :  v  \r\n\nB:2"); slot(1, 0, "http://b/", ""); commit();
    tags[10] = 1;
    plc_http_scan(0);
    CHECK("no host: nothing, no capability", sent == 0 && plc_http_capabilities() == 0);
    splc_http_register(host, NULL);
    CHECK("capability bit 12", plc_http_capabilities() == 0x1000);
    plc_http_scan(1);
    CHECK("event sends once", sent == 1 && last.slot == 0 && last.method == 1 && tags[20] == 1);
    CHECK("url", strcmp(url, "http://a/x") == 0);
    CHECK("headers", strcmp(hdr, "X-K: v\r\nB: 2\r\nContent-Type: application/json\r\n") == 0);
    CHECK("json body", strcmp(body, "{\"A\":-7,\"B\":24.5}") == 0);
    tags[11] = 1; plc_http_scan(2);
    CHECK("one request in flight", sent == 1);
    tags[10] = 0; plc_http_scan(3); tags[10] = 1; plc_http_scan(4);
    done(1, 200, false); plc_http_scan(5);
    CHECK("result of another slot ignored", tags[20] == 1 && sent == 1);
    done(0, 201, false); plc_http_scan(6);
    CHECK("done", tags[20] == 0 && tags[30] == 201 && tags[40] == 1 && tags[50] == 0);
    CHECK("waiting slot goes next, busy trigger dropped", sent == 2 && last.slot == 1);
    plc_http_scan(7);
    CHECK("done pulse lasts one cycle", tags[40] == 0 && sent == 2);
    done(1, 404, false); plc_http_scan(8);
    CHECK("404 is an error", tags[31] == 404 && tags[51] == 1 && tags[41] == 0);
    tags[10] = 0; plc_http_scan(9); tags[10] = 1; plc_http_scan(10);
    done(0, 200, true); plc_http_scan(11);
    CHECK("transport error", tags[30] == 0 && tags[50] == 1);
    tags[10] = 0; plc_http_scan(12); refuse = 1; tags[10] = 1; plc_http_scan(13); refuse = 0; plc_http_scan(14);
    CHECK("refused request is dropped", sent == 3 && tags[20] == 0);
    tags[10] = 0; plc_http_scan(15); tags[10] = 1; plc_http_scan(16);
    slot(0, 0x20, "http://a/raw", "content-type: x/y"); commit();
    CHECK("reconfigured while busy: busy cleared", sent == 4 && tags[20] == 0);
    tags[30] = 99; done(0, 200, false); plc_http_scan(17);
    CHECK("stale result ignored", tags[30] == 99 && tags[40] == 0);
    CHECK("raw body, own content type", sent == 5 && strcmp(body, "-7") == 0 && strcmp(hdr, "content-type: x/y\r\n") == 0);
    done(0, 200, false); tags[10] = 0; tags[11] = 0; plc_http_scan(18);
    slot(0, 0x08 | 0x10, "http://a/c", ""); str(160, "{\"v\":{val},\"t\":{ts}}"); commit();
    plc_http_scan(100);
    CHECK("cyclic stopped while trigger is 0", sent == 5);
    tags[10] = 1; plc_http_scan(200);
    CHECK("cyclic starts at once, custom body", sent == 6 && strcmp(body, "{\"v\":-7,\"t\":1000}") == 0);
    done(0, 200, false); plc_http_scan(2199);
    CHECK("not before the interval", sent == 6);
    plc_http_scan(2200);
    CHECK("again after the interval", sent == 7);
    /* host never answers: TimeoutSec 5 + 10 s backstop (sent at 2200) */
    uint16_t old = last.req_id;
    plc_http_scan(17199);
    CHECK("silent host: still busy before the backstop", tags[20] == 1);
    plc_http_scan(17200);
    CHECK("silent host: error pulse, status 0", tags[50] == 1 && tags[30] == 0);
    plc_http_scan(19200);          /* the next cyclic period */
    CHECK("silent host: next request goes out with a new id", sent == 8 && last.req_id != old && tags[20] == 1);
    tags[30] = 77; splc_http_complete(0, old, 200, false); plc_http_scan(19201);
    CHECK("late answer of the dropped request ignored", tags[30] == 77 && tags[20] == 1);
    done(0, 200, false); plc_http_scan(19202);
    CHECK("current id accepted", tags[30] == 200 && tags[20] == 0);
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