#!/usr/bin/env python3
"""Headers theo SPLC_CFG_HDR_CHARS (M2): dịch plc_mqtt.c và plc_http.c THẬT với HDR_CHARS = 95, 1, 96, 200.
Kiểm: số thanh ghi mỗi slot, tổng thanh ghi, kích thước Flash (so với công thức viết độc lập trong file này),
ghi Headers qua draft, COMMIT, Flash export/import, và chuỗi header HTTP gửi đi (ca dài tối đa, ASan/UBSan
bắt tràn HEADERS_MAX).   python3 test/test_hdr_params_host.py"""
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
#include "splc_http_wire.h"
#include "plc_rtc.h"
#include "plc_tagtype.h"
#include "plc_tag.h"
int32_t tag_read(uint16_t i) { (void)i; return 1; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 7; return true; }
static char sent[2048] = "";
static int pub(const char *t, const char *p, size_t n, uint8_t q, bool r, void *c)
{ (void)t; (void)p; (void)n; (void)q; (void)r; (void)c; return 0; }
static int req(const splc_http_request_t *r, void *c)
{ (void)c; strncpy(sent, r->headers, sizeof sent - 1); return 0; }
static void wr(unsigned off, uint16_t v) { plc_mqtt_telemetry_write((uint16_t)off, 1, &v); }
static void str(unsigned off, const char *s)
{ size_t n = strlen(s);
  for (size_t i = 0; i < n; i += 2)
      wr(off + (unsigned)(i / 2), (uint16_t)(((uint8_t)s[i] << 8) | (uint8_t)(i + 1 < n ? s[i + 1] : 0))); }
static void hdr(const char *s)
{ size_t n = strlen(s);
  for (size_t i = 0; i < n; i += 2) {
      uint16_t v = (uint16_t)(((uint8_t)s[i] << 8) | (uint8_t)(i + 1 < n ? s[i + 1] : 0));
      plc_mqtt_headers_write((uint16_t)(i / 2), 1, &v);   /* slot 0 */
  } }
