#!/usr/bin/env python3
"""PC test of services/plc_secure/plc_secure_link.c (real code) with a fake transport, a fake Modbus
library and a fake App. Needs gcc (or CC), Python 3.8+ and the 'cryptography' package (App side AEAD only).
Run: python test/test_secure_link_host.py   -> TOTAL FAIL = 0 when everything passes."""
import hashlib, hmac, os, secrets, subprocess, sys, tempfile, threading

try:
    from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305
except ImportError:
    sys.exit("needs: pip install cryptography (App side of the test only)")

# ---- P-256 + HKDF: same independent App side as test_handshake_host.py ----
P = 0xffffffff00000001000000000000000000000000ffffffffffffffffffffffff
N = 0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551
G = (0x6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296,
     0x4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5)
def add(a, b):
    if a is None: return b
    if b is None: return a
    if a[0] == b[0] and (a[1] + b[1]) % P == 0: return None
    m = ((3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, P) if a == b else (b[1] - a[1]) * pow(b[0] - a[0], -1, P)) % P
    x = (m * m - a[0] - b[0]) % P
    return x, (m * (a[0] - x) - a[1]) % P
def mul(k, q):
    r = None
    while k:
        if k & 1: r = add(r, q)
        q, k = add(q, q), k >> 1
    return r
def b32(i): return i.to_bytes(32, "big")
def num(b): return int.from_bytes(b, "big")
def pub(d): return b"".join(map(b32, mul(d, G)))
def point(xy): return num(xy[:32]), num(xy[32:])
def verify(q_xy, msg, sig):
    r, s = num(sig[:32]), num(sig[32:])
    if not (0 < r < N and 0 < s < N): return False
    w = pow(s, -1, N)
    pt = add(mul(num(hashlib.sha256(msg).digest()) * w % N, G), mul(r * w % N, point(q_xy)))
    return pt is not None and pt[0] % N == r
def hkdf(ikm, salt, info, n):
    prk, t, out, i = hmac.new(salt, ikm, "sha256").digest(), b"", b"", 1
    while len(out) < n:
        t = hmac.new(prk, t + info + bytes([i]), "sha256").digest(); out, i = out + t, i + 1
    return out[:n]
def crc16(d):
    c = 0xFFFF
    for x in d:
        c ^= x
        for _ in range(8): c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c
def crc_add(d): return d + crc16(d).to_bytes(2, "little")

# ---- build ----
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
def lib(*p): return os.path.join(root, "simple_plc", *p)
src, hk, ecc = lib("services", "plc_secure"), lib("libs", "hkdf"), lib("libs", "micro_ecc")
poly, chacha = lib("libs", "poly1305_donna"), lib("libs", "chacha20")
defs = ["-DuECC_CONSTANT_TIME=1", "-DuECC_OPTIMIZATION_LEVEL=2"] + [
    f"-DuECC_SUPPORTS_{c}=0" for c in ("secp160r1", "secp192r1", "secp224r1", "secp256k1")]
inc = [x for d in (src, hk, ecc, poly, chacha, lib("components", "hash"), lib("components", "trng")) for x in ("-I", d)]
ours = [os.path.join(root, "test", f) for f in ("secure_link_host.c", "sx_hash_host.c")] + [
    os.path.join(src, f) for f in ("plc_secure_link.c", "plc_secure_handshake.c", "plc_secure_kdf.c",
                                  "plc_secure_aead.c", "plc_secure_frame.c")]
third = [os.path.join(hk, f) for f in ("hkdf.c", "hmac.c", "usha.c", "sha1.c", "sha224-256.c", "sha384-512.c")] + [
    os.path.join(ecc, "uECC.c"), os.path.join(poly, "poly1305-donna.c")]

fails = 0
def check(name, ok):
    global fails
    fails += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {name}", flush=True)

