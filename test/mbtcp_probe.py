#!/usr/bin/env python3
"""
mbtcp_probe.py - measures the Modbus TCP slave (ST67, non-OS) from the PC side. READ-ONLY: only FC03 of the
registers that tcp_probe.py already reads (0x0000 descriptor). No pymodbus needed, standard library only.

  python mbtcp_probe.py latency  IP [--interval 0.2] [--duration 600] [--timeout 1.0]
  python mbtcp_probe.py connect  IP [--cycles 100] [--pause 0.5]
  python mbtcp_probe.py hold     IP [--hold 90] [--after-request]
  python mbtcp_probe.py selftest                      (runs against a local fake slave, no board)

latency : one connection, one FC03 every --interval s. Histogram of the round trip as the MASTER sees it, count
          of timeouts, and for each timeout whether the answer arrived late (MCU slow) or never (MCU dropped it:
          look for "answer too late" in the board log).
connect : open, one FC03, close, repeat. Connect time, first-answer time, failures. Run it BEFORE and AFTER any
          change to the listener handling (the 5 s lockout experiment).
hold    : client A connects and stays silent (or does one request, with --after-request, then stays silent);
          client B tries every second. Shows how long B is blocked (the firmware has a 60 s idle timeout).
"""
import argparse, socket, struct, sys, threading, time

EDGES = [50, 100, 250, 450, 500, 1000, 2000]          # ms
LABELS = ["<50", "<100", "<250", "<450", "<500", "<1000", "<2000", ">=2000"]


def hist_add(h, ms):
    i = 0
    while i < len(EDGES) and ms >= EDGES[i]:
        i += 1
    h[i] += 1


def hist_str(h):
    return "  ".join(f"{l}:{n}" for l, n in zip(LABELS, h))


def req(tid, unit, addr, count):
    return struct.pack(">HHHBBHH", tid & 0xFFFF, 0, 6, unit, 3, addr, count)


class Conn:
    """A socket plus its receive buffer, so no byte is lost and every answer is matched by transaction id."""
    def __init__(self, sock):
        self.sock = sock
        self.buf = b""
        self.stale = 0                     # answers that arrived for an older request (discarded)

    def frame(self, deadline):
        """One complete MBAP frame or None on timeout. Raises ConnectionError when the peer closed."""
        while True:
            if len(self.buf) >= 6:
                need = 6 + struct.unpack(">H", self.buf[4:6])[0]
                if len(self.buf) >= need:
                    fr, self.buf = self.buf[:need], self.buf[need:]
                    return fr
            left = deadline - time.monotonic()
            if left <= 0:
                return None
            self.sock.settimeout(left)
            try:
                d = self.sock.recv(512)
            except socket.timeout:
                return None
            if not d:
                raise ConnectionError("peer closed")
            self.buf += d

    def close(self):
        """Orderly close (FIN): shutdown first, then close. Safe to call twice."""
        _OPEN.discard(self)
        try:
            self.sock.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass
        try:
            self.sock.close()
        except OSError:
            pass


_OPEN = set()                              # every Conn still open: closed on exit, error or Ctrl+C


def close_all():
    for c in list(_OPEN):
        c.close()


def connect(host, port, timeout=3.0):
    t0 = time.monotonic()
    s = socket.create_connection((host, port), timeout=timeout)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    c = Conn(s)
    _OPEN.add(c)
    return c, (time.monotonic() - t0) * 1000.0


def connect_retry(a, tries=6):
    """connect() that reports failures instead of raising: returns Conn or None."""
    for i in range(1, tries + 1):
        t0 = time.monotonic()
        try:
            c, ms = connect(a.host, a.port)
            if i > 1:
                print(f"  (connected on try {i}, after earlier failures)")
            return c
        except OSError as e:
            print(f"  connect try {i}/{tries} failed after {(time.monotonic() - t0) * 1000:.0f} ms: {e.__class__.__name__}")
            time.sleep(a.pause)
    return None


