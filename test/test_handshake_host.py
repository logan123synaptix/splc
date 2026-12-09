#!/usr/bin/env python3
"""PC test of plc_secure_handshake with a fake App. Needs gcc (or set CC), Python 3.8+, no packages.
The App side (P-256, HKDF, verify) is written here independently of the firmware code."""
import hashlib, hmac, os, secrets, subprocess, sys, tempfile

# ---- minimal P-256 (test only, not constant time) ----
P = 0xffffffff00000001000000000000000000000000ffffffffffffffffffffffff
N = 0xffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551
G = (0x6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296,
     0x4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5)

def add(a, b):
    if a is None: return b
    if b is None: return a
    if a[0] == b[0] and (a[1] + b[1]) % P == 0: return None
    m = ((3 * a[0] * a[0] - 3) * pow(2 * a[1], -1, P) if a == b
         else (b[1] - a[1]) * pow(b[0] - a[0], -1, P)) % P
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
        t = hmac.new(prk, t + info + bytes([i]), "sha256").digest()
        out, i = out + t, i + 1
    return out[:n]

# ---- build ----
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
def lib(*p): return os.path.join(root, "simple_plc", *p)
src, hk, ecc = lib("services", "plc_secure"), lib("libs", "hkdf"), lib("libs", "micro_ecc")
defs = ["-DuECC_CONSTANT_TIME=1", "-DuECC_OPTIMIZATION_LEVEL=2"] + [
    f"-DuECC_SUPPORTS_{c}=0" for c in ("secp160r1", "secp192r1", "secp224r1", "secp256k1")]
inc = [x for d in (src, hk, ecc, lib("components", "hash"), lib("components", "trng")) for x in ("-I", d)]
ours = [os.path.join(root, "test", f) for f in ("handshake_host.c", "sx_hash_host.c")] + [
    os.path.join(src, f) for f in ("plc_secure_handshake.c", "plc_secure_kdf.c")]
third = [os.path.join(hk, f) for f in
         ("hkdf.c", "hmac.c", "usha.c", "sha1.c", "sha224-256.c", "sha384-512.c")] + [os.path.join(ecc, "uECC.c")]

fails = 0
def check(name, ok):
    global fails
    fails += not ok
    print(f"  {'PASS' if ok else 'FAIL'}  {name}")

with tempfile.TemporaryDirectory() as tmp:
    cc = os.environ.get("CC", "gcc")
    objs = []
    for files, flags in ((ours, ["-Wall", "-Wextra", "-Werror"]), (third, ["-w"])):
        for f in files:
            objs.append(os.path.join(tmp, os.path.basename(f) + ".o"))
            subprocess.check_call([cc, "-std=gnu11", "-O2", *flags, *defs, *inc, "-c", f, "-o", objs[-1]])
    exe = os.path.join(tmp, "hs.exe")
    # micro-ecc asks the OS for random bytes; on Windows that is BCryptGenRandom (bcrypt.dll).
    subprocess.check_call([cc, *objs, "-o", exe] + (["-lbcrypt"] if os.name == "nt" else []))

    # throw-away test keys, new on every run
    vendor = secrets.token_bytes(32)
    d_dev, d_app = secrets.randbelow(N - 1) + 1, secrets.randbelow(N - 1) + 1
    app_pub, app_salt = pub(d_app), secrets.token_bytes(16)

    def request(pk=app_pub, ver=2):
        token = hmac.new(vendor, app_salt + pk, "sha256").digest()[:8]
        return bytes([0x53, 0x48, ver, 0]) + pk + app_salt + token

    mcu = subprocess.Popen([exe, vendor.hex(), b32(d_dev).hex()],
                           stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def send(now, req):
        mcu.stdin.write(f"{now} {req.hex()}\n")
        mcu.stdin.flush()
        r, resp, keys = mcu.stdout.readline().split()
        return int(r), bytes.fromhex(resp), bytes.fromhex(keys)

    OK, DROP, LOCKED = 0, 1, 2
    good = request()
    r, resp, keys = send(1000, good)
    check("good request accepted", r == OK)
    mcu_pub, mcu_salt, sig = resp[4:68], resp[68:84], resp[84:148]
    check("response header", resp[:4] == bytes([0x53, 0x53, 0x00, 0x20]))
    msg = app_salt + mcu_salt + mcu_pub + app_pub + bytes([0, 2])
    check("162 B signature verifies", len(msg) == 162 and verify(pub(d_dev), msg, sig))
    check("160 B signature does NOT verify", not verify(pub(d_dev), msg[:160], sig))
    shared = b32(mul(d_app, point(mcu_pub))[0])
    check("App and MCU derive the same 68 B",
          hkdf(shared, app_salt + mcu_salt, b"SPLC-SEC-V2-SESSION", 68) == keys)
    r2, resp2, keys2 = send(1001, good)
    check("second handshake gives new key and salt",
          r2 == OK and resp2[4:68] != mcu_pub and resp2[68:84] != mcu_salt and keys2 != keys)

    bad_token = good[:-1] + bytes([good[-1] ^ 1])
    r, resp, keys = send(2000, bad_token)
    check("wrong token dropped, nothing returned", r == DROP and not any(resp) and not any(keys))
    check("wrong length dropped", send(2100, good[:-1])[0] == DROP)
    check("good request clears the failures", send(2200, good)[0] == OK)
    check("wrong version dropped", send(3000, request(ver=1))[0] == DROP)
    check("point not on curve dropped", send(3100, request(pk=bytes(63) + b"\x01"))[0] == DROP)
    check("third failure dropped", send(3200, bad_token)[0] == DROP)
    check("then locked, even for a good request", send(3300, good)[0] == LOCKED)
    check("still locked at 4999 ms", send(8199, good)[0] == LOCKED)
    check("open again at 5000 ms", send(8200, good)[0] == OK)
    slow = [send(t, bad_token)[0] for t in (20000, 26000, 32000)]
    check("3 failures over 12 s do not lock", slow == [DROP] * 3 and send(32001, good)[0] == OK)

    mcu.stdin.close()
    mcu.wait()

print(f"\nTOTAL FAIL = {fails}")
sys.exit(1 if fails else 0)