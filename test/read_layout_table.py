#!/usr/bin/env python3
"""Đọc bảng mô tả khối 0x0A40 của board qua Modbus TCP và đối chiếu với vector JSON (MỤC A).
Chỉ ghi thanh ghi chọn 0x0A50. Không cần pymodbus.

  python3 test/read_layout_table.py IP [--port 502] [--unit 1] [--profile wifi_io]
  python3 test/read_layout_table.py selftest        (slave giả dựng từ JSON, không cần board)

Kiểm: bit 18 trong 0x0A08; header 0x0A40..0x0A4B; từng mục 0..N-1 (ghi 0x0A50, đọc cửa sổ);
chữ ký CRC-32 tính lại từ chính dữ liệu đọc được; vùng dự trữ 0x0A4C..0x0A4F = 0;
ghi chỉ số >= số mục phải ra exception 3; ghi vào header phải ra exception 2."""
import argparse, json, os, socket, struct, sys, threading, zlib

JSON = os.path.join(os.path.dirname(os.path.abspath(__file__)), "vectors", "splc_layout_vectors.json")
HDR, SEL, LAST = 0x0A40, 0x0A50, 0x0A5C
CAPS, CAP_BIT = 0x0A08, 18
FIELDS = ["kind_id", "flags", "base", "count", "stride", "max_pins", "p0", "p1", "p2", "p3", "p4", "rsv"]

class ModbusError(Exception):
    def __init__(self, code): super().__init__(f"exception {code}"); self.code = code

class Client:
    def __init__(self, ip, port, unit, timeout=2.0):
        self.s = socket.create_connection((ip, port), timeout=timeout); self.unit = unit; self.tid = 0
    def _rt(self, pdu):
        self.tid = (self.tid + 1) & 0xFFFF
        self.s.sendall(struct.pack(">HHHB", self.tid, 0, len(pdu) + 1, self.unit) + pdu)
        h = self._rx(7); n = struct.unpack(">H", h[4:6])[0]
        body = self._rx(n - 1)
        if body[0] & 0x80: raise ModbusError(body[1])
        return body
    def _rx(self, n):
        b = b""
        while len(b) < n:
            c = self.s.recv(n - len(b))
            if not c: raise ConnectionError("đóng kết nối")
            b += c
        return b
    def read(self, addr, qty):
        b = self._rt(struct.pack(">BHH", 3, addr, qty))
        return list(struct.unpack(">%dH" % qty, b[2:2 + 2 * qty]))
    def write1(self, addr, val): self._rt(struct.pack(">BHH", 6, addr, val))

fails = 0
def check(name, got, want):
    global fails
    ok = got == want; fails += not ok
    print("PASS" if ok else "FAIL", name, "" if ok else f"-> đọc {got!r}, cần {want!r}")

def expect_exc(name, fn, code):
    global fails
    try: fn(); fails += 1; print("FAIL", name, "-> không có exception")
    except ModbusError as e:
        ok = e.code == code; fails += not ok
        print("PASS" if ok else "FAIL", name, f"(exception {e.code})" if ok else f"-> exception {e.code}, cần {code}")

