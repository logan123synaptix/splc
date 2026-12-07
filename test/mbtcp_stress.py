#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
mbtcp_stress.py - bai test do ben cua board (Modbus TCP slave + MQTT) tu may PC.

Dat vao repo mesh_wf (nhanh non_os):  SynaptixSDK/components/st67/test/board/mbtcp_stress.py

CHI DUNG LENH DOC (FC03). Script KHONG BAO GIO ghi thanh ghi, khong nap rule, khong doi cau hinh.
Rieng MQTT: neu ban bat kiem tra MQTT dau-cuoi, script se GUI LENH cua ban LAP LAI nhieu lan.
=> CHI dung lenh vo hai (lenh doc trang thai / echo / lenh len mot dau ra khong noi tai).
   Dung bao gio dung lenh dong/mo cua that.

Yeu cau: Python 3.8+. Modbus TCP chi dung thu vien chuan.
Tuy chon:  pip install paho-mqtt   (kiem tra MQTT dau-cuoi)
           pip install pyserial    (ghi log UART cua board de doi chieu thoi gian)

Vi du:
  python mbtcp_stress.py --ip 192.168.110.45
  python mbtcp_stress.py --ip 192.168.110.45 --level 4 --chaos-min 10 --soak-min 10 \
      --mqtt-host 192.168.110.10 --mqtt-cmd-topic dev/45/commands --mqtt-cmd-payload '{"cmd":"ping"}' \
      --mqtt-resp-topic dev/45/response --serial COM7
  python mbtcp_stress.py --ip 192.168.110.45 --only manual_ap_off     (tu tay tat/bat AP)
  python mbtcp_stress.py --list

Cac muc (level):
  1  co ban: do do tre, anh chup thanh ghi trang thai, MQTT dau-cuoi
  2  khung loi / bien giao thuc (khong gay hai, board phai tra exception hoac bo qua, roi van song)
  3  lam dung ket noi: RST, nua dong, nhieu ket noi, flood, goi tung byte, treo giua khung,
     client im lang, proxy gia lap mang xau (tre, cat manh, dung hinh 2 s, RST giua chung)
  4  chaos ngau nhien (co --seed de tai hien) va soak dai
  Sau MOI kich ban: doi board tra loi lai (do thoi gian hoi phuc), kiem tra MQTT dau-cuoi (neu cau hinh),
  so sanh thanh ghi trang thai voi luc dau.

