import serial
import struct
import sys
import time

# Doc truc tiep gia tri tag tren board (FC03 @ 0x0900 + idx*2) va tag ma khoi MQTT telemetry 0 dang tro toi.
# Chay:  python read_vreg_tags.py COM14        (USB-CDC cua board, unit 1)
# Neu MB_READ dung, VREG0..VREG3 (tag 40..43) phai la P,Q,S,U (so thuc, tuong doi on dinh theo thoi gian).

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM14"
BAUD = 115200
UNIT = 1
TIMEOUT = 1.5
REG_TAGS = 0x0900
FIRST_VREG = 40      # DI4 + DO4 + AI0 + VFLAG32 -> VREG0 = tag 40 (bang so lieu doc tu pin cua ban)


def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def fc03(ser, addr, qty):
    req = bytearray([UNIT, 0x03, addr >> 8, addr & 0xFF, qty >> 8, qty & 0xFF])
    c = crc16(req)
    req += bytes([c & 0xFF, c >> 8])
    ser.reset_input_buffer()
    ser.write(req)
    ser.flush()
    need = 5 + qty * 2
    rx = bytearray()
    t0 = time.monotonic()
    while len(rx) < need and time.monotonic() - t0 < TIMEOUT:
        rx += ser.read(need - len(rx))
    if len(rx) < need:
        raise TimeoutError(f"timeout {len(rx)}/{need}")
    if rx[1] & 0x80:
        raise RuntimeError(f"exception 0x{rx[2]:02X}")
    if crc16(rx[:-2]) != (rx[-2] | rx[-1] << 8):
        raise ValueError("CRC error")
    return [(rx[3 + i * 2] << 8) | rx[4 + i * 2] for i in range(qty)]


def as_float(hi, lo):
    return struct.unpack(">f", struct.pack(">HH", hi, lo))[0]


with serial.Serial(PORT, BAUD, timeout=0.2) as ser:
    blk = fc03(ser, 0x0C00, 16)
    n = blk[6]
    tags = blk[7:7 + 8]
    print(f"MQTT telemetry block 0: flags=0x{blk[0]:04X} tag_count={n}")
    print("  bound tag indices:", [t for t in tags[:n]], "(VREG0 = tag", FIRST_VREG, ")")
    topic = bytes(b for r in fc03(ser, 0x0C10, 16) for b in (r >> 8, r & 0xFF)).split(b"\0")[0]
    print("  topic:", topic.decode("ascii", "replace"))

    print("\nGia tri tag (5 lan, moi 1 giay):")
    for k in range(5):
        row = []
        for idx in range(FIRST_VREG, FIRST_VREG + 5):
            hi, lo = fc03(ser, REG_TAGS + idx * 2, 2)
            row.append(f"VREG{idx - FIRST_VREG}=0x{hi:04X}{lo:04X}({as_float(hi, lo):.6g})")
        print("  " + "  ".join(row))
        time.sleep(1.0)