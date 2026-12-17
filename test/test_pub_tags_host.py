#!/usr/bin/env python3
"""MQTT Pub và HTTP theo số tag (M2): dịch plc_mqtt.c, plc_http.c, splc_mqtt_fmt.c THẬT,
ghi slot qua draft, commit, scan rồi so payload gửi đi.  python3 test/test_pub_tags_host.py"""
import glob, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")
MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_mqtt.h"
#include "plc_http.h"
#include "splc_mqtt_wire.h"
#include "plc_rtc.h"
#include "plc_tagtype.h"
#include "plc_tag.h"
int32_t tag_read(uint16_t i) { return 2500 + i; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 7; return true; }
static char sent[1024] = "(khong gui)";
static int pub(const char *t, const char *p, size_t n, uint8_t q, bool r, void *c)
{ (void)t; (void)q; (void)r; (void)c; memcpy(sent, p, n); sent[n] = 0; return 0; }
static int req(const splc_http_request_t *r, void *c)
{ (void)c; memcpy(sent, r->body, r->body_len); sent[r->body_len] = 0; return 0; }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{
    for (size_t i = 0; i < strlen(s); i += 2)
        wr(off + i / 2, (uint16_t)(((uint8_t)s[i] << 8) | (uint8_t)s[i + 1 < strlen(s) ? i + 1 : strlen(s)]));
}
int main(int argc, char **argv)     /* http(0/1) payloadMode số_tag template */
{
    if (argc != 5) return 2;
    int http = atoi(argv[1]), mode = atoi(argv[2]), n = atoi(argv[3]);
    plc_mqtt_init();
    wr(6, (uint16_t)n);
    for (int k = 0; k < SPLC_CFG_PUB_TAGS; k++) wr(SPLC_OFF_PUB_TAGS + k, (uint16_t)(k < n ? k + 1 : 0xFFFF));
    wr(SPLC_OFF_PUB_DONE, 0xFFFF); wr(SPLC_OFF_PUB_ERROR, 0xFFFF);
    /* tag cuối cùng: 2 chữ số thập phân (chỉ có tác dụng khi payload không ghi đè) */
    wr(SPLC_OFF_PUB_DECIMALS + (n - 1) / 8, (uint16_t)(2u << (2 * ((n - 1) % 8))));
    if (http) {
        wr(0, 0x0100 | 0x0001 | 0x0002 | 0x0008 | 0x0020);   /* HTTP, enable, POST, cyclic, custom */
        wr(1, 0xFFFF); wr(2, 1); wr(3, 5); wr(4, 0xFFFF); wr(5, 0xFFFF);
        str(SPLC_OFF_HTTP_URL, "http://a.local/");
    } else {
        wr(0, (uint16_t)(SPLC_MQTT_CTRL_ENABLED_BIT | (mode << SPLC_MQTT_CTRL_PAYLOAD_SHIFT)));
        wr(1, 0xFFFF); wr(3, 1000);
        str(SPLC_OFF_PUB_TOPIC, "a/b");
    }
    str(SPLC_OFF_PUB_TEMPLATE, argv[4]);
    if (!plc_mqtt_validate_draft()) { printf("ERR %u\n", plc_mqtt_last_error()); return 0; }
    plc_mqtt_commit_draft();
    splc_mqtt_register(pub, NULL);
    splc_http_register(req, NULL);
    splc_mqtt_status_t st;                       /* giả lập broker đã nối, đúng generation */
    splc_mqtt_broker_t bk; bool conf;
    splc_mqtt_get_broker(&bk, &conf, &st.generation);
    st.flags = SPLC_MQTT_STATUS_CONNECTED; st.latency_ms = 0; st.last_error = 0;
    splc_mqtt_set_status(&st);
    for (uint32_t t = 2000; t < 8000; t += 1000) { plc_mqtt_scan(t); plc_http_scan(t); }
    printf("OK %d %s\n", SPLC_PUB_HEADER_REGS + 256, sent);
    return 0;
}
"""
inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})
fails = 0


def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")


with tempfile.TemporaryDirectory() as tmp:
    def put(n, t):
        open(os.path.join(tmp, n), "w").write(t)
    put("main.c", MAIN)
    put("splcopts.h", "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 0\n")
    put("board_tag_define.h", "#define MAX_TAGS 256\n")
    put("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))

    def build(*defs):
        src = [os.path.join(tmp, "main.c"), os.path.join(LIB, "services/plc_mqtt/plc_mqtt.c"),
               os.path.join(LIB, "services/plc_http/plc_http.c"), os.path.join(LIB, "utils/mqtt_fmt/splc_mqtt_fmt.c")]
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-ffunction-sections", "-fdata-sections", "-Wl,--gc-sections",
                            "-I" + tmp, *["-I" + d for d in inc], *defs, *src, "-lm", "-o", os.path.join(tmp, "t")],
                           capture_output=True, text=True)
        return r

    def run(http, mode, n, tmpl="x"):
        return subprocess.run([os.path.join(tmp, "t"), str(http), str(mode), str(n), tmpl],
                              capture_output=True, text=True).stdout.strip()

    def compact(n):
        v = [str(2500 + i) for i in range(1, n)] + [f"{(2500 + n) / 100:.2f}"]
        return '{"d":[' + ",".join(v) + '],"ts":7}'

    for profile in (False, True):
        p = ['-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'] if profile else []
        for tags in ((8, 13) if profile else (8,)):   # không profile: địa chỉ cố định, 13 tag đè Sub
            r = build(*p, *([] if profile and tags == 8 else [f"-DSPLC_CFG_PUB_TAGS={tags}"]))
            tag = f"{'wifi-io' if profile else 'mặc định'}, {tags} tag"
            if r.returncode:
                check(tag + ": dịch được", r.stderr[:1500], "")
                continue
            stride = {8: 320, 13: 326}[tags]
            check(tag + ": MQTT compact", run(0, 0, tags), f"OK {stride} {compact(tags)}")
            check(tag + ": MQTT custom", run(0, 2, tags, "{val%d}|{val%d:2}" % (tags, tags)),
                  f"OK {stride} {(2500 + tags) / 100:.2f}|{(2500 + tags) / 100:.2f}")
            check(tag + ": HTTP body", run(1, 2, tags, "{val1}|{val%d:1}" % tags),
                  f"OK {stride} 2501|{(2500 + tags) / 10:.1f}")
            check(tag + ": thừa 1 tag bị từ chối (mã 6)", run(0, 0, tags + 1), "ERR 6")

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)