def wait_tid(c, tid, deadline):
    """Waits for the answer of `tid`; frames of other ids are counted in c.stale and dropped."""
    while True:
        fr = c.frame(deadline)
        if fr is None:
            return None
        if struct.unpack(">H", fr[:2])[0] == (tid & 0xFFFF):
            return fr
        c.stale += 1


def one_request(c, tid, a, timeout):
    """Returns (rtt_ms or None, late_ms or None). late_ms: the answer came after `timeout` (within 4 s more)."""
    t0 = time.monotonic()
    c.sock.sendall(req(tid, a.unit, a.addr, a.count))
    if wait_tid(c, tid, t0 + timeout) is not None:
        return (time.monotonic() - t0) * 1000.0, None
    if wait_tid(c, tid, t0 + timeout + 4.0) is not None:
        return None, (time.monotonic() - t0) * 1000.0
    return None, None


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p / 100.0))] if v else 0.0


def cmd_latency(a):
    s, ct = connect(a.host, a.port)
    print(f"connected in {ct:.0f} ms; FC03 0x{a.addr:04X} x{a.count} every {a.interval}s for {a.duration}s")
    h = [0] * (len(EDGES) + 1)
    n = to_late = to_never = 0
    worst = 0.0
    rtts = []
    first = True
    t_start = t_rep = time.monotonic()
    tid = 0
    while time.monotonic() - t_start < a.duration:
        tid += 1
        tq = time.monotonic()
        try:
            rtt, late = one_request(s, tid, a, a.timeout)
        except (ConnectionError, OSError) as e:
            print(f"[{time.monotonic()-t_start:7.1f}s] connection lost: {e}; reconnecting")
            s.close()
            try:
                s, ct = connect(a.host, a.port)
            except OSError as e2:
                print(f"   reconnect failed: {e2}")
                first = True
                time.sleep(1.0)
                s = None
            if s is None:
                continue
            continue
        n += 1
        if rtt is not None:
            rtts.append(rtt)
            hist_add(h, rtt)
            if first:
                print(f"first request on this connection: {rtt:.0f} ms")
            worst = max(worst, rtt)
            if rtt >= 450:
                print(f"[{time.monotonic()-t_start:7.1f}s] slow answer: {rtt:.0f} ms")
        elif late is not None:
            to_late += 1
            hist_add(h, late)
            print(f"[{time.monotonic()-t_start:7.1f}s] TIMEOUT (> {a.timeout}s), answer arrived late: {late:.0f} ms")
        else:
            to_never += 1
            print(f"[{time.monotonic()-t_start:7.1f}s] TIMEOUT, no answer in {a.timeout+4:.0f} s (request #{tid}{' = FIRST on this connection' if first else ''}; dropped by the MCU?)")
        first = False
        if time.monotonic() - t_rep >= 30:
            t_rep = time.monotonic()
            print(f"  ... {n} req | {hist_str(h)} | timeouts late={to_late} never={to_never}")
        time.sleep(max(0.0, a.interval - (time.monotonic() - tq)))
    print(f"\nrequests={n} worst={worst:.0f} ms timeouts: answered late={to_late}, never={to_never}")
    print("round trip histogram (ms): " + hist_str(h))
    print(f"round trip p50={pct(rtts,50):.0f} p95={pct(rtts,95):.0f} p99={pct(rtts,99):.0f} ms; stale answers discarded: {s.stale if s else 0}")
    if s:
        s.close()
    return 0


