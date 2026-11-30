#!/usr/bin/env python3
r"""
bus_sniffer.py - Nghe thu dong Modbus RTU tren bus RS-485 (dongle noi song
song A/B voi board va dong ho THAT). Khong gui gi len bus.

Dat o: simple_plc\test\bus_sniffer.py
Chay : python test\bus_sniffer.py COM35 --baudrate 9600 --parity N
       (thu lan luot --parity E, --parity O, --stopbits 2 neu khung ra rac)
Can  : pip install pyserial

Luu y do chinh xac thoi gian: dongle USB co do tre (thuong 1-16 ms), nen thoi
gian chi mang tinh tham khao, KHONG chung minh duoc phan hoi nhanh duoi vai ms.
Gia tri cua script nam o NOI DUNG byte (rac, thieu byte, parity sai).
"""
import argparse
import struct
import sys
import time

import serial


def crc16(d):
    c = 0xFFFF
    for b in d:
        c ^= b
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c


def crc_ok(f):
    return len(f) >= 4 and crc16(f[:-2]) == (f[-2] | f[-1] << 8)


def hx(b):
    return " ".join(f"{x:02X}" for x in b)


def parse(buf):
    """Tra ve (loai, do dai) neu buf bat dau bang khung hop le, nguoc lai None."""
    n = len(buf)
    if n >= 8 and buf[1] in (1, 2, 3, 4) and crc_ok(buf[:8]):
        return "REQ", 8
    if n >= 3 and buf[1] in (1, 2, 3, 4):
        L = 5 + buf[2]
        if n >= L and crc_ok(buf[:L]):
            return "RSP", L
    if n >= 5 and buf[1] & 0x80 and crc_ok(buf[:5]):
        return "EXC", 5
    return None


def floats(data):
    out = []
    for i in range(0, len(data) - 3, 4):
        w0, w1 = struct.unpack(">HH", data[i:i + 4])
        cdab = struct.unpack(">f", struct.pack(">HH", w1, w0))[0]
        abcd = struct.unpack(">f", struct.pack(">HH", w0, w1))[0]
        out.append(f"[{i//4}] CDAB={cdab:.3f} ABCD={abcd:.3f}")
    return "  ".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("port")
    ap.add_argument("--baudrate", type=int, default=9600)
    ap.add_argument("--parity", choices=["N", "E", "O"], default="N")
    ap.add_argument("--stopbits", type=int, choices=[1, 2], default=1)
    ap.add_argument("--gap-ms", type=float, default=8.0)
    a = ap.parse_args()

    ser = serial.Serial(a.port, a.baudrate, 8, a.parity, a.stopbits,
                        timeout=0.001)
    print(f"Sniffer {a.port} {a.baudrate} 8{a.parity}{a.stopbits} "
          f"(Ctrl+C de dung)", flush=True)

    t0 = time.perf_counter()
    buf = bytearray()
    t_first = t_last = 0.0
    last_req_end = None
    last_req_qty = None
    cnt = {"REQ": 0, "RSP": 0, "EXC": 0, "JUNK": 0}
    gap = a.gap_ms / 1000.0

    def stamp(t):
        return f"{(t - t0):9.3f}s"

    try:
        while True:
            d = ser.read(256)
            now = time.perf_counter()
            if d:
                if not buf:
                    t_first = now
                buf += d
                t_last = now
            # cat cac khung hop le o dau buffer
            while buf:
                p = parse(bytes(buf))
                if not p:
                    break
                kind, L = p
                f = bytes(buf[:L])
                del buf[:L]
                cnt[kind] += 1
                if kind == "REQ":
                    q = struct.unpack(">HH", f[2:6])
                    last_req_end = t_last
                    last_req_qty = q[1]
                    print(f"{stamp(t_first)} REQ  slave={f[0]} FC{f[1]:02d} "
                          f"start={q[0]} qty={q[1]} | {hx(f)}")
                elif kind == "RSP":
                    lat = "" if last_req_end is None else \
                        f" (sau REQ ~{(t_first-last_req_end)*1000:.0f} ms)"
                    exp = ""
                    if last_req_qty is not None and f[2] != 2 * last_req_qty:
                        exp = (f"  !! bytecount={f[2]} khac 2*qty="
                               f"{2*last_req_qty}")
                    print(f"{stamp(t_first)} RSP  slave={f[0]} FC{f[1]:02d} "
                          f"{f[2]} byte data{lat}{exp}\n"
                          f"           {hx(f)}\n"
                          f"           {floats(f[3:-2])}")
                else:
                    print(f"{stamp(t_first)} EXC  slave={f[0]} "
                          f"FC{f[1]&0x7F:02d} ma={f[2]:02d} | {hx(f)}")
                if buf:
                    t_first = now
            # du lieu khong khop khung nao va bus da lang
            if buf and now - t_last >= gap:
                raw = bytes(buf)
                buf.clear()
                cnt["JUNK"] += 1
                print(f"{stamp(t_first)} JUNK {len(raw)} byte: {hx(raw)}")
                for k in range(1, len(raw)):
                    p = parse(raw[k:])
                    if p:
                        print(f"           -> co khung {p[0]} hop le SAU "
                              f"{k} byte rac dau: {hx(raw[:k])}")
                        break
                else:
                    print("           -> khong co khung hop le (kiem tra "
                          "parity/stop bit/baud, hoac khung bi cat)")
    except KeyboardInterrupt:
        pass
    finally:
        print(f"\nTONG KET: REQ={cnt['REQ']} RSP={cnt['RSP']} "
              f"EXC={cnt['EXC']} JUNK={cnt['JUNK']}")
        ser.close()


if __name__ == "__main__":
    sys.exit(main())