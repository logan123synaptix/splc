#!/usr/bin/env python3
"""Gia lap App cho SPLC Secure Transport (FC 0x64) de tim loi ket noi.

Cac lenh:
  rtu COM7        noi qua cong COM (USB-CDC / RS-485), khung Modbus RTU
  tcp 192.168.1.50  noi qua Modbus TCP (cong 502)
  block file.bin  kiem khoi bao mat 256 B doc tu Flash (khong can noi board)
  selftest        chay thu client voi MCU gia lap trong may (khong can board)

Doc va dem du lieu theo splc_secure_wire.h, plc_secure_handshake.c, plc_secure_kdf.c,
plc_secure_frame.c, plc_secure_link.c (splc d9c0e03). Chua chay tren board that.
"""
import argparse
import hashlib
import hmac
import os
import re
import socket
import struct
import sys
import time
import zlib

from cryptography.exceptions import InvalidSignature, InvalidTag
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import (
    Prehashed, decode_dss_signature, encode_dss_signature)
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

FC_SECURE = 0x64
SUB_HS_REQ, SUB_HS_RSP, SUB_DATA, SUB_CERT = 0x01, 0x02, 0x03, 0x04
CURVE = ec.SECP256R1()


# ---------------------------------------------------------------- tien ich
def crc16(data):
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def pub_to_xy(pub):
    n = pub.public_numbers()
    return n.x.to_bytes(32, "big") + n.y.to_bytes(32, "big")


def pub_from_xy(xy):
    return ec.EllipticCurvePublicNumbers(
        int.from_bytes(xy[:32], "big"), int.from_bytes(xy[32:], "big"), CURVE).public_key()


def verify_rs(pub, digest, rs):
    r, s = int.from_bytes(rs[:32], "big"), int.from_bytes(rs[32:], "big")
    try:
        pub.verify(encode_dss_signature(r, s), digest, ec.ECDSA(Prehashed(hashes.SHA256())))
        return True
    except InvalidSignature:
        return False


def sign_rs(priv, digest):
    r, s = decode_dss_signature(priv.sign(digest, ec.ECDSA(Prehashed(hashes.SHA256()))))
    return r.to_bytes(32, "big") + s.to_bytes(32, "big")


def sha256(b):
    return hashlib.sha256(b).digest()


def read_secret(path):
    """Lay 32 byte tu SPLC_DEV_VENDOR_SECRET_INIT { ... } hoac Keys/dev_keys.h (macro cung ten)."""
    text = open(path, encoding="utf-8", errors="replace").read()
    m = re.search(r"VENDOR_SECRET[A-Z_]*\s*(\{.*?\})", text, re.S)
    if not m:
        sys.exit("Khong tim thay macro *VENDOR_SECRET* trong " + path)
    vals = [int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{1,2})", m.group(1))]
    if len(vals) != 32:
        sys.exit("Vendor secret trong %s co %d byte, can 32" % (path, len(vals)))
    return bytes(vals)


def uid_from_args(a):
    if getattr(a, "uid_words", None):
        w = [int(x, 16) for x in a.uid_words.split(",")]
        return struct.pack("<III", *w)          # bo nho little-endian: dung thu tu firmware doc
    if getattr(a, "uid_hex", None):
        return bytes.fromhex(a.uid_hex)
    return None


# ---------------------------------------------------------------- khung Modbus
def build_frame(framing, unit, sub, payload, tid=1):
    if framing == "rtu":
        body = bytes([unit, FC_SECURE, sub]) + payload
        return body + struct.pack("<H", crc16(body))
    pdu = bytes([FC_SECURE, sub]) + payload
    return struct.pack(">HHHB", tid, 0, len(pdu) + 1, unit) + pdu


def parse_frame(framing, f):
    """Tra ve (sub, payload) hoac chuoi mo ta loi."""
    if framing == "rtu":
        if len(f) < 5:
            return "khung qua ngan (%d byte)" % len(f)
        if crc16(f[:-2]) != struct.unpack("<H", f[-2:])[0]:
            return "sai CRC16 (nhan %d byte)" % len(f)
        if f[1] != FC_SECURE:
            return "ma chuc nang 0x%02X (loi Modbus?) %s" % (f[1], f.hex())
        return f[2], f[3:-2]
    if len(f) < 9:
        return "khung TCP qua ngan (%d byte)" % len(f)
    if f[7] != FC_SECURE:
        return "ma chuc nang 0x%02X %s" % (f[7], f.hex())
    return f[8], f[9:]


