#!/usr/bin/env python3
"""Template size per slot (D3): builds the REAL plc_mqtt.c and plc_http.c (wifi-io profile, TMPL_BYTES overridden)
with TMPL_BYTES = 256, 512 (default), 768 and checks, against the independent Python formulas
(layout_formulas.pubhttp):
  - template offset and slot stride;
  - Flash sizes: template image = slots x TMPL_BYTES, header image = slots x header regs x 2;
  - a template that fills EVERY template register (no NUL) is accepted, published (MQTT) / posted (HTTP) with the
    exact expected text, also after a Flash export -> init -> import round trip;
  - the last register of the Pub window is writable and the register after it is rejected.
ASan/UBSan on.   python3 test/test_tmpl_bytes_host.py"""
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
static char sent[4096] = "(khong gui)";
static int pub(const char *t, const char *p, size_t n, uint8_t q, bool r, void *c)
{ (void)t; (void)q; (void)r; (void)c; if (n >= sizeof sent) n = sizeof sent - 1; memcpy(sent, p, n); sent[n] = 0; return 0; }
static int req(const splc_http_request_t *r, void *c)
{ (void)c; size_t n = r->body_len; if (n >= sizeof sent) n = sizeof sent - 1; memcpy(sent, r->body, n); sent[n] = 0; return 0; }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{ size_t n = strlen(s); for (size_t i = 0; i < n; i += 2) wr(off + (unsigned)(i / 2), (uint16_t)(((uint8_t)s[i] << 8) | (uint8_t)(i + 1 < n ? s[i + 1] : 0))); }
static uint8_t img_h[PLC_MQTT_FLASH_SIZE], img_t[PLC_MQTT_TMPL_FLASH_SIZE];
int main(int argc, char **argv)     /* argv: http(0/1) template */
{
    if (argc != 3) return 2;
    int http = atoi(argv[1]);
    printf("LAYOUT %u %u %u\n", (unsigned)SPLC_OFF_PUB_TEMPLATE, (unsigned)SPLC_MQTT_REGS_PER_BLOCK, (unsigned)SPLC_MQTT_MAX_TEMPLATE_CHARS);
    printf("SIZES %u %u\n", (unsigned)PLC_MQTT_TMPL_FLASH_SIZE, (unsigned)PLC_MQTT_FLASH_SIZE);
    plc_mqtt_init();
    uint16_t v = 1;
    printf("LASTREG %d\n", (int)plc_mqtt_telemetry_write((uint16_t)(SPLC_MQTT_PUB_REGS - 1U), 1, &v));
    v = 0; plc_mqtt_telemetry_write((uint16_t)(SPLC_MQTT_PUB_REGS - 1U), 1, &v);
    printf("PASTEND %d\n", (int)plc_mqtt_telemetry_write((uint16_t)SPLC_MQTT_PUB_REGS, 1, &v));
    wr(6, 1);
    wr(SPLC_OFF_PUB_TAGS, 1);
    for (int k = 1; k < SPLC_CFG_PUB_TAGS; k++) wr(SPLC_OFF_PUB_TAGS + k, 0xFFFF);
    wr(SPLC_OFF_PUB_DONE, 0xFFFF); wr(SPLC_OFF_PUB_ERROR, 0xFFFF);
    if (http) {
        wr(0, 0x0100 | 0x0001 | 0x0002 | 0x0008 | 0x0020);   /* HTTP, enable, POST, cyclic, custom */
        wr(1, 0xFFFF); wr(2, 1); wr(3, 5); wr(4, 0xFFFF); wr(5, 0xFFFF);
        str(SPLC_OFF_HTTP_URL, "http://a.b/c");
    } else {
        wr(0, (uint16_t)(SPLC_MQTT_CTRL_ENABLED_BIT | (2 << SPLC_MQTT_CTRL_PAYLOAD_SHIFT)));
        wr(1, 0xFFFF); wr(3, 1000);
        str(SPLC_OFF_PUB_TOPIC, "t/x");
    }
    str(SPLC_OFF_PUB_TEMPLATE, argv[2]);
    if (!plc_mqtt_validate_draft()) { printf("ERR %u\n", plc_mqtt_last_error()); return 0; }
    plc_mqtt_commit_draft();
    plc_mqtt_outbound_export(img_h);
    plc_mqtt_tmpl_export(img_t);
    plc_mqtt_init();                                            /* forget everything ... */
    printf("IMPORT %d\n", (int)plc_mqtt_outbound_import(img_h, img_t));   /* ... and load it back from the images */
    splc_mqtt_register(pub, NULL); splc_http_register(req, NULL);
    splc_mqtt_status_t st; splc_mqtt_broker_t bk; bool conf;
    splc_mqtt_get_broker(&bk, &conf, &st.generation);
    st.flags = SPLC_MQTT_STATUS_CONNECTED; st.latency_ms = 0; st.last_error = 0;
    splc_mqtt_set_status(&st);
    for (uint32_t t = 2000; t < 8000; t += 1000) { plc_mqtt_scan(t); plc_http_scan(t); }
    printf("SENT [%s]\n", sent);
    return 0;
}
"""
fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

def mk_tmpl(n):                 # n literal characters: fills ALL n/2 registers, no NUL when full, no token (no expansion)
    return "1" * n

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components") for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})
SLOTS = 16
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
        return r.returncode, r.stdout.strip().splitlines(), r.stderr[:300]
    # wifi-io keeps its V3 addresses through the 0x5200 gap, so its chain tops out at TMPL_BYTES = 768 (the chain
    # assert refuses 1024). A board with no gap (RSV = 0, chain from 0x0B00) takes 1024 and 2048: same profile
    # file with every RSV forced to 0 and CHAIN_START moved.
    prof = open(os.path.join(LIB, "config/boards/splc_profile_wifi_io.h"), encoding="utf-8").read()
    os.makedirs(os.path.join(tmp, "boards"), exist_ok=True)
    put("boards/splc_profile_nogap.h", prof.replace("#ifndef SPLC_RSV_RULE\n#define SPLC_RSV_RULE             0x300\n#endif\n", "").split("#define SPLC_RSV_COUNTER")[0] + "#endif\n")
    NOGAP = ["-DSPLC_CFG_CHAIN_START=0x0B00"]
    # (TMPL_BYTES, extra defs, HTTP_BODY_MAX: None = default 512). Bodies sized to TMPL_BYTES, and a smaller one, prove the
    # HTTP render buffer is its own parameter: a full template is posted when it fits, refused (ERR 4) when it does not.
    for T, extra, body_max in ((256, [], None), (512, [], None), (768, [], None), (1024, NOGAP, None), (1024, NOGAP, 1024),
                               (1024, NOGAP, 768), (2048, NOGAP, None), (2048, NOGAP, 2048)):
        tag = f"TMPL_BYTES={T}" + (" (RSV=0)" if extra else "") + (f" HTTP_BODY_MAX={body_max}" if body_max else "")
        prof_h = "splc_profile_nogap.h" if extra else "splc_profile_wifi_io.h"
        defs = [f'-DSPLC_BOARD_PROFILE_H="boards/{prof_h}"', f"-DSPLC_CFG_TMPL_BYTES={T}", *extra,
                f"-DSPLC_MQTT_PAYLOAD_MAX={min(T + 1, 512)}", *([f"-DSPLC_CFG_HTTP_BODY_MAX={body_max}"] if body_max else [])]   # render buffer is its own parameter (128..512): worst case of a full template = T + NUL
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            "-I" + tmp, *["-I" + d for d in inc], *defs, *src, "-lm", "-o", os.path.join(tmp, "t")],
                           capture_output=True, text=True)
        if r.returncode:
            check(tag + ": dịch được", r.stderr[:1500], ""); continue
        stride, pf, hf = pubhttp(8, 64, 87, T)
        header = stride - T // 2
        for http in (0, 1):
            kind = "HTTP" if http else "MQTT"
            # The render buffers are separate parameters and cap the usable template: MQTT SPLC_MQTT_PAYLOAD_MAX is
            # 128..512 (worst case + NUL, so at most 511 characters); HTTP SPLC_CFG_HTTP_BODY_MAX (default 512, a parameter).
            # A template longer than the buffer allows must be refused (ERR 4), so the test fills the largest legal one.
            n = min(T, body_max or 512) if http else min(T, 511)
            body = "1" * n
            rc, out, err = run(http, mk_tmpl(n))
            check(f"{tag} {kind}: thoát sạch (ASan/UBSan)", (rc, err), (0, ""))
            d = {l.split()[0]: l for l in out}
            check(f"{tag} {kind}: offset template, stride, ký tự template", d.get("LAYOUT"), f"LAYOUT {pf['template'][0]} {stride} {T}")
            check(f"{tag} {kind}: kích thước ảnh Flash (template, header)", d.get("SIZES"), f"SIZES {SLOTS * T} {SLOTS * header * 2}")
            check(f"{tag} {kind}: thanh ghi cuối cửa sổ ghi được (0 = OK)", d.get("LASTREG"), "LASTREG 0")
            check(f"{tag} {kind}: thanh ghi ngay sau cửa sổ bị từ chối (BAD_ADDRESS = 1)", d.get("PASTEND"), "PASTEND 1")
            check(f"{tag} {kind}: import từ ảnh Flash", d.get("IMPORT"), "IMPORT 1")
            check(f"{tag} {kind}: template {n} ký tự (đầy) được gửi đúng", d.get("SENT"), f"SENT [{body}]")
            if n < T:
                rc, out, err = run(http, mk_tmpl(T))
                check(f"{tag} {kind}: template {T} ký tự vượt bộ đệm render bị từ chối (TOO_LONG = 4)", out[-1] if out else None, "ERR 4")
print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)