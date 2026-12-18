#!/usr/bin/env python3
"""Kiểm công thức stride/offset đề xuất.
Phần 1: với tham số mặc định, so với offset lấy TỪ CODE firmware (gcc offsetof, #define).
Phần 2: quét nhiều tham số khác: các trường không đè nhau, không vượt stride."""
import itertools, math, pathlib, re, subprocess, sys, tempfile

S = pathlib.Path(__file__).resolve().parent.parent / "simple_plc" / "services"
from layout_formulas import R, mb, sub, pubhttp, tcp, cluster

# ---------------- PHẦN 1: đối chiếu với code ----------------
def from_structs(items, opts="", inc=()):
    """items: (nhãn, biểu thức C) -> giá trị do gcc tính từ header thật."""
    src = ('#include <stdio.h>\n#include <stddef.h>\n#include "plc_mqtt/splc_mqtt_wire.h"\n'
           '#include "plc_http/splc_http_wire.h"\n#include "plc_tcp_client/splc_tcp_wire.h"\n'
           + "".join(f'#include "{h}"\n' for h in inc) +
           'int main(void){\n' + "".join(f'printf("%d\\n",(int)({e}));\n' for _, e in items) + "return 0;}\n")
    with tempfile.TemporaryDirectory() as d:
        c, x = pathlib.Path(d, "a.c"), pathlib.Path(d, "a")
        c.write_text(src)
        pathlib.Path(d, "splcopts.h").write_text(opts)   # splc_opt.h cần file này; rỗng = mặc định
        subprocess.run(["gcc", f"-I{d}", f"-I{S}", f"-I{S.parent / 'config'}", f"-I{S.parent / 'port' / 'modbus_serial'}", str(c), "-o", str(x)], check=True)
        out = subprocess.check_output([str(x)], text=True).split()
    return {k: int(v) for (k, _), v in zip(items, out)}

def define(path, name):
    m = re.search(rf"^#define\s+{name}\s+(0x[0-9A-Fa-f]+|\d+)U?\b", (S/path).read_text(), re.M)
    if not m: sys.exit(f"không thấy {name} trong {path}")
    return int(m.group(1), 0)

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

# MB_READ / MB_WRITE: các hằng giờ là biểu thức công thức, nên để gcc tính từ header thật (plc_mbm.h, plc_mbw.h)
# rồi so với công thức Python độc lập và với giá trị V3 cũ (4 khối, 4 pin, stride 64, header 16, pin 12).
MBK = ("PLC_MBM_MAX_PINS", "PLC_MBM_BLOCK_REGS", "PLC_MBM_BLOCKS", "PLC_MBW_MAX_PINS", "PLC_MBW_BLOCK_REGS",
       "PLC_MBW_BLOCKS", "SPLC_OFF_MB_PIN(0)", "SPLC_MB_PIN_REGS")
mc = from_structs([(k, k) for k in MBK], opts="#define SPLC_MBM_ENABLE 1\n#define SPLC_MBW_ENABLE 1\n",
                  inc=("plc_mbm/plc_mbm.h", "plc_mbw/plc_mbw.h"))
for name, pre in (("MB_READ", "PLC_MBM"), ("MB_WRITE", "PLC_MBW")):
    s_, f_ = mb(mc[pre + "_MAX_PINS"])
    check(f"{name}.stride", s_, mc[pre + "_BLOCK_REGS"])
    check(f"{name}.pin0", f_["pin0"][0], mc["SPLC_OFF_MB_PIN(0)"])
    check(f"{name}.pin_len", f_["pin0"][1], mc["SPLC_MB_PIN_REGS"])
    for k, v in {"_BLOCKS": 4, "_MAX_PINS": 4, "_BLOCK_REGS": 64}.items():
        check(f"{name} mặc định = V3: {pre + k}", mc[pre + k], v)
check("MB mặc định = V3: SPLC_OFF_MB_PIN(0)", mc["SPLC_OFF_MB_PIN(0)"], 16)
check("MB mặc định = V3: SPLC_MB_PIN_REGS", mc["SPLC_MB_PIN_REGS"], 12)

