#!/usr/bin/env python3
"""
em2m_sim.py - Gia lap dong ho 1 pha SELEC EM2M-1P (Modbus RTU slave) va log
chi tiet moi khung board gui.

Dat o: simple_plc\test\em2m_sim.py
Chay : python test\em2m_sim.py COM35 --baudrate 9600 --slave 1
Can  : pip install pyserial

Map thanh ghi (wire 0-based, theo script tham chieu cua nguoi dung):
  14..15 P (W)   16..17 Q (VAr)   18..19 S (VA)   20..21 U (V)   22..23 I (A)
  float32, mac dinh word-swapped (CDAB): thanh ghi dau = word THAP.
Ho tro FC03 va FC04 (cung map). Ngoai vung -> exception 02.

Tuy chon kiem tra board:
  --delay-ms N     tre phan hoi N ms (thu Timeout 200 ms cua MB_READ)
  --drop-every N   bo qua (khong tra loi) 1 trong moi N yeu cau
  --order abcd     doi thu tu word
  --static         giu gia tri co dinh (P=100,Q=50,S=112,U=230,I=10)
"""
import argparse
import random
import struct
import sys
import time
from datetime import datetime

import serial


def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def hexs(b: bytes) -> str:
    return " ".join(f"{x:02X}" for x in b)


def ts() -> str:
    return datetime.now().strftime("%H:%M:%S.%f")[:-3]


def log(msg: str):
    print(f"[{ts()}] {msg}", flush=True)


FC_NAMES = {1: "Read Coils", 2: "Read Discrete", 3: "Read Holding",
            4: "Read Input", 5: "Write Coil", 6: "Write Reg",
            15: "Write Coils", 16: "Write Regs"}

BASE = 14
NAMES = ["P(W)", "Q(VAr)", "S(VA)", "U(V)", "I(A)"]


class Meter:
    def __init__(self, order, static):
        self.order = order
        self.static = static
        self.vals = [100.0, 50.0, 112.0, 230.0, 10.0]

    def step(self):
        if self.static:
            return
        u = 230.0 + random.uniform(-2, 2)
        i = max(0.1, self.vals[4] + random.uniform(-0.3, 0.3))
        s = u * i
        pf = random.uniform(0.85, 0.95)
        p = s * pf
        q = (max(s * s - p * p, 0)) ** 0.5
        self.vals = [p, q, s, u, i]

    def regs(self):
        out = []
        for v in self.vals:
            hi, lo = struct.unpack(">HH", struct.pack(">f", v))
            out += [lo, hi] if self.order == "cdab" else [hi, lo]
        return out  # 10 thanh ghi, dia chi 14..23

    def get(self, start, qty):
        if qty < 1 or qty > 125:
            return None, 3
        if start < BASE or start + qty > BASE + 10:
            return None, 2
        r = self.regs()
        return r[start - BASE:start - BASE + qty], 0


