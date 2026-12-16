#!/usr/bin/env python3
"""tcp_test_server.py - may chu TCP tren PC de thu khoi TCP Client cua board, co kiem tra tu dong.
Khong ghi gi len board. Chi nhan du lieu, in ra, va doi chieu voi cau hinh ban noi vao.

Chay (mac dinh khop cau hinh thu: cong 9000, Cyclic 5 s, reconnect 5 s, REG, HB 12 s):
  python tcp_test_server.py                                  (nghe 0.0.0.0:9000)
  python tcp_test_server.py --duration 120                   (tu dung sau 120 s, in tong ket)
  python tcp_test_server.py --close-after 20                 (server tu dong ket noi sau 20 s: thu nối lại)
  python tcp_test_server.py --reject-first 2                 (hai ket noi dau bi dong ngay)
  python tcp_test_server.py --reply OK                       (tra "OK" sau moi goi DATA: board phai bo qua)
  python tcp_test_server.py selftest                         (tu thu server bang client gia, khong can board)

Cach phan loai goi nhan duoc (TCP khong co ranh gioi, nen doan theo noi dung):
  REG  = chuoi --reg (mac dinh "REG") o DAU chunk;   HB = chuoi --hb (mac dinh "HB");   DATA = phan con lai.
  Template DATA KHONG duoc bat dau bang chuoi REG/HB. Neu hai goi bi gop thanh mot chunk thi duoc tach
  theo dau chunk (REG/HB truoc, phan con lai la DATA).

Kiem tra (FAIL in ra ngay, tong ket o cuoi; ma thoat 0 = khong FAIL, 2 = co FAIL):
  1. REG la goi DAU TIEN cua moi ket noi, va chi mot lan (khi --reg khac rong).
  2. HB cach nhau --hb-interval giay (+-tol), tinh tu luc gui REG (hoac luc nhan ket noi neu khong co REG).
  3. DATA lien tiep cach nhau --data-interval giay (+-tol) (chi khi --data-interval > 0).
  4. Mat HB / mat DATA: qua han (interval + tol) ma khong thay goi tiep.
  5. Noi lai: sau khi SERVER chu dong dong (--close-after, --reject-first), ket noi moi den trong khoang
     [reconnect - tol, reconnect + 1 + reconnect-slack] giay (board doc link moi 1 s nen phat hien tre toi da ~1 s).
     Chi dung khi mot khoi TCP dung ban noi nay (hai khoi cung IP se lan nhau).
  6. Khong co ket noi nao suot thoi gian chay (khi dung --duration).
Gioi han: so do thoi gian o PC, khong thay do tre cua Wi-Fi; dung --tol lon hon neu mang cham.
"""
import argparse
import socket
import sys
import threading
import time
from types import SimpleNamespace

RECV_POLL_S = 1.0   # sx_tcp.c RECV_POLL_MS: board doc link mo moi 1 s


def stamp():
    t = time.time()
    return time.strftime("%H:%M:%S", time.localtime(t)) + ".%03d" % (int(t * 1000) % 1000)


def make_args(**kw):
    d = dict(port=9000, reg="REG", hb="HB", hb_interval=12.0, data_interval=5.0, tol=1.5,
             reconnect=5.0, reconnect_slack=8.0, close_after=0.0, reject_first=0, reply="",
             duration=0.0, verbose=False)
    d.update(kw)
    return SimpleNamespace(**d)


