#!/usr/bin/env python3
"""Chi DOC cac slot HTTP dang co tren board (khong ghi, khong commit). Dung de xem App da nap gi.

Chay (PowerShell, thu muc simple_plc):
  python .\\test\\http_dump.py COM14 --keys-h .\\simple_plc\\services\\plc_secure_service\\splc_dev_keys.h

In: WireProfile, capability, commit 0x38E1..0x38E5, va voi moi slot co ControlFlags khac 0:
cac thanh ghi tho 0..17, Url, CustomHeaders, Key va TagIndex cua Field 0.
"""
import argparse
import sys

import test_http_live as t


def regs_to_str(regs):
    b = bytearray()
    for r in regs:
        b += bytes([(r >> 8) & 0xFF, r & 0xFF])
    b = bytes(b).split(b"\0", 1)[0]
    return b.decode("ascii", "replace")


def read_all(c, addr, qty, chunk=40):
    out = []
    for i in range(0, qty, chunk):
        out += c.read(addr + i, min(chunk, qty - i))
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("target")
    ap.add_argument("--keys-h", dest="keys_h", required=True)
    ap.add_argument("--unit", type=int, default=1)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--port-tcp", type=int, default=502)
    ap.add_argument("--timeout", type=float, default=2.5)
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    c = t.open_secure(a)
    prof = c.read(t.ADDR_PROFILE, 1)[0]
    caps = c.read(t.ADDR_CAPS, 2)
    print("WireProfile=%d  capability=0x%08X" % (prof, (caps[0] << 16) | caps[1]))
    st = c.read(t.COMMIT + 1, 5)
    print("Commit: Status=%s loi=%s ActivePub=%d ActiveSub=%d ActiveHttp=%d"
          % (t.STATUS_NAMES.get(st[0], st[0]), t.ERR_NAMES.get(st[1], st[1]), st[2], st[3], st[4]))
    found = 0
    for k in range(16):
        base = t.slot_addr(k)
        flags = c.read(base, 1)[0]
        if flags in (0, t.NONE):
            continue
        found += 1
        r = read_all(c, base, 18)
        print("Slot %d (0x%04X): ControlFlags=0x%04X  Enabled=%d" % (k, base, r[0], r[0] & 1))
        print("    reg[0..17] = " + " ".join("%04X" % x for x in r))
        print("    Url     = %r" % regs_to_str(read_all(c, base + 32, 64)))
        print("    Headers = %r" % regs_to_str(read_all(c, base + 96, 64)))
        f = read_all(c, base + 224, 12)
        print("    Field0  Key=%r  TagIndex(reg 11)=0x%04X" % (regs_to_str(f[:8]), f[11]))
    if not found:
        print("Khong co slot nao co ControlFlags khac 0.")


if __name__ == "__main__":
    main()