def run(c, vec):
    caps = c.read(CAPS, 2); caps32 = (caps[0] << 16) | caps[1]
    check("HARDWARE_CAPABILITIES bit 18 (SPLC_CAP_LAYOUT_TABLE)", (caps32 >> CAP_BIT) & 1, 1)
    h = c.read(HDR, 12); eh = vec["expected"]["header"]
    for i, k in enumerate(["table_version", "mapping_version", "wire_profile", "entries", "window_regs", "chain_start"]):
        check(f"header.{k}", h[i], eh[k])
    check("header.signature", (h[6] << 16) | h[7], eh["signature"])
    check("header +8..+11 dự trữ", h[8:12], [0, 0, 0, 0])
    check("0x0A4C..0x0A4F dự trữ", c.read(HDR + 12, 4), [0, 0, 0, 0])
    n = h[3]; ents = []
    for i in range(n):
        c.write1(SEL, i)
        w = c.read(SEL, 13)
        if w[0] != i: check(f"mục {i}: thanh ghi chọn echo", w[0], i)
        ents.append(w[1:13])
        e = vec["expected"]["entries"][i]
        check(f"mục {i} {e['name']}", dict(zip(FIELDS, w[1:13])), {k: e[k] for k in FIELDS})
    regs = h[:6] + h[8:12] + [v for e in ents for v in e]
    crc = zlib.crc32(b"".join(struct.pack(">H", v) for v in regs))
    check("chữ ký tính lại từ dữ liệu đọc", crc, (h[6] << 16) | h[7])
    expect_exc(f"ghi chỉ số {n} (>= số mục)", lambda: c.write1(SEL, n), 3)
    check("sau lỗi, thanh ghi chọn giữ nguyên", c.read(SEL, 1)[0], n - 1)
    expect_exc("ghi vào header 0x0A40", lambda: c.write1(HDR, 1), 2)

def load(profile):
    d = json.load(open(JSON, encoding="utf-8"))
    for p in d["profiles"]:
        if p["name"] == profile: return p
    sys.exit("không có profile %s trong JSON: %s" % (profile, [p["name"] for p in d["profiles"]]))

def fake_slave(vec, srv):
    """Slave giả chỉ để thử script: dựng thanh ghi từ JSON (không dùng code firmware)."""
    eh = vec["expected"]["header"]; ents = vec["expected"]["entries"]; sel = [0]
    hdr = [eh["table_version"], eh["mapping_version"], eh["wire_profile"], eh["entries"], eh["window_regs"],
           eh["chain_start"], eh["signature"] >> 16, eh["signature"] & 0xFFFF, 0, 0, 0, 0]
    def reg(a):
        if a == CAPS: return (1 << CAP_BIT) >> 16      # uint32, High Word trước
        if a == CAPS + 1: return (1 << CAP_BIT) & 0xFFFF
        if HDR <= a < HDR + 12: return hdr[a - HDR]
        if HDR + 12 <= a < SEL: return 0
        if a == SEL: return sel[0]
        return ents[sel[0]][FIELDS[a - SEL - 1]]
    def serve(conn):
        with conn:
            while True:
                h = conn.recv(7)
                if len(h) < 7: return
                tid, _, ln, unit = struct.unpack(">HHHB", h); pdu = conn.recv(ln - 1)
                fc = pdu[0]; a, q = struct.unpack(">HH", pdu[1:5])
                if fc == 3: out = bytes([3, 2 * q]) + b"".join(struct.pack(">H", reg(a + i)) for i in range(q))
                elif fc == 6 and a == SEL: 
                    out = pdu if q < len(ents) else bytes([0x86, 3])
                    if q < len(ents): sel[0] = q
                elif fc == 6: out = bytes([0x86, 2])
                else: out = bytes([fc | 0x80, 1])
                conn.sendall(struct.pack(">HHHB", tid, 0, len(out) + 1, unit) + out)
    def acc():
        while True:
            try: conn, _ = srv.accept()
            except OSError: return
            threading.Thread(target=serve, args=(conn,), daemon=True).start()
    threading.Thread(target=acc, daemon=True).start()

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("ip"); ap.add_argument("--port", type=int, default=502)
    ap.add_argument("--unit", type=int, default=1); ap.add_argument("--profile", default="wifi_io")
    a = ap.parse_args(); vec = load(a.profile)
    if a.ip == "selftest":
        srv = socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(2); fake_slave(vec, srv)
        c = Client("127.0.0.1", srv.getsockname()[1], 1)
    else:
        c = Client(a.ip, a.port, a.unit)
    run(c, vec)
    print("KẾT QUẢ:", "OK" if not fails else f"{fails} FAIL"); sys.exit(1 if fails else 0)

if __name__ == "__main__": main()