def cmd_size(a):
    """FC03 with growing register counts: the answer grows up to 125 registers (259-byte ADU, the Modbus maximum)."""
    sizes = [int(x) for x in a.sizes.split(",")]
    c, ms = connect(a.host, a.port)
    print(f"connected in {ms:.0f} ms; FC03 addr 0x{a.addr:04X}, {a.reps} requests per size, every {a.interval}s")
    tid = 1
    bad = 0
    for n in sizes:
        rtts, fails, wrong = [], 0, 0
        for _ in range(a.reps):
            tid += 1
            t0 = time.monotonic()
            try:
                c.sock.sendall(req(tid, a.unit, a.addr, n))
                fr = wait_tid(c, tid, t0 + a.timeout)
            except (ConnectionError, OSError) as e:
                print(f"  count={n}: connection lost ({e}); reconnecting")
                c.close()
                c, _ = connect(a.host, a.port)
                fails += 1
                continue
            if fr is None:
                fails += 1
            else:
                rtts.append((time.monotonic() - t0) * 1000.0)
                if len(fr) != 9 + 2 * n or fr[7] != 3:       # exception frame (fc|0x80) or wrong length
                    wrong += 1
            time.sleep(a.interval)
        bad += fails + wrong
        print(f"  count={n:3d} (answer {9 + 2 * n:3d} B): ok={len(rtts) - wrong} timeout={fails} wrong/exception={wrong}"
              f"  p50={pct(rtts, 50):.0f} max={max(rtts, default=0):.0f} ms")
    c.close()
    print("size sweep: " + ("PASS" if bad == 0 else f"{bad} problem(s)"))
    return 0 if bad == 0 else 1


def cmd_oversize(a):
    """One frame whose MBAP length field is larger than a plain Modbus frame (secure frames are ~1065 B)."""
    for ln in [int(x) for x in a.lengths.split(",")]:
        c = connect_retry(a)
        if c is None:
            print(f"  MBAP length={ln:4d}: could not connect (board not accepting TCP?)")
            continue
        c.sock.sendall(struct.pack(">HHHBB", 1, 0, ln, a.unit, 3) + bytes(ln - 2))
        t0 = time.monotonic()
        try:
            fr = c.frame(t0 + 3.0)
            what = "no answer in 3 s, connection still open" if fr is None else f"answer {len(fr)} B, fc=0x{fr[7]:02X}"
        except (ConnectionError, OSError) as e:
            what = f"connection closed by the MCU after {(time.monotonic() - t0) * 1000:.0f} ms ({e.__class__.__name__})"
        print(f"  MBAP length={ln:4d} (frame {6 + ln} B): {what}")
        c.close()
        time.sleep(a.pause)
    return 0


def cmd_connect(a):
    fails = 0
    ct_l, rt_l = [], []
    for i in range(a.cycles):
        try:
            s, ct = connect(a.host, a.port)
            rtt, late = one_request(s, i + 1, a, a.timeout)
            s.close()
            if rtt is None:
                fails += 1
                print(f"cycle {i+1}: connected in {ct:.0f} ms but NO answer in {a.timeout}s")
            else:
                ct_l.append(ct)
                rt_l.append(rtt)
        except OSError as e:
            fails += 1
            print(f"cycle {i+1}: FAILED: {e}")
        time.sleep(a.pause)
    def st(v):
        return f"min={min(v):.0f} avg={sum(v)/len(v):.0f} max={max(v):.0f} ms" if v else "n/a"
    print(f"\ncycles={a.cycles} failures={fails}\nconnect time: {st(ct_l)}\nfirst answer: {st(rt_l)}")
    return 0