int main(int argc, char **argv)     /* argv[1] = chuỗi header ghi vào slot 0 */
{
    if (argc != 2) return 2;
    printf("LAYOUT %u %u %u %u\n", (unsigned)SPLC_HTTP_HEADERS_REGS, (unsigned)PLC_MQTT_HEADERS_REGS,
           (unsigned)PLC_MQTT_HEADERS_FLASH_SIZE, (unsigned)SPLC_HTTP_HEADERS_CHARS);
    plc_mqtt_init();
    wr(0, 0x0100 | 0x0001 | 0x0002 | 0x0008 | 0x0020);   /* HTTP, enable, POST, cyclic, custom */
    wr(1, 0xFFFF); wr(2, 1); wr(3, 5); wr(4, 0xFFFF); wr(5, 0xFFFF);
    wr(6, 1);
    wr(SPLC_OFF_PUB_TAGS, 1);
    for (int k = 1; k < SPLC_CFG_PUB_TAGS; k++) wr(SPLC_OFF_PUB_TAGS + k, 0xFFFF);
    wr(SPLC_OFF_PUB_DONE, 0xFFFF); wr(SPLC_OFF_PUB_ERROR, 0xFFFF);
    str(SPLC_OFF_HTTP_URL, "http://a.local/");
    str(SPLC_OFF_PUB_TEMPLATE, "{val1}");
    hdr(argv[1]);
    if (!plc_mqtt_validate_draft()) { printf("ERR %u\n", plc_mqtt_last_error()); return 0; }
    plc_mqtt_commit_draft();
    /* Flash: export, kiểm byte đầu của slot 0, rồi import lại */
    uint8_t *img = calloc(PLC_MQTT_HEADERS_FLASH_SIZE, 1);
    plc_mqtt_headers_export(img);
    int ok_img = strlen(argv[1]) == 0 || memcmp(img, argv[1], strlen(argv[1])) == 0;
    printf("FLASH %d %d\n", ok_img, (int)plc_mqtt_headers_import(img));
    free(img);
    splc_http_register(req, NULL);
    splc_mqtt_register(pub, NULL);
    splc_mqtt_status_t st; splc_mqtt_broker_t bk; bool conf;
    splc_mqtt_get_broker(&bk, &conf, &st.generation);
    st.flags = SPLC_MQTT_STATUS_CONNECTED; st.latency_ms = 0; st.last_error = 0;
    splc_mqtt_set_status(&st);
    for (uint32_t t = 2000; t < 8000; t += 1000) { plc_mqtt_scan(t); plc_http_scan(t); }
    printf("SENT ");
    for (const char *p = sent; *p; p++) printf("%02x", (unsigned char)*p);
    printf("\n");
    return 0;
}
"""

# ---- tham chiếu độc lập (không dùng code C) ----
def regs_for(chars):            # chars ký tự + NUL, làm tròn lên 2 byte/thanh ghi
    return (chars + 1 + 1) // 2

def normalise(h):               # chuẩn hóa như đặc tả: "Tên: Giá trị\r\n", thêm Content-Type nếu thiếu
    out, has = "", False
    for line in h.replace("\r", "").split("\n"):
        a = line.strip(" ")
        if not a or ":" not in a:
            continue
        name, value = a.split(":", 1)
        name, value = name.rstrip(" "), value.lstrip(" ")
        has = has or name.lower() == "content-type"
        out += f"{name}: {value}\r\n"
    if not has:
        out += "Content-Type: application/json\r\n"
    return out

def worst_case(n):              # n ký tự, dạng bung ra dài nhất: các dòng "a:" (3 ký tự -> 5 byte)
    k, rem = divmod(n, 3)
    return "a:\n" * k + ("" if rem == 0 else (" " if rem == 1 else "a:"))

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})

with tempfile.TemporaryDirectory() as tmp:
    def put(n, t): open(os.path.join(tmp, n), "w").write(t)
    put("main.c", MAIN)
    put("splcopts.h", "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 0\n")
    put("board_tag_define.h", "#define MAX_TAGS 256\n")
    put("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    src = [os.path.join(tmp, "main.c"), os.path.join(LIB, "services/plc_mqtt/plc_mqtt.c"),
           os.path.join(LIB, "services/plc_http/plc_http.c"), os.path.join(LIB, "utils/mqtt_fmt/splc_mqtt_fmt.c")]

    def build(*defs):
        return subprocess.run(["gcc", "-std=gnu11", "-w", "-g", "-fsanitize=address,undefined",
                               "-fno-sanitize-recover=all", "-I" + tmp, *["-I" + d for d in inc], *defs,
                               *src, "-lm", "-o", os.path.join(tmp, "t")], capture_output=True, text=True)

    def run(h):
        r = subprocess.run([os.path.join(tmp, "t"), h], capture_output=True, text=True)
        return r.returncode, r.stdout.strip().splitlines(), r.stderr[:300]

    for chars in (95, 1, 96, 200):
        defs = [] if chars == 95 else [f"-DSPLC_CFG_HDR_CHARS={chars}"]
        tag = f"HDR_CHARS={chars}"
        r = build(*defs)
        if r.returncode:
            check(tag + ": dịch được", r.stderr[:1500], "")
            continue
        rg = regs_for(chars)
        want_layout = f"LAYOUT {rg} {16 * rg} {32 * rg} {chars}"
        # ca 1: header trống
        rc, out, err = run("")
        check(tag + ": thoát sạch (ASan/UBSan)", (rc, err), (0, ""))
        check(tag + ": layout (thanh ghi/slot, tổng, Flash, ký tự)", out[0] if out else None, want_layout)
        check(tag + ": header trống -> chỉ Content-Type mặc định",
              out[-1] if out else None, "SENT " + normalise("").encode().hex())
        # ca 2: ca dài tối đa (HDR_CHARS ký tự); với 1 ký tự: "a" là sai cú pháp -> bị từ chối
        h = "a" if chars == 1 else worst_case(chars)
        rc, out, err = run(h)
        if chars == 1:
            check(tag + ": 1 ký tự (không có dấu hai chấm) bị từ chối", out[1] if len(out) > 1 else None, "ERR 6")
            continue
        check(tag + ": ca dài tối đa thoát sạch (HEADERS_MAX không tràn)", (rc, err), (0, ""))
        check(tag + ": Flash export/import", out[1] if len(out) > 1 else None, "FLASH 1 1")
        check(tag + f": header {len(h)} ký tự chuẩn hóa đúng", out[-1] if out else None,
              "SENT " + normalise(h).encode().hex())

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)