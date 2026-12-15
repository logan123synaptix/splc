#!/usr/bin/env python3
"""Do hanh vi socket cua HTTP client tren board that, qua link bao mat FC 0x64 (COM hoac TCP).

Dung lai SecureClient, open_secure, commit, Receiver cua test_http_live.py, nhung dung layout slot HTTP
MOI (SPLC_LAYOUT_HTTP.md: body 512 B, Url 87 ky tu o +20..+63, cua so Headers tach rieng).

Gioi han can biet: firmware chi co MOT socket HTTP, moi luc mot yeu cau. Script nay KHONG dem duoc so
socket toi da cua module (can doan tham do trong firmware). Cai no do duoc la ba thu quyet dinh thiet ke
nhieu khoi TCP:

  ok     Slot gui binh thuong toi may chu PC, doc Status (ma HTTP) qua tag.
  stall  Connect toi IP khong ton tai. Doc System Tags (0x0820) lien tuc va do tre moi lan doc: neu
         engine bi chan boi connect thi do tre tang vot, neu watchdog reset thi link mat phien.
  leak   Nhieu lan connect that bai (cong PC dong), roi doi sang may chu that. Neu van gui duoc thi khong
         ro ri handle (code vendor: Close khong lam gi khi Connect that bai, chi co 6 handle).
  wifi   Tuong tac: gui binh thuong, ban tat AP vai giay roi bat lai, kiem tra board gui lai duoc.

Cac tag ket qua cua slot dung VREG0..VREG3 cua wifi-io (chi so 40..43): Status, Done, Error, Busy.
Do chi so tag bat dau cua VREG la 4 DI + 4 DO + 0 AI + 32 VFLAG = 40 [theo thu tu TagLayoutMap],
sua --tag-base neu board khac. Gia tri tag doc o 0x0900 + 2 * chi so (hai thanh ghi, cao truoc).

Chay (PowerShell, thu muc simple_plc):
  python .\\test\\test_http_socket.py COM7 --keys-h .\\simple_plc\\services\\plc_secure_service\\splc_dev_keys.h
  python .\\test\\test_http_socket.py COM7 --keys-h ... --only stall --duration 90
  python .\\test\\test_http_socket.py selftest                                      (khong can board)

Dung may chu co san (vi du http_sink.py dang chay tren PC): them --sink http://IP:CONG, vi du
  python .\\test\\test_http_socket.py COM7 --keys-h ... --sink http://192.168.110.180:8000 --only ok
Khi do script KHONG mo may chu nhan cua no (se trung cong) va khong dem duoc so yeu cau PC nhan; no
lay tag Status lam bang chung gui duoc. Tag Status giu gia tri cua lan gui truoc, nen chay sink voi
--reply-status 201 va truyen cung --reply-status 201 de khong nhan nham gia tri cu. Xem log sink de
xac nhan yeu cau da toi.

Can: pip install pyserial cryptography. Cho Windows Firewall mo cong may chu khi no hoi.
CANH BAO: moi commit ghi Flash (sector Config). Script commit khoang 4..8 lan moi kich ban. Mac dinh
dung slot 15 de khong dong cham slot 0..2 cua ban. Neu board chua nap firmware co Url 87 ky tu thi
dung --layout 79. Chua chay tren board that.
"""
import argparse
import collections
import socket
import sys
import time
from urllib.parse import urlparse

import test_http_live as th

NONE = 0xFFFF
SYS_BASE = 0x0820            # System Tags 1000..1007, FC03, 8 thanh ghi
TAG_WIN = 0x0900             # gia tri tag luc chay: 2 thanh ghi moi tag
FLAGS = 0x0100 | 0x20 | 0x08 | 0x02 | 0x01   # BlockKind 1, PayloadMode 2 (Custom), Cyclic, POST, Enabled
SLOT_REGS = 320


# ---------------------------------------------------------------- dung slot
def pack(s, nregs, must_term):
    """Chuoi ASCII vao nregs thanh ghi, ky tu dau o byte cao. must_term: phai con cho cho NUL."""
    b = s.encode("ascii")
    cap = nregs * 2 - (1 if must_term else 0)
    if len(b) > cap:
        sys.exit("chuoi dai %d ky tu, toi da %d: %s" % (len(b), cap, s[:40]))
    b = b.ljust(nregs * 2, b"\0")
    return [(b[i] << 8) | b[i + 1] for i in range(0, nregs * 2, 2)]


