#!/usr/bin/env python3
"""Pub/HTTP theo số ký tự topic và URL (M2): dịch plc_mqtt.c và plc_http.c THẬT (profile wifi-io, ghi đè tham số)
với (topic, url) = (64,87) mặc định, (16,87), (100,40), (33,39), (1,8).
Kiểm: offset topic/url/template và stride so với công thức Python độc lập (layout_formulas.pubhttp);
MQTT gửi đúng topic dài tối đa; HTTP gửi đúng URL dài tối đa.
Có ASan/UBSan.   python3 test/test_pubhttp_params_host.py"""
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout_formulas import pubhttp

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_mqtt.h"
#include "plc_http.h"
#include "splc_mqtt_wire.h"
#include "splc_http_wire.h"
#include "plc_rtc.h"
#include "plc_tagtype.h"
#include "plc_tag.h"
int32_t tag_read(uint16_t i) { (void)i; return 7; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 7; return true; }
static char sent_topic[512] = "(khong gui)", sent_url[512] = "(khong gui)";
static int pub(const char *t, const char *p, size_t n, uint8_t q, bool r, void *c)
{ (void)p; (void)n; (void)q; (void)r; (void)c; strncpy(sent_topic, t, sizeof sent_topic - 1); return 0; }
static int req(const splc_http_request_t *r, void *c)
{ (void)c; strncpy(sent_url, r->url, sizeof sent_url - 1); return 0; }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{ size_t n = strlen(s);
  for (size_t i = 0; i < n; i += 2)
      wr(off + (unsigned)(i / 2), (uint16_t)(((uint8_t)s[i] << 8) | (uint8_t)(i + 1 < n ? s[i + 1] : 0))); }
int main(int argc, char **argv)     /* argv: http(0/1) chuỗi (topic hoặc url) */
{
    if (argc != 3) return 2;
    int http = atoi(argv[1]);
    printf("LAYOUT %u %u %u %u %u\n", (unsigned)SPLC_OFF_PUB_TOPIC, (unsigned)SPLC_OFF_HTTP_URL,
           (unsigned)SPLC_PUB_HEADER_REGS, (unsigned)SPLC_MQTT_REGS_PER_BLOCK, (unsigned)SPLC_HTTP_URL_REGS);
    plc_mqtt_init();
    wr(6, 1);
    wr(SPLC_OFF_PUB_TAGS, 1);
    for (int k = 1; k < SPLC_CFG_PUB_TAGS; k++) wr(SPLC_OFF_PUB_TAGS + k, 0xFFFF);
    wr(SPLC_OFF_PUB_DONE, 0xFFFF); wr(SPLC_OFF_PUB_ERROR, 0xFFFF);
    if (http) {
        wr(0, 0x0100 | 0x0001 | 0x0002 | 0x0008 | 0x0020);   /* HTTP, enable, POST, cyclic, custom */
        wr(1, 0xFFFF); wr(2, 1); wr(3, 5); wr(4, 0xFFFF); wr(5, 0xFFFF);
        str(SPLC_OFF_HTTP_URL, argv[2]);
    } else {
        wr(0, (uint16_t)(SPLC_MQTT_CTRL_ENABLED_BIT | (2 << SPLC_MQTT_CTRL_PAYLOAD_SHIFT)));
        wr(1, 0xFFFF); wr(3, 1000);
        str(SPLC_OFF_PUB_TOPIC, argv[2]);
    }
    str(SPLC_OFF_PUB_TEMPLATE, "{val1}");
    if (!plc_mqtt_validate_draft()) { printf("ERR %u\n", plc_mqtt_last_error()); return 0; }
    plc_mqtt_commit_draft();
    splc_mqtt_register(pub, NULL);
    splc_http_register(req, NULL);
    splc_mqtt_status_t st; splc_mqtt_broker_t bk; bool conf;
    splc_mqtt_get_broker(&bk, &conf, &st.generation);
    st.flags = SPLC_MQTT_STATUS_CONNECTED; st.latency_ms = 0; st.last_error = 0;
    splc_mqtt_set_status(&st);
    for (uint32_t t = 2000; t < 8000; t += 1000) { plc_mqtt_scan(t); plc_http_scan(t); }
    printf("SENT %s\n", http ? sent_url : sent_topic);
    return 0;
}
"""

def mk_topic(n):                # chữ và số, không ký tự đại diện; dài đúng n
    return ("t" + "0123456789abcdefghijklmnopqrstuvwxyz" * 8)[:n]

def mk_url(n):                  # "http://" + chữ; dài đúng n (n >= 8)
    return ("http://" + "a0b1c2d3e4f5g6h7i8j9" * 8)[:n]

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})

CASES = ((64, 87), (16, 87), (100, 40), (33, 39), (1, 8))

with tempfile.TemporaryDirectory() as tmp:
    def put(n, t): open(os.path.join(tmp, n), "w").write(t)
    put("main.c", MAIN)
    put("splcopts.h", "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 0\n")
    put("board_tag_define.h", "#define MAX_TAGS 256\n")
    put("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    src = [os.path.join(tmp, "main.c"), os.path.join(LIB, "services/plc_mqtt/plc_mqtt.c"),
           os.path.join(LIB, "services/plc_http/plc_http.c"), os.path.join(LIB, "utils/mqtt_fmt/splc_mqtt_fmt.c")]

    def run(*a):
        r = subprocess.run([os.path.join(tmp, "t"), *map(str, a)], capture_output=True, text=True)
        return r.returncode, r.stdout.strip().splitlines(), r.stderr[:200]

    for topic, url in CASES:
        tag = f"topic={topic} url={url}"
        defs = ['-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"', f"-DSPLC_CFG_PUB_TOPIC_CHARS={topic}",
                f"-DSPLC_CFG_HTTP_URL_CHARS={url}"]
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            "-I" + tmp, *["-I" + d for d in inc], *defs, *src, "-lm", "-o", os.path.join(tmp, "t")],
                           capture_output=True, text=True)
        if r.returncode:
            check(tag + ": dịch được", r.stderr[:1500], "")
            continue
        # tham số tag/template giữ mặc định của wifi-io (8 tag, 512 byte)
        stride, pf, hf = pubhttp(8, topic, url, 512)
        header = stride - 256
        want = f"LAYOUT {pf['topic'][0]} {hf['url'][0]} {header} {stride} {(url + 2) // 2}"
        rc, out, err = run(0, mk_topic(topic))
        check(tag + ": MQTT thoát sạch (ASan/UBSan)", (rc, err), (0, ""))
        check(tag + ": layout (offset topic/url, header, stride, URL regs)", out[0] if out else None, want)
        check(tag + ": MQTT gửi topic dài đúng tối đa", out[-1] if out else None, "SENT " + mk_topic(topic))
        rc, out, err = run(1, mk_url(url))
        check(tag + ": HTTP thoát sạch (ASan/UBSan)", (rc, err), (0, ""))
        check(tag + ": HTTP gửi URL dài đúng tối đa", out[-1] if out else None, "SENT " + mk_url(url))

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)