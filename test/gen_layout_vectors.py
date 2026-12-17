#!/usr/bin/env python3
"""Sinh vector JSON cho App (SPLC_CONFIG_BLOCK_NEW.md, mục 8, 10).
Dữ liệu lấy từ BẢN C THẬT (dịch bằng gcc), rồi đối chiếu bản Python tham chiếu; lệch thì không ghi.
  python3 test/gen_layout_vectors.py           ghi test/vectors/splc_layout_vectors.json
  python3 test/gen_layout_vectors.py --check   sinh lại và so với file đang có (không ghi)"""
import json, pathlib, subprocess, sys, tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
CFG = ROOT / "simple_plc" / "config"
OUT = ROOT / "test" / "vectors" / "splc_layout_vectors.json"
sys.path.insert(0, str(ROOT / "test"))
from layout_table import DEF, WIFI_IO_RSV, MAPPING, TABLE_VERSION, MAPPING_VERSION, WIN_REGS, table
from layout_formulas import mb, sub, pubhttp, tcp, cluster

WIFI_IO = '-DSPLC_BOARD_PROFILE_H="boards/splc_profile_wifi_io.h"'
FIELDS = ["kind_id", "flags", "base", "count", "stride", "max_pins", "p0", "p1", "p2", "p3", "p4", "rsv"]

# (tên, mô tả, dùng profile wifi-io?, tham số đổi so với mặc định, RSV)
PROFILES = [
    ("wifi_io", "wifi-io: giá trị bằng V3, địa chỉ V3, RSV khác 0", True, {}, dict(WIFI_IO_RSV)),
    ("rsv0_small", "RSV = 0, ít khối hơn, nhiều pin MB/Sub", False,
     dict(RULES=50, TIMER_BLOCKS=4, COUNTER_BLOCKS=4, MB_READ_BLOCKS=2, MB_READ_PINS=8, MB_WRITE_BLOCKS=2,
          MB_WRITE_PINS=2, PULSE_BLOCKS=4, PORTS=2, PUB_SLOTS=8, SUB_BLOCKS=4, SUB_PINS=2, TCP_BLOCKS=1), {}),
    ("many_rules", "CHAIN_START khác, 200 rule", False, dict(CHAIN_START=0x0C00, RULES=200), {}),
    ("tags_13", "13 tag cho Pub/HTTP và TCP client", False,
     dict(PUB_TAGS=13, TCP_TAGS=13, TMPL_BYTES=256), {}),
    ("long_strings", "độ dài chuỗi khác mặc định, cụm Broker/Will đổi", False,
     dict(BROKER_HOST_CHARS=128, BROKER_CRED_CHARS=63, WILL_TOPIC_CHARS=63, WILL_PAYLOAD_CHARS=64,
          SUB_TOPIC_CHARS=63, SUB_KEY_CHARS=31, PUB_TOPIC_CHARS=128, HTTP_URL_CHARS=120, HDR_CHARS=127), {}),
]

OFFSETS = ["SPLC_OFF_MB_PIN(1)", "SPLC_OFF_SUB_PIN(1)", "SPLC_OFF_PUB_TAGS", "SPLC_OFF_PUB_DONE",
           "SPLC_OFF_PUB_ERROR", "SPLC_OFF_PUB_DECIMALS", "SPLC_OFF_PUB_TOPIC", "SPLC_OFF_HTTP_URL",
           "SPLC_OFF_PUB_TEMPLATE", "SPLC_OFF_TCP_TAGS", "SPLC_OFF_TCP_HOST", "SPLC_OFF_TCP_HEARTBEAT",
           "SPLC_OFF_TCP_REGISTRATION", "SPLC_OFF_TCP_TEMPLATE", "SPLC_OFF_BK_HOST", "SPLC_OFF_BK_CLIENT_ID",
           "SPLC_OFF_BK_USERNAME", "SPLC_OFF_BK_PASSWORD", "SPLC_OFF_BK_STATUS", "SPLC_OFF_CL_WILL",
           "SPLC_OFF_WL_TOPIC", "SPLC_OFF_WL_PAYLOAD", "SPLC_OFF_CL_TLS", "SPLC_OFF_CL_COMMIT",
           "SPLC_BROKER_FLASH_BYTES", "SPLC_WILL_FLASH_BYTES"]

def gcc(src, defs, exe):
    r = subprocess.run(["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", f"-I{CFG}", *defs, str(src),
                        "-o", str(exe)], capture_output=True, text=True)
    if r.returncode:
        sys.exit("gcc lỗi:\n" + r.stderr[:1500])
    return subprocess.check_output([str(exe)], text=True).splitlines()

