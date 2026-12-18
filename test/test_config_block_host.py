#!/usr/bin/env python3
"""Test host cho splc_config_block.h (gcc, không build ARM)."""
import pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
CFG = ROOT / "simple_plc" / "config"
SRC = ROOT / "test" / "config_block_host.c"
WIFI_IO = '-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'

# Địa chỉ V3 (bảng 5.6 của tài liệu)
EXPECT = {"RULE": 0x0100, "TIMER": 0x0B00, "COUNTER": 0x0B40, "MB_READ": 0x1000,
          "MB_WRITE": 0x1100, "PULSE": 0x1200, "WIFI": 0x1300, "PORT_TABLE": 0x1400,
          "ZIGBEE": 0x1700, "PUB_HTTP": 0x2000, "SUB": 0x3400, "BROKER_CLUSTER": 0x3800,
          "HEADERS": 0x3900, "TCP_CLIENT": 0x3C00, "RULE_XFER": 0x9000}

failed = 0

def check(name, ok, info=""):
    global failed
    failed += not ok
    print(("PASS " if ok else "FAIL ") + name + ("" if ok else "  " + info))

def build(defs, exe):
    return subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", f"-I{CFG}",
                           *defs, str(SRC), "-o", str(exe)], capture_output=True, text=True)

with tempfile.TemporaryDirectory() as d:
    exe = pathlib.Path(d) / "t"

    r = build([WIFI_IO], exe)
    check("wifi-io biên dịch được", r.returncode == 0, r.stderr[:800])
    if r.returncode == 0:
        rows = [l.split() for l in subprocess.check_output([str(exe)], text=True).splitlines()]
        base = {x[0]: int(x[5]) for x in rows if x[0] != "END"}
        for n, a in EXPECT.items():
            check(f"{n} = 0x{a:04X}", base.get(n) == a, f"ra {base.get(n)}")
        check("số loại khối = 15", len(base) == 15)
        check("cuối chuỗi = 0x9650", rows[-1] == ["END", str(0x9650)], str(rows[-1]))
        stride = {x[0]: int(x[3]) for x in rows if x[0] != "END"}
        check("cụm Broker: stride 231",
              (stride["BROKER_CLUSTER"],) == (231,))
        check("stride TCP = 208, Pub = 320, Headers = 48",
              (stride["TCP_CLIENT"], stride["PUB_HTTP"], stride["HEADERS"]) == (208, 320, 48))

    # Ca hợp lệ: RSV = 0, chuỗi bắt đầu sau vùng cố định
    r = build(["-DSPLC_CFG_CHAIN_START=0x0B00", "-DSPLC_CFG_RULES=200",
               "-DSPLC_CFG_TCP_TAGS=13"], exe)
    check("RSV=0, CHAIN_START=0x0B00, 200 rule, 13 tag TCP", r.returncode == 0, r.stderr[:800])

    # TMPL_BYTES lớn là hợp lệ khi chuỗi còn vừa; việc kiểm ảnh Payload nằm ở plc_payload_flash.c
    for name, defs in (("TMPL=1024, 16 slot", ["-DSPLC_CFG_TMPL_BYTES=1024"]),
                       ("TMPL=1024, 8 slot (ảnh 8192 byte)", ["-DSPLC_CFG_TMPL_BYTES=1024", "-DSPLC_CFG_PUB_SLOTS=8"]),
                       ("TMPL=2048, 16 slot", ["-DSPLC_CFG_TMPL_BYTES=2048"])):
        r = build(["-DSPLC_CFG_CHAIN_START=0x0B00", *defs], exe)
        check("hợp lệ: " + name, r.returncode == 0, r.stderr[:800])

    bad = [
        ("RSV lẻ", [WIFI_IO, "-DSPLC_RSV_RULE=0x340"], "RSV phai la boi"),
        ("đè vùng 0x0800 (RSV=0 từ 0x0100)", ["-DSPLC_CFG_CHAIN_START=0x0100"], "de len 0x0800"),
        ("thiếu CHAIN_START", [], "Board phai khai SPLC_CFG_CHAIN_START"),
        ("CHAIN_START thấp", ["-DSPLC_CFG_CHAIN_START=0"], "CHAIN_START khong hop le"),
        ("vượt 0xA000", ["-DSPLC_CFG_CHAIN_START=0x9000"], "chuoi vuot 0xA000"),
    ]
    base_b = ["-DSPLC_CFG_CHAIN_START=0x0B00"]
    bad += [
        ("TMPL không là bội của 256", base_b + ["-DSPLC_CFG_TMPL_BYTES=600"], "multiple of 256"),
        ("TMPL=1024 trên wifi-io: chuỗi vượt 0xA000", [WIFI_IO, "-DSPLC_CFG_TMPL_BYTES=1024"], "chuoi vuot 0xA000"),
        ("244 rule", base_b + ["-DSPLC_CFG_RULES=244"], "ban ghi Rule"),
        ("9 khối Sub", base_b + ["-DSPLC_CFG_SUB_BLOCKS=9"], "mat na nhap Sub"),
        ("9 khối TCP", base_b + ["-DSPLC_CFG_TCP_BLOCKS=9"], "mat na nhap TCP"),
        ("30 slot Pub", base_b + ["-DSPLC_CFG_PUB_SLOTS=30", "-DSPLC_CFG_TMPL_BYTES=256"], "mat na nhap MQTT"),
    ]
    for name, defs, msg in bad:
        r = build(defs, exe)
        check("bị chặn: " + name, r.returncode != 0 and msg in r.stderr, r.stderr[:400])

    # Rule record vs one 8192-byte sector: 8 + 32*RULES + 8*(TIMER+COUNTER) [+ 260 with PULSE] <= 8192.
    # The boundary comes from an independent formula; RULES = rmax must build, rmax + 1 must be blocked.
    # PULSE_BLOCKS adds 4 + 32 * P bytes (EXT section: 4 B header + 32 B per block); default P = 8 -> 260.
    for T, C, pulse, P in ((8, 8, 1, 8), (4, 4, 1, 8), (10, 6, 1, 8), (2, 2, 1, 8), (8, 8, 0, 8), (4, 4, 0, 8),
                           (8, 8, 1, 4), (8, 8, 1, 1), (4, 4, 1, 2)):
        rmax = (8192 - 8 - 8 * (T + C) - ((4 + 32 * P) if pulse else 0)) // 32
        for rules, want_ok in ((rmax, True), (rmax + 1, False)):
            r = build(["-DSPLC_CFG_CHAIN_START=0x0B00", f"-DSPLC_CFG_RULES={rules}", f"-DSPLC_CFG_TIMER_BLOCKS={T}",
                       f"-DSPLC_CFG_COUNTER_BLOCKS={C}", f"-DSPLC_CFG_PULSE_ENABLE={pulse}",
                       f"-DSPLC_CFG_PULSE_BLOCKS={P}"], exe)
            ok = (r.returncode == 0) if want_ok else (r.returncode != 0 and "ban ghi Rule vuot sector" in r.stderr)
            check(f"Rule vs sector: Timer {T} + Counter {C}, PULSE {pulse} x{P} blocks, {rules} rule " + ("hợp lệ" if want_ok else "bị chặn"),
                  ok, r.stderr[:300])

