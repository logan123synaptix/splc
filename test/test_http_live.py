#!/usr/bin/env python3
"""Thu khoi HTTP_CLIENT (slot Outbound BlockKind=1) tren board that, qua link bao mat FC 0x64.

Dung lai client trong splc_app_sim.py (GetCert, bat tay, doc/ghi ma hoa). Script tu dung mot may chu
HTTP nho tren PC, nap mot slot HTTP vao board, commit 0x38E0, roi cho board gui POST.

Cac buoc:
  1. GetCert + bat tay. Doc WireProfile (0x0020) va capability (0x0A08, bit 12 = HTTP_CLIENT).
  2. Thu tu choi: ghi URL https:// vao slot, commit, ky vong ma loi 8 (URL_INVALID). Bo bang --no-reject-test.
  3. Ghi slot that (Cyclic, trigger 0xFFFF = luon chay), commit, doc 0x38E1..0x38E5
     (Status 2 = SUCCESS, loi 0, ActiveHttp >= 1).
  4. Cho --wait giay, in tung yeu cau board gui toi may chu PC. PASS neu nhan duoc it nhat 1 yeu cau.
  5. Don dep: tat slot (ghi 0, commit). Giu lai bang --keep.

Chay (PowerShell, thu muc simple_plc):
  python .\\test\\test_http_live.py COM7 --keys-h .\\simple_plc\\services\\plc_secure_service\\splc_dev_keys.h
  python .\\test\\test_http_live.py 192.168.1.60 --keys-h ... --port-tcp 502        (Modbus TCP)
  python .\\test\\test_http_live.py selftest                                         (khong can board)

Can: pip install pyserial cryptography. Cho Windows Firewall mo cong may chu khi no hoi.
CANH BAO: commit ghi Flash. Mac dinh dung slot 15 de khong dong cham slot 0..2 cua ban. Chua chay tren board that.
"""
import argparse
import json
import os
import socket
import struct
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

import splc_app_sim as sim

SLOT_BASE, SLOT_STRIDE, SLOT_REGS = 0x2000, 0x140, 320
COMMIT, COMMIT_MAGIC = 0x38E0, 0xA5A5
ADDR_PROFILE, ADDR_CAPS = 0x0020, 0x0A08
NONE = 0xFFFF
ERR_NAMES = {0: "NONE", 1: "TOPIC_EMPTY", 2: "BROKER_INVALID", 3: "JSON_SYNTAX", 4: "TOO_LONG",
             5: "RESERVED_NONZERO", 6: "INVALID_FIELD", 7: "FLASH", 8: "URL_INVALID"}
STATUS_NAMES = {0: "IDLE", 1: "VERIFYING", 2: "SUCCESS", 3: "ERROR"}


class ModbusError(Exception):
    pass


