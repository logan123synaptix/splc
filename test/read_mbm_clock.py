import serial
import sys
import time

# Doc nguoc cau hinh MB_READ dang CHAY tren board (FC03), de biet Deploy da vao chua.
# Chay:  python read_mbm_block.py COM14        (USB-CDC cua board, unit 1)

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM14"
BAUD = 115200
UNIT = 1
TIMEOUT = 1.5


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
        raise TimeoutError(f"timeout {len(rx)}/{need} bytes: {rx.hex(' ')}")
    if rx[1] & 0x80:
        raise RuntimeError(f"exception 0x{rx[2]:02X}")
    if crc16(rx[:-2]) != (rx[-2] | rx[-1] << 8):
        raise ValueError("CRC error")
    return [(rx[3 + i * 2] << 8) | rx[4 + i * 2] for i in range(qty)]


with serial.Serial(PORT, BAUD, timeout=0.2) as ser:
    b = fc03(ser, 0x1000, 32)            # block 0: header + pin 0 + pin 1 (32 regs)
    print("MB_READ block 0 @0x1000 (running):")
    print(f"  +0  flags            = 0x{b[0]:04X}   (bit0 = enabled; bits4..7 = port)")
    print(f"  +1  FC<<8 | slave    = 0x{b[1]:04X}   (mong doi 0x0401)")
    print(f"  +2  start address    = {b[2]}   (mong doi 14)")
    print(f"  +3  reg count        = {b[3]}   (mong doi 10)")
    print(f"  +4..5 poll interval  = {(b[4] << 16) | b[5]} ms")
    print(f"  +6..7 timeout        = {(b[6] << 16) | b[7]} ms")
    print(f"  +8  valid tag        = 0x{b[8]:04X}   (0xFFFF = khong noi)")
    print(f"  +9  error tag        = 0x{b[9]:04X}")
    print(f"  +10 err_code tag     = 0x{b[10]:04X}")
    print(f"  +11 pin count        = {b[11]}   (mong doi 4)")
    for i in range(2):
        p = b[16 + 12 * i: 28 + 12 * i]
        print(f"  pin {i}: tag={p[0]} offset={p[1]} type={p[2]} endian={p[3]} (mong doi type 6, endian 1)")

    print("\nBang cong RS-485 @0x1400 (cong 1):")
    r = fc03(ser, 0x1400, 16)
    print(f"  +0 enabled|port = 0x{r[0]:04X}   (mong doi 0x01xx)")
    print(f"  +1..2 baud      = {(r[1] << 16) | r[2]}   (mong doi 9600)")
    print(f"  +3 parity       = {r[3]}   (0 = None)")
    print(f"  +4 data|stop    = 0x{r[4]:04X}   (mong doi 0x0801)")
    print(f"  +14 role        = {r[14]}   (0 = Master)")