# ---- header C phải bằng công thức Python ở nhiều bộ tham số ----
sys.path.insert(0, str(ROOT / "test"))
from layout_formulas import mb, sub, pubhttp, tcp, cluster

DEF = dict(MB_READ_PINS=4, MB_WRITE_PINS=4, SUB_PINS=4, SUB_TOPIC_CHARS=32, SUB_KEY_CHARS=24,
           BROKER_HOST_CHARS=64, BROKER_CRED_CHARS=32, WILL_TOPIC_CHARS=32, WILL_PAYLOAD_CHARS=30,
           PUB_TAGS=8, PUB_TOPIC_CHARS=64, HTTP_URL_CHARS=87, TMPL_BYTES=512, TCP_TAGS=8)
SETS = [{}, dict(MB_READ_PINS=8), dict(MB_WRITE_PINS=16), dict(SUB_PINS=8, SUB_TOPIC_CHARS=63),
        dict(PUB_TAGS=13, TMPL_BYTES=256), dict(PUB_TOPIC_CHARS=128, HTTP_URL_CHARS=40), dict(TCP_TAGS=13),
        dict(BROKER_HOST_CHARS=128, BROKER_CRED_CHARS=63), dict(WILL_TOPIC_CHARS=63, WILL_PAYLOAD_CHARS=64),
        dict(BROKER_HOST_CHARS=1, BROKER_CRED_CHARS=1, WILL_TOPIC_CHARS=1, WILL_PAYLOAD_CHARS=1)]