def py_offsets(P):
    s, sf = sub(P["SUB_PINS"], P["SUB_TOPIC_CHARS"], P["SUB_KEY_CHARS"])
    _, pf, hf = pubhttp(P["PUB_TAGS"], P["PUB_TOPIC_CHARS"], P["HTTP_URL_CHARS"], P["TMPL_BYTES"])
    _, tf = tcp(P["TCP_TAGS"], P["TCP_HOST_CHARS"], P["TCP_HB_CHARS"], P["TCP_REG_CHARS"], P["TCP_TMPL_CHARS"])
    _, top, (bt, bf), (wt, wf) = cluster(P["BROKER_HOST_CHARS"], P["BROKER_CRED_CHARS"],
                                         P["WILL_TOPIC_CHARS"], P["WILL_PAYLOAD_CHARS"])
    v = [mb(2)[1]["pin1"][0], sf["pin1"][0], pf["tags"][0], pf["done"][0],
         pf["error"][0], pf["decimals"][0], pf["topic"][0], hf["url"][0], pf["template"][0], tf["tags"][0],
         tf["host"][0], tf["heartbeat"][0], tf["registration"][0], tf["template"][0], bf["host"][0],
         bf["client_id"][0], bf["username"][0], bf["password"][0], bf["status"][0], top["will"][0],
         wf["topic"][0], wf["payload"][0], top["tls"][0], top["commit"][0], bt * 2, wt * 2]
    return v

def build():
    doc = {"format_version": 1,
           "description": "Vector kiem thu bo cuc khoi V4 (SPLC_CONFIG_BLOCK_NEW.md muc 7, 8). Sinh tu ban C that, "
                          "doi chieu ban Python tham chieu. App tinh lai bang thuat toan cua minh va doi chieu.",
           "table": {"table_version": TABLE_VERSION, "mapping_version": MAPPING_VERSION, "window_regs": WIN_REGS,
                     "header_addr": 0x0A40, "select_addr": 0x0A50, "entry_fields": FIELDS},
           "mapping": [{"name": n, "kind_id": k, "align": a} for n, k, a in MAPPING],
           "signature": "CRC-32/ISO-HDLC tren header +0..+5 va +8..+11, roi 12 truong cua moi muc theo chi so; "
                        "moi thanh ghi 2 byte big-endian; khong gom thanh ghi chon",
           "profiles": []}
    with tempfile.TemporaryDirectory() as d:
        d = pathlib.Path(d)
        (d / "off.c").write_text('#include <stdio.h>\n#include "splc_config_block.h"\nint main(void){\n' + "".join(
            f'printf("%d\\n",(int)({e}));\n' for e in OFFSETS) + "return 0;}\n")
        for name, desc, wifi, over, rsv in PROFILES:
            P = dict(DEF, **over)
            if wifi:
                P.update(CHAIN_START=0x0100, WIRE_PROFILE=3)
            defs = ([WIFI_IO] if wifi else [f"-DSPLC_CFG_CHAIN_START={P['CHAIN_START']}",
                                           f"-DSPLC_CFG_WIRE_PROFILE={P['WIRE_PROFILE']}"])
            defs += [f"-DSPLC_CFG_{k}={v}" for k, v in over.items()]
            if not wifi:                        # RSV của wifi-io nằm trong profile
                defs += [f"-DSPLC_RSV_{k}={v}" for k, v in rsv.items()]
            lines = gcc(ROOT / "test" / "layout_table_host.c", defs, d / "t")
            rows = {l.split()[0]: [int(x) for x in l.split()[1:]] for l in lines if not l.startswith("ENT")}
            ents = [[int(x) for x in l.split()[4:]] for l in lines if l.startswith("ENT")]   # bỏ ENT, i, rc, echo
            hdr, sig = rows["HDR"], rows["SIG"][0]
            offs = [int(x) for x in gcc(d / "off.c", defs, d / "o")]
            # đối chiếu bản Python độc lập: lệch thì dừng, không ghi
            ph, pe, pend, psig = table(P, rsv)
            if hdr != ph or ents != pe or sig != psig or offs != py_offsets(P):
                sys.exit(f"LỆCH C và Python ở profile {name}: không ghi vector")
            doc["profiles"].append({
                "name": name, "description": desc,
                "params": {k: P[k] for k in sorted(P)}, "rsv": {n: rsv.get(n, 0) for n, _, _ in MAPPING},
                "expected": {"header": {"table_version": hdr[0], "mapping_version": hdr[1], "wire_profile": hdr[2],
                                        "entries": hdr[3], "window_regs": hdr[4], "chain_start": hdr[5],
                                        "signature": sig, "signature_hex": f"0x{sig:08X}"},
                             "entries": [dict(index=i, name=MAPPING[i][0], **dict(zip(FIELDS, e)))
                                         for i, e in enumerate(ents)],
                             "chain_end": pend,
                             "offsets": dict(zip(OFFSETS, offs))}})
    return json.dumps(doc, indent=1, ensure_ascii=False) + "\n"

if __name__ == "__main__":
    text = build()
    if "--check" in sys.argv:
        ok = OUT.exists() and OUT.read_text(encoding="utf-8") == text
        print("KẾT QUẢ:", "OK, file vector khớp" if ok else "LỆCH: chạy lại không kèm --check để sinh mới")
        sys.exit(0 if ok else 1)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(text, encoding="utf-8")
    print("đã ghi", OUT.relative_to(ROOT), f"({len(text)} byte)")