class SerialLink:
    framing = "rtu"

    def __init__(self, port, baud, timeout):
        import serial
        self.s = serial.Serial(port, baud, timeout=0.04)
        self.timeout = timeout

    def txrx(self, frame):
        self.s.reset_input_buffer()
        self.s.write(frame)
        end, buf, last = time.time() + self.timeout, b"", None
        while time.time() < end:
            chunk = self.s.read(256)
            if chunk:
                buf += chunk
                last = time.time()
            elif last is not None and time.time() - last > 0.04:
                break
        return buf


class TcpLink:
    framing = "tcp"

    def __init__(self, host, port, timeout):
        self.s = socket.create_connection((host, port), timeout=3)
        self.timeout = timeout

    def txrx(self, frame):
        self.s.sendall(frame)
        self.s.settimeout(self.timeout)
        buf = b""
        try:
            while len(buf) < 6:
                c = self.s.recv(512)
                if not c:
                    return buf
                buf += c
            total = 6 + struct.unpack(">H", buf[4:6])[0]
            while len(buf) < total:
                c = self.s.recv(512)
                if not c:
                    break
                buf += c
        except socket.timeout:
            pass
        return buf


# ---------------------------------------------------------------- App gia lap
class AppSim:
    def __init__(self, link, unit, secret, root_pub=None, uid=None, verbose=False, getcert_payload=b""):
        self.link, self.unit, self.secret = link, unit, secret
        self.getcert_payload = getcert_payload
        self.root_pub, self.uid, self.verbose = root_pub, uid, verbose
        self.tid = 0
        self.cert = None

    def xact(self, sub, payload):
        self.tid += 1
        out = build_frame(self.link.framing, self.unit, sub, payload, self.tid)
        if self.verbose:
            print("  >>", out.hex())
        rx = self.link.txrx(out)
        if self.verbose:
            print("  <<", rx.hex() if rx else "(khong co gi)")
        if not rx:
            return None
        return parse_frame(self.link.framing, rx)

    # -- buoc 1
    def get_cert(self):
        print("[1] GetCert (SubFC 0x04), payload %d byte%s" % (len(self.getcert_payload),
              (" = " + self.getcert_payload.hex()) if self.getcert_payload else " (ICD muc 6, khung RTU 5 B)"))
        r = self.xact(SUB_CERT, self.getcert_payload)
        if r is None:
            print("    KHONG TRA LOI. Firmware bo im khi: policy REFUSE (khoi bao mat hong), unit_id sai,")
            print("    khung sai (RTU/TCP), hoac board chua nap khoi hop le (hs == NULL).")
            if self.getcert_payload:
                print("    Payload GetCert khac 0 B: firmware (plc_secure_link.c, plen != 0) bo im. App that gui 0200.")
            return False
        if isinstance(r, str):
            print("    Tra loi loi:", r)
            return False
        sub, p = r
        if sub != SUB_CERT or len(p) != 144:
            print("    Tra loi la la: sub=0x%02X, %d byte (can 0x04, 144 byte)" % (sub, len(p)))
            return False
        uid, hw, flags = p[:12], *struct.unpack("<HH", p[12:16])
        self.cert = p
        print("    uid(thu tu bo nho) =", uid.hex(), " hw_revision =", hw, " flags = 0x%04X" % flags)
        if self.uid is not None:
            print("    UID cert khop UID chip:", "CO" if uid == self.uid else "KHONG (cert gan sai chip)")
        if self.root_pub:
            ok = verify_rs(self.root_pub, sha256(p[:80]), p[80:144])
            print("    Chu ky Root CA tren cert:", "HOP LE" if ok else
                  "SAI -> App se tu choi cert; Root CA nap khoi khac Root CA cua App")
        return True

    # -- buoc 2
    def handshake(self):
        print("[2] Bat tay (SubFC 0x01)")
        eph = ec.generate_private_key(CURVE)
        app_pub = pub_to_xy(eph.public_key())
        salt = os.urandom(16)
        token = hmac.new(self.secret, salt + app_pub, hashlib.sha256).digest()[:8]
        req = b"\x53\x48\x02\x00" + app_pub + salt + token
        assert len(req) == 92
        r = self.xact(SUB_HS_REQ, req)
        if r is None:
            print("    KHONG TRA LOI (bo im). Nguyen nhan co the:")
            print("      - vendor_secret khac nhau (firmware phai duoc BUILD LAI va NAP LAI sau khi doi)")
            print("      - dang bi khoa 5 s (3 lan sai trong 10 s): cho 6 s roi thu lai")
            print("      - khung/unit_id sai, hoac khoi bao mat o trang thai REFUSE")
            return None
        if isinstance(r, str):
            print("    Tra loi loi:", r)
            return None
        sub, p = r
        if sub != SUB_HS_RSP or len(p) != 148:
            print("    Tra loi la la: sub=0x%02X, %d byte (can 0x02, 148 byte)" % (sub, len(p)))
            return None
        magic, status, hw = p[:2], p[2], p[3]
        mcu_pub, mcu_salt, sig = p[4:68], p[68:84], p[84:148]
        print("    magic=%s status=0x%02X hw=%d" % (magic.hex(), status, hw))
        if magic != b"\x53\x53" or status != 0:
            print("    Phan hoi khong hop le (magic/status)")
            return None
        # chung minh MCU so huu device_privkey
        pubkey_xy = self.cert[16:80] if self.cert else None
        msg = salt + mcu_salt + mcu_pub + app_pub + b"\x00\x02"
        assert len(msg) == 162
        if pubkey_xy:
            ok = verify_rs(pub_from_xy(pubkey_xy), sha256(msg), sig)
            print("    Chu ky thach thuc cua MCU:", "HOP LE" if ok else
                  "SAI -> device_privkey khong khop device_pubkey trong cert")
        try:
            shared = eph.exchange(ec.ECDH(), pub_from_xy(mcu_pub))
        except ValueError:
            print("    mcu_pub khong phai diem tren duong cong")
            return None
        okm = HKDF(hashes.SHA256(), 68, salt + mcu_salt, b"SPLC-SEC-V2-SESSION").derive(shared)
        self.k_tx, self.k_rx, self.sid = okm[:32], okm[32:64], okm[64:68]
        self.tx_ctr = 0
        print("    Bat tay XONG. session_id =", self.sid.hex())
        return True

    # -- buoc 3
    def secure_read(self, addr=0x0A08, qty=2):
        print("[3] Doc ma hoa FC03 addr=0x%04X qty=%d (SubFC 0x03)" % (addr, qty))
        inner = bytes([self.unit, 3]) + struct.pack(">HH", addr, qty)
        inner += struct.pack("<H", crc16(inner))
        hdr = struct.pack("<HH", 0x5853, len(inner)) + self.sid + struct.pack("<Q", self.tx_ctr)
        nonce = self.sid + struct.pack("<Q", self.tx_ctr)
        self.tx_ctr += 1
        frame = hdr + ChaCha20Poly1305(self.k_tx).encrypt(nonce, inner, hdr)
        r = self.xact(SUB_DATA, frame)
        if r is None:
            print("    KHONG TRA LOI: sai tag/replay/khong co phien (firmware bo im).")
            return False
        if isinstance(r, str):
            print("    Tra loi loi:", r)
            return False
        sub, p = r
        if sub != SUB_DATA or len(p) < 33:
            print("    Tra loi la la: sub=0x%02X, %d byte" % (sub, len(p)))
            return False
        h, body = p[:16], p[16:]
        ctr = struct.unpack("<Q", h[8:16])[0]
        try:
            plain = ChaCha20Poly1305(self.k_rx).decrypt(self.sid + struct.pack("<Q", ctr), body, h)
        except InvalidTag:
            print("    Tag cua MCU sai (khoa khong khop)")
            return False
        ok = crc16(plain[:-2]) == struct.unpack("<H", plain[-2:])[0]
        print("    Giai ma duoc:", plain.hex(), "CRC noi khung:", "dung" if ok else "sai")
        return True

    def run(self):
        if not self.get_cert():
            return False
        if self.handshake() is None:
            return False
        return self.secure_read()


