#!/usr/bin/env python3
"""Cụm Broker/Will theo bốn tham số chuỗi (M2): dịch plc_mqtt.c THẬT (profile wifi-io, ghi đè tham số) với
(host, cred, will_topic, will_payload) = (64,32,32,30) mặc định, (1,1,1,1), (33,31,31,31), (100,50,40,60).
Kiểm: layout so với công thức Python độc lập (layout_formulas.cluster), ghi broker + Will qua draft, COMMIT,
đọc lại bằng splc_mqtt_get_broker, Flash export/import. Chuỗi dài đúng tối đa (không NUL). Có ASan/UBSan.
  python3 test/test_brk_params_host.py"""
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout_formulas import cluster

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")

MAIN = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plc_mqtt.h"
#include "splc_mqtt_wire.h"
#include "plc_rtc.h"
#include "plc_tagtype.h"
#include "plc_tag.h"
int32_t tag_read(uint16_t i) { (void)i; return 1; }
void tag_write(uint16_t i, int32_t v) { (void)i; (void)v; }
plc_tagtype_t plc_tagtype_get(uint16_t i) { (void)i; return (plc_tagtype_t)0; }
bool plc_rtc_get_epoch(uint32_t *e) { *e = 7; return true; }
/* ghi chuỗi (không NUL nếu đầy) vào `nregs` thanh ghi bắt đầu ở `off`, bằng một lần ghi */
static uint16_t *pack(const char *s, unsigned nregs)
{ uint16_t *b = calloc(nregs, sizeof *b); size_t n = strlen(s);
  for (unsigned r = 0; r < nregs; r++) {
      unsigned i = 2 * r;
      b[r] = (uint16_t)(((i < n ? (uint8_t)s[i] : 0) << 8) | (i + 1 < n ? (uint8_t)s[i + 1] : 0));
  }
  return b; }