def cmd_hold(a):
    print(f"A connects{' + one request' if a.after_request else ''} and stays silent for {a.hold}s; B tries every 1 s")
    sa, ct = connect(a.host, a.port)
    if a.after_request:
        rtt, _ = one_request(sa, 1, a, a.timeout)
        print(f"A request: {'%.0f ms' % rtt if rtt is not None else 'no answer'}")
    t0 = time.monotonic()
    got = None
    while time.monotonic() - t0 < a.hold:
        time.sleep(1.0)
        try:
            sb, ctb = connect(a.host, a.port, timeout=2.0)
            rtt, _ = one_request(sb, 7, a, 2.0)
            sb.close()
            if rtt is not None:
                got = time.monotonic() - t0
                print(f"B served after {got:.1f} s (connect {ctb:.0f} ms, answer {rtt:.0f} ms) while A was still open")
                break
            print(f"  t={time.monotonic()-t0:5.1f}s B connected but no answer")
        except OSError as e:
            print(f"  t={time.monotonic()-t0:5.1f}s B refused/failed: {e}")
    if got is None:
        print("B was never served while A stayed silent; closing A and retrying B")
    sa.close()
    t1 = time.monotonic()
    for _ in range(20):
        try:
            sb, ctb = connect(a.host, a.port, timeout=2.0)
            rtt, _ = one_request(sb, 8, a, 2.0)
            sb.close()
            if rtt is not None:
                print(f"after A closed: B served in {time.monotonic()-t1:.1f} s")
                return 0
        except OSError:
            pass
        time.sleep(1.0)
    print("B still not served 20 s after A closed")
    return 1


# ---- local fake slave for --selftest (no board needed) ------------------------------------------------------
def fake_slave(port, stop, slow_every=7, slow_s=0.6):
    srv = socket.socket(); srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port)); srv.listen(1); srv.settimeout(0.2)
    n = 0
    while not stop.is_set():
        try:
            c, _ = srv.accept()
        except socket.timeout:
            continue
        c.settimeout(0.2)
        while not stop.is_set():
            try:
                d = c.recv(512)
            except socket.timeout:
                continue
            except OSError:
                break
            if not d:
                break
            n += 1
            tid, _, _, unit, fc, addr, cnt = struct.unpack(">HHHBBHH", d[:12])
            if n % slow_every == 0:
                time.sleep(slow_s)
            c.sendall(struct.pack(">HHHBBB", tid, 0, 3 + 2 * cnt, unit, fc, 2 * cnt) + b"\x00\x01" * cnt)
        c.close()
    srv.close()


def selftest():
    stop = threading.Event()
    th = threading.Thread(target=fake_slave, args=(15020, stop), daemon=True); th.start()
    time.sleep(0.3)
    ns = argparse.Namespace(host="127.0.0.1", port=15020, unit=1, addr=0, count=10, interval=0.05, duration=4,
                            timeout=0.5, cycles=5, pause=0.05, hold=3, after_request=True,
                            sizes="1,10,125", reps=3, lengths="254,300")
    print("--- latency"); cmd_latency(ns)
    print("--- connect"); cmd_connect(ns)
    print("--- size"); cmd_size(ns)
    stop.set(); th.join(1.0)
    print("selftest finished")
    return 0


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("mode", choices=["latency", "connect", "hold", "size", "oversize", "selftest"])
    p.add_argument("host", nargs="?")
    p.add_argument("--port", type=int, default=5020)
    p.add_argument("--unit", type=int, default=1)
    p.add_argument("--addr", type=lambda x: int(x, 0), default=0x0000)
    p.add_argument("--count", type=int, default=10)
    p.add_argument("--interval", type=float, default=0.2)
    p.add_argument("--duration", type=float, default=600)
    p.add_argument("--timeout", type=float, default=1.0)
    p.add_argument("--sizes", default="1,10,30,60,100,125")
    p.add_argument("--reps", type=int, default=30)
    p.add_argument("--lengths", default="254,255,300,600,1065")
    p.add_argument("--cycles", type=int, default=100)
    p.add_argument("--pause", type=float, default=0.5)
    p.add_argument("--hold", type=float, default=90)
    p.add_argument("--after-request", action="store_true")
    a = p.parse_args()
    if a.mode == "selftest":
        return selftest()
    if not a.host:
        p.error("host is required")
    try:
        return {"latency": cmd_latency, "connect": cmd_connect, "hold": cmd_hold, "size": cmd_size, "oversize": cmd_oversize}[a.mode](a)
    except KeyboardInterrupt:
        print("\ninterrupted: closing the connection")
        return 130
    finally:
        close_all()


if __name__ == "__main__":
    sys.exit(main())