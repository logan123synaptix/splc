#!/usr/bin/env python3
"""Kiểm công thức stride/offset đề xuất.
Phần 1: với tham số mặc định, so với offset lấy TỪ CODE firmware (gcc offsetof, #define).
Phần 2: quét nhiều tham số khác: các trường không đè nhau, không vượt stride."""
import itertools, math, pathlib, re, subprocess, sys, tempfile

S = pathlib.Path(__file__).resolve().parent.parent / "simple_plc" / "services"
from layout_formulas import R, mb, sub, pubhttp, tcp

# ---------------- PHẦN 1: đối chiếu với code ----------------
def from_structs(items):
    """items: (nhãn, biểu thức C) -> giá trị do gcc tính từ header thật."""
    src = ('#include <stdio.h>\n#include <stddef.h>\n#include "plc_mqtt/splc_mqtt_wire.h"\n'
           '#include "plc_http/splc_http_wire.h"\n#include "plc_tcp_client/splc_tcp_wire.h"\n'
           'int main(void){\n' + "".join(f'printf("%d\\n",(int)({e}));\n' for _, e in items) + "return 0;}\n")
    with tempfile.TemporaryDirectory() as d:
        c, x = pathlib.Path(d, "a.c"), pathlib.Path(d, "a")
        c.write_text(src)
        subprocess.run(["gcc", f"-I{S}", str(c), "-o", str(x)], check=True)
        out = subprocess.check_output([str(x)], text=True).split()
    return {k: int(v) for (k, _), v in zip(items, out)}

def define(path, name):
    m = re.search(rf"^#define\s+{name}\s+(\d+)U?\b", (S/path).read_text(), re.M)
    if not m: sys.exit(f"không thấy {name} trong {path}")
    return int(m.group(1))

failed = total = 0
def check(name, got, want, quiet=False):
    global failed, total
    total += 1
    if got != want: failed += 1; print(f"FAIL {name}: công thức {got}, code {want}")
    elif not quiet: print(f"PASS {name} = {want}")

st = []
def add(label, typ, field=None):
    st.append((label, f"offsetof({typ},{field})/2" if field else f"sizeof({typ})/2"))
PUB, HTTP, TCP = "SPLC_MqttTelemetryBlock_t", "splc_http_slot_t", "SPLC_TcpClientBlock_t"
pub_map = {"tags":"bound_tags", "done":"done_tag_index", "error":"err_tag_index",
           "decimals":"tag_decimals", "topic":"topic", "template":"payload_template"}
http_map = {"tags":"tag_indices", "done":"done_tag", "error":"error_tag",
            "decimals":"tag_decimals", "url":"url", "template":"body_template"}
tcp_map = {"tags":"tag_indices", "reserved0":"reserved0", "host":"remote_host", "heartbeat":"heartbeat_payload",
           "registration":"registration_payload", "reserved1":"reserved1", "template":"custom_template"}
for tag, typ, m in (("pub", PUB, pub_map), ("http", HTTP, http_map), ("tcp", TCP, tcp_map)):
    add(f"{tag}.stride", typ)
    for k, v in m.items(): add(f"{tag}.{k}", typ, v)
code = from_structs(st)

stride, pf, hf = pubhttp(8, 64, 87, 512)
ts, tf = tcp(8, 63, 15, 31, 255)
for tag, s, f, m in (("pub", stride, pf, pub_map), ("http", stride, hf, http_map), ("tcp", ts, tf, tcp_map)):
    check(f"{tag}.stride", s, code[f"{tag}.stride"])
    for k in m: check(f"{tag}.{k}", f[k][0], code[f"{tag}.{k}"])

for name, path in (("MB_READ", "plc_mbm/plc_mbm"), ("MB_WRITE", "plc_mbw/plc_mbw")):
    s, f = mb(define(path + ".h", "PLC_M%s_MAX_PINS" % ("BM" if "mbm" in path else "BW")))
    check(f"{name}.stride", s, define(path + ".h", "PLC_M%s_BLOCK_REGS" % ("BM" if "mbm" in path else "BW")))
    pins = define(path + ".c", "F_PINS" if "mbm" in path else "F_PAYLOAD")
    check(f"{name}.pin0", f["pin0"][0], pins)
check("MB_READ.pin_len", mb(4)[1]["pin0"][1], define("plc_mbm/plc_mbm.c", "PIN_REGS"))

W, H = "plc_mqtt/splc_mqtt_wire.h", "plc_mqtt_sub/plc_mqtt_sub.h"
s, f = sub(define(W, "SPLC_MQTT_SUB_MAX_PINS"), 32, define(W, "SPLC_MQTT_SUB_KEY_CHARS"))
check("SUB.stride", s, define(W, "SPLC_MQTT_SUB_BLOCK_REGS"))
check("SUB.topic", f["topic"][0], define(H, "PLC_MQTT_SUB_OFF_TOPIC"))
check("SUB.topic_len", f["topic"][1], define(W, "SPLC_MQTT_SUB_TOPIC_REGS"))
check("SUB.pin0", f["pin0"][0], define(H, "PLC_MQTT_SUB_OFF_PINS"))
check("SUB.pin_len", f["pin0"][1], define(W, "SPLC_MQTT_SUB_PIN_REGS"))
check("SUB.used", f["pin3"][0] + f["pin3"][1], define(W, "SPLC_MQTT_SUB_USED_REGS"))

# ---------------- PHẦN 2: tham số khác ----------------
def layout_ok(stride, fields):
    end = 0
    for o, n in sorted(fields.values()):
        if o < end: return False
        end = o + n
    return end <= stride

bad, n = [], 0
def sweep(name, args, *results):
    global n
    stride, *maps = results
    for m in maps:
        n += 1
        if not layout_ok(stride, m): bad.append((name, args))

for P in range(1, 33): sweep("mb", P, *mb(P))
for a in itertools.product(range(1, 17), (1, 31, 32, 33, 128), (1, 23, 24, 25, 64)): sweep("sub", a, *sub(*a))
for a in itertools.product(range(1, 33), (2, 63, 64, 65, 256), (1, 87, 88, 255), (64, 512, 1024)):
    sweep("pubhttp", a, *pubhttp(*a))
for a in itertools.product(range(1, 33), (15, 63, 64), (15, 16), (31, 32), (127, 255, 256)): sweep("tcp", a, *tcp(*a))
check(f"quét {n} layout: số ca đè trường hoặc vượt stride", len(bad), 0)
if bad: print(bad[:10])

print("\nVí dụ đổi tham số:")
print("  MB 8 pin: stride", mb(8)[0])
print("  Sub 8 pin: stride", sub(8, 32, 24)[0])
s, p, h = pubhttp(13, 64, 87, 512)
print("  Pub/HTTP 13 tag: stride", s, "| topic", p["topic"][0], "| url", h["url"][0], "| template", p["template"][0])
print(f"\nKẾT QUẢ: {total-failed}/{total} PASS")
sys.exit(1 if failed else 0)