# ---------------------------------------------------------------- kiem khoi 256 B
def check_block(path, root_pub, uid):
    b = open(path, "rb").read()
    print("Khoi:", path, "(%d byte)" % len(b))
    if len(b) < 256:
        print("  Thieu byte: can 256")
        return False
    b = b[:256]
    ok = True

    def rep(cond, text):
        nonlocal ok
        print("  [%s] %s" % ("OK " if cond else "LOI", text))
        ok &= bool(cond)

    if b == b"\xff" * 256:
        print("  Khoi TRONG (0xFF): firmware chay che do OPEN, chua nap.")
        return False
    rep(struct.unpack("<I", b[:4])[0] == 0x53504C43, "magic 'SPLC' (43 4C 50 53 o offset 0)")
    crc_calc, crc_blk = zlib.crc32(b[:0xFC]) & 0xFFFFFFFF, struct.unpack("<I", b[0xFC:])[0]
    rep(crc_calc == crc_blk, "CRC-32 0x%08X (tinh) vs 0x%08X (luu, LE o 0xFC)" % (crc_calc, crc_blk))
    print("      strict =", b[4], "(firmware: khac 0 = STRICT)")
    cert = b[0x28:0xB8]
    if uid is not None:
        rep(cert[:12] == uid, "UID trong cert = UID chip (%s vs %s)" % (cert[:12].hex(), uid.hex()))
    else:
        print("      UID cert:", cert[:12].hex(), "(chua co --uid-words de so)")
    try:
        priv = ec.derive_private_key(int.from_bytes(b[8:0x28], "big"), CURVE)
        rep(pub_to_xy(priv.public_key()) == cert[16:80], "device_privkey sinh ra dung device_pubkey trong cert")
    except ValueError:
        rep(False, "device_privkey khong hop le")
    if root_pub:
        rep(verify_rs(root_pub, sha256(cert[:80]), cert[80:144]), "chu ky Root CA tren cert")
    rep(b[0xB8:0xFC] == b"\xff" * 68, "vung dem 0xB8..0xFB = 0xFF")
    print("KET LUON:", "khoi hop le theo kiem tra cua firmware" if ok else "khoi co loi, xem dong LOI")
    return ok


