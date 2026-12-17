"""Bản Python tham chiếu của bảng mô tả khối 0x0A40 (mục 7). Độc lập với header C:
xếp chuỗi, bảng và chữ ký (zlib.crc32) đều tính lại từ công thức ở layout_formulas.py."""
import struct, zlib
from layout_formulas import R, mb, sub, pubhttp, tcp, cluster

TABLE_VERSION, MAPPING_VERSION, WIN_REGS = 1, 1, 13
MAPPING = [("RULE", 1, 0x100), ("TIMER", 2, 0x100), ("COUNTER", 3, 0x40), ("MB_READ", 4, 0x100),
           ("MB_WRITE", 5, 0x100), ("PULSE", 6, 0x100), ("WIFI", 7, 0x100), ("PORT_TABLE", 8, 0x100),
           ("ZIGBEE", 9, 0x100), ("PUB_HTTP", 10, 0x100), ("SUB", 11, 0x100),
           ("BROKER_CLUSTER", 12, 0x100), ("HEADERS", 13, 0x100), ("TCP_CLIENT", 14, 0x100),
           ("RULE_XFER", 15, 0x100)]

DEF = dict(CHAIN_START=0x0B00, WIRE_PROFILE=4, RULES=100, TIMER_BLOCKS=8, COUNTER_BLOCKS=8,
           MB_READ_BLOCKS=4, MB_WRITE_BLOCKS=4, PULSE_BLOCKS=8, PORTS=4, PUB_SLOTS=16, TMPL_BYTES=512,
           SUB_BLOCKS=8, HDR_CHARS=95, TCP_BLOCKS=2, TCP_TAGS=8, TCP_HOST_CHARS=63, TCP_HB_CHARS=15,
           TCP_REG_CHARS=31, TCP_TMPL_CHARS=255, MB_READ_PINS=4, MB_WRITE_PINS=4, SUB_PINS=4,
           SUB_TOPIC_CHARS=32, SUB_KEY_CHARS=24, PUB_TAGS=8, PUB_TOPIC_CHARS=64, HTTP_URL_CHARS=87,
           BROKER_HOST_CHARS=64, BROKER_CRED_CHARS=32, WILL_TOPIC_CHARS=32, WILL_PAYLOAD_CHARS=30)
WIFI_IO_RSV = dict(RULE=0x300, COUNTER=0x400, PORT_TABLE=0x200, ZIGBEE=0x800, TCP_CLIENT=0x5200)

def entries(P, rsv):
    """Trả danh sách 15 mục, mỗi mục 12 trường, và cuối chuỗi."""
    hdr_slots = P.get("HDR_SLOTS", P["PUB_SLOTS"])
    count = dict(RULE=P["RULES"], TIMER=P["TIMER_BLOCKS"], COUNTER=P["COUNTER_BLOCKS"],
                 MB_READ=P["MB_READ_BLOCKS"], MB_WRITE=P["MB_WRITE_BLOCKS"], PULSE=P["PULSE_BLOCKS"],
                 WIFI=1, PORT_TABLE=P["PORTS"], ZIGBEE=1, PUB_HTTP=P["PUB_SLOTS"], SUB=P["SUB_BLOCKS"],
                 BROKER_CLUSTER=1, HEADERS=hdr_slots, TCP_CLIENT=P["TCP_BLOCKS"], RULE_XFER=1)
    stride = dict(RULE=16, TIMER=8, COUNTER=8, MB_READ=mb(P["MB_READ_PINS"])[0],
                  MB_WRITE=mb(P["MB_WRITE_PINS"])[0], PULSE=16, WIFI=57, PORT_TABLE=16, ZIGBEE=64,
                  PUB_HTTP=pubhttp(P["PUB_TAGS"], P["PUB_TOPIC_CHARS"], P["HTTP_URL_CHARS"], P["TMPL_BYTES"])[0],
                  SUB=sub(P["SUB_PINS"], P["SUB_TOPIC_CHARS"], P["SUB_KEY_CHARS"])[0],
                  BROKER_CLUSTER=cluster(P["BROKER_HOST_CHARS"], P["BROKER_CRED_CHARS"],
                                         P["WILL_TOPIC_CHARS"], P["WILL_PAYLOAD_CHARS"])[0],
                  HEADERS=R(P["HDR_CHARS"] + 1),
                  TCP_CLIENT=tcp(P["TCP_TAGS"], P["TCP_HOST_CHARS"], P["TCP_HB_CHARS"],
                                 P["TCP_REG_CHARS"], P["TCP_TMPL_CHARS"])[0],
                  RULE_XFER=0x10 + 16 * P["RULES"])
    z = (0, 0, 0, 0, 0, 0)
    par = dict(MB_READ=(P["MB_READ_PINS"], 0, 0, 0, 0, 0), MB_WRITE=(P["MB_WRITE_PINS"], 0, 0, 0, 0, 0),
               PUB_HTTP=(0, P["PUB_TAGS"], P["PUB_TOPIC_CHARS"], P["HTTP_URL_CHARS"], P["TMPL_BYTES"], 0),
               SUB=(P["SUB_PINS"], P["SUB_TOPIC_CHARS"], P["SUB_KEY_CHARS"], 0, 0, 0),
               BROKER_CLUSTER=(0, P["BROKER_HOST_CHARS"], P["BROKER_CRED_CHARS"],
                               P["WILL_TOPIC_CHARS"], P["WILL_PAYLOAD_CHARS"], 0),
               HEADERS=(0, P["HDR_CHARS"], 0, 0, 0, 0),
               TCP_CLIENT=(0, P["TCP_TAGS"], P["TCP_HOST_CHARS"], P["TCP_HB_CHARS"],
                           P["TCP_REG_CHARS"], P["TCP_TMPL_CHARS"]))
    cur, out = P["CHAIN_START"], []
    for name, kid, align in MAPPING:
        base = -(-cur // align) * align
        r = rsv.get(name, 0)
        out.append([kid, 1, base, count[name], stride[name], *par.get(name, z), r])
        cur = base + count[name] * stride[name] + r
    return out, cur

def header(P, ents, sig=0):
    return [TABLE_VERSION, MAPPING_VERSION, P["WIRE_PROFILE"], len(ents), WIN_REGS, P["CHAIN_START"],
            sig >> 16, sig & 0xFFFF, 0, 0, 0, 0]

def signature(P, ents):
    h = header(P, ents)
    regs = h[:6] + h[8:12] + [v for e in ents for v in e]
    return zlib.crc32(b"".join(struct.pack(">H", v) for v in regs))

def table(P, rsv):
    """(header 16 thanh ghi gồm 4 dự trữ, các mục, cuối chuỗi, chữ ký)."""
    ents, end = entries(P, rsv)
    sig = signature(P, ents)
    return header(P, ents, sig) + [0] * 4, ents, end, sig