class Mcu:
    """The C harness. Each call returns the frames the device wrote to the transport."""
    def __init__(self, exe, kind, policy, vendor, d_dev, cert, unit=1):
        self.p = subprocess.Popen([exe, kind, str(unit), policy, vendor.hex(), b32(d_dev).hex(), cert.hex()],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    def _run(self, line):
        dog = threading.Timer(20, self.p.kill); dog.start()          # a stuck harness must never hang the test
        try:
            self.p.stdin.write(line + "\n"); self.p.stdin.flush()
            out = []
            while True:
                l = self.p.stdout.readline()
                if not l: raise RuntimeError("harness died or hung on: " + line[:60])
                l = l.strip()
                if l == "ok": return out
                out.append(l)
        finally:
            dog.cancel()
    def rx(self, now, data):
        assert data, "never send an empty rx"
        return [bytes.fromhex(l[4:]) for l in self._run(f"rx {now} {data.hex()}") if l.startswith("out ")]
    def at(self, now):
        return [bytes.fromhex(l[4:]) for l in self._run(f"at {now}") if l.startswith("out ")]
    def stats(self):
        v = next(l for l in self._run("stats") if l.startswith("stats")).split()[1:]
        return dict(zip(("plain", "secure", "hs", "dropped", "lost", "active"), map(int, v)))
    def end(self): self._run("end")
    def close(self): self.p.stdin.close(); self.p.wait(timeout=10)

INFO = b"SPLC-SEC-V2-SESSION"
UNIT = 1
def regs0(a, c): return b"".join(((a + i) * 3 & 0xFFFF).to_bytes(2, "big") for i in range(c))

def run(exe, kind, vendor, d_dev, cert):
    tcp = kind == "tcp"
    t = [1000]
    def step(): t[0] += 100; return t[0]                              # 100 ms apart: far more than the 5 ms gap
    mcu = Mcu(exe, kind, "open", vendor, d_dev, cert)
    st = {"tid": 0, "keys": None, "ctr": 0}

    def wrap(unit, fc, sub_payload):                                   # outer frame for FC / SubFC + payload
        if tcp:
            st["tid"] += 1
            return (st["tid"].to_bytes(2, "big") + b"\0\0" + (1 + len(sub_payload) + 1).to_bytes(2, "big")
                    + bytes([unit, fc]) + sub_payload)
        return crc_add(bytes([unit, fc]) + sub_payload)
    def secure_fc(sub, payload, unit=UNIT): return wrap(unit, 0x64, bytes([sub]) + payload)
    def plain(pdu, unit=UNIT):                                         # plain Modbus frame
        if tcp:
            st["tid"] += 1
            return st["tid"].to_bytes(2, "big") + b"\0\0" + (1 + len(pdu)).to_bytes(2, "big") + bytes([unit]) + pdu
        return crc_add(bytes([unit]) + pdu)
    def inner(pdu, unit=UNIT): return crc_add(bytes([unit]) + pdu)     # RTU with CRC, also inside TCP
    def fc03(a, c): return bytes([3]) + a.to_bytes(2, "big") + c.to_bytes(2, "big")
    def fc16(a, vals):
        return (bytes([16]) + a.to_bytes(2, "big") + len(vals).to_bytes(2, "big") + bytes([2 * len(vals)])
                + b"".join(v.to_bytes(2, "big") for v in vals))
    def reg_reply(a, c): return inner(bytes([3, 2 * c]) + regs0(a, c))
    def sealed(pdu_inner, ctr=None, flip=False, unit=UNIT):
        k = st["keys"]
        n = st["ctr"] if ctr is None else ctr
        hdr = b"SX" + len(pdu_inner).to_bytes(2, "little") + k[64:68] + n.to_bytes(8, "little")
        ct = ChaCha20Poly1305(k[:32]).encrypt(k[64:68] + n.to_bytes(8, "little"), pdu_inner, hdr)
        if flip: ct = ct[:-1] + bytes([ct[-1] ^ 1])
        if ctr is None: st["ctr"] += 1
        return secure_fc(3, hdr + ct, unit)
    def payload_of(f):                                                 # SecurePayload of an outer reply
        if tcp: return f[9:]
        assert crc16(f[:-2]) == int.from_bytes(f[-2:], "little"), "reply CRC"
        return f[3:-2]
    def open_reply(f):
        pl = payload_of(f); hdr = pl[:16]
        pt = ChaCha20Poly1305(st["keys"][32:64]).decrypt(hdr[4:16], pl[16:], hdr)
        return int.from_bytes(hdr[8:16], "little"), pt
    def silent(r): return r == []

    # ---- plain frames ----
    print(f"== {kind.upper()}: plain frames and certificate ==")
    r = mcu.rx(step(), plain(fc03(2, 3)))
    check("plain FC03 reaches the library and is answered",
          len(r) == 1 and (r[0][6:] == bytes([UNIT, 3, 6]) + regs0(2, 3) if tcp else r[0] == crc_add(bytes([UNIT, 3, 6]) + regs0(2, 3))))
    check("plain frame for another unit: silent", silent(mcu.rx(step(), plain(fc03(2, 3), unit=2))))
    r = mcu.rx(step(), secure_fc(4, b""))
    check("GetCert returns the 144 B certificate", len(r) == 1 and payload_of(r[0]) == cert)
    if tcp:
        check("GetCert with a payload: silent", silent(mcu.rx(step(), secure_fc(4, b"\x01"))))
    else:
        bad = bytearray(secure_fc(4, b"")); bad[-1] ^= 1
        check("GetCert with a bad CRC: silent", silent(mcu.rx(step(), bytes(bad))))
        check("a good frame right after a bad CRC is eaten (boundary not trusted)", silent(mcu.rx(t[0] + 1, secure_fc(4, b""))))
        check("after a silent gap the next frame works", len(mcu.rx(step(), secure_fc(4, b""))) == 1)
    d_app = secrets.randbelow(N - 1) + 1
    ap, salt = pub(d_app), secrets.token_bytes(16)
    tok = hmac.new(vendor_g, salt + ap, "sha256").digest()[:8]
    req = bytes([0x53, 0x48, 2, 0]) + ap + salt + tok
    st["keys"] = b"\x11" * 68
    check("encrypted frame with no session: silent", silent(mcu.rx(step(), sealed(inner(fc03(0, 1))))))
    st["ctr"] = 0

    # ---- handshake ----
    print(f"== {kind.upper()}: handshake and encrypted data ==")
    r = mcu.rx(step(), secure_fc(1, req))
    check("handshake answered (SubFC 0x02, 148 B)", len(r) == 1 and len(payload_of(r[0])) == 148 and
          (r[0][8] == 2 if tcp else r[0][2] == 2))
    resp = payload_of(r[0]) if r else bytes(148)
    check("response status 0, hw revision 0x20", resp[:4] == bytes([0x53, 0x53, 0, 0x20]))
    mcu_pub, mcu_salt, sig = resp[4:68], resp[68:84], resp[84:148]
    msg = salt + mcu_salt + mcu_pub + ap + bytes([0, 2])
    check("162 B signature verifies with the device key", verify(pub(d_dev_g), msg, sig))
    st["keys"] = hkdf(b32(mul(d_app, point(mcu_pub))[0]), salt + mcu_salt, INFO, 68)
    st["ctr"] = 0
    r = mcu.rx(step(), sealed(inner(fc03(5, 4))))
    ok = len(r) == 1
    c0, pt = open_reply(r[0]) if ok else (None, b"")
    check("encrypted FC03: reply decrypts and is correct", ok and pt == reg_reply(5, 4))
    check("first reply uses counter 0", c0 == 0)
    r = mcu.rx(step(), sealed(inner(fc03(0, 1))))
    check("second reply uses counter 1", len(r) == 1 and open_reply(r[0])[0] == 1)
    r = mcu.rx(step(), sealed(inner(fc16(10, [7, 8]))))
    check("encrypted FC16 write is answered", len(r) == 1 and open_reply(r[0])[1] == inner(fc16(10, [7, 8])[:5]))
    r = mcu.rx(step(), sealed(inner(fc03(10, 2))))
    check("read-back shows the written values", len(r) == 1 and open_reply(r[0])[1] == inner(bytes([3, 4, 0, 7, 0, 8])))
    r = mcu.rx(step(), plain(fc03(2, 1)))
    check("policy OPEN: plain frame still works during a session", len(r) == 1)
    r = mcu.rx(step(), sealed(inner(fc03(20, 105))))
    check("largest read (105 registers): 215 B inner frame fits", len(r) == 1 and len(open_reply(r[0])[1]) == 215)
    r = mcu.rx(step(), sealed(inner(fc16(30, list(range(1, 104))))))
    check("largest write (103 registers): 215 B inner frame fits", len(r) == 1 and open_reply(r[0])[1] == inner(fc16(30, [1] * 103)[:5]))

    for count in (106, 110, 125):
        r = mcu.rx(step(), sealed(inner(fc03(0, count))))
        check(f"read of {count} registers: encrypted exception 0x03, not silence",
              len(r) == 1 and open_reply(r[0])[1] == inner(bytes([0x83, 3])))
    r = mcu.rx(step(), sealed(inner(fc03(1, 1))))
    check("normal read still works after an exception", len(r) == 1 and open_reply(r[0])[1] == reg_reply(1, 1))

    # ---- attacks and counters ----
    base = mcu.stats()["dropped"]
    check("tampered tag: silent", silent(mcu.rx(step(), sealed(inner(fc03(0, 1)), flip=True))))
    st["ctr"] -= 1                                                     # the bad frame used no counter on the MCU
    good = sealed(inner(fc03(1, 1)))
    check("same counter with a good tag is still accepted after a bad one", len(mcu.rx(step(), good)) == 1)
    check("replay of the accepted frame: silent", silent(mcu.rx(step(), good)))
    check("a counter far ahead is accepted", len(mcu.rx(step(), sealed(inner(fc03(1, 1)), ctr=st["ctr"] + 50))) == 1)
    check("an older counter is refused", silent(mcu.rx(step(), sealed(inner(fc03(1, 1)), ctr=st["ctr"] + 10))))
    if not tcp:   # on TCP the link does not look at the unit of the outer frame
        check("encrypted frame for another unit: silent",
              silent(mcu.rx(step(), sealed(inner(fc03(1, 1)), ctr=st["ctr"] + 100, unit=2))))
    check("drop counter grew", mcu.stats()["dropped"] > base)

    # ---- framing ----
    print(f"== {kind.upper()}: framing ==")
    st["ctr"] += 200
    f = sealed(inner(fc03(3, 2)))
    a, b = 5, len(f) - 10
    t0 = step()
    r1, r2, r3 = mcu.rx(t0, f[:a]), mcu.rx(t0 + 2, f[a:b]), mcu.rx(t0 + 4, f[b:])
    check("a frame split in three pieces is rebuilt", r1 == [] and r2 == [] and len(r3) == 1 and open_reply(r3[0])[1] == reg_reply(3, 2))
    f = sealed(inner(fc03(3, 2)))
    t0 = step()
    check("half a frame, then silence: nothing answered", silent(mcu.rx(t0, f[:len(f) // 2])) and silent(mcu.at(t0 + 200)))
    st["ctr"] -= 1                                                     # that frame was never accepted
    r = mcu.rx(t0 + 300, sealed(inner(fc03(3, 2))))
    check("a good frame after the stalled one works", len(r) == 1 and open_reply(r[0])[1] == reg_reply(3, 2))
    two = plain(fc03(0, 1)) + plain(fc03(1, 1))
    check("two plain frames back to back are both answered", len(mcu.rx(step(), two)) == 2)

    # ---- lockout ----
    print(f"== {kind.upper()}: handshake lockout ==")
    badreq = req[:-1] + bytes([req[-1] ^ 1])
    base_t = step() + 100000
    ok1 = silent(mcu.rx(base_t, secure_fc(1, badreq)))
    ok2 = silent(mcu.rx(base_t + 100, secure_fc(1, badreq)))
    ok3 = silent(mcu.rx(base_t + 200, secure_fc(1, badreq)))
    check("3 bad tokens: silent", ok1 and ok2 and ok3)
    check("locked: a good handshake gets no answer", silent(mcu.rx(base_t + 300, secure_fc(1, req))))
    check("still locked just before 5 s", silent(mcu.rx(base_t + 200 + 4999, secure_fc(1, req))))
    check("open again after 5 s", len(mcu.rx(base_t + 200 + 5000, secure_fc(1, req))) == 1)
    check("session is active", mcu.stats()["active"] == 1)
    mcu.end()
    st["keys"] = b"\x22" * 68
    check("after session_end an encrypted frame is silent", silent(mcu.rx(step() + 100000, sealed(inner(fc03(0, 1))))))
    mcu.close()

    if tcp:
        m = Mcu(exe, kind, "open", vendor_g, d_dev_g, cert)
        st["tid"] = 0
        short = (b"\0\1\0\0" + (3 + 91).to_bytes(2, "big") + bytes([UNIT, 0x64, 1]) + req[:-1])
        r = [m.rx(1000 + i * 100, short) for i in range(3)]
        check("TCP: 3 handshakes of wrong length are silent", r == [[], [], []])
        check("TCP: a wrong length counts as a failed attempt (then locked)", silent(m.rx(1400, secure_fc(1, req))))
        check("TCP: open again after 5 s", len(m.rx(1200 + 5000, secure_fc(1, req))) == 1)
        m.close()

    # ---- policies ----
    for pol in ("strict", "refuse"):
        print(f"== {kind.upper()}: policy {pol.upper()} ==")
        m = Mcu(exe, kind, pol, vendor_g, d_dev_g, cert)
        pl = len(m.rx(1000, plain(fc03(0, 1))))
        sec = len(m.rx(1200, secure_fc(1, req)))
        check(f"{pol}: plain frame is dropped", pl == 0)
        check(f"{pol}: handshake " + ("works" if pol == "strict" else "is dropped"), sec == (1 if pol == "strict" else 0))
        m.close()

if __name__ == "__main__":
    print("PC test of plc_secure_link (fake transport, fake Modbus library, fake App)")
    vendor_g = secrets.token_bytes(32)
    d_dev_g = secrets.randbelow(N - 1) + 1
    cert_g = secrets.token_bytes(144)
    with tempfile.TemporaryDirectory() as tmp:
        cc = os.environ.get("CC", "gcc"); objs = []
        for files, flags in ((ours, ["-Wall", "-Wextra", "-Werror"]), (third, ["-w"])):
            for f in files:
                objs.append(os.path.join(tmp, os.path.basename(f) + ".o"))
                subprocess.check_call([cc, "-std=gnu11", "-O2", *flags, *defs, *inc, "-c", f, "-o", objs[-1]])
        exe = os.path.join(tmp, "link.exe")
        subprocess.check_call([cc, *objs, "-o", exe] + (["-lbcrypt"] if os.name == "nt" else []))
        for kind in ("rtu", "tcp"):
            run(exe, kind, vendor_g, d_dev_g, cert_g)
    print(f"\nTOTAL FAIL = {fails}")
    sys.exit(1 if fails else 0)