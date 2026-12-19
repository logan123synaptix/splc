#!/usr/bin/env python3
"""Kích thước các phần record Flash cấu hình (D1): splc_flash_sizes.h tính bằng công thức từ tham số board.
Với mỗi bộ tham số, kiểm ba chiều:
  (1) công thức trong splc_flash_sizes.h  ==  macro *_FLASH_SIZE của chính dịch vụ (nguồn độc lập, giống
      các _Static_assert trong plc_config_flash.c);
  (2) ==  giá trị tính bằng Python viết độc lập trong file này (layout_formulas);
  (3) mặc định (wifi-io, và không profile) == số V3: 640/512/128/64/64/114/192/8/2056/1408/1536/832, scratch 2048.
Bộ đệm scratch: lớn hơn mọi phần, chia hết cho 16.   python3 test/test_flash_sizes_host.py"""
import glob, os, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from layout_formulas import mb, pubhttp, tcp, cluster

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIB = os.path.join(ROOT, "simple_plc")

MAIN = r"""
#include <stdio.h>
#include "splc_flash_sizes.h"
#include "plc_mbm.h"
#include "plc_mbw.h"
#include "plc_mqtt.h"
#include "plc_mqtt_sub.h"
#include "plc_tcp_client.h"
int main(void)
{
    printf("FORMULA %u %u %u %u %u %u %u %u %u %u %u %u\n", (unsigned)SPLC_FSZ_MB, (unsigned)SPLC_FSZ_MBW,
           (unsigned)SPLC_FSZ_TYPES, (unsigned)SPLC_FSZ_ZIGBEE, (unsigned)SPLC_FSZ_WILL, (unsigned)SPLC_FSZ_WIFI,
           (unsigned)SPLC_FSZ_BROKER, (unsigned)SPLC_FSZ_PAYREF, (unsigned)SPLC_FSZ_OUTBOUND, (unsigned)SPLC_FSZ_SUB,
           (unsigned)SPLC_FSZ_HEADERS, (unsigned)SPLC_FSZ_TCP);
    printf("SERVICE %u %u %u %u %u %u %u %u\n", (unsigned)PLC_MBM_FLASH_SIZE, (unsigned)PLC_MBW_FLASH_SIZE,
           (unsigned)PLC_MQTT_WILL_FLASH_SIZE, (unsigned)PLC_MQTT_BROKER_FLASH_SIZE,
           8U + (unsigned)PLC_MQTT_FLASH_SIZE, (unsigned)PLC_MQTT_SUB_FLASH_SIZE,
           (unsigned)PLC_MQTT_HEADERS_FLASH_SIZE, (unsigned)PLC_TCP_FLASH_SIZE);
    printf("SCRATCH %u\n", (unsigned)SPLC_FSZ_SCRATCH);
    return 0;
}
"""

def R(x):                       # ceil(x/2): thanh ghi cho x ký tự, không NUL
    return (x + 1) // 2

# tên tham số, mặc định (V3)
D = dict(MB_READ_PINS=4, MB_WRITE_PINS=4, MB_READ_BLOCKS=4, MB_WRITE_BLOCKS=4, SUB_PINS=4, SUB_TOPIC_CHARS=32,
         SUB_KEY_CHARS=24, SUB_BLOCKS=8, HDR_CHARS=95, PUB_TAGS=8, PUB_TOPIC_CHARS=64, HTTP_URL_CHARS=87,
         BROKER_HOST_CHARS=64, BROKER_CRED_CHARS=32, WILL_TOPIC_CHARS=32, WILL_PAYLOAD_CHARS=30,
         TCP_HOST_CHARS=63, PORTS=4, PUB_SLOTS=16, TCP_BLOCKS=2, WIFI_SSID_CHARS=32, WIFI_PASS_CHARS=64)