def decode_floats(regs, start, order):
    s = []
    for k in range(0, len(regs) - 1, 2):
        a = start + k
        if a < BASE or (a - BASE) % 2:
            continue
        w0, w1 = regs[k], regs[k + 1]
        hi, lo = (w1, w0) if order == "cdab" else (w0, w1)
        v = struct.unpack(">f", struct.pack(">HH", hi, lo))[0]
        idx = (a - BASE) // 2
        s.append(f"{NAMES[idx]}={v:.3f}")
    return ", ".join(s)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("--baudrate", type=int, default=9600)
    ap.add_argument("--slave", type=int, default=1)
    ap.add_argument("--order", choices=["cdab", "abcd"], default="cdab")
    ap.add_argument("--delay-ms", type=float, default=0.0)
    ap.add_argument("--drop-every", type=int, default=0)
    ap.add_argument("--gap-ms", type=float, default=10.0,
                    help="khoang lang ket thuc khung (mac dinh 10 ms)")
    ap.add_argument("--static", action="store_true")
    a = ap.parse_args()

    ser = serial.Serial(a.port, a.baudrate, bytesize=8, parity="N",
                        stopbits=1, timeout=0.001)
    m = Meter(a.order, a.static)
    log(f"EM2M SIM @ {a.port} {a.baudrate} 8N1 slave={a.slave} "
        f"order={a.order.upper()} delay={a.delay_ms}ms "
        f"drop_every={a.drop_every} static={a.static}")
    log(f"Map: wire {BASE}..{BASE+9} = P,Q,S,U,I float32 "
        f"({'word THAP truoc' if a.order == 'cdab' else 'word CAO truoc'})")
    log("Cho khung tu board... (Ctrl+C de dung)")

    buf = bytearray()
    last_rx = 0.0
    last_req_t = None
    n_req = n_ok = n_bad = n_other = n_drop = 0
    gap = a.gap_ms / 1000.0

    try:
        while True:
            d = ser.read(256)
            now = time.perf_counter()
            if d:
                if not buf:
                    first_t = now
                buf += d
                last_rx = now
                continue
            if not buf or now - last_rx < gap:
                continue

            frame = bytes(buf)
            buf.clear()
            rx_end = last_rx
            dt = "" if last_req_t is None else \
                f" (cach khung truoc {(first_t - last_req_t)*1000:.0f} ms)"
            last_req_t = first_t
            log(f"RX {len(frame):2d} B: {hexs(frame)}{dt}")

            if len(frame) < 4:
                n_bad += 1
                log("   -> khung qua ngan, bo qua")
                continue
            if crc16(frame[:-2]) != (frame[-2] | frame[-1] << 8):
                n_bad += 1
                exp = crc16(frame[:-2])
                log(f"   -> CRC SAI (nhan {frame[-2]:02X} {frame[-1]:02X}, "
                    f"dung {exp & 0xFF:02X} {exp >> 8:02X}) - khung rac/"
                    f"bi cat/va cham")
                continue

            sl, fc = frame[0], frame[1]
            name = FC_NAMES.get(fc, "?")
            if sl != a.slave:
                n_other += 1
                log(f"   -> slave={sl} != {a.slave}, bo qua (FC{fc:02d} {name})")
                continue
            n_req += 1

            if fc in (3, 4) and len(frame) == 8:
                start, qty = struct.unpack(">HH", frame[2:6])
                log(f"   -> Yeu cau #{n_req}: slave={sl} FC{fc:02d} {name} "
                    f"start={start} (Modicon {(30001 if fc == 4 else 40001) + start}) "
                    f"qty={qty}  CRC OK")
                if a.drop_every and n_req % a.drop_every == 0:
                    n_drop += 1
                    log(f"   <- CO TINH KHONG TRA LOI (drop #{n_drop})")
                    continue
                m.step()
                regs, exc = m.get(start, qty)
                if exc:
                    resp = bytes([sl, fc | 0x80, exc])
                    why = {2: "dia chi ngoai vung", 3: "qty khong hop le"}[exc]
                    log(f"   <- Exception {exc:02d} ({why})")
                else:
                    resp = bytes([sl, fc, qty * 2]) + b"".join(
                        struct.pack(">H", r) for r in regs)
                    log("   <- Gia tri: " + decode_floats(regs, start, a.order))
                resp += struct.pack("<H", crc16(resp))
                if a.delay_ms:
                    time.sleep(a.delay_ms / 1000.0)
                ser.write(resp)
                ser.flush()
                lat = (time.perf_counter() - rx_end) * 1000
                n_ok += 1
                log(f"TX {len(resp):2d} B: {hexs(resp)}  "
                    f"(tre {lat:.1f} ms tu byte cuoi cua yeu cau)")
            else:
                log(f"   -> FC{fc:02d} {name} len={len(frame)}: sim khong ho "
                    f"tro, tra exception 01")
                resp = bytes([sl, fc | 0x80, 1])
                resp += struct.pack("<H", crc16(resp))
                ser.write(resp)
                ser.flush()
                log(f"TX {len(resp):2d} B: {hexs(resp)}")
    except KeyboardInterrupt:
        pass
    finally:
        log(f"TONG KET: yeu cau dung slave={n_req}, da tra loi={n_ok}, "
            f"CRC/khung loi={n_bad}, slave khac={n_other}, bo qua co y={n_drop}")
        ser.close()


if __name__ == "__main__":
    sys.exit(main())