# ---------------------------------------------------------------- MCU gia lap (selftest)
class MockLink:
    """Cai dat lai phia firmware theo ma C, chi de thu client. Khong chung minh khop firmware that."""
    framing = "rtu"

    def __init__(self, secret, unit=1):
        self.secret, self.unit = secret, unit
        self.root = ec.generate_private_key(CURVE)
        self.dev = ec.generate_private_key(CURVE)
        c = bytes(range(12)) + struct.pack("<HH", 7, 0) + pub_to_xy(self.dev.public_key())
        self.cert = c + sign_rs(self.root, sha256(c))
        self.sess = None

    def txrx(self, frame):
        r = parse_frame("rtu", frame)
        if isinstance(r, str) or frame[0] != self.unit:
            return b""
        sub, p = r
        if sub == SUB_CERT:
            if p:   # firmware that: plen != 0 -> drop
                return b""
            return build_frame("rtu", self.unit, SUB_CERT, self.cert)
        if sub == SUB_HS_REQ:
            if len(p) != 92 or p[:4] != b"\x53\x48\x02\x00":
                return b""
            pub, salt, tok = p[4:68], p[68:84], p[84:92]
            want = hmac.new(self.secret, salt + pub, hashlib.sha256).digest()[:8]
            if not hmac.compare_digest(want, tok):
                return b""
            eph = ec.generate_private_key(CURVE)
            mpub, msalt = pub_to_xy(eph.public_key()), os.urandom(16)
            okm = HKDF(hashes.SHA256(), 68, salt + msalt, b"SPLC-SEC-V2-SESSION").derive(
                eph.exchange(ec.ECDH(), pub_from_xy(pub)))
            self.sess = [okm[:32], okm[32:64], okm[64:68], 0, 0]
            sig = sign_rs(self.dev, sha256(salt + msalt + mpub + pub + b"\x00\x02"))
            return build_frame("rtu", self.unit, SUB_HS_RSP, b"\x53\x53\x00\x07" + mpub + msalt + sig)
        if sub == SUB_DATA and self.sess:
            ka, km, sid, rx_exp, tx = self.sess
            h, body = p[:16], p[16:]
            ctr = struct.unpack("<Q", h[8:16])[0]
            try:
                plain = ChaCha20Poly1305(ka).decrypt(sid + struct.pack("<Q", ctr), body, h)
            except InvalidTag:
                return b""
            rep = bytes([self.unit, 3, 4, 0x00, 0x01, 0x0F, 0xB3])
            rep += struct.pack("<H", crc16(rep))
            hh = struct.pack("<HH", 0x5853, len(rep)) + sid + struct.pack("<Q", tx)
            self.sess[4] += 1
            return build_frame("rtu", self.unit, SUB_DATA,
                               hh + ChaCha20Poly1305(km).encrypt(sid + struct.pack("<Q", tx), rep, hh))
        return b""