class Server:
    def __init__(self, a, log=print):
        self.a = a
        self.log = log
        self.lock = threading.Lock()
        self.stop_ev = threading.Event()
        self.passes = 0
        self.fails = []
        self.stats = {"conns": 0, "REG": 0, "HB": 0, "DATA": 0}
        self.closed = {}              # ip -> (thoi diem dong, do server chu dong?)
        self.sock = None
        self.threads = []
        self.port = 0

    # ---------------------------------------------------------------- ket qua
    def ok(self, name, cond, detail=""):
        with self.lock:
            if cond:
                self.passes += 1
                if self.a.verbose:
                    self.log("[%s]   PASS %s %s" % (stamp(), name, detail))
            else:
                self.fails.append("%s %s" % (name, detail))
                self.log("[%s]   FAIL %s %s" % (stamp(), name, detail))

    # ---------------------------------------------------------------- phan loai
    def split(self, text):
        a = self.a
        out = []
        while True:
            if a.reg and text.startswith(a.reg):
                out.append(("REG", a.reg))
                text = text[len(a.reg):]
            elif a.hb and text.startswith(a.hb):
                out.append(("HB", a.hb))
                text = text[len(a.hb):]
            else:
                break
        if text:
            out.append(("DATA", text))
        return out

    # ---------------------------------------------------------------- su kien
    def event(self, st, kind, text, now):
        a = self.a
        cid = st["cid"]
        st["n"] += 1
        with self.lock:
            self.stats[kind] += 1
        self.log("[%s] #%d %s  +%5.2fs  %-4s %3d B  %r" %
                 (stamp(), cid, st["peer"], now - st["last_any"], kind, len(text), text[:120]))
        st["last_any"] = now

        if a.reg:
            if kind == "REG":
                self.ok("#%d REG la goi dau tien, mot lan" % cid, st["n"] == 1 and not st["seen_reg"])
                st["seen_reg"] = True
                st["base"] = now
            elif not st["seen_reg"]:
                self.ok("#%d %s den truoc REG" % (cid, kind), False)
        if kind == "HB" and a.hb_interval > 0:
            ref = st["last_hb"] if st["last_hb"] is not None else st["base"]
            gap = now - ref
            self.ok("#%d HB cach %.2f s (mong %g +-%g)" % (cid, gap, a.hb_interval, a.tol),
                    abs(gap - a.hb_interval) <= a.tol)
            st["last_hb"] = now
            st["hb_flag"] = False
        if kind == "DATA" and a.data_interval > 0:
            if st["last_data"] is not None:
                gap = now - st["last_data"]
                self.ok("#%d DATA cach %.2f s (mong %g +-%g)" % (cid, gap, a.data_interval, a.tol),
                        abs(gap - a.data_interval) <= a.tol)
            st["last_data"] = now
            st["data_flag"] = False

    def watch(self, st, now):
        """Mat goi: qua han ma khong thay goi tiep (bao mot lan moi dot mat)."""
        a = self.a
        cid = st["cid"]
        if a.hb_interval > 0 and a.hb:
            ref = st["last_hb"] if st["last_hb"] is not None else st["base"]
            if now - ref > a.hb_interval + a.tol and not st["hb_flag"]:
                st["hb_flag"] = True
                self.ok("#%d mat HB (da %.1f s)" % (cid, now - ref), False)
        if a.data_interval > 0 and st["last_data"] is not None:
            if now - st["last_data"] > a.data_interval + a.tol and not st["data_flag"]:
                st["data_flag"] = True
                self.ok("#%d mat DATA (da %.1f s)" % (cid, now - st["last_data"]), False)

    # ---------------------------------------------------------------- mot ket noi
    def handle(self, s, peer, cid, forced_reject):
        a = self.a
        now = time.monotonic()
        ip = peer[0]
        st = {"cid": cid, "peer": "%s:%d" % peer, "n": 0, "seen_reg": False, "base": now,
              "last_any": now, "last_hb": None, "last_data": None, "hb_flag": False, "data_flag": False}
        prev = self.closed.pop(ip, None)
        if prev is not None and prev[1] and a.reconnect > 0:
            gap = now - prev[0]
            lo = a.reconnect - a.tol
            hi = a.reconnect + RECV_POLL_S + a.reconnect_slack
            self.ok("#%d noi lai sau %.2f s (mong %g..%g)" % (cid, gap, lo, hi), lo <= gap <= hi)
        self.log("[%s] #%d %s  nhan ket noi%s" % (stamp(), cid, st["peer"],
                                                     " (se dong ngay: --reject-first)" if forced_reject else ""))
        forced = False
        end = "board dong"
        s.settimeout(0.25)
        try:
            if forced_reject:
                forced = True
                end = "server dong ngay"
            else:
                deadline = now + a.close_after if a.close_after > 0 else None
                while not self.stop_ev.is_set():
                    t = time.monotonic()
                    if deadline is not None and t >= deadline:
                        forced = True
                        end = "server dong sau %g s (--close-after)" % a.close_after
                        break
                    try:
                        data = s.recv(4096)
                    except socket.timeout:
                        self.watch(st, time.monotonic())
                        continue
                    except OSError:
                        end = "loi ket noi (board reset/RST)"
                        break
                    if not data:
                        end = "board dong ket noi (FIN)"
                        break
                    t = time.monotonic()
                    for kind, text in self.split(data.decode("latin-1")):
                        self.event(st, kind, text, t)
                        if kind == "DATA" and a.reply:
                            try:
                                s.sendall(a.reply.encode("latin-1"))
                            except OSError:
                                pass
                    self.watch(st, t)
                else:
                    end = "server dung"
        finally:
            try:
                s.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            s.close()
            with self.lock:
                self.closed[ip] = (time.monotonic(), forced)
            self.log("[%s] #%d %s  dong: %s, %d goi" % (stamp(), cid, st["peer"], end, st["n"]))

    # ---------------------------------------------------------------- vong nghe
    def start(self):
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.sock.bind(("0.0.0.0", self.a.port))
        self.sock.listen(8)
        self.sock.settimeout(0.25)
        self.port = self.sock.getsockname()[1]
        t = threading.Thread(target=self._accept_loop, daemon=True)
        t.start()
        self.threads.append(t)
        return self.port

    def _accept_loop(self):
        cid = 0
        while not self.stop_ev.is_set():
            try:
                s, peer = self.sock.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            cid += 1
            with self.lock:
                self.stats["conns"] += 1
            t = threading.Thread(target=self.handle, args=(s, peer, cid, cid <= self.a.reject_first),
                                 daemon=True)
            t.start()
            self.threads.append(t)

    def stop(self):
        self.stop_ev.set()
        try:
            self.sock.close()
        except OSError:
            pass
        for t in self.threads:
            t.join(timeout=2.0)

    def summary(self, ran_with_duration):
        if ran_with_duration:
            self.ok("co it nhat mot ket noi trong luc chay", self.stats["conns"] > 0)
        s = self.stats
        self.log("")
        self.log("Tong ket: %d ket noi, %d REG, %d HB, %d DATA; %d PASS, %d FAIL" %
                 (s["conns"], s["REG"], s["HB"], s["DATA"], self.passes, len(self.fails)))
        for f in self.fails:
            self.log("  FAIL: %s" % f)
        self.log("KET QUA: %s" % ("TAT CA DAT" if not self.fails else "CO FAIL"))
        return 0 if not self.fails else 2