EXPR = ["SPLC_STRIDE_MB_READ", "SPLC_STRIDE_MB_WRITE", "SPLC_STRIDE_SUB", "SPLC_OFF_SUB_PIN(1)",
        "SPLC_STRIDE_PUB_HTTP", "SPLC_OFF_PUB_TOPIC", "SPLC_OFF_HTTP_URL", "SPLC_OFF_PUB_TEMPLATE",
        "SPLC_STRIDE_TCP_CLIENT", "SPLC_OFF_TCP_TEMPLATE",
        "SPLC_STRIDE_BROKER_CLUSTER", "SPLC_OFF_CL_WILL", "SPLC_OFF_CL_TLS", "SPLC_OFF_CL_COMMIT",
        "SPLC_OFF_BK_HOST", "SPLC_OFF_BK_CLIENT_ID", "SPLC_OFF_BK_USERNAME", "SPLC_OFF_BK_PASSWORD",
        "SPLC_OFF_BK_STATUS", "SPLC_OFF_WL_TOPIC", "SPLC_OFF_WL_PAYLOAD",
        "SPLC_BROKER_FLASH_BYTES", "SPLC_WILL_FLASH_BYTES"]

def expect(c):
    s, sf = sub(c["SUB_PINS"], c["SUB_TOPIC_CHARS"], c["SUB_KEY_CHARS"])
    p, pf, hf = pubhttp(c["PUB_TAGS"], c["PUB_TOPIC_CHARS"], c["HTTP_URL_CHARS"], c["TMPL_BYTES"])
    t, tf = tcp(c["TCP_TAGS"], 63, 15, 31, 255)
    cs, ct, (bt, bf), (wt, wf) = cluster(c["BROKER_HOST_CHARS"], c["BROKER_CRED_CHARS"],
                                         c["WILL_TOPIC_CHARS"], c["WILL_PAYLOAD_CHARS"])
    cl = [cs, ct["will"][0], ct["tls"][0], ct["commit"][0], bf["host"][0], bf["client_id"][0],
          bf["username"][0], bf["password"][0], bf["status"][0], wf["topic"][0], wf["payload"][0], bt * 2, wt * 2]
    return [mb(c["MB_READ_PINS"])[0], mb(c["MB_WRITE_PINS"])[0], s, sf["pin1"][0],
            p, pf["topic"][0], hf["url"][0], pf["template"][0], t, tf["template"][0]] + cl

with tempfile.TemporaryDirectory() as d:
    c_file, exe = pathlib.Path(d, "o.c"), pathlib.Path(d, "o")
    c_file.write_text('#include <stdio.h>\n#include "splc_config_block.h"\nint main(void){\n'
                      + "".join(f'printf("%d\\n",(int)({e}));\n' for e in EXPR) + "return 0;}\n")
    for over in SETS:
        defs = [f"-DSPLC_CFG_{k}={v}" for k, v in over.items()]
        r = subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", f"-I{CFG}", WIFI_IO,
                            *defs, str(c_file), "-o", str(exe)], capture_output=True, text=True)
        got = [int(x) for x in subprocess.check_output([str(exe)], text=True).split()] if not r.returncode else r.stderr[:600]
        check(f"header = công thức {over or 'mặc định'}", got == expect(dict(DEF, **over)),
              f"{got} != {expect(dict(DEF, **over))}")

print("KẾT QUẢ:", "OK" if not failed else f"{failed} lỗi")
sys.exit(1 if failed else 0)