def selftest():
    secret = os.urandom(32)
    mock = MockLink(secret)
    good = AppSim(mock, 1, secret, root_pub=mock.root.public_key(), uid=bytes(range(12)))
    print("== Thu 1: dung vendor_secret ==")
    r1 = good.run()
    print("\n== Thu 2: sai vendor_secret (ky vong: bo im) ==")
    bad = AppSim(MockLink(secret), 1, os.urandom(32))
    bad.cert = None
    r2 = bad.handshake()
    print("\nSELFTEST:", "DAT" if (r1 and r2 is None) else "KHONG DAT")


# ---------------------------------------------------------------- main
def main():
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--keys-h", help="splc_dev_keys.h hoac Keys/dev_keys.h (lay vendor secret)")
    common.add_argument("--root-pub", help="dev_root_ca_pub.pem (kiem chu ky cert)")
    common.add_argument("--unit", type=int, default=1)
    common.add_argument("--timeout", type=float, default=2.5, help="giay, App cho 2500 ms")
    common.add_argument("--uid-words", help="3 word UID doc bang CLI, vi du 0x00000001,0x00000002,0x00000003")
    common.add_argument("--uid-hex", help="12 byte UID theo thu tu bo nho (24 ky tu hex)")
    common.add_argument("--getcert-payload", default="", help="hex, payload cua GetCert. App that gui 0200 (2 B); mac dinh rong (0 B)")
    common.add_argument("-v", "--verbose", action="store_true", help="in khung tho")

    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sp = ap.add_subparsers(dest="cmd", required=True)
    s = sp.add_parser("rtu", parents=[common])
    s.add_argument("port")
    s.add_argument("--baud", type=int, default=115200)
    t = sp.add_parser("tcp", parents=[common])
    t.add_argument("host")
    t.add_argument("--port", type=int, default=502)
    k = sp.add_parser("block", parents=[common])
    k.add_argument("file")
    sp.add_parser("selftest")
    a = ap.parse_args()

    if a.cmd == "selftest":
        return selftest()
    root = None
    if a.root_pub:
        root = serialization.load_pem_public_key(open(a.root_pub, "rb").read())
    uid = uid_from_args(a)
    if a.cmd == "block":
        return sys.exit(0 if check_block(a.file, root, uid) else 1)
    if not a.keys_h:
        sys.exit("Can --keys-h (file chua vendor secret)")
    secret = read_secret(a.keys_h)
    print("Vendor secret: 32 byte, SHA-256[:8] = %s  (so voi App, khong in khoa)" % sha256(secret)[:8].hex())
    link = SerialLink(a.port, a.baud, a.timeout) if a.cmd == "rtu" else TcpLink(a.host, a.port, a.timeout)
    sim = AppSim(link, a.unit, secret, root, uid, a.verbose, bytes.fromhex(a.getcert_payload))
    sys.exit(0 if sim.run() else 1)


if __name__ == "__main__":
    main()