def build_slot(url, interval, timeout, layout, tags, template='{"probe":1}'):
    """320 thanh ghi cua slot HTTP. layout 87: Url +20..+63; layout 79: Url +24..+63.
    tags = (busy, status, done, error) la chi so tag, hoac None neu khong dung."""
    url_regs = 44 if layout == 87 else 40
    url_off = 64 - url_regs
    busy, status, done, error = tags if tags else (NONE, NONE, NONE, NONE)
    r = [0] * SLOT_REGS
    r[0], r[1], r[2], r[3] = FLAGS, NONE, interval, timeout
    r[4], r[5], r[6] = busy, status, 0                 # TagCount = 0: webhook tinh
    for i in range(7, 15):
        r[i] = NONE                                     # TagIndices, ca 8 o 0xFFFF khi TagCount = 0
    r[15], r[16], r[17] = done, error, 0
    r[url_off:url_off + url_regs] = pack(url, url_regs, True)
    r[64:320] = pack(template, 256, False)
    return r


def deploy(c, a, regs):
    c.write(th.slot_addr(a.slot), regs)
    res = th.commit(c)
    th.show_commit(res)
    return res


def disable(c, a):
    c.write(th.slot_addr(a.slot), [0])
    th.show_commit(th.commit(c))


# ---------------------------------------------------------------- link va thong ke
def to_s32(hi, lo):
    v = (hi << 16) | lo
    return v - (1 << 32) if v & 0x80000000 else v


class Session:
    def __init__(self, a):
        self.a = a
        self.c = None
        self.lost = 0
        self.open()

    def open(self):
        ns = argparse.Namespace(**{**vars(self.a), "timeout": self.a.link_timeout})
        self.c = th.open_secure(ns)

    def reopen(self):
        for _ in range(3):
            try:
                self.open()
                return True
            except SystemExit:
                time.sleep(1.0)
        return False