# ====================================================================== selftest
def _client(port, steps):
    """steps: danh sach (delay_truoc_s, bytes) hoac ('close',): tu nhan ket noi, gui theo lich."""
    s = socket.create_connection(("127.0.0.1", port), timeout=3)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    for step in steps:
        time.sleep(step[0])
        if len(step) > 1:
            s.sendall(step[1])
    return s


def _run(a, body):
    logs = []
    srv = Server(a, log=lambda m: logs.append(m))
    port = srv.start()
    try:
        body(port)
    finally:
        srv.stop()
    return srv


def selftest():
    bad = []

    def check(name, cond):
        print("%s  %s" % ("PASS" if cond else "FAIL", name))
        if not cond:
            bad.append(name)

    base = dict(port=0, hb_interval=1.0, data_interval=0.5, tol=0.35, reconnect=1.0, reconnect_slack=3.0)

    def fast(**over):
        d = dict(base)
        d.update(over)
        return make_args(**d)

    # 1. client dung: REG roi DATA moi 0,5 s, HB moi 1 s (lech 0,2 s de khong gop chunk)
    def good(port):
        steps = [(0.0, b"REG")]
        t = 0.0
        sched = []
        for k in range(1, 7):                       # DATA luc 0.5 .. 3.0 s
            sched.append((k * 0.5, b"data%d" % k))
        for k in range(1, 3):                       # HB luc 1.0, 2.0 s (tinh tu REG) -> dat sau DATA 0.05 s
            sched.append((k * 1.0 + 0.05, b"HB"))
        sched.sort()
        last = 0.0
        for when, payload in sched:
            steps.append((when - last, payload))
            last = when
        s = _client(port, steps)
        time.sleep(0.3)
        s.close()
    srv = _run(fast(), good)
    check("client dung: 0 FAIL", not srv.fails)
    check("client dung: dem REG=1, HB=2, DATA=6",
          (srv.stats["REG"], srv.stats["HB"], srv.stats["DATA"]) == (1, 2, 6))

    # 2. HB den truoc REG
    def hb_first(port):
        s = _client(port, [(0.0, b"HB"), (0.1, b"REG")])
        time.sleep(0.3)
        s.close()
    srv = _run(fast(), hb_first)
    check("HB truoc REG bi bat", any("truoc REG" in f for f in srv.fails))
    check("REG khong phai goi dau bi bat", any("REG la goi dau" in f for f in srv.fails))

    # 3. REG lap lai
    def reg_twice(port):
        s = _client(port, [(0.0, b"REG"), (0.2, b"REG")])
        time.sleep(0.3)
        s.close()
    srv = _run(fast(hb_interval=0, data_interval=0), reg_twice)
    check("REG lap lai bi bat", any("REG la goi dau" in f for f in srv.fails))

    # 4. DATA sai chu ky (0,5 roi 1,5 s)
    def bad_data(port):
        s = _client(port, [(0.0, b"REG"), (0.5, b"d1"), (1.5, b"d2")])
        time.sleep(0.3)
        s.close()
    srv = _run(fast(hb_interval=0), bad_data)
    check("DATA sai chu ky bi bat", any("DATA cach" in f for f in srv.fails))

    # 5. mat HB (chi REG roi im)
    def no_hb(port):
        s = _client(port, [(0.0, b"REG")])
        time.sleep(2.0)
        s.close()
    srv = _run(fast(data_interval=0), no_hb)
    check("mat HB bi bat", any("mat HB" in f for f in srv.fails))

    # 6. mat DATA (mot DATA roi im)
    def no_data(port):
        s = _client(port, [(0.0, b"REG"), (0.2, b"d1")])
        time.sleep(1.3)
        s.close()
    srv = _run(fast(hb_interval=0), no_data)
    check("mat DATA bi bat", any("mat DATA" in f for f in srv.fails))

    # 7. noi lai dung han (server dong sau 0,5 s, client doi 1,1 s roi noi lai), hai vong
    def recon(delay):
        def body(port):
            for _ in range(3):
                s = _client(port, [(0.0, b"REG")])
                s.settimeout(3)
                try:
                    s.recv(10)                        # cho server dong
                except OSError:
                    pass
                s.close()
                time.sleep(delay)
        return body
    srv = _run(fast(hb_interval=0, data_interval=0, close_after=0.5), recon(1.1))
    check("noi lai dung han: 0 FAIL", not srv.fails and srv.stats["conns"] == 3)
    srv = _run(fast(hb_interval=0, data_interval=0, close_after=0.5), recon(0.1))
    check("noi lai qua som bi bat", any("noi lai sau" in f for f in srv.fails))

    # 8. --reject-first: hai ket noi dau bi dong ngay, ket noi thu ba song
    def rej(port):
        for _ in range(2):
            s = socket.create_connection(("127.0.0.1", port), timeout=3)
            s.settimeout(2)
            try:
                got = s.recv(10)
            except OSError:
                got = b"x"
            check("reject-first: server dong ngay", got == b"")
            s.close()
            time.sleep(1.05)
        s = _client(port, [(0.0, b"REG")])
        time.sleep(0.4)
        s.close()
    srv = _run(fast(hb_interval=0, data_interval=0, reject_first=2), rej)
    check("reject-first: 0 FAIL, 3 ket noi", not srv.fails and srv.stats["conns"] == 3)

    # 9. --reply: tra loi sau DATA, client nhan duoc
    got = []

    def rep(port):
        s = _client(port, [(0.0, b"REG"), (0.2, b"d1")])
        s.settimeout(1)
        try:
            got.append(s.recv(10))
        except OSError:
            pass
        s.close()
    _run(fast(hb_interval=0, data_interval=0, reply="OK"), rep)
    check("reply: client nhan OK", got == [b"OK"])

    # 10. gop chunk: "REGd1" tach thanh REG + DATA
    def coalesced(port):
        s = _client(port, [(0.0, b"REGd1")])
        time.sleep(0.3)
        s.close()
    srv = _run(fast(hb_interval=0, data_interval=0), coalesced)
    check("chunk gop REG+DATA tach dung, 0 FAIL",
          not srv.fails and (srv.stats["REG"], srv.stats["DATA"]) == (1, 1))

    print()
    print("SELFTEST: %s" % ("TAT CA DAT" if not bad else "CO %d FAIL: %s" % (len(bad), "; ".join(bad))))
    return 0 if not bad else 1


