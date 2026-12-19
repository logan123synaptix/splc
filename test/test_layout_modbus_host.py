#!/usr/bin/env python3
"""Kiểm việc nối bảng 0x0A40 vào plc_modbus_cfg.c bằng chính callback Modbus (dịch gcc trên host).
So với test/vectors/splc_layout_vectors.json (profile wifi_io, chỉ dùng làm dữ liệu mẫu).
  python3 test/test_layout_modbus_host.py"""
import json, pathlib, subprocess, sys, tempfile, zlib
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import layout_formulas as LF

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

def build(d, off=(), profile=True, extra=(), srcs=()):
    lines = ["#define SPLC_PLATFORM SPLC_PLATFORM_STM32H5", "#define SPLC_BOARD SPLC_BOARD_WIFI_IO",
             "#define SPLC_MODBUS_MAX_TRANSPORTS 2", "#define SPLC_LOG_LEVEL 0",
             "#define SPLC_LOG_COMPILE_FILTER 1"]
    lines += [f"#define SPLC_{n}_ENABLE {0 if n in off else 1}" for n in ON]
    lines += [PROFILE] if profile else []
    lines += list(extra)
    (d / "splcopts.h").write_text("\n".join(lines) + "\n")
    # ký hiệu của module khác không được gọi trong bài này: cho phép bỏ trống
    return subprocess.run(["gcc", "-std=gnu11", "-w", "-no-pie", f"-I{d}", *INC, str(ROOT / "test/layout_modbus_host.c"), *map(str, srcs),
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

    r = build(d, extra=["#define SPLC_CFG_PUB_SLOTS 8"])
    check("profile đổi tham số chưa hỗ trợ: không dịch được", r.returncode != 0 and "M1: firmware chua doi" in r.stderr)

    # Read-dispatch table (D2): the MB_READ / MB_WRITE / port-table windows follow the parameters. A gap reads
    # as 0 by design, so the table itself is dumped and compared with the independent formula, and no two
    # windows may overlap. 3 blocks x 64 regs: windows shrink, every later base stays put (round up to 0x100).
    def windows(extra, all_rows=False):   # all_rows: keep rows whose callback is not linked in this test (FB, PULSE, WIFI, ZIGBEE)
        r = build(d, extra=extra, srcs=[LIB / "services/plc_mbm/plc_mbm.c", LIB / "services/plc_mbw/plc_mbw.c"])
        if r.returncode:
            sys.exit(r.stderr[:2000])
        w = [(a, b) for a, b, cb in run(d, ["blk 0 0"]) if cb or all_rows]
        ws = sorted(w)
        return w, all(ws[i][1] < ws[i + 1][0] for i in range(len(ws) - 1))
    for label, rb, wb, ports in (("mặc định", 4, 4, 4), ("MB 3+3 khối", 3, 3, 4), ("MB 2+3 khối, 8 bản ghi cổng", 2, 3, 8)):
        w, ordered = windows([f"#define SPLC_CFG_MB_READ_BLOCKS {rb}", f"#define SPLC_CFG_MB_WRITE_BLOCKS {wb}",
                              f"#define SPLC_CFG_PORTS {ports}"])
        mbw_base = (0x1000 + rb * 64 + 0xFF) // 0x100 * 0x100   # independent formula (stride 64 with 4 pins)
        want = [(0x1000, 0x1000 + rb * 64 - 1), (mbw_base, mbw_base + wb * 64 - 1), (0x1400, 0x1400 + ports * 16 - 1)]
        check(f"{label}: cửa sổ MB_READ, MB_WRITE, bảng cổng đúng công thức", all(x in w for x in want))
        check(f"{label}: các cửa sổ đọc không chồng lấn", ordered)

    # Step 2 of address chain (a): the FB / PULSE / WIFI / ZIGBEE read rows follow BASE .. BASE + REGS - 1.
    # Independent formula: Counter offset = Timer span rounded up to 0x40; window = offset + counters * 8.
    # wifi-io default must equal V3: 0x0B00..0x0B7F, 0x1200..0x12FF, 0x1300..0x13FF, 0x1700..0x173F.
    for label, t, c, pw in (("wifi-io mặc định (= V3)", 8, 8, 256), ("Timer 12 + Counter 4, cửa sổ PULSE 192", 12, 4, 192)):
        w, ordered = windows([f"#define SPLC_CFG_TIMER_BLOCKS {t}", f"#define SPLC_CFG_COUNTER_BLOCKS {c}",
                              f"#define SPLC_CFG_PULSE_WINDOW_REGS {pw}"], all_rows=True)
        coff = (t * 8 + 0x3F) // 0x40 * 0x40
        want = [(0x0B00, 0x0B00 + coff + c * 8 - 1), (0x1200, 0x1200 + pw - 1), (0x1300, 0x13FF), (0x1700, 0x173F)]
        check(f"{label}: hàng FB, PULSE, WIFI, ZIGBEE đúng công thức", all(x in w for x in want))
        check(f"{label}: các cửa sổ đọc không chồng lấn", ordered)

    # Step 3: a served window must not run into the next block of the chain (PULSE window 256 = exactly the
    # distance to WIFI at default; 257 overlaps). Checked at compile time, any board with a profile.
    r = build(d, extra=["#define SPLC_CFG_PULSE_WINDOW_REGS 256"])
    check("cửa sổ PULSE 256 (đúng bằng khoảng cách tới WIFI): dịch được", r.returncode == 0)
    r = build(d, extra=["#define SPLC_CFG_PULSE_WINDOW_REGS 257"])
    check("cửa sổ PULSE 257: đè khối kế, không dịch được", r.returncode != 0 and "PULSE window overlaps the next block" in r.stderr)
    r = build(d, extra=["#define SPLC_CFG_PULSE_WINDOW_REGS 512"])
    check("cửa sổ PULSE 512: đè khối kế, không dịch được", r.returncode != 0 and "PULSE window overlaps the next block" in r.stderr)
    r = build(d, off=("PULSE",), extra=["#define SPLC_CFG_PULSE_WINDOW_REGS 512"])
    check("PULSE tắt: không kiểm cửa sổ PULSE", r.returncode == 0)

    # Lượt (b): RULE and RULE_XFER rows follow SPLC_BASE_RULE / SPLC_BASE_RULE_XFER and the rule count.
    # Independent formula: layout_formulas.rule(N). wifi-io (N = 100) and no profile stay V3:
    # 0x0100..0x073F, control 0x9000..0x9005, staging 0x9010..0x964F.
    for label, extra, n, profile, table in (
            ("wifi-io mặc định (= V3)", [], 100, True, True),
            ("không profile (= V3)", [], 100, False, False),
            ("Rule 50, các khối sau giữ nguyên địa chỉ", ["#define MAX_RULES 50", "#define SPLC_CFG_RULES 50", "#define SPLC_RSV_RULE 0x600"], 50, True, True)):
        r = build(d, extra=extra, profile=profile)
        if r.returncode:
            sys.exit(r.stderr[:2000])
        f = LF.rule(n)
        base, xfer = 0x0100, 0x9000
        st = xfer + f["staging_off"]
        last = st + f["staging_regs"] - 1
        cmds = ["blk 0 0", f"w16 {st} 2 4660", f"r {st} 2", f"w16 {last} 1 7", f"w16 {last + 1} 1 7",
                f"r {base + f['active_regs'] - 1} 1", f"r {base + f['active_regs']} 1"]
        if table:
            cmds += ["w6 2640 0", "r 2640 13"]
        res = run(d, cmds)
        nblk = len(run(d, ["blk 0 0"]))
        rows = {(a, b) for a, b, cb in res[:nblk]}
        t = res[nblk:]
        want = {(base, base + f["active_regs"] - 1), (st, last)} | {(xfer + i, xfer + i) for i in range(6)}
        check(f"{label}: hàng bảng đọc RULE, điều khiển RULE_XFER, Staging đúng công thức", want <= rows)
        check(f"{label}: ghi 2 thanh ghi đầu Staging rồi đọc lại", t[0] == [0] and t[1] == [0, 4660, 4660])
        check(f"{label}: thanh ghi cuối Staging ghi được, thanh ghi kế sau bị từ chối", t[2] == [0] and t[3][0] != 0)
        check(f"{label}: thanh ghi cuối bảng Active đọc được, thanh ghi kế sau (ngoài cửa sổ) đọc ra 0", t[4] == [0, 0] and t[5] == [0, 0])
        if table:
            e = t[7]
            check(f"{label}: bảng 0x0A40 mục RULE: base, count, stride", e[:3] == [0, 0, 1] and e[4:7] == [base, n, 16])

print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL")
sys.exit(1 if fails else 0)