class Stats:
    def __init__(self):
        self.lats, self.errs, self.status = [], [], collections.Counter()
        self.last = {}

    def summary(self, slow_ms):
        n = len(self.lats)
        if n == 0:
            return "khong co lan doc nao thanh cong, %d loi" % len(self.errs)
        s = sorted(self.lats)
        slow = sum(1 for x in s if x * 1000 >= slow_ms)
        return ("%d lan doc, %d loi; tre trung vi %.0f ms, lon nhat %.0f ms, %d lan >= %d ms; Status da thay: %s"
                % (n, len(self.errs), s[n // 2] * 1000, s[-1] * 1000, slow, slow_ms,
                   dict(sorted(self.status.items()))))

    def max_ms(self):
        return max(self.lats) * 1000 if self.lats else 0.0


def poll(c, tag_base):
    t = time.perf_counter()
    c.read(SYS_BASE, 8)
    tg = c.read(TAG_WIN + 2 * tag_base, 8)
    lat = time.perf_counter() - t
    vals = [to_s32(tg[i], tg[i + 1]) for i in (0, 2, 4, 6)]
    return lat, dict(zip(("status", "done", "error", "busy"), vals))


def watch(s, a, seconds, label):
    """Doc lien tuc System Tags va tag ket qua; tra ve Stats."""
    st = Stats()
    t_end = time.time() + seconds
    t_print = time.time() + 5
    while time.time() < t_end:
        try:
            lat, tg = poll(s.c, a.tag_base)
            st.lats.append(lat)
            st.status[tg["status"]] += 1
            st.last = tg
        except th.ModbusError as e:
            st.errs.append(str(e))
            s.lost += 1
            print("    [%s] LOI DOC: %s" % (label, e))
            if not s.reopen():
                print("    [%s] khong noi lai duoc link, dung." % label)
                break
        if time.time() >= t_print:
            print("    [%s] %s; tag hien tai %s" % (label, st.summary(a.slow_ms), st.last))
            t_print = time.time() + 5
        time.sleep(a.poll_ms / 1000.0)
    return st


# ---------------------------------------------------------------- kich ban
def closed_port():
    s = socket.socket()
    s.bind(("", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def parse_sink(url):
    """http://IP[:CONG] -> (host, cong). Chi nhan http://."""
    u = urlparse(url)
    if u.scheme != "http" or not u.hostname:
        sys.exit("--sink phai la http://IP[:CONG], nhan duoc: %s" % url)
    return u.hostname, (u.port or 80)


class ExternalSink:
    """May chu nhan chay ngoai script (http_sink.py): script khong dem duoc yeu cau, chi co tag Status."""
    items = ()

    def stop(self):
        pass


def new_rx(a):
    return ExternalSink() if a.sink else th.Receiver(a.port, a.reply_status)


def delivered(a, rx, last, n):
    """Da toi may chu chua: may chu ngoai -> Status = reply_status; may chu cua script -> >= n yeu cau."""
    if a.sink:
        return (last or {}).get("status") == a.reply_status
    return len(rx.items) >= n


def tags_of(a):
    b = a.tag_base
    return (b + 3, b, b + 1, b + 2)                    # busy, status, done, error


def scenario_ok(s, a, ip, check):
    print("[ok] slot %d gui toi http://%s:%d/ok, ky vong ma HTTP %d%s"
          % (a.slot, ip, a.port, a.reply_status, " (may chu ngoai)" if a.sink else ""))
    rx = new_rx(a)
    try:
        if a.sink:
            try:
                prior = poll(s.c, a.tag_base)[1]["status"]
                if prior == a.reply_status:
                    print("    CANH BAO: tag Status da bang %d tu truoc, ket qua co the la gia tri cu; xem log sink." % prior)
            except th.ModbusError:
                pass
        res = deploy(s.c, a, build_slot("http://%s:%d/ok" % (ip, a.port), a.interval, a.http_timeout,
                                        a.layout, tags_of(a)))
        check(res[0] == 2 and res[1] == 0, "commit thanh cong (Status 2, loi 0)")
        check(res[4] >= 1, "ActiveHttp >= 1")
        t0 = time.time()
        last = None
        while time.time() - t0 < a.wait and not delivered(a, rx, last, 2):
            st = watch(s, a, 1.0, "ok")
            last = st.last or last
        if a.sink:
            check(delivered(a, rx, last, 1), "tag Status = %d (doc duoc %s); xem log sink co yeu cau toi"
                  % (a.reply_status, (last or {}).get("status")))
        else:
            check(len(rx.items) >= 1, "may chu PC nhan duoc %d yeu cau" % len(rx.items))
            if last:
                check(last.get("status") == a.reply_status, "tag Status = %d (doc duoc %s)"
                      % (a.reply_status, last.get("status")))
    finally:
        rx.stop()
        if not a.keep:
            disable(s.c, a)


def scenario_stall(s, a, ip, check):
    dead = a.dead_ip or (ip.rsplit(".", 1)[0] + ".250")
    print("[stall] connect toi %s:9 (IP phai KHONG ton tai trong mang), %d giay, TimeoutSec=%d"
          % (dead, a.duration, a.http_timeout))
    try:
        res = deploy(s.c, a, build_slot("http://%s:9/x" % dead, a.interval, a.http_timeout,
                                        a.layout, tags_of(a)))
        check(res[0] == 2 and res[1] == 0, "commit thanh cong")
        st = watch(s, a, a.duration, "stall")
        print("    KET QUA: " + st.summary(a.slow_ms))
        check(not st.errs, "khong mat link / khong reset trong luc connect chan (%d loi)" % len(st.errs))
        check(st.max_ms() < a.stall_limit_ms,
              "do tre doc lon nhat %.0f ms < %d ms (engine khong bi connect chan lau)"
              % (st.max_ms(), a.stall_limit_ms))
    finally:
        if not a.keep:
            disable(s.c, a)


def scenario_leak(s, a, ip, check):
    port = closed_port()
    print("[leak] pha 1: %d giay connect that bai toi %s:%d (cong PC dong), chu ky %d s"
          % (a.leak_seconds, ip, port, a.interval))
    rx = None
    try:
        res = deploy(s.c, a, build_slot("http://%s:%d/x" % (ip, port), a.interval, a.http_timeout,
                                        a.layout, tags_of(a)))
        check(res[0] == 2 and res[1] == 0, "commit pha 1")
        st = watch(s, a, a.leak_seconds, "leak1")
        print("    pha 1: " + st.summary(a.slow_ms))
        if a.sink:
            check(st.status.get(0, 0) > 0, "pha 1: da thay Status = 0 (connect that bai), nen Status pha 2 khong phai gia tri cu")
        print("[leak] pha 2: doi sang may chu that http://%s:%d/ok" % (ip, a.port))
        rx = new_rx(a)
        res = deploy(s.c, a, build_slot("http://%s:%d/ok" % (ip, a.port), a.interval, a.http_timeout,
                                        a.layout, tags_of(a)))
        check(res[0] == 2 and res[1] == 0, "commit pha 2")
        t0 = time.time()
        last = {}
        while time.time() - t0 < a.wait and not delivered(a, rx, last, 2):
            st2 = watch(s, a, 1.0, "leak2")
            last = st2.last or last
        if a.sink:
            check(delivered(a, rx, last, 1), "sau chuoi connect that bai board van gui duoc: Status = %d (doc duoc %s); xem log sink"
                  % (a.reply_status, last.get("status")))
        else:
            check(len(rx.items) >= 1, "sau chuoi connect that bai board van gui duoc (%d yeu cau): khong ro ri handle"
                  % len(rx.items))
            if last:
                check(last.get("status") == a.reply_status, "Status = %d (doc duoc %s)"
                      % (a.reply_status, last.get("status")))
    finally:
        if rx:
            rx.stop()
        if not a.keep:
            disable(s.c, a)


def scenario_wifi(s, a, ip, check):
    print("[wifi] tuong tac: gui binh thuong, ban tat AP, roi bat lai")
    rx = new_rx(a)
    try:
        deploy(s.c, a, build_slot("http://%s:%d/wifi" % (ip, a.port), a.interval, a.http_timeout,
                                  a.layout, tags_of(a)))
        t0 = time.time()
        last = {}
        while time.time() - t0 < a.wait and not delivered(a, rx, last, 2):
            st = watch(s, a, 1.0, "wifi")
            last = st.last or last
        check(delivered(a, rx, last, 1), "gui duoc luc dau (%s)"
              % (("Status = %s" % last.get("status")) if a.sink else ("%d yeu cau" % len(rx.items))))
        input("    >> TAT Wi-Fi/AP cua board, doi khoang 10 giay, bam Enter: ")
        before = len(rx.items)
        off = watch(s, a, 8 if a.sink else 5, "wifi-off")
        if a.sink:
            print("    luc mat Wi-Fi, tag Status da thay: %s" % dict(sorted(off.status.items())))
        input("    >> BAT lai Wi-Fi/AP, bam Enter roi doi board noi lai: ")
        t0 = time.time()
        last = {}
        while time.time() - t0 < a.wait * 2:
            if a.sink:
                if delivered(a, rx, last, 1):
                    break
            elif len(rx.items) > before:
                break
            st = watch(s, a, 1.0, "wifi-on")
            last = st.last or last
        if a.sink:
            check(delivered(a, rx, last, 1), "board gui lai duoc sau khi Wi-Fi tro lai: Status = %d (doc duoc %s); xem log sink"
                  % (a.reply_status, last.get("status")))
        else:
            check(len(rx.items) > before, "board gui lai duoc sau khi Wi-Fi tro lai (%d -> %d yeu cau)"
                  % (before, len(rx.items)))
    finally:
        rx.stop()
        if not a.keep:
            disable(s.c, a)


# ---------------------------------------------------------------- selftest, khong can board
def selftest():
    r = build_slot("http://10.0.0.5:8000/in", 2, 3, 87, (43, 40, 41, 42))
    assert len(r) == 320 and r[0] == 0x012B and r[1] == NONE and r[2:4] == [2, 3]
    assert r[4:7] == [43, 40, 0] and r[7:15] == [NONE] * 8 and r[15:18] == [41, 42, 0]
    assert r[18:20] == [0, 0], "dành rieng +18..+19 phai 0"
    assert r[20] == 0x6874 and r[64] == 0x7B22                      # 'ht' va '{"'
    long_url = "http://192.168.110.175:8082/api/v1/devices/3c2301075b33499f89975e8eafb2cd99/telemetry"
    assert len(long_url) == 85
    r87 = build_slot(long_url, 5, 5, 87, None)
    assert r87[20:64][-1] & 0xFF == 0, "thanh ghi Url cuoi phai ket thuc NUL"
    b = b"".join(bytes([v >> 8, v & 0xFF]) for v in r87[20:64]).split(b"\0")[0]
    assert b.decode() == long_url
    r79 = build_slot("http://h/x", 5, 5, 79, None)
    assert r79[18:24] == [0] * 6 and r79[24] == 0x6874
    assert to_s32(0xFFFF, 0xFFFF) == -1 and to_s32(0, 200) == 200
    try:
        pack("a" * 89, 44, True)
        raise AssertionError("phai tu choi chuoi 89 ky tu")
    except SystemExit:
        pass
    assert parse_sink("http://192.168.110.180:8000") == ("192.168.110.180", 8000)
    assert parse_sink("http://10.0.0.5") == ("10.0.0.5", 80)
    for bad in ("https://10.0.0.5:8000", "192.168.1.1:8000", "http://"):
        try:
            parse_sink(bad)
            raise AssertionError("phai tu choi --sink " + bad)
        except SystemExit:
            pass
    ext = argparse.Namespace(sink="http://h:1", reply_status=200)
    assert delivered(ext, ExternalSink(), {"status": 200}, 2)
    assert not delivered(ext, ExternalSink(), {"status": 0}, 1) and not delivered(ext, ExternalSink(), None, 1)
    own = argparse.Namespace(sink=None, reply_status=200)

    class _Rx:
        items = [1, 2]
    assert delivered(own, _Rx(), None, 2) and not delivered(own, _Rx(), None, 3)
    print("SELFTEST: DAT")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("target", help="COM7, dia chi IP cua board, hoac 'selftest'")
    ap.add_argument("--keys-h", help="splc_dev_keys.h (lay vendor secret, khong in khoa)")
    ap.add_argument("--unit", type=int, default=1)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--port-tcp", type=int, default=502)
    ap.add_argument("--link-timeout", type=float, default=6.0,
                    help="giay cho tra loi tren link; de lon de do tre khi connect chan khong thanh loi")
    ap.add_argument("--slot", type=int, default=15, help="slot HTTP dung de thu (0..15)")
    ap.add_argument("--layout", type=int, choices=(87, 79), default=87,
                    help="87: Url o +20..+63 (firmware moi); 79: Url o +24..+63 (firmware cu)")
    ap.add_argument("--tag-base", type=int, default=40,
                    help="chi so tag VREG0 (4 DI + 4 DO + 0 AI + 32 VFLAG = 40); dung cho Status/Done/Error/Busy")
    ap.add_argument("--ip", help="IP cua PC (mac dinh tu doan), board phai toi duoc IP nay")
    ap.add_argument("--port", type=int, default=8000, help="cong may chu HTTP tren PC")
    ap.add_argument("--sink", help="may chu co san, vi du http://192.168.110.180:8000 (http_sink.py); khi co, bo qua --ip/--port va khong mo may chu nhan cua script")
    ap.add_argument("--dead-ip", help="IP khong ton tai trong mang (mac dinh: IP PC doi so cuoi thanh .250)")
    ap.add_argument("--interval", type=int, default=2, help="PeriodicIntervalSec")
    ap.add_argument("--http-timeout", dest="http_timeout", type=int, default=3, help="TimeoutSec cua slot")
    ap.add_argument("--reply-status", type=int, default=200, help="ma HTTP may chu PC tra ve")
    ap.add_argument("--duration", type=int, default=60, help="giay cua kich ban stall")
    ap.add_argument("--leak-seconds", type=int, default=40, help="giay connect that bai cua kich ban leak")
    ap.add_argument("--wait", type=int, default=25, help="giay cho yeu cau toi may chu that")
    ap.add_argument("--poll-ms", type=int, default=100, help="nghi giua hai lan doc")
    ap.add_argument("--slow-ms", type=int, default=500, help="nguong tinh la lan doc cham")
    ap.add_argument("--stall-limit-ms", type=int, default=1500, help="do tre doc lon nhat chap nhan duoc")
    ap.add_argument("--only", choices=("ok", "stall", "leak", "wifi", "all"), default="all",
                    help="all = ok, stall, leak (wifi la tuong tac, chay rieng)")
    ap.add_argument("--keep", action="store_true", help="khong tat slot khi xong")
    ap.add_argument("-v", "--verbose", action="store_true")
    a = ap.parse_args()
    if a.target == "selftest":
        return selftest()
    if not a.keys_h:
        sys.exit("Can --keys-h")
    if not 0 <= a.slot <= 15:
        sys.exit("--slot phai 0..15")

    fails = 0

    def check(ok, text):
        nonlocal fails
        print(("PASS  " if ok else "FAIL  ") + text)
        fails += 0 if ok else 1

    sink_host = None
    if a.sink:
        sink_host, a.port = parse_sink(a.sink)
    s = Session(a)
    ip = sink_host or a.ip or th.local_ip()
    print("PC %s; slot %d; layout Url %d; tag Status/Done/Error/Busy = %d..%d" %
          (ip, a.slot, a.layout, a.tag_base, a.tag_base + 3))
    todo = {"all": ("ok", "stall", "leak"), "ok": ("ok",), "stall": ("stall",), "leak": ("leak",),
            "wifi": ("wifi",)}[a.only]
    runners = {"ok": scenario_ok, "stall": scenario_stall, "leak": scenario_leak, "wifi": scenario_wifi}
    for name in todo:
        runners[name](s, a, ip, check)
    print("TOTAL FAIL = %d   (so lan mat link trong ca phien: %d)" % (fails, s.lost))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())