W, H = "plc_mqtt/splc_mqtt_wire.h", "plc_mqtt_sub/plc_mqtt_sub.h"
# Sub: các hằng giờ là biểu thức công thức trong splc_config_block.h, nên để gcc tính từ header thật
# rồi so với công thức Python độc lập và với giá trị V3 cũ (stride 128, topic ở 8, pin đầu ở 24, 88 dùng).
SUBK = ("SPLC_MQTT_SUB_MAX_PINS", "SPLC_MQTT_SUB_KEY_CHARS", "SPLC_MQTT_SUB_TOPIC_CHARS", "SPLC_MQTT_SUB_BLOCK_REGS",
        "SPLC_MQTT_SUB_TOPIC_REGS", "SPLC_MQTT_SUB_PIN_REGS", "SPLC_MQTT_SUB_USED_REGS", "SPLC_OFF_SUB_TOPIC",
        "SPLC_OFF_SUB_PIN(0)", "SPLC_MQTT_SUB_KEY_REGS", "SPLC_MQTT_SUB_BLOCKS")
sc = from_structs([(k, k) for k in SUBK])
s, f = sub(sc["SPLC_MQTT_SUB_MAX_PINS"], sc["SPLC_MQTT_SUB_TOPIC_CHARS"], sc["SPLC_MQTT_SUB_KEY_CHARS"])
check("SUB.stride", s, sc["SPLC_MQTT_SUB_BLOCK_REGS"])
check("SUB.topic", f["topic"][0], sc["SPLC_OFF_SUB_TOPIC"])
check("SUB.topic_len", f["topic"][1], sc["SPLC_MQTT_SUB_TOPIC_REGS"])
check("SUB.pin0", f["pin0"][0], sc["SPLC_OFF_SUB_PIN(0)"])
check("SUB.pin_len", f["pin0"][1], sc["SPLC_MQTT_SUB_PIN_REGS"])
check("SUB.used", f["pin3"][0] + f["pin3"][1], sc["SPLC_MQTT_SUB_USED_REGS"])
for k, v in {"SPLC_MQTT_SUB_BLOCKS": 8, "SPLC_MQTT_SUB_BLOCK_REGS": 128, "SPLC_OFF_SUB_TOPIC": 8, "SPLC_OFF_SUB_PIN(0)": 24,
             "SPLC_MQTT_SUB_USED_REGS": 88, "SPLC_MQTT_SUB_TOPIC_REGS": 16, "SPLC_MQTT_SUB_PIN_REGS": 16,
             "SPLC_MQTT_SUB_KEY_REGS": 12}.items():
    check(f"SUB mặc định = V3: {k}", sc[k], v)

# Cụm Broker/Will/TLS/Commit: đối chiếu với struct wire, hằng offset trong plc_mqtt.c và địa chỉ V3
BK = "SPLC_MqttBrokerConfig_t"
bk = from_structs([("port", f"offsetof({BK},broker_port)/2"), ("keepalive", f"offsetof({BK},keepalive_sec)/2"),
                   ("host", f"offsetof({BK},broker_host)/2"), ("client_id", f"offsetof({BK},client_id)/2"),
                   ("username", f"offsetof({BK},username)/2"), ("password", f"offsetof({BK},password)/2"),
                   ("status", f"offsetof({BK},status_flags)/2"), ("total", f"sizeof({BK})/2")])
# Các hằng của cụm giờ là biểu thức công thức: để gcc tính từ header thật (splc_mqtt_wire.h, plc_mqtt.h, plc_mqtt.c không include được nên đọc WL_* riêng)
CK = ("SPLC_MQTT_BROKER_HOST_MAX_CHARS", "SPLC_MQTT_BROKER_CRED_MAX_CHARS", "PLC_MQTT_WILL_TOPIC_MAX_CHARS",
      "PLC_MQTT_WILL_PAYLOAD_MAX_CHARS", "SPLC_MQTT_BROKER_CONFIG_REGS", "SPLC_MQTT_WILL_REGS",
      "SPLC_MODBUS_REG_MQTT_BROKER_BASE", "SPLC_MODBUS_REG_MQTT_WILL_BASE", "SPLC_MODBUS_REG_MQTT_TLS_BASE",
      "SPLC_MQTT_TLS_READ_REGS", "SPLC_MODBUS_REG_MQTT_COMMIT_BASE", "SPLC_MQTT_COMMIT_REGS_TCP",
      "PLC_MQTT_BROKER_FLASH_SIZE", "PLC_MQTT_WILL_FLASH_SIZE", "PLC_MQTT_BROKER_CFG_REGS", "PLC_MQTT_BROKER_REGS",
      "PLC_MQTT_WILL_REGS", "SPLC_OFF_WL_TOPIC", "SPLC_OFF_WL_PAYLOAD")