# ====================================================================== main
def main():
    if len(sys.argv) > 1 and sys.argv[1] == "selftest":
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=9000)
    ap.add_argument("--reg", default="REG", help="chuoi Registration ('' = khong kiem tra REG)")
    ap.add_argument("--hb", default="HB", help="chuoi Heartbeat ('' = khong kiem tra HB)")
    ap.add_argument("--hb-interval", type=float, default=12.0, help="giay; 0 = khong kiem tra chu ky HB")
    ap.add_argument("--data-interval", type=float, default=5.0, help="giay (Cyclic); 0 = khong kiem tra chu ky DATA")
    ap.add_argument("--tol", type=float, default=1.5, help="sai so cho phep, giay")
    ap.add_argument("--reconnect", type=float, default=5.0, help="reconnect_delay_sec cua khoi; 0 = khong kiem tra noi lai")
    ap.add_argument("--reconnect-slack", type=float, default=8.0, help="thoi gian toi da them cho Connect + REG, giay")
    ap.add_argument("--close-after", type=float, default=0.0, help="server tu dong ket noi sau n giay (0 = khong)")
    ap.add_argument("--reject-first", type=int, default=0, help="n ket noi dau bi dong ngay")
    ap.add_argument("--reply", default="", help="tra chuoi nay sau moi goi DATA")
    ap.add_argument("--duration", type=float, default=0.0, help="tu dung sau n giay (0 = chay den Ctrl+C)")
    ap.add_argument("-v", "--verbose", action="store_true", help="in ca dong PASS")
    a = ap.parse_args()

    srv = Server(a, log=lambda m: (print(m), sys.stdout.flush()))
    port = srv.start()
    print("Nghe 0.0.0.0:%d  REG=%r HB=%r (%g s) DATA moi %g s  tol %g  reconnect %g s%s%s. Ctrl+C de dung." %
          (port, a.reg, a.hb, a.hb_interval, a.data_interval, a.tol, a.reconnect,
           "  close-after %g s" % a.close_after if a.close_after else "",
           "  reject-first %d" % a.reject_first if a.reject_first else ""))
    t0 = time.monotonic()
    try:
        while not (a.duration and time.monotonic() - t0 >= a.duration):
            time.sleep(0.2)
    except KeyboardInterrupt:
        pass
    srv.stop()
    return srv.summary(a.duration > 0)


if __name__ == "__main__":
    sys.exit(main())