Ket qua: PASS / INFO / WARN / FAIL. Thoat 1 neu co FAIL.
Luu y: mat goi that / jitter that o tang Wi-Fi KHONG gia lap duoc tu PC. Xem phan "THU CONG" o cuoi file.
"""
import argparse
import collections
import json
import os
import random
import socket
import struct
import sys
import threading
import time

T0 = time.time()
LOGF = None


def log(msg):
    line = "[%8.2f] %s" % (time.time() - T0, msg)
    print(line, flush=True)
    if LOGF:
        LOGF.write(line + "\n")
        LOGF.flush()


# ----------------------------------------------------------------------------- Modbus TCP

class ModbusError(Exception):
    pass


_tid = 0


def next_tid():
    global _tid
    _tid = (_tid + 1) & 0xFFFF
    return _tid


def frame(tid, unit, pdu, proto=0, length=None):
    if length is None:
        length = len(pdu) + 1
    return struct.pack(">HHHB", tid, proto, length, unit) + pdu


def read_exact(sock, n, deadline):
    buf = b""
    while len(buf) < n:
        rem = deadline - time.time()
        if rem <= 0:
            raise socket.timeout("timeout")
        sock.settimeout(rem)
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("closed by device")
        buf += chunk
    return buf


def read_response(sock, timeout):
    deadline = time.time() + timeout
    hdr = read_exact(sock, 7, deadline)
    tid, _proto, length, unit = struct.unpack(">HHHB", hdr)
    if length < 1 or length > 260:
        raise ModbusError("bad length %d" % length)
    pdu = read_exact(sock, length - 1, deadline)
    return tid, unit, pdu


def read_req(tid, unit, addr, qty, fc=3):
    return frame(tid, unit, struct.pack(">BHH", fc, addr, qty))


def req_read(sock, addr, qty, unit, fc=3, timeout=3.0):
    """Tra ve (regs | None, ma_exception, thoi_gian_s)."""
    tid = next_tid()
    t = time.time()
    sock.sendall(read_req(tid, unit, addr, qty, fc))
    rtid, _runit, pdu = read_response(sock, timeout)
    dt = time.time() - t
    if rtid != tid:
        raise ModbusError("transaction id %d != %d" % (rtid, tid))
    if len(pdu) >= 2 and (pdu[0] & 0x80):
        return None, pdu[1], dt
    n = pdu[1]
    return struct.unpack(">%dH" % (n // 2), pdu[2:2 + n]), 0, dt


def open_sock(args, timeout=None):
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    s.settimeout(timeout or args.connect_timeout)
    try:
        s.connect((args.ip, args.port))
    except Exception:
        s.close()
        raise
    return s


def close(s):
    try:
        if s:
            s.close()
    except OSError:
        pass


def rst(s):
    """Dong bang RST (khong gui FIN): mo phong client chet / rut mang."""
    if s is None:
        return
    for fmt in ("ii", "hh"):
        try:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack(fmt, 1, 0))
            break
        except (OSError, struct.error):
            continue
    close(s)


# ----------------------------------------------------------------------------- tien ich do

def alive_once(args):
    s = None
    try:
        s = open_sock(args)
        _r, exc, dt = req_read(s, args.live_addr, args.live_qty, args.unit, timeout=args.resp_timeout)
        return True, dt
    except Exception as e:  # noqa
        return False, "%s: %s" % (type(e).__name__, e)
    finally:
        close(s)


def wait_alive(args, max_wait):
    """(thoi_gian_hoi_phuc_s | None, thong_tin)."""
    t = time.time()
    while True:
        ok, info = alive_once(args)
        if ok:
            return time.time() - t, info
        if time.time() - t >= max_wait:
            return None, info
        time.sleep(0.5)


def snapshot(args):
    snap = {}
    s = open_sock(args)
    try:
        for a, q in args.status_regs:
            regs, exc, _dt = req_read(s, a, q, args.unit, timeout=args.resp_timeout)
            snap[(a, q)] = tuple(regs) if regs is not None else ("exception", exc)
    finally:
        close(s)
    return snap


def fmt_snap(snap):
    return "  ".join("0x%04X[%d]=%s" % (a, q, " ".join("%04X" % v if isinstance(v, int) else str(v)
                                                      for v in vals)) for (a, q), vals in sorted(snap.items()))


RANK = {"PASS": 0, "INFO": 1, "WARN": 2, "FAIL": 3}
RESULTS = []
BASELINE = {}


def worst(a, b):
    return a if RANK[a] >= RANK[b] else b


def record(level, name, status, detail=""):
    RESULTS.append((level, name, status, detail))
    log("%-4s L%d %-26s %s" % (status, level, name, detail))


def grade_recovery(args, t):
    if t is None:
        return "FAIL"
    if t <= args.recover_ok:
        return "PASS"
    if t <= args.recover_warn:
        return "WARN"
    return "FAIL"


# ----------------------------------------------------------------------------- MQTT dau-cuoi (tuy chon)

class MqttProbe:
    def __init__(self, args):
        self.args = args
        self.enabled = bool(args.mqtt_host and args.mqtt_cmd_topic and args.mqtt_resp_topic)
        self.client = None
        self.msgs = collections.deque()
        self.lock = threading.Lock()
        self.n = 0
        self.connected = threading.Event()

    def start(self):
        if not self.enabled:
            log("MQTT: khong cau hinh (can --mqtt-host, --mqtt-cmd-topic, --mqtt-resp-topic): chi kiem Modbus")
            return
        try:
            import paho.mqtt.client as mqtt
        except ImportError:
            log("MQTT: thieu paho-mqtt (pip install paho-mqtt): TAT kiem MQTT dau-cuoi")
            self.enabled = False
            return
        cid = "mbtcp-stress-%d" % os.getpid()
        try:
            c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=cid)
        except AttributeError:
            c = mqtt.Client(client_id=cid)
        if self.args.mqtt_user:
            c.username_pw_set(self.args.mqtt_user, self.args.mqtt_pass)
        if self.args.mqtt_tls:
            c.tls_set()

        def on_connect(cl, _u, _f, rc, *_a):
            cl.subscribe(self.args.mqtt_resp_topic, qos=self.args.mqtt_qos)
            self.connected.set()

        def on_message(_cl, _u, msg):
            with self.lock:
                self.msgs.append((time.time(), msg.payload))

        def on_disconnect(_cl, *_a):
            self.connected.clear()

        c.on_connect = on_connect
        c.on_message = on_message
        c.on_disconnect = on_disconnect
        c.reconnect_delay_set(1, 10)
        c.connect_async(self.args.mqtt_host, self.args.mqtt_port, keepalive=30)
        c.loop_start()
        self.client = c
        if not self.connected.wait(10):
            log("MQTT: PC chua noi duoc broker %s:%d sau 10 s (tiep tuc thu lai)" %
                (self.args.mqtt_host, self.args.mqtt_port))

    def stop(self):
        if self.client:
            self.client.loop_stop()
            self.client.disconnect()

    def roundtrip(self, timeout):
        """Thoi gian tu luc gui lenh den luc co phan hoi, hoac None."""
        with self.lock:
            self.msgs.clear()
        self.n += 1
        payload = self.args.mqtt_cmd_payload.replace("{n}", str(self.n))
        t = time.time()
        self.client.publish(self.args.mqtt_cmd_topic, payload, qos=self.args.mqtt_qos)
        end = t + timeout
        exp = self.args.mqtt_expect.replace("{n}", str(self.n)) if self.args.mqtt_expect else None
        # So khop bo qua khoang trang: {"seq": 11} == {"seq":11}
        exp_b = b"".join(exp.encode().split()) if exp else b""
        while time.time() < end:
            with self.lock:
                for ts, p in self.msgs:
                    if not exp or exp_b in b"".join(bytes(p).split()):
                        return ts - t
            time.sleep(0.05)
        return None

    def check(self, max_wait):
        """(thoi_gian_hoi_phuc_s | None, so_lan_thu)."""
        if not self.enabled:
            return None, 0
        t = time.time()
        tries = 0
        while True:
            tries += 1
            dt = self.roundtrip(self.args.mqtt_timeout)
            if dt is not None:
                return time.time() - t, tries
            if time.time() - t >= max_wait:
                return None, tries


# ----------------------------------------------------------------------------- UART board (tuy chon)

class SerialTap:
    KEYS = ("too late", "no answer", " took ", "reset", "stall", "assert", "fault", "watchdog",
            "closed:", "dropped", "accept", "error", "fail", "timeout")

    def __init__(self, args):
        self.args = args
        self.ser = None
        self.f = None
        self.stop = threading.Event()

    def start(self):
        if not self.args.serial:
            return
        try:
            import serial
        except ImportError:
            log("UART: thieu pyserial (pip install pyserial): bo qua log board")
            return
        try:
            self.ser = serial.Serial(self.args.serial, self.args.baud, timeout=0.2)
        except Exception as e:  # noqa
            log("UART: khong mo duoc %s: %s" % (self.args.serial, e))
            return
        self.f = open(self.args.out + ".device.log", "w", encoding="utf-8", errors="replace")
        threading.Thread(target=self._run, daemon=True).start()
        log("UART: ghi log board vao %s.device.log" % self.args.out)

    def _run(self):
        buf = b""
        while not self.stop.is_set():
            try:
                d = self.ser.read(256)
            except Exception:
                break
            if not d:
                continue
            buf += d
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode("utf-8", "replace").rstrip("\r")
                self.f.write("[%8.2f] %s\n" % (time.time() - T0, text))
                self.f.flush()
                low = text.lower()
                if any(k in low for k in self.KEYS):
                    log("DEVICE> " + text)

    def mark(self, text):
        if self.f:
            self.f.write("[%8.2f] ======== %s\n" % (time.time() - T0, text))
            self.f.flush()

    def close(self):
        self.stop.set()
        if self.ser:
            self.ser.close()
        if self.f:
            self.f.close()


# ----------------------------------------------------------------------------- kich ban: muc 1

def sc_latency(args):
    lat, fails = [], 0
    s = None
    for _ in range(args.latency_n):
        try:
            if s is None:
                s = open_sock(args)
            _r, _e, dt = req_read(s, args.load_addr, args.load_qty, args.unit, timeout=args.resp_timeout)
            lat.append(dt)
        except Exception:  # noqa
            fails += 1
            close(s)
            s = None
    close(s)
    if not lat:
        return "FAIL", "khong co phan hoi nao (%d/%d loi)" % (fails, args.latency_n)
    lat.sort()
    p95 = lat[int(len(lat) * 0.95) - 1] if len(lat) >= 20 else lat[-1]
    d = "n=%d loi=%d min=%.0f avg=%.0f p95=%.0f max=%.0f ms (doc %d thanh ghi)" % (
        len(lat), fails, lat[0] * 1e3, sum(lat) / len(lat) * 1e3, p95 * 1e3, lat[-1] * 1e3, args.load_qty)
    if fails:
        return "FAIL", d
    if lat[-1] > 0.5:
        return "WARN", d + "  (>500 ms: bang nguong 'answer too late' cua engine)"
    return "PASS", d


def sc_status_snapshot(args):
    snap = snapshot(args)
    BASELINE.update(snap)
    return "INFO", fmt_snap(snap)


# ----------------------------------------------------------------------------- kich ban: muc 2

def raw_exchange(args, data, wait=3.0, then_wait=0.0):
    s = open_sock(args)
    try:
        s.sendall(data)
        try:
            _t, _u, pdu = read_response(s, wait)
            if pdu and (pdu[0] & 0x80):
                return "exception 0x%02X" % pdu[1]
            return "tra loi binh thuong (%d B)" % len(pdu)
        except socket.timeout:
            return "khong tra loi trong %.0f s" % wait
        except ConnectionError:
            return "board dong ket noi"
        except ModbusError as e:
            return "phan hoi la: %s" % e
    finally:
        if then_wait:
            time.sleep(then_wait)
        close(s)


def mk_raw(name, builder, wait=3.0):
    def fn(args):
        return "INFO", raw_exchange(args, builder(args), wait)
    fn.__name__ = name
    return fn


def sc_two_frames(args):
    s = open_sock(args)
    try:
        t1, t2 = next_tid(), next_tid()
        s.sendall(read_req(t1, args.unit, args.live_addr, args.live_qty) +
                  read_req(t2, args.unit, args.live_addr, args.live_qty))
        got = 0
        try:
            for _ in range(2):
                read_response(s, args.resp_timeout)
                got += 1
        except Exception:  # noqa
            pass
        return ("PASS" if got == 2 else "FAIL"), "2 khung trong 1 goi TCP: nhan %d/2 phan hoi" % got
    finally:
        close(s)


def sc_trailing_garbage(args):
    s = open_sock(args)
    try:
        s.sendall(read_req(next_tid(), args.unit, args.live_addr, args.live_qty) + os.urandom(30))
        try:
            read_response(s, args.resp_timeout)
            first = "phan hoi dau OK"
        except Exception as e:  # noqa
            first = "phan hoi dau: %s" % e
        return "INFO", first
    finally:
        close(s)


# ----------------------------------------------------------------------------- kich ban: muc 3

def sc_rst_after_request(args, n=None):
    n = n or args.cycles
    ok = fail = 0
    for _ in range(n):
        try:
            s = open_sock(args)
            s.sendall(read_req(next_tid(), args.unit, args.load_addr, args.load_qty))
            rst(s)
            ok += 1
        except Exception:  # noqa
            fail += 1
    return ("WARN" if fail else "PASS"), "%d lan gui roi RST khong doc; connect loi %d" % (ok, fail)


def sc_half_close(args):
    s = open_sock(args)
    try:
        s.sendall(read_req(next_tid(), args.unit, args.live_addr, args.live_qty))
        s.shutdown(socket.SHUT_WR)
        try:
            read_response(s, args.resp_timeout)
            return "INFO", "nua dong (FIN sau request): van nhan phan hoi"
        except Exception as e:  # noqa
            return "INFO", "nua dong: %s" % e
    finally:
        close(s)


def sc_silent_hold(args, hold=None):
    """Client A noi roi im lang; client B co vao duoc khong va sau bao lau (client cu chiem slot)."""
    limit = hold if hold is not None else args.recover_max
    a = open_sock(args)
    t = time.time()
    try:
        while True:
            ok, _info = alive_once(args)
            if ok:
                took = time.time() - t
                st = "PASS" if took <= args.recover_ok else ("WARN" if took <= args.recover_warn else "FAIL")
                return st, "client B vao duoc sau %.1f s trong luc client A im lang (idle timeout board = 60 s)" % took
            if time.time() - t >= limit:
                return ("WARN" if hold is not None else "FAIL"), \
                    "client B KHONG vao duoc trong %.0f s trong luc client A im lang" % limit
            time.sleep(1.0)
    finally:
        close(a)


def sc_storm_graceful(args):
    ok = fail = 0
    t0 = time.time()
    for _ in range(args.cycles):
        s = None
        try:
            s = open_sock(args)
            req_read(s, args.live_addr, args.live_qty, args.unit, timeout=args.resp_timeout)
            ok += 1
        except Exception:  # noqa
            fail += 1
        finally:
            close(s)
    st = "PASS" if fail == 0 else ("WARN" if ok >= 0.8 * args.cycles else "FAIL")
    return st, "%d connect-doc-dong: dung %d, loi %d, %.1f s" % (args.cycles, ok, fail, time.time() - t0)


def sc_storm_rst(args, n=None):
    n = n or args.cycles
    ok = fail = 0
    for _ in range(n):
        try:
            rst(open_sock(args))
            ok += 1
        except Exception:  # noqa
            fail += 1
    return ("WARN" if fail else "PASS"), "%d connect roi RST ngay (khong gui gi); connect loi %d" % (ok, fail)


def sc_multi_connect(args):
    socks, served, refused = [], 0, 0
    try:
        for _ in range(6):
            try:
                socks.append(open_sock(args, timeout=3.0))
            except Exception:  # noqa
                refused += 1
        for s in socks:
            try:
                req_read(s, args.live_addr, args.live_qty, args.unit, timeout=4.0)
                served += 1
            except Exception:  # noqa
                pass
        return "INFO", "mo %d ket noi dong thoi (bi tu choi %d), duoc phuc vu %d" % (len(socks), refused, served)
    finally:
        for s in socks:
            close(s)


def sc_pipeline_flood(args, n=None):
    n = n or args.flood
    s = open_sock(args)
    sent = got = 0
    t0 = time.time()
    try:
        s.settimeout(5.0)
        try:
            for _ in range(n):
                s.sendall(read_req(next_tid(), args.unit, args.load_addr, args.load_qty))
                sent += 1
        except Exception:  # noqa
            pass
        try:
            while got < sent:
                read_response(s, 10.0)
                got += 1
        except Exception:  # noqa
            pass
        d = "gui %d yeu cau lien tiep khong doi, nhan %d phan hoi, %.1f s" % (sent, got, time.time() - t0)
        return ("PASS" if got == n else "WARN"), d
    finally:
        close(s)


def sc_slow_bytes(args, delay=None):
    delay = delay if delay is not None else args.slow_delay
    s = open_sock(args)
    try:
        data = read_req(next_tid(), args.unit, args.live_addr, args.live_qty)
        for b in data:
            s.sendall(bytes([b]))
            time.sleep(delay)
        try:
            _t, _u, _p = read_response(s, args.resp_timeout)
            return "PASS", "goi tung byte moi %.2f s (%.1f s tong): van tra loi" % (delay, delay * len(data))
        except Exception as e:  # noqa
            return "INFO", "goi tung byte moi %.2f s: %s" % (delay, e)
    finally:
        close(s)


def sc_stall_mid(args, stall=None):
    stall = stall if stall is not None else args.stall
    s = open_sock(args)
    try:
        data = read_req(next_tid(), args.unit, args.live_addr, args.live_qty)
        s.sendall(data[:8])
        time.sleep(stall)
        s.sendall(data[8:])
        try:
            read_response(s, args.resp_timeout)
            return "PASS", "dung giua khung %.1f s roi gui not: van tra loi" % stall
        except Exception as e:  # noqa
            return "INFO", "dung giua khung %.1f s: %s" % (stall, e)
    finally:
        close(s)


def sc_abort_mid_response(args, n=None):
    n = n or max(3, args.cycles // 3)
    done = 0
    for _ in range(n):
        s = None
        try:
            s = open_sock(args)
            s.sendall(b"".join(read_req(next_tid(), args.unit, args.load_addr, args.load_qty) for _ in range(10)))
            s.settimeout(2.0)
            try:
                s.recv(5)
            except Exception:  # noqa
                pass
            done += 1
        except Exception:  # noqa
            pass
        finally:
            rst(s)
    return "PASS", "%d lan: gui 10 yeu cau, doc 5 byte roi RST giua luc board dang tra loi" % done


def sc_proxy_impair(args, n=None):
    """Proxy cuc bo xen giua PC va board: tre, cat manh 1-8 byte, dung hinh 2 s, RST giua chung."""
    n = n or args.proxy_n
    rnd = random.Random(args.seed)
    lsock = socket.socket()
    lsock.bind(("127.0.0.1", 0))
    lsock.listen(5)
    port = lsock.getsockname()[1]
    stop = threading.Event()

    def pipe(src, dst):
        try:
            while not stop.is_set():
                src.settimeout(0.5)
                try:
                    d = src.recv(4096)
                except socket.timeout:
                    continue
                if not d:
                    break
                i = 0
                while i < len(d):
                    k = rnd.choice((1, 2, 3, 5, 8))
                    chunk = d[i:i + k]
                    i += k
                    time.sleep(rnd.random() * args.proxy_delay)
                    if rnd.random() < 0.01:
                        time.sleep(2.0)
                    dst.sendall(chunk)
        except Exception:  # noqa
            pass
        finally:
            for x in (src, dst):
                try:
                    x.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass

    def acceptor():
        lsock.settimeout(0.5)
        while not stop.is_set():
            try:
                c, _ = lsock.accept()
            except socket.timeout:
                continue
            except OSError:
                break
            try:
                u = open_sock(args)
            except Exception:  # noqa
                close(c)
                continue
            threading.Thread(target=pipe, args=(c, u), daemon=True).start()
            threading.Thread(target=pipe, args=(u, c), daemon=True).start()

    th = threading.Thread(target=acceptor, daemon=True)
    th.start()
    ok = fail = 0
    lat = []
    try:
        for i in range(n):
            s = None
            try:
                s = socket.create_connection(("127.0.0.1", port), timeout=3.0)
                if i % 10 == 9:                       # moi 10 lan: gui roi RST giua chung
                    s.sendall(read_req(next_tid(), args.unit, args.live_addr, args.live_qty)[:6])
                    rst(s)
                    s = None
                    continue
                _r, _e, dt = req_read(s, args.live_addr, args.live_qty, args.unit, timeout=args.resp_timeout + 4)
                lat.append(dt)
                ok += 1
            except Exception:  # noqa
                fail += 1
            finally:
                close(s)
    finally:
        stop.set()
        close(lsock)
        th.join(2)
    d = "qua proxy xau: dung %d, loi %d" % (ok, fail)
    if lat:
        d += ", tre max %.0f ms" % (max(lat) * 1e3)
    return ("PASS" if fail == 0 else ("WARN" if ok >= 0.9 * (ok + fail) else "FAIL")), d


# ----------------------------------------------------------------------------- THU CONG

def sc_manual_ap_off(args):
    """Tat AP/router bang tay (mo phong mat Wi-Fi) de do duong recovery (hardware reset ST67)."""
    print("\n>>> TAT AP/router (hoac rut cap WAN neu board noi LAN). Doi %d s roi bam Enter de BAT lai..."
          % args.manual_off_s)
    input("    Bam Enter ngay khi da TAT: ")
    t_off = time.time()
    print("    Dang tinh gio mat mang. Bam Enter khi da BAT lai AP.")
    input("    Bam Enter khi da BAT: ")
    t_on = time.time()
    t, info = wait_alive(args, args.recover_max * 2)
    d = "mat mang %.0f s; Modbus hoi phuc %s sau khi bat AP" % (
        t_on - t_off, ("sau %.1f s" % t) if t is not None else "KHONG hoi phuc")
    return grade_recovery(args, t), d


# ----------------------------------------------------------------------------- muc 4

def sc_soak(args):
    end = time.time() + args.soak_min * 60
    s = None
    n = fail = reconn = 0
    worst_dt = 0.0
    mq_fail = mq_n = 0
    next_mq = time.time() + args.mqtt_every
    consec = 0
    while time.time() < end:
        try:
            if s is None or n % 20 == 0:
                close(s)
                s = open_sock(args)
                reconn += 1
            _r, _e, dt = req_read(s, args.live_addr, args.live_qty, args.unit, timeout=args.resp_timeout)
            worst_dt = max(worst_dt, dt)
            consec = 0
        except Exception as e:  # noqa
            fail += 1
            consec += 1
            close(s)
            s = None
            log("   soak: loi doc #%d: %s" % (fail, e))
            if consec >= 10:
                close(s)
                return "FAIL", "10 loi lien tiep sau %d lan doc" % n
        n += 1
        if MQTT.enabled and time.time() >= next_mq:
            next_mq = time.time() + args.mqtt_every
            mq_n += 1
            dt = MQTT.roundtrip(args.mqtt_timeout)
            if dt is None:
                mq_fail += 1
                log("   soak: MQTT khong phan hoi (lan %d)" % mq_n)
        time.sleep(args.soak_interval)
    close(s)
    d = "%d lan doc, loi %d, ket noi lai %d, tre max %.0f ms; MQTT %d/%d loi" % (
        n, fail, reconn, worst_dt * 1e3, mq_fail, mq_n)
    return ("FAIL" if (fail or mq_fail) else "PASS"), d


def sc_chaos(args):
    rnd = random.Random(args.seed)
    actions = [
        ("rst_after_request", lambda: sc_rst_after_request(args, rnd.randint(2, 8))),
        ("storm_rst", lambda: sc_storm_rst(args, rnd.randint(5, 20))),
        ("pipeline_flood", lambda: sc_pipeline_flood(args, rnd.randint(10, 60))),
        ("slow_bytes", lambda: sc_slow_bytes(args, rnd.choice((0.05, 0.1, 0.3, 0.5)))),
        ("stall_mid", lambda: sc_stall_mid(args, rnd.uniform(0.5, 6.0))),
        ("abort_mid_response", lambda: sc_abort_mid_response(args, rnd.randint(2, 6))),
        ("multi_connect", lambda: sc_multi_connect(args)),
        ("silent_hold_short", lambda: sc_silent_hold(args, hold=rnd.randint(3, 12))),
        ("garbage", lambda: ("INFO", raw_exchange(args, os.urandom(rnd.randint(1, 80)), 2.0))),
        ("len_huge", lambda: ("INFO", raw_exchange(
            args, frame(next_tid(), args.unit, b"\x03\x2e\x00", length=0xFFFF), 3.0))),
        ("truncated_header", lambda: ("INFO", raw_exchange(args, b"\x00\x01\x00", 2.0, then_wait=2.0))),
    ]
    end = time.time() + args.chaos_min * 60
    count = 0
    max_rec = 0.0
    bad = []
    while time.time() < end:
        name, fn = rnd.choice(actions)
        count += 1
        TAP.mark("chaos #%d %s" % (count, name))
        try:
            st, d = fn()
        except Exception as e:  # noqa
            st, d = "INFO", "ngoai le phia PC: %s" % e
        t, info = wait_alive(args, args.recover_warn)
        if t is None:
            log("   chaos #%d %s: board KHONG tra loi lai trong %.0f s (%s)" % (count, name, args.recover_warn, info))
            return "FAIL", "sau %d hanh dong, hanh dong cuoi '%s' (seed=%d) lam board khong tra loi" % (
                count, name, args.seed)
        max_rec = max(max_rec, t)
        if t > args.recover_ok:
            bad.append("%s:%.1fs" % (name, t))
            log("   chaos #%d %s: hoi phuc cham %.1f s" % (count, name, t))
        if MQTT.enabled and count % args.mqtt_every_n == 0:
            mt, tries = MQTT.check(args.mqtt_wait)
            if mt is None:
                return "FAIL", ("sau %d hanh dong (seed=%d, cuoi '%s'): Modbus SONG nhung MQTT KHONG phan hoi "
                                "- dung trieu chung buoi sang" % (count, args.seed, name))
    d = "%d hanh dong ngau nhien (seed=%d), hoi phuc max %.1f s%s" % (
        count, args.seed, max_rec, ("; cham: " + ", ".join(bad[:6])) if bad else "")
    return ("WARN" if bad else "PASS"), d


# ----------------------------------------------------------------------------- bang kich ban

def scenarios():
    S = []
    add = lambda lvl, name, fn, slow=False: S.append((lvl, name, fn, slow))   # noqa
    add(1, "latency", sc_latency)
    add(1, "status_snapshot", sc_status_snapshot)
    add(2, "illegal_function", mk_raw("illegal_function", lambda a: frame(next_tid(), a.unit, b"\x63\x00\x00\x00\x01")))
    add(2, "quantity_zero", mk_raw("quantity_zero", lambda a: read_req(next_tid(), a.unit, a.live_addr, 0)))
    add(2, "quantity_126", mk_raw("quantity_126", lambda a: read_req(next_tid(), a.unit, a.live_addr, 126)))
    add(2, "address_out_of_range", mk_raw("address_out_of_range", lambda a: read_req(next_tid(), a.unit, 0xFFFF, 125)))
    add(2, "bad_protocol_id", mk_raw("bad_protocol_id", lambda a: frame(
        next_tid(), a.unit, struct.pack(">BHH", 3, a.live_addr, a.live_qty), proto=1)))
    add(2, "wrong_unit_id", mk_raw("wrong_unit_id", lambda a: read_req(next_tid(), 0xF7, a.live_addr, a.live_qty)))
    add(2, "length_too_short", mk_raw("length_too_short", lambda a: frame(next_tid(), a.unit, b"", length=1)))
    add(2, "length_huge", mk_raw("length_huge", lambda a: frame(
        next_tid(), a.unit, b"\x03\x2e\x00", length=0xFFFF), wait=5.0))
    add(2, "garbage_64", mk_raw("garbage_64", lambda a: os.urandom(64)))
    add(2, "truncated_header", mk_raw("truncated_header", lambda a: b"\x00\x01\x00", wait=5.0))
    add(2, "truncated_pdu", mk_raw("truncated_pdu", lambda a: frame(
        next_tid(), a.unit, b"\x03\x2e\x00", length=6), wait=5.0))
    add(2, "two_frames_one_segment", sc_two_frames)
    add(2, "trailing_garbage", sc_trailing_garbage)
    add(3, "rst_after_request", sc_rst_after_request)
    add(3, "half_close", sc_half_close)
    add(3, "storm_graceful", sc_storm_graceful)
    add(3, "storm_rst", sc_storm_rst)
    add(3, "multi_connect", sc_multi_connect)
    add(3, "pipeline_flood", sc_pipeline_flood)
    add(3, "slow_bytes_fast", lambda a: sc_slow_bytes(a, a.slow_delay))
    add(3, "slow_bytes_1s", lambda a: sc_slow_bytes(a, 1.0), slow=True)
    add(3, "stall_mid_frame", sc_stall_mid)
    add(3, "abort_mid_response", sc_abort_mid_response)
    add(3, "proxy_impair", sc_proxy_impair)
    add(3, "silent_hold", sc_silent_hold, slow=True)
    add(4, "chaos", sc_chaos)
    add(4, "soak", sc_soak)
    add(9, "manual_ap_off", sc_manual_ap_off)       # chi chay khi dung --only
    return S


MQTT = None
TAP = None


def run_one(args, level, name, fn):
    log("---- L%d %s" % (level, name))
    TAP.mark("L%d %s" % (level, name))
    st, detail = "INFO", ""
    try:
        st, detail = fn(args)
    except Exception as e:  # noqa
        st, detail = "FAIL", "ngoai le: %s: %s" % (type(e).__name__, e)

    if level == 1 and name == "status_snapshot":
        record(level, name, st, detail)
        return
    t, info = wait_alive(args, args.recover_max)
    gr = grade_recovery(args, t)
    if t is None:
        detail += "  | board KHONG tra loi lai trong %.0f s (%s)" % (args.recover_max, info)
    elif t > args.recover_ok:
        detail += "  | hoi phuc sau %.1f s" % t
    st = worst(st, gr)

    if MQTT.enabled and name not in ("chaos", "soak"):
        mt, tries = MQTT.check(args.mqtt_wait)
        if mt is None:
            if not MQTT.connected.is_set():
                detail += "  | PC dang MAT KET NOI broker MQTT: ket qua MQTT khong dung de ket luan ve board"
            else:
                detail += "  | MQTT KHONG phan hoi sau %.0f s trong khi Modbus %s" % (
                    args.mqtt_wait, "song" if t is not None else "cung chet")
            st = "FAIL"
        elif mt > args.mqtt_slow:
            detail += "  | MQTT hoi phuc sau %.1f s (%d lan thu)" % (mt, tries)
            st = worst(st, "WARN")
    if t is not None and BASELINE:
        try:
            now = snapshot(args)
            diff = {k: v for k, v in now.items() if BASELINE.get(k) != v}
            if diff:
                detail += "  | thanh ghi trang thai DOI so voi luc dau: " + fmt_snap(diff)
        except Exception:  # noqa
            pass
    record(level, name, st, detail)


def parse_regs(items):
    out = []
    for it in items:
        a, q = it.split(":")
        out.append((int(a, 0), int(q, 0)))
    return out


def main():
    global LOGF, MQTT, TAP
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--ip", help="IP cua board, vd 192.168.110.45")
    ap.add_argument("--port", type=int, default=502)
    ap.add_argument("--unit", type=int, default=1, help="Modbus unit id (mac dinh 1)")
    ap.add_argument("--level", type=int, default=3, help="chay cac muc <= LEVEL (mac dinh 3; 4 = chaos + soak)")
    ap.add_argument("--only", help="chi chay cac kich ban nay (phay), vd latency,storm_rst. Xem --list")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--skip-slow", action="store_true", help="bo silent_hold va slow_bytes_1s")
    ap.add_argument("--seed", type=int, default=12345, help="seed cho chaos/proxy (tai hien)")
    ap.add_argument("--out", help="tien to file log (mac dinh mbtcp_test_<ip>_<gio>)")
    g = ap.add_argument_group("thanh ghi")
    g.add_argument("--live-addr", type=lambda x: int(x, 0), default=0x2EE1, help="thanh ghi doc de biet board song")
    g.add_argument("--live-qty", type=int, default=2)
    g.add_argument("--load-addr", type=lambda x: int(x, 0), default=0x2E00, help="khoi doc lon (tao tai)")
    g.add_argument("--load-qty", type=int, default=96)
    g.add_argument("--status-reg", action="append", metavar="ADDR:COUNT",
                   help="thanh ghi trang thai de so voi luc dau (lap duoc). Mac dinh 0x2E54:12 va 0x2EE1:2")
    t = ap.add_argument_group("thoi gian")
    t.add_argument("--connect-timeout", type=float, default=5.0)
    t.add_argument("--resp-timeout", type=float, default=3.0)
    t.add_argument("--recover-ok", type=float, default=5.0, help="hoi phuc <= giay nay = PASS")
    t.add_argument("--recover-warn", type=float, default=65.0, help="<= giay nay = WARN (idle timeout 60 s)")
    t.add_argument("--recover-max", type=float, default=90.0, help="doi toi da truoc khi FAIL")
    n = ap.add_argument_group("cuong do")
    n.add_argument("--latency-n", type=int, default=100)
    n.add_argument("--cycles", type=int, default=30)
    n.add_argument("--flood", type=int, default=100)
    n.add_argument("--slow-delay", type=float, default=0.2)
    n.add_argument("--stall", type=float, default=4.0)
    n.add_argument("--proxy-n", type=int, default=60)
    n.add_argument("--proxy-delay", type=float, default=0.05)
    n.add_argument("--chaos-min", type=float, default=5.0)
    n.add_argument("--soak-min", type=float, default=5.0)
    n.add_argument("--soak-interval", type=float, default=1.0)
    n.add_argument("--manual-off-s", type=int, default=120)
    m = ap.add_argument_group("MQTT dau-cuoi (tuy chon). DUNG LENH VO HAI: se bi gui lap lai")
    m.add_argument("--mqtt-host")
    m.add_argument("--mqtt-port", type=int, default=1883)
    m.add_argument("--mqtt-user")
    m.add_argument("--mqtt-pass")
    m.add_argument("--mqtt-tls", action="store_true")
    m.add_argument("--mqtt-qos", type=int, default=0)
    m.add_argument("--mqtt-cmd-topic")
    m.add_argument("--mqtt-cmd-payload", default="{}", help="co the chua {n} = so thu tu")
    m.add_argument("--mqtt-resp-topic")
    m.add_argument("--mqtt-expect", help="chuoi phai co trong phan hoi, co the chua {n} (mac dinh: bat ky)")
    m.add_argument("--mqtt-timeout", type=float, default=5.0, help="cho phan hoi moi lan thu")
    m.add_argument("--mqtt-wait", type=float, default=20.0, help="cho toi da sau moi kich ban truoc khi FAIL")
    m.add_argument("--mqtt-slow", type=float, default=8.0, help="hoi phuc MQTT > giay nay = WARN")
    m.add_argument("--mqtt-every", type=float, default=30.0, help="soak: moi bao nhieu giay thu MQTT")
    m.add_argument("--mqtt-every-n", type=int, default=5, help="chaos: thu MQTT moi N hanh dong")
    u = ap.add_argument_group("UART board (tuy chon)")
    u.add_argument("--serial", help="cong COM log cua board, vd COM7 hoac /dev/ttyUSB0")
    u.add_argument("--baud", type=int, default=115200)
    args = ap.parse_args()
    if args.mqtt_cmd_payload and args.mqtt_cmd_payload.lstrip().startswith("{"):
        try:
            json.loads(args.mqtt_cmd_payload.replace("{n}", "1"))
        except ValueError:
            ap.error("--mqtt-cmd-payload khong phai JSON hop le: %r. "
                     "Neu dung Windows PowerShell 5.1, dau \" bi xoa: viet "
                     "'{\\\"seq\\\":{n}}' hoac dung --%% sau ten script."
                     % args.mqtt_cmd_payload)

    S = scenarios()
    if args.list:
        for lvl, name, _fn, slow in S:
            print("L%d  %-24s%s" % (lvl, name, "  (cham)" if slow else ""))
        return 0
    if not args.ip:
        ap.error("can --ip")
    args.status_regs = parse_regs(args.status_reg) if args.status_reg else [(0x2E54, 12), (0x2EE1, 2)]
    if not args.out:
        args.out = "mbtcp_test_%s_%s" % (args.ip, time.strftime("%Y%m%d_%H%M%S"))
    LOGF = open(args.out + ".log", "w", encoding="utf-8")
    log("mbtcp_stress -> %s:%d unit %d   (log: %s.log)  seed=%d" % (args.ip, args.port, args.unit, args.out, args.seed))
    log("CHI DOC (FC03). Khong ghi thanh ghi, khong nap rule.")

    MQTT = MqttProbe(args)
    TAP = SerialTap(args)
    TAP.start()
    MQTT.start()

    ok, info = alive_once(args)
    if not ok:
        log("Board khong tra loi o %s:%d (%s). Dung." % (args.ip, args.port, info))
        return 2

    only = set(x.strip() for x in args.only.split(",")) if args.only else None
    try:
        for lvl, name, fn, slow in S:
            if only is not None:
                if name not in only:
                    continue
            else:
                if lvl > args.level or lvl == 9:
                    continue
                if slow and args.skip_slow:
                    continue
            run_one(args, lvl, name, fn)
    except KeyboardInterrupt:
        log("Bi ngat tay (Ctrl+C)")
    finally:
        if MQTT.enabled:
            mt, _tries = MQTT.check(args.mqtt_wait)
            record(0, "final_mqtt_check", "PASS" if mt is not None else "FAIL",
                   ("MQTT phan hoi sau %.1f s" % mt) if mt is not None else "MQTT khong phan hoi o cuoi")
        t, info = wait_alive(args, args.recover_max)
        record(0, "final_modbus_check", grade_recovery(args, t),
               ("Modbus tra loi sau %.1f s" % t) if t is not None else "Modbus khong tra loi o cuoi")
        MQTT.stop()
        TAP.close()

    log("=" * 78)
    cnt = collections.Counter(r[2] for r in RESULTS)
    for lvl, name, st, d in RESULTS:
        log("%-4s L%d %-26s %s" % (st, lvl, name, d[:110] if st in ("WARN", "FAIL") else ""))
    log("TONG: PASS %d  INFO %d  WARN %d  FAIL %d" % (cnt["PASS"], cnt["INFO"], cnt["WARN"], cnt["FAIL"]))
    LOGF.close()
    return 1 if cnt["FAIL"] else 0


if __name__ == "__main__":
    sys.exit(main())

# ------------------------------------------------------------------------------------------------
# THU CONG (khong lam duoc tu script): mang xau that o tang Wi-Fi
#  - Mat goi / tre / jitter: Linux router hoac may lam AP:  tc qdisc add dev <if> root netem delay 200ms 100ms loss 10%
#    Windows: cong cu "clumsy" (dung WinDivert) tren may PC lam hotspot.
#  - Roi song Wi-Fi: dat board o xa AP den khi RSSI thap, hoac boc giay bac.
#  - Mat AP: --only manual_ap_off  (kiem hardware reset ST67 + noi lai + MQTT hoi phuc).
#  - Mat broker MQTT: tat broker 2 phut roi bat (xem board tu noi lai, Subscribe con khong).
#  - Cup dien: rut nguon luc dang nap rule (kiem Flash khong hong).
#  Moi kich ban tren: chay script voi --only latency,status_snapshot truoc va sau, keo them --mqtt-*.
# ------------------------------------------------------------------------------------------------