ck = from_structs([(k, k) for k in CK], opts="#define SPLC_MQTT_ENABLE 1\n", inc=("plc_mqtt/plc_mqtt.h",))
cs, ct, (bt, bf), (wt, wf) = cluster(ck["SPLC_MQTT_BROKER_HOST_MAX_CHARS"], ck["SPLC_MQTT_BROKER_CRED_MAX_CHARS"],
                                     ck["PLC_MQTT_WILL_TOPIC_MAX_CHARS"], ck["PLC_MQTT_WILL_PAYLOAD_MAX_CHARS"])
for k in ("port", "keepalive", "host", "client_id", "username", "password", "status"):
    check(f"BROKER.{k}", bf[k][0], bk[k])
check("BROKER.total", bt, bk["total"])
check("BROKER.total (hằng)", bt, ck["SPLC_MQTT_BROKER_CONFIG_REGS"])
check("BROKER.cfg_regs (hằng plc_mqtt.h)", bf["status"][0], ck["PLC_MQTT_BROKER_CFG_REGS"])
check("BROKER.regs (hằng plc_mqtt.h)", bt, ck["PLC_MQTT_BROKER_REGS"])
check("WILL.control", wf["control"][0], define("plc_mqtt/plc_mqtt.c", "WL_CONTROL"))
check("WILL.topic", wf["topic"][0], ck["SPLC_OFF_WL_TOPIC"])
check("WILL.payload", wf["payload"][0], ck["SPLC_OFF_WL_PAYLOAD"])
check("WILL.total", wt, ck["SPLC_MQTT_WILL_REGS"])
check("WILL.regs (hằng plc_mqtt.h)", wt, ck["PLC_MQTT_WILL_REGS"])
b0 = ck["SPLC_MODBUS_REG_MQTT_BROKER_BASE"]
check("CLUSTER.will", ct["will"][0], ck["SPLC_MODBUS_REG_MQTT_WILL_BASE"] - b0)
check("CLUSTER.tls", ct["tls"][0], ck["SPLC_MODBUS_REG_MQTT_TLS_BASE"] - b0)
check("CLUSTER.tls_len", ct["tls"][1], ck["SPLC_MQTT_TLS_READ_REGS"])
check("CLUSTER.commit", ct["commit"][0], ck["SPLC_MODBUS_REG_MQTT_COMMIT_BASE"] - b0)
check("CLUSTER.commit_len", ct["commit"][1], ck["SPLC_MQTT_COMMIT_REGS_TCP"])
check("CLUSTER.flash broker", bt * 2, ck["PLC_MQTT_BROKER_FLASH_SIZE"])
check("CLUSTER.flash will", wt * 2, ck["PLC_MQTT_WILL_FLASH_SIZE"])
for k, v in {"SPLC_MQTT_BROKER_HOST_MAX_CHARS": 64, "SPLC_MQTT_BROKER_CRED_MAX_CHARS": 32, "PLC_MQTT_WILL_TOPIC_MAX_CHARS": 32,
             "PLC_MQTT_WILL_PAYLOAD_MAX_CHARS": 30, "SPLC_MQTT_BROKER_CONFIG_REGS": 96, "SPLC_MQTT_WILL_REGS": 32,
             "PLC_MQTT_BROKER_FLASH_SIZE": 192, "PLC_MQTT_WILL_FLASH_SIZE": 64}.items():
    check(f"CLUSTER mặc định = V3: {k}", ck[k], v)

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
for a in itertools.product((1, 63, 64, 65, 128, 255), (1, 31, 32, 33, 64), (1, 31, 32, 33, 64), (1, 29, 30, 31, 64)):
    cs_, top, (bt_, bf_), (wt_, wf_) = cluster(*a)
    sweep("cluster", a, cs_, top)
    sweep("broker", a, bt_, bf_)
    sweep("will", a, wt_, wf_)
check(f"quét {n} layout: số ca đè trường hoặc vượt stride", len(bad), 0)
if bad: print(bad[:10])

print("\nVí dụ đổi tham số:")
print("  MB 8 pin: stride", mb(8)[0])
print("  Sub 8 pin: stride", sub(8, 32, 24)[0])
s, p, h = pubhttp(13, 64, 87, 512)
print("  Pub/HTTP 13 tag: stride", s, "| topic", p["topic"][0], "| url", h["url"][0], "| template", p["template"][0])
print(f"\nKẾT QUẢ: {total-failed}/{total} PASS")
sys.exit(1 if failed else 0)