static void bk_str(unsigned off, const char *s, unsigned chars)
{ unsigned n = SPLC_REGS(chars); uint16_t *b = pack(s, n); plc_mqtt_broker_write((uint16_t)off, (uint16_t)n, b); free(b); }
static void wl_str(unsigned off, const char *s, unsigned chars)
{ unsigned n = SPLC_REGS(chars); uint16_t *b = pack(s, n); plc_mqtt_will_write((uint16_t)off, (uint16_t)n, b); free(b); }
static void bk_reg(unsigned off, uint16_t v) { plc_mqtt_broker_write((uint16_t)off, 1, &v); }
static void wl_reg(unsigned off, uint16_t v) { plc_mqtt_will_write((uint16_t)off, 1, &v); }
int main(int argc, char **argv)     /* host client user pass will_topic will_payload */
{
    if (argc != 7) return 2;
    printf("LAYOUT %u %u %u %u %u %u %u %u %u %u %u %u\n", (unsigned)SPLC_OFF_BK_HOST, (unsigned)SPLC_OFF_BK_CLIENT_ID,
           (unsigned)SPLC_OFF_BK_USERNAME, (unsigned)SPLC_OFF_BK_PASSWORD, (unsigned)SPLC_OFF_BK_STATUS,
           (unsigned)PLC_MQTT_BROKER_REGS, (unsigned)SPLC_OFF_WL_TOPIC, (unsigned)SPLC_OFF_WL_PAYLOAD,
           (unsigned)PLC_MQTT_WILL_REGS, (unsigned)PLC_MQTT_BROKER_FLASH_SIZE, (unsigned)PLC_MQTT_WILL_FLASH_SIZE,
           (unsigned)sizeof(SPLC_MqttBrokerConfig_t));
    plc_mqtt_init();
    bk_reg(BK_CONTROL_OFF, SPLC_BROKER_CTRL_ENABLED_BIT);
    bk_reg(1, 1883); bk_reg(2, 60);
    bk_str(SPLC_OFF_BK_HOST, argv[1], SPLC_CFG_BROKER_HOST_CHARS);
    bk_str(SPLC_OFF_BK_CLIENT_ID, argv[2], SPLC_CFG_BROKER_CRED_CHARS);
    bk_str(SPLC_OFF_BK_USERNAME, argv[3], SPLC_CFG_BROKER_CRED_CHARS);
    bk_str(SPLC_OFF_BK_PASSWORD, argv[4], SPLC_CFG_BROKER_CRED_CHARS);
    wl_reg(0, PLC_MQTT_WILL_CTRL_ENABLED_BIT | PLC_MQTT_WILL_CTRL_RETAIN_BIT);
    wl_str(SPLC_OFF_WL_TOPIC, argv[5], SPLC_CFG_WILL_TOPIC_CHARS);
    wl_str(SPLC_OFF_WL_PAYLOAD, argv[6], SPLC_CFG_WILL_PAYLOAD_CHARS);
    if (!plc_mqtt_validate_draft()) { printf("ERR %u\n", plc_mqtt_last_error()); return 0; }
    plc_mqtt_commit_draft();
    splc_mqtt_broker_t bk; bool conf; uint32_t gen;
    splc_mqtt_get_broker(&bk, &conf, &gen);
    printf("BK %d %u %u %s %s %s %s\n", (int)conf, bk.port, bk.keepalive_sec, bk.host, bk.client_id, bk.username, bk.password);
    printf("WL %d %d %s %s\n", (int)bk.will_enabled, (int)bk.will_retain, bk.will_topic, bk.will_payload);
    /* Flash */
    uint8_t *bi = calloc(PLC_MQTT_BROKER_FLASH_SIZE, 1), *wi = calloc(PLC_MQTT_WILL_FLASH_SIZE, 1);
    plc_mqtt_broker_export(bi); plc_mqtt_will_export(wi);
    int zero = 1;
    for (size_t i = 2U * SPLC_OFF_BK_STATUS; i < PLC_MQTT_BROKER_FLASH_SIZE; i++) zero &= (bi[i] == 0);
    int pw = memcmp(bi + 2U * SPLC_OFF_BK_PASSWORD, argv[4], strlen(argv[4])) == 0;
    int wp = memcmp(wi + 2U * SPLC_OFF_WL_PAYLOAD, argv[6], strlen(argv[6])) == 0;
    int ib = plc_mqtt_broker_import(bi), iw = plc_mqtt_will_import(wi);
    printf("FLASH %d %d %d %d %d\n", zero, pw, wp, ib, iw);
    free(bi); free(wi);
    return 0;
}
""".replace("BK_CONTROL_OFF", "0")

def regs(chars):                # SPLC_REGS: ceil(chars/2), không NUL
    return (chars + 1) // 2

def mk(tag, n):                 # chuỗi in được, dài đúng n ký tự
    return (tag + "0123456789abcdefghijklmnopqrstuvwxyz" * 8)[:n]

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})

CASES = ((64, 32, 32, 30), (1, 1, 1, 1), (33, 31, 31, 31), (100, 50, 40, 60))

with tempfile.TemporaryDirectory() as tmp:
    def put(n, t): open(os.path.join(tmp, n), "w").write(t)
    put("main.c", MAIN)
    put("splcopts.h", "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 0\n")
    put("board_tag_define.h", "#define MAX_TAGS 256\n")
    put("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    src = [os.path.join(tmp, "main.c"), os.path.join(LIB, "services/plc_mqtt/plc_mqtt.c"),
           os.path.join(LIB, "services/plc_http/plc_http.c"), os.path.join(LIB, "utils/mqtt_fmt/splc_mqtt_fmt.c")]

    for h, c, wt, wp in CASES:
        tag = f"host={h} cred={c} will={wt}/{wp}"
        defs = ['-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"', f"-DSPLC_CFG_BROKER_HOST_CHARS={h}",
                f"-DSPLC_CFG_BROKER_CRED_CHARS={c}", f"-DSPLC_CFG_WILL_TOPIC_CHARS={wt}", f"-DSPLC_CFG_WILL_PAYLOAD_CHARS={wp}"]
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                            "-I" + tmp, *["-I" + d for d in inc], *defs, *src, "-lm", "-o", os.path.join(tmp, "t")],
                           capture_output=True, text=True)
        if r.returncode:
            check(tag + ": dịch được", r.stderr[:1500], "")
            continue
        s = [mk("h", h), mk("c", c), mk("u", c), mk("p", c), mk("t", wt), mk("w", wp)]
        r = subprocess.run([os.path.join(tmp, "t"), *s], capture_output=True, text=True)
        out = r.stdout.strip().splitlines()
        check(tag + ": thoát sạch (ASan/UBSan)", (r.returncode, r.stderr[:200]), (0, ""))
        # layout: công thức Python độc lập
        _, _, (bt, bf), (wtot, wf) = cluster(h, c, wt, wp)
        want = ["LAYOUT", bf["host"][0], bf["client_id"][0], bf["username"][0], bf["password"][0], bf["status"][0], bt,
                wf["topic"][0], wf["payload"][0], wtot, bt * 2, wtot * 2, bt * 2]
        check(tag + ": layout (offset host/client/user/pass/status, tổng, will, Flash, sizeof)",
              out[0] if out else None, " ".join(map(str, want)))
        check(tag + ": broker đọc lại (chuỗi dài đúng tối đa)", out[1] if len(out) > 1 else None,
              f"BK 1 1883 60 {s[0]} {s[1]} {s[2]} {s[3]}")
        check(tag + ": Will đọc lại", out[2] if len(out) > 2 else None, f"WL 1 1 {s[4]} {s[5]}")
        check(tag + ": Flash (status = 0, mật khẩu và payload đúng vị trí, import OK)",
              out[3] if len(out) > 3 else None, "FLASH 1 1 1 1 1")

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)