# ---------------------------------------------------------------- client ma hoa
class SecureClient(sim.AppSim):
    """AppSim cong them mot giao dich Modbus ma hoa tong quat (FC03 / FC16)."""

    def txn(self, pdu):
        inner = bytes([self.unit]) + pdu
        inner += struct.pack("<H", sim.crc16(inner))
        hdr = struct.pack("<HH", 0x5853, len(inner)) + self.sid + struct.pack("<Q", self.tx_ctr)
        nonce = self.sid + struct.pack("<Q", self.tx_ctr)
        self.tx_ctr += 1
        frame = hdr + ChaCha20Poly1305(self.k_tx).encrypt(nonce, inner, hdr)
        r = self.xact(sim.SUB_DATA, frame)
        if r is None:
            raise ModbusError("board khong tra loi (sai tag, replay, mat phien, hoac khung thuong bi bo im)")
        if isinstance(r, str):
            raise ModbusError("tra loi loi: " + r)
        sub, p = r
        if sub != sim.SUB_DATA or len(p) < 33:
            raise ModbusError("tra loi la: sub=0x%02X, %d byte" % (sub, len(p)))
        h, body = p[:16], p[16:]
        ctr = struct.unpack("<Q", h[8:16])[0]
        try:
            plain = ChaCha20Poly1305(self.k_rx).decrypt(self.sid + struct.pack("<Q", ctr), body, h)
        except InvalidTag:
            raise ModbusError("tag cua board sai")
        if sim.crc16(plain[:-2]) != struct.unpack("<H", plain[-2:])[0]:
            raise ModbusError("sai CRC trong khung giai ma")
        rsp = plain[1:-2]
        if rsp[0] & 0x80:
            raise ModbusError("exception Modbus FC 0x%02X ma 0x%02X" % (rsp[0] & 0x7F, rsp[1]))
        return rsp

    def read(self, addr, qty):
        rsp = self.txn(bytes([3]) + struct.pack(">HH", addr, qty))
        n = rsp[1]
        return list(struct.unpack(">%dH" % (n // 2), rsp[2:2 + n]))

    def write(self, addr, regs, chunk=40):
        for i in range(0, len(regs), chunk):
            part = regs[i:i + chunk]
            self.txn(bytes([0x10]) + struct.pack(">HHB", addr + i, len(part), 2 * len(part))
                     + struct.pack(">%dH" % len(part), *part))


# ---------------------------------------------------------------- dung slot
def pack_str(s, nregs=64):
    b = s.encode("ascii")
    if len(b) > 127:
        sys.exit("chuoi dai %d ky tu, toi da 127: %s" % (len(b), s[:40]))
    b = b.ljust(nregs * 2, b"\0")
    return [(b[i] << 8) | b[i + 1] for i in range(0, nregs * 2, 2)]


def build_slot(url, headers, template, interval, timeout, payload, tag, key):
    """320 thanh ghi cua slot HTTP (SPLC_LAYOUT_HTTP.md muc 3, 4). payload: 'custom' hoac 'json'."""
    flags = 0x0100 | 1 | (1 << 1) | (1 << 3)            # BlockKind=1, Enabled, POST, Cyclic
    flags |= (0 if payload == "json" else 1) << 4        # PayloadMode 0 JSON, 1 Custom
    r = [0] * SLOT_REGS
    r[0], r[1], r[2], r[3], r[4], r[5] = flags, NONE, interval, timeout, NONE, NONE
    r[6] = 1 if payload == "json" else 0
    for i in range(7, 15):
        r[i] = NONE
    r[15], r[16] = NONE, NONE
    r[17] = NONE if payload == "json" else tag        # DataTagIndex: Custom bat buoc tag co that
    r[32:96] = pack_str(url)
    r[96:160] = pack_str(headers)
    r[160:224] = pack_str(template)
    if payload == "json":
        r[224:224 + 8] = pack_str(key, 8)[:8]            # Key 16 B
        r[224 + 11] = tag                                # TagIndex cuoi moi Field
    return r


def slot_addr(k):
    return SLOT_BASE + k * SLOT_STRIDE


def commit(c):
    """Commit khong gui lai. Tra ve (status, ma loi, activePub, activeSub, activeHttp)."""
    c.write(COMMIT, [COMMIT_MAGIC])
    time.sleep(0.5)
    reg = c.read(COMMIT + 1, 5)
    return tuple(reg)


def show_commit(res):
    st, err, ap, asub, ah = res
    print("    Status=%d (%s)  loi=%d (%s)  ActivePub=%d ActiveSub=%d ActiveHttp=%d"
          % (st, STATUS_NAMES.get(st, "?"), err, ERR_NAMES.get(err, "?"), ap, asub, ah))


# ---------------------------------------------------------------- may chu PC
class Receiver:
    def __init__(self, port, reply_status):
        self.items = []
        outer = self

        class H(BaseHTTPRequestHandler):
            def _h(self):
                n = int(self.headers.get("Content-Length") or 0)
                body = self.rfile.read(n) if n else b""
                outer.items.append((time.time(), self.command, self.path, dict(self.headers), body))
                print("    <- %s %s  Content-Type=%s  %d B  %s" % (
                    self.command, self.path, self.headers.get("Content-Type"), len(body),
                    body.decode("utf-8", "replace")))
                self.send_response(reply_status)
                self.send_header("Content-Length", "2")
                self.send_header("Connection", "close")
                self.end_headers()
                self.wfile.write(b"ok")

            do_POST = do_PUT = _h

            def log_message(self, *a):
                pass

        self.srv = ThreadingHTTPServer(("0.0.0.0", port), H)
        threading.Thread(target=self.srv.serve_forever, daemon=True).start()

    def stop(self):
        self.srv.shutdown()


def local_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("8.8.8.8", 80))                       # khong gui goi nao
        return s.getsockname()[0]
    finally:
        s.close()


# ---------------------------------------------------------------- chay that
def open_secure(a):
    secret = sim.read_secret(a.keys_h)
    print("Vendor secret: 32 byte, SHA-256[:8] = %s" % sim.sha256(secret)[:8].hex())
    if a.target.upper().startswith("COM") or a.target.startswith("/dev/"):
        link = sim.SerialLink(a.target, a.baud, a.timeout)
    else:
        link = sim.TcpLink(a.target, a.port_tcp, a.timeout)
    c = SecureClient(link, a.unit, secret, verbose=a.verbose)
    if not c.get_cert() or c.handshake() is None:
        sys.exit(2)
    return c


def run(a, c):
    fails = 0

    def check(ok, text):
        nonlocal fails
        print(("PASS  " if ok else "FAIL  ") + text)
        fails += 0 if ok else 1

    prof = c.read(ADDR_PROFILE, 1)[0]
    caps = c.read(ADDR_CAPS, 2)
    caps32 = (caps[0] << 16) | caps[1]
    print("[1] WireProfile=%d  capability=0x%08X" % (prof, caps32))
    check(caps32 & 0x1000 != 0, "capability bit 12 HTTP_CLIENT")
    if prof != 3:
        print("    Luu y: WireProfile khong phai 3 (firmware chua bao V3).")

    addr = slot_addr(a.slot)
    ip = a.ip or local_ip()
    url = "http://%s:%d%s" % (ip, a.port, a.path)
    hdr = "Content-Type: application/json"
    tpl = '{"splc":"http-live-test"}'

    if not a.no_reject_test:
        print("[2] Thu tu choi https:// (ky vong ma loi 8)")
        c.write(addr, build_slot("https://example.com/x", hdr, tpl, a.interval, a.timeout, a.payload, a.tag, a.key))
        res = commit(c)
        show_commit(res)
        check(res[1] == 8, "https:// bi tu choi, ma loi 8")

    print("[3] Nap slot %d (0x%04X), URL %s, %s" % (a.slot, addr, url, a.payload))
    rx = Receiver(a.port, a.reply_status)
    try:
        c.write(addr, build_slot(url, hdr, tpl, a.interval, a.timeout, a.payload, a.tag, a.key))
        res = commit(c)
        show_commit(res)
        check(res[0] == 2 and res[1] == 0, "commit thanh cong (Status 2, loi 0)")
        check(res[4] >= 1, "ActiveHttp >= 1")

        print("[4] Cho %d giay, board gui moi %d giay (gui ngay lan dau)" % (a.wait, a.interval))
        t0 = time.time()
        while time.time() - t0 < a.wait and len(rx.items) < a.expect:
            time.sleep(0.2)
        check(len(rx.items) >= 1, "may chu nhan duoc %d yeu cau" % len(rx.items))
        if rx.items:
            _, method, path, heads, body = rx.items[0]
            check(method == "POST", "phuong thuc POST")
            check(path == a.path, "duong dan " + a.path)
            check(heads.get("Content-Type", "").startswith("application/json"), "Content-Type application/json")
            try:
                json.loads(body.decode())
                check(True, "body la JSON hop le")
            except Exception:
                check(False, "body la JSON hop le")
    finally:
        rx.stop()
        if not a.keep:
            print("[5] Don dep: tat slot %d" % a.slot)
            c.write(addr, [0] * 1)
            show_commit(commit(c))
    print("TOTAL FAIL = %d" % fails)
    return fails


# ---------------------------------------------------------------- selftest: board gia
class FakeBoard(sim.MockLink):
    """Cai lai phia board, chi de thu script: bo nho thanh ghi, draft, commit kiem URL."""

    def __init__(self, secret):
        super().__init__(secret)
        self.mem = {ADDR_PROFILE: 3, ADDR_CAPS: 0x0001, ADDR_CAPS + 1: 0x1FB3}
        self.draft, self.commit_state = {}, (0, 0, 0, 0, 0)
        self.sent = []                                  # yeu cau board "gui" khi commit thanh cong

    def _handle(self, pdu):
        fc = pdu[0]
        if fc == 3:
            a, q = struct.unpack(">HH", pdu[1:5])
            vals = [self.mem.get(a + i, 0) for i in range(q)]
            if a == COMMIT + 1:
                vals = list(self.commit_state)
            return bytes([3, 2 * q]) + struct.pack(">%dH" % q, *vals)
        a, q = struct.unpack(">HH", pdu[1:5])
        vals = struct.unpack(">%dH" % q, pdu[6:6 + 2 * q])
        if a == COMMIT:
            self.commit_state = self._commit()
        else:
            for i, v in enumerate(vals):
                self.draft[a + i] = v
        return bytes([0x10]) + pdu[1:5]

    def _commit(self):
        base = SLOT_BASE + 15 * SLOT_STRIDE
        url = b"".join(struct.pack(">H", self.draft.get(base + 32 + i, 0)) for i in range(64)).split(b"\0")[0]
        flags = self.draft.get(base, 0)
        self.draft = {}
        if flags & 1 and not url.startswith(b"http://"):
            return (3, 8, 0, 0, 0)
        return (2, 0, 0, 0, 1 if flags & 1 else 0)

    def txrx(self, frame):
        r = sim.parse_frame("rtu", frame)
        if isinstance(r, str) or r[0] != sim.SUB_DATA or not self.sess:
            return super().txrx(frame)
        ka, km, sid, _, tx = self.sess
        h, body = r[1][:16], r[1][16:]
        ctr = struct.unpack("<Q", h[8:16])[0]
        plain = ChaCha20Poly1305(ka).decrypt(sid + struct.pack("<Q", ctr), body, h)
        rep = bytes([self.unit]) + self._handle(plain[1:-2])
        rep += struct.pack("<H", sim.crc16(rep))
        hh = struct.pack("<HH", 0x5853, len(rep)) + sid + struct.pack("<Q", tx)
        self.sess[4] += 1
        return sim.build_frame("rtu", self.unit, sim.SUB_DATA,
                               hh + ChaCha20Poly1305(km).encrypt(sid + struct.pack("<Q", tx), rep, hh))


def selftest():
    import http.client
    secret = os.urandom(32)
    board = FakeBoard(secret)
    c = SecureClient(board, 1, secret, uid=None)
    assert c.get_cert() and c.handshake() is not None
    regs = build_slot("http://10.0.0.5:8000/in", "Content-Type: application/json", '{"a":1}', 5, 5, "custom", 0, "v")
    assert len(regs) == 320 and regs[0] == 0x011B and regs[1] == NONE and regs[32] == 0x6874   # 'ht'
    jr = build_slot("http://h/", "", "", 5, 5, "json", 3, "val")
    assert jr[0] == 0x010B and jr[6] == 1 and jr[224 + 11] == 3 and jr[224] == 0x7661          # 'va'
    c.write(slot_addr(15), regs)
    assert commit(c)[:2] == (2, 0)
    c.write(slot_addr(15), build_slot("https://x/", "", "", 5, 5, "custom", 0, "v"))
    assert commit(c)[1] == 8
    rx = Receiver(18765, 200)
    cn = http.client.HTTPConnection("127.0.0.1", 18765)
    cn.request("POST", "/in", b'{"a":1}', {"Content-Type": "application/json"})
    assert cn.getresponse().status == 200 and len(rx.items) == 1
    rx.stop()
    print("SELFTEST: DAT")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("target", help="COM7, dia chi IP cua board, hoac 'selftest'")
    ap.add_argument("--keys-h", help="splc_dev_keys.h (lay vendor secret, khong in khoa)")
    ap.add_argument("--unit", type=int, default=1)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--port-tcp", type=int, default=502)
    ap.add_argument("--timeout", type=float, default=2.5, help="giay cho tra loi tren link")
    ap.add_argument("--slot", type=int, default=15, help="slot HTTP dung de thu (0..15)")
    ap.add_argument("--ip", help="IP cua PC (mac dinh tu doan), board phai toi duoc IP nay")
    ap.add_argument("--port", type=int, default=8000, help="cong may chu HTTP tren PC")
    ap.add_argument("--path", default="/in")
    ap.add_argument("--interval", type=int, default=5, help="PeriodicIntervalSec")
    ap.add_argument("--http-timeout", dest="http_timeout", type=int, default=5, help="TimeoutSec cua slot")
    ap.add_argument("--payload", choices=("custom", "json"), default="custom")
    ap.add_argument("--tag", type=int, default=0, help="TagIndex cua truong JSON (chi voi --payload json)")
    ap.add_argument("--key", default="val", help="khoa JSON (chi voi --payload json)")
    ap.add_argument("--reply-status", type=int, default=200, help="ma HTTP may chu PC tra ve")
    ap.add_argument("--wait", type=int, default=25)
    ap.add_argument("--expect", type=int, default=2, help="so yeu cau cho toi da truoc khi dung som")
    ap.add_argument("--no-reject-test", action="store_true")
    ap.add_argument("--keep", action="store_true", help="khong tat slot khi xong")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    if a.target == "selftest":
        return selftest()
    if not a.keys_h:
        sys.exit("Can --keys-h")
    if not 0 <= a.slot <= 15:
        sys.exit("--slot phai 0..15")
    a.timeout_link, a.timeout = a.timeout, a.http_timeout
    c = open_secure(argparse.Namespace(**{**vars(a), "timeout": a.timeout_link}))
    sys.exit(1 if run(a, c) else 0)


if __name__ == "__main__":
    main()