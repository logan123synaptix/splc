#!/usr/bin/env python3
"""Host test of plc_http.c (slot layout of 2026-12-14: Custom body only, tag_count 0..8, Headers window) with a fake host. No ARM toolchain."""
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
static void regs_of(uint16_t *out, unsigned n, const char *s)
{
    size_t len = strlen(s);
    for (unsigned i = 0; i < n; i++) {
        size_t b = 2u * i;
        out[i] = (uint16_t)(((b < len ? (uint8_t)s[b] : 0) << 8) | (b + 1 < len ? (uint8_t)s[b + 1] : 0));
    }
}
static void str(unsigned off, const char *s, unsigned n)
{
    uint16_t r[256]; regs_of(r, n, s);
    for (unsigned i = 0; i < n; i++) wr(off + i, r[i]);
}
static void hw(unsigned k, const char *h)
{
    uint16_t r[48]; regs_of(r, 48, h);
    plc_mqtt_headers_write((uint16_t)(k * 48u), 48, r);
}
/* trigger tag 10+k, busy 20+k, status 30+k, done 40+k, error 50+k; bound tags 2, 3, 4, ... */
static void slot(unsigned k, uint16_t extra, const char *u, const char *h, unsigned cnt, const char *t)
{
    unsigned b = k * 320u;
    wr(b, (uint16_t)(0x0123 | extra)); wr(b + 1, 10 + k); wr(b + 2, 2); wr(b + 3, 5); wr(b + 4, 20 + k);
    wr(b + 5, 30 + k); wr(b + 6, cnt);
    for (unsigned j = 0; j < 8; j++) wr(b + 7 + j, j < cnt ? (j == 0 ? 2 : j == 1 ? 3 : 4) : 0xFFFF);
    wr(b + 15, 40 + k); wr(b + 16, 50 + k); wr(b + 17, 0);
    for (unsigned j = 18; j < 20; j++) wr(b + j, 0);
    str(b + 20, u, 44); str(b + 64, t, 256); hw(k, h);
}
static void commit(void) { CHECK("commit", plc_mqtt_validate_draft()); plc_mqtt_commit_draft(); }
/* the code COMMIT would refuse with, 0 = accepted; the draft is dropped either way */
static int bad(void)
{
    bool ok = plc_mqtt_validate_draft(); int e = ok ? 0 : plc_mqtt_last_error();
    plc_mqtt_discard_draft(); return e;
}
static uint8_t oh[PLC_MQTT_FLASH_SIZE], ot[PLC_MQTT_TMPL_FLASH_SIZE], hh[PLC_MQTT_HEADERS_FLASH_SIZE], hh2[PLC_MQTT_HEADERS_FLASH_SIZE];
int main(void)
{
    float f = 24.5f;
    tags[2] = -7; memcpy(&tags[3], &f, 4);
    plc_mqtt_init();
    slot(0, 0, "http://a/x", "  X-K :  v  \r\n\nB:2", 2, "{\"A\":{val1},\"B\":{val2}}");
    slot(1, 0, "http://b/", "", 0, "ping"); commit();
    tags[10] = 1;
    plc_http_scan(0);
    CHECK("no host: nothing, no capability", sent == 0 && plc_http_capabilities() == 0);
    splc_http_register(host, NULL);
    CHECK("capability bit 12", plc_http_capabilities() == 0x1000);
    plc_http_scan(1);
    CHECK("event sends once", sent == 1 && last.slot == 0 && last.method == 1 && tags[20] == 1);
    CHECK("url", strcmp(url, "http://a/x") == 0);
    CHECK("headers", strcmp(hdr, "X-K: v\r\nB: 2\r\nContent-Type: application/json\r\n") == 0);
    CHECK("custom body, 2 tags", strcmp(body, "{\"A\":-7,\"B\":24.5}") == 0);
    tags[11] = 1; plc_http_scan(2);
    CHECK("one request in flight", sent == 1);
    tags[10] = 0; plc_http_scan(3); tags[10] = 1; plc_http_scan(4);
    done(1, 200, false); plc_http_scan(5);
    CHECK("result of another slot ignored", tags[20] == 1 && sent == 1);
    done(0, 201, false); plc_http_scan(6);
    CHECK("done", tags[20] == 0 && tags[30] == 201 && tags[40] == 1 && tags[50] == 0);
    CHECK("waiting slot goes next, busy trigger dropped", sent == 2 && last.slot == 1);
    CHECK("static webhook (tag_count 0): own body, default content type",
          strcmp(body, "ping") == 0 && strcmp(hdr, "Content-Type: application/json\r\n") == 0);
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
    slot(0, 0, "http://a/raw", "content-type: x/y", 1, "{val1}"); commit();
    CHECK("reconfigured while busy: busy cleared", sent == 4 && tags[20] == 0);
    tags[30] = 99; done(0, 200, false); plc_http_scan(17);
    CHECK("stale result ignored", tags[30] == 99 && tags[40] == 0);
    CHECK("own content type kept as written", sent == 5 && strcmp(body, "-7") == 0 && strcmp(hdr, "content-type: x/y\r\n") == 0);
    done(0, 200, false); tags[10] = 0; tags[11] = 0; plc_http_scan(18);
    slot(0, 0x08, "http://a/c", "", 1, "{\"v\":{val1},\"t\":{ts}}"); commit();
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

    /* ---- COMMIT checks of an HTTP slot (slot 2 is disabled in the running config: nothing here is committed) */
    char u[128], t[600], h[128];
    slot(2, 0, "http://c/", "", 1, "{val1}");
    CHECK("valid slot accepted", bad() == 0);
    for (unsigned p = 0; p < 4; p++) {
        slot(2, 0, "http://c/", "", 1, "{val1}"); wr(640, (uint16_t)(0x0103 | (p << 4)));
        char n[64]; sprintf(n, "PayloadMode %u: %s", p, p == 2 ? "accepted" : "refused (6)");
        CHECK(n, bad() == (p == 2 ? 0 : 6));
    }
    slot(2, 0, "http://c/", "", 9, "x");
    CHECK("tag_count 9 refused (6)", bad() == 6);
    slot(2, 0, "http://c/", "", 0, "x"); wr(640 + 7, 2);
    CHECK("tag_count 0 with a bound tag refused (6)", bad() == 6);
    slot(2, 0, "http://c/", "", 2, "x"); wr(640 + 9, 5);
    CHECK("unused tag cell not 0xFFFF refused (6)", bad() == 6);
    slot(2, 0, "http://c/", "", 0, "{val1}");
    CHECK("tag_count 0: {val1} refused (3)", bad() == 3);
    slot(2, 0, "http://c/", "", 0, "{\"a\":[{vals}],\"d\":\"{device}\"}");
    CHECK("tag_count 0: {vals} is empty, accepted", bad() == 0);
    slot(2, 0, "http://c/", "", 0, "{unit}");
    CHECK("{unit} refused (3)", bad() == 3);
    memset(u, 'a', sizeof u); memcpy(u, "http://", 7); u[87] = 0;
    slot(2, 0, u, "", 1, "{val1}");
    CHECK("Url of 87 characters accepted", bad() == 0);
    u[87] = 'a'; u[88] = 0;
    slot(2, 0, u, "", 1, "{val1}");
    CHECK("Url of 88 characters refused (8)", bad() == 8);
    slot(2, 0, "https://c/", "", 1, "{val1}");
    CHECK("https:// refused (8)", bad() == 8);
    memset(t, 'x', sizeof t); t[512] = 0;
    slot(2, 0, "http://c/", "", 1, t);
    CHECK("template of 512 characters (no NUL) accepted", bad() == 0);
    memset(t, 'x', 500); strcpy(t + 500, "{device}");
    slot(2, 0, "http://c/", "", 1, t);
    CHECK("worst-case body over 512 refused (4)", bad() == 4);
    memset(t, 'x', 450); strcpy(t + 450, "{vals}");
    slot(2, 0, "http://c/", "", 0, t);
    CHECK("same template, tag_count 0: fits", bad() == 0);
    slot(2, 0, "http://c/", "", 8, t);
    CHECK("same template, tag_count 8: worst case over 512 (4)", bad() == 4);
    wr(640 + 0, 0x0123 | 0x0040);
    CHECK("UseMtls refused (6)", bad() == 6);
    wr(640 + 0, 0x0123 | 0x0080);
    CHECK("CaSource refused (6)", bad() == 6);
    slot(2, 0, "http://c/", "", 1, "{val1}"); wr(640 + 19, 1);
    CHECK("reserved register not 0 refused (5)", bad() == 5);

    /* ---- Headers window */
    memset(h, 'b', sizeof h); memcpy(h, "A:", 2); h[95] = 0;
    slot(2, 0, "http://c/", h, 1, "{val1}");
    CHECK("Headers of 95 characters accepted", bad() == 0);
    h[95] = 'b'; h[96] = 0;
    slot(2, 0, "http://c/", h, 1, "{val1}");
    CHECK("Headers of 96 characters refused (6)", bad() == 6);
    slot(2, 0, "http://c/", "no colon here", 1, "{val1}");
    CHECK("Headers line without ':' refused (6)", bad() == 6);
    hw(3, "A: b");
    CHECK("Headers on a disabled slot refused (5)", bad() == 5);
    wr(960, 0x0100); hw(3, "A: b");
    CHECK("Headers on a disabled HTTP slot refused (5)", bad() == 5);
    hw(0, "novalue");
    CHECK("Headers draft alone re-checks the enabled slot (6)", bad() == 6);
    hw(0, "Z: 1");
    {
        uint16_t r[2];
        plc_mqtt_headers_read(0, 2, r);
        CHECK("window reads the RUNNING Headers, not the draft", r[0] == 0x0000 && r[1] == 0x0000);
        plc_mqtt_discard_draft();
    }
    {
        uint16_t two[2] = {0, 0};
        CHECK("Headers write past 0x3BFF is BAD_ADDRESS", plc_mqtt_headers_write(767, 2, two) == PLC_MQTT_WRITE_BAD_ADDRESS);
        CHECK("Headers write at the last register is accepted", plc_mqtt_headers_write(767, 1, two) == PLC_MQTT_WRITE_OK);
        plc_mqtt_discard_draft();
    }

    /* ---- an empty Content-Type line counts as written; Headers changes and in-flight requests */
    slot(0, 0x08, "http://a/c", "Content-Type:", 1, "{val1}"); commit();
    plc_http_scan(19300);
    CHECK("empty Content-Type line is sent as written, none added", sent == 9 && strcmp(hdr, "Content-Type: \r\n") == 0 && tags[20] == 1);
    hw(0, "Content-Type:"); commit();
    CHECK("same Headers committed: the request keeps flying", tags[20] == 1);
    hw(0, "X: y"); commit();
    CHECK("changed Headers: slot reconfigured, busy cleared", tags[20] == 0);
    {
        uint16_t r[2];
        plc_mqtt_headers_read(0, 2, r);
        CHECK("committed Headers read back", r[0] == 0x583A && r[1] == 0x2079);
    }

    /* ---- Flash images: outbound + payload + headers, restored in that order */
    plc_mqtt_outbound_export(oh); plc_mqtt_tmpl_export(ot); plc_mqtt_headers_export(hh);
    CHECK("headers image of slot 0", hh[0] == 'X' && hh[1] == ':' && hh[2] == ' ' && hh[3] == 'y');
    plc_mqtt_init();
    CHECK("restore outbound", plc_mqtt_outbound_import(oh, ot));
    CHECK("restore headers", plc_mqtt_headers_import(hh));
    plc_mqtt_headers_export(hh2);
    CHECK("headers round trip", memcmp(hh, hh2, sizeof hh) == 0);
    hh[5 * 96] = 'A';
    CHECK("image with Headers on a disabled slot refused", !plc_mqtt_headers_import(hh));
    plc_mqtt_headers_export(hh2); hh[5 * 96] = 0;
    CHECK("refused image: Headers left as they were", memcmp(hh, hh2, sizeof hh) == 0);
    plc_mqtt_init();
    CHECK("outbound restored but no Headers section: Headers empty", plc_mqtt_outbound_import(oh, ot) && plc_mqtt_headers(0)[0] == 0);
    plc_mqtt_clear_all();
    CHECK("clear_all empties the Headers", plc_mqtt_headers(0)[0] == 0);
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