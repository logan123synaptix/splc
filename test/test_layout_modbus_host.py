#!/usr/bin/env python3
"""Kiểm việc nối bảng 0x0A40 vào plc_modbus_cfg.c bằng chính callback Modbus (dịch gcc trên host).
So với test/vectors/splc_layout_vectors.json (profile wifi_io, chỉ dùng làm dữ liệu mẫu).
  python3 test/test_layout_modbus_host.py"""
import json, pathlib, subprocess, sys, tempfile, zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
LIB = ROOT / "simple_plc"
VEC = json.loads((ROOT / "test/vectors/splc_layout_vectors.json").read_text(encoding="utf-8"))["profiles"][0]
INC = [f"-I{d}" for d in sorted({p.parent for p in LIB.rglob("*.h")})]
ON = ["MQTT", "MQTT_SUB", "MQTT_TLS_CERT", "TCP", "MBM", "MBW", "REAL", "WIFI", "PULSE", "SYSTAG", "ZIGBEE"]
PROFILE = '#define SPLC_BOARD_PROFILE_H "boards/splc_profile_wifi_io.h"'
fails = 0

def check(name, ok):
    global fails
    fails += not ok
    print("PASS" if ok else "FAIL", name)

def build(d, off=(), profile=True, extra=()):
    lines = ["#define SPLC_PLATFORM SPLC_PLATFORM_STM32H5", "#define SPLC_BOARD SPLC_BOARD_WIFI_IO",
             "#define SPLC_MODBUS_MAX_TRANSPORTS 2", "#define SPLC_LOG_LEVEL 0",
             "#define SPLC_LOG_COMPILE_FILTER 1"]
    lines += [f"#define SPLC_{n}_ENABLE {0 if n in off else 1}" for n in ON]
    lines += [PROFILE] if profile else []
    lines += list(extra)
    (d / "splcopts.h").write_text("\n".join(lines) + "\n")
    # ký hiệu của module khác không được gọi trong bài này: cho phép bỏ trống
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-no-pie", f"-I{d}", *INC, str(ROOT / "test/layout_modbus_host.c"),
                           "-Wl,--unresolved-symbols=ignore-all", "-o", str(d / "t")], capture_output=True, text=True)

def run(d, cmds):
    out = subprocess.run([str(d / "t")], input="\n".join(cmds) + "\n", capture_output=True, text=True, check=True).stdout
    return [[int(x) for x in l.split()] for l in out.splitlines()]

def expected(off_names):
    h = VEC["expected"]["header"]
    ents = [[e[k] for k in ("kind_id", "flags", "base", "count", "stride", "max_pins", "p0", "p1", "p2", "p3", "p4", "rsv")]
            for e in VEC["expected"]["entries"]]
    for i, e in enumerate(VEC["expected"]["entries"]):
        if e["name"] in off_names:
            ents[i][1] = 0
    hdr = [h["table_version"], h["mapping_version"], h["wire_profile"], h["entries"], h["window_regs"], h["chain_start"]]
    sig = zlib.crc32(b"".join(v.to_bytes(2, "big") for v in hdr + [0] * 4 + sum(ents, [])))
    return hdr + [sig >> 16, sig & 0xFFFF] + [0] * 8, ents, sig

def table_case(d, label, off, off_names):
    r = build(d, off=off)
    if r.returncode:
        sys.exit(r.stderr[:2000])
    hdr, ents, sig = expected(off_names)
    n = len(ents)
    res = run(d, ["r 2624 16"] + [c for i in range(n) for c in (f"w6 2640 {i}", "r 2640 13")])
    check(f"{label}: header 0x0A40, chữ ký 0x{sig:08X}", res[0] == [0] + hdr)
    check(f"{label}: {n} mục đọc qua 0x0A50", all(res[1 + 2 * i] == [0] and res[2 + 2 * i] == [0, i] + ents[i] for i in range(n)))

with tempfile.TemporaryDirectory() as tmp:
    d = pathlib.Path(tmp)
    table_case(d, "bật hết", (), set())
    table_case(d, "tắt Zigbee", ("ZIGBEE",), {"ZIGBEE"})
    table_case(d, "tắt MBW, TCP, Sub", ("MBW", "TCP", "MQTT_SUB"), {"MB_WRITE", "TCP_CLIENT", "SUB"})

    build(d)
    n = VEC["expected"]["header"]["entries"]
    res = run(d, ["r 2640 1", "w16 2640 1 3", "r 2640 1", f"w6 2640 {n}", "r 2640 1", "w6 2624 1", "w6 2641 1",
                  "w16 2640 2 1", "r 2640 1", "r 2653 3", "r 2568 2"])
    check("chưa ghi thì chọn = 0", res[0] == [0, 0])
    check("FC16 1 thanh ghi ghi được", res[1] == [0] and res[2] == [0, 3])
    check("chỉ số quá lớn: exception 3, giữ giá trị cũ", res[3] == [3] and res[4] == [0, 3])
    check("ghi vùng chỉ đọc: exception 2", res[5] == [2] and res[6] == [2])
    check("ghi 2 thanh ghi: exception 2, không đổi", res[7] == [2] and res[8] == [0, 3])
    check("sau 0x0A5C đọc ra 0", res[9] == [0, 0, 0, 0])
    check("0x0A08 có bit 18", res[10][0] == 0 and res[10][1] & 4 == 4)

    r = build(d, profile=False)
    res = run(d, ["r 2624 4", "w6 2640 1", "r 2568 2"]) if not r.returncode else None
    check("không khai profile: không có bảng, không có bit 18",
          bool(res) and res[0] == [0, 0, 0, 0, 0] and res[1] == [2] and res[2][1] & 4 == 0)

    r = build(d, extra=["#define SPLC_CFG_TIMER_BLOCKS 9"])
    check("profile đổi tham số chưa hỗ trợ: không dịch được", r.returncode != 0 and "M1: firmware chua doi" in r.stderr)

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)