def expected(p):
    """Kích thước từng phần, tính độc lập bằng Python."""
    rs = mb(p["MB_READ_PINS"])[0]; ws = mb(p["MB_WRITE_PINS"])[0]
    _, _, (bt, _), (wt, _) = cluster(p["BROKER_HOST_CHARS"], p["BROKER_CRED_CHARS"], p["WILL_TOPIC_CHARS"], p["WILL_PAYLOAD_CHARS"])
    stride = pubhttp(p["PUB_TAGS"], p["PUB_TOPIC_CHARS"], p["HTTP_URL_CHARS"], 512)[0]
    used = 8 + R(p["SUB_TOPIC_CHARS"]) + p["SUB_PINS"] * (4 + R(p["SUB_KEY_CHARS"]))
    ts = tcp(8, p["TCP_HOST_CHARS"], 15, 31, 255)[0]
    return [2 * (p["MB_READ_BLOCKS"] * rs + p["PORTS"] * 16), 2 * p["MB_WRITE_BLOCKS"] * ws, 128, 64, 2 * wt, 2 * (1 + R(p["WIFI_SSID_CHARS"]) + R(p["WIFI_PASS_CHARS"]) + 8),
            2 * bt, 8, 8 + 2 * p["PUB_SLOTS"] * (stride - 256), 2 * p["SUB_BLOCKS"] * used,
            2 * p["PUB_SLOTS"] * (p["HDR_CHARS"] // 2 + 1), 2 * p["TCP_BLOCKS"] * ts]

V3 = [640, 512, 128, 64, 64, 114, 192, 8, 2056, 1408, 1536, 832]

fails = 0
def check(name, got, want):
    global fails
    ok = got == want
    fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> {got!r}, cần {want!r}")

inc = sorted({os.path.dirname(p) for d in ("services", "core", "utils", "config", "port", "components")
              for p in glob.glob(os.path.join(LIB, d, "**", "*.h"), recursive=True)})

PROFILE = '-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'
CASES = [
    ("wifi-io (mặc định)", [PROFILE], {}),
    ("không profile (mặc định)", [], {}),
    ("MB pin 6/7, MB 3/5 khối", [PROFILE], dict(MB_READ_PINS=6, MB_WRITE_PINS=7, MB_READ_BLOCKS=3, MB_WRITE_BLOCKS=5)),
    ("HDR_CHARS=200", [PROFILE], dict(HDR_CHARS=200)),
    ("Broker/Will 100/50/40/60", [PROFILE], dict(BROKER_HOST_CHARS=100, BROKER_CRED_CHARS=50, WILL_TOPIC_CHARS=40, WILL_PAYLOAD_CHARS=60)),
    ("Sub 5 pin, topic 40, key 30", [PROFILE], dict(SUB_PINS=5, SUB_TOPIC_CHARS=40, SUB_KEY_CHARS=30)),
    ("Pub 13 tag, topic 100, URL 40", [PROFILE], dict(PUB_TAGS=13, PUB_TOPIC_CHARS=100, HTTP_URL_CHARS=40)),
    ("TCP host 100", [PROFILE], dict(TCP_HOST_CHARS=100)),
    ("Wi-Fi SSID 33 / PASS 65 (odd)", [PROFILE], dict(WIFI_SSID_CHARS=33, WIFI_PASS_CHARS=65)),
    ("Wi-Fi SSID 64 / PASS 128", [PROFILE], dict(WIFI_SSID_CHARS=64, WIFI_PASS_CHARS=128)),
    ("phần lớn hơn 2048 (MB 40 pin)", [PROFILE], dict(MB_READ_PINS=40, MB_READ_BLOCKS=4)),
]

with tempfile.TemporaryDirectory() as tmp:
    def put(n, t): open(os.path.join(tmp, n), "w").write(t)
    put("main.c", MAIN)
    put("splcopts.h", "#define SPLC_MQTT_ENABLE 1\n#define SPLC_MQTT_SUB_ENABLE 1\n#define SPLC_TCP_ENABLE 1\n"
                      "#define SPLC_MBM_ENABLE 1\n#define SPLC_MBW_ENABLE 1\n")
    put("board_tag_define.h", "#define MAX_TAGS 256\n")
    put("splc_log.h", "".join(f"#define log_{n}(t,...) ((void)(t))\n" for n in ("debug", "info", "warn", "error")))
    for name, base, over in CASES:
        p = {**D, **over}
        defs = [*base, *[f"-DSPLC_CFG_{k}={v}" for k, v in over.items()]]
        r = subprocess.run(["gcc", "-std=gnu11", "-w", "-I" + tmp, *["-I" + d for d in inc], *defs,
                            os.path.join(tmp, "main.c"), "-o", os.path.join(tmp, "t")], capture_output=True, text=True)
        if r.returncode:
            check(name + ": dịch được", r.stderr[:1500], "")
            continue
        out = subprocess.run([os.path.join(tmp, "t")], capture_output=True, text=True).stdout.strip().splitlines()
        f = list(map(int, out[0].split()[1:])); s = list(map(int, out[1].split()[1:])); scratch = int(out[2].split()[1])
        want = expected(p)
        check(name + ": công thức == Python độc lập", f, want)
        # dịch vụ: MB, MBW, WILL, BROKER, OUTBOUND, SUB, HEADERS, TCP (cùng thứ tự rút gọn)
        pick = [f[0], f[1], f[4], f[6], f[8], f[9], f[10], f[11]]
        check(name + ": công thức == macro *_FLASH_SIZE của dịch vụ", pick, s)
        largest = max(f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[8] - f[7], f[9], f[10], f[11])
        check(name + ": scratch >= phần lớn nhất, chia hết cho 16, sàn 2048",
              (scratch >= largest, scratch % 16, scratch >= 2048), (True, 0, True))
        if not over:
            check(name + ": bằng số V3", f, V3)
            check(name + ": scratch V3", scratch, 2048)

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)