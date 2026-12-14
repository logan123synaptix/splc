#!/usr/bin/env python3
"""May chu hung HTTP tren PC: in moi yeu cau board gui toi (IP nguon, dong yeu cau, header, body).
Khong ghi gi len board. Chay: python .\\test\\http_sink.py   (mac dinh cong 8000, tra 200)
"""
import argparse
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class Sink(BaseHTTPRequestHandler):
    reply_status = 200
    protocol_version = "HTTP/1.1"

    def _handle(self):
        n = int(self.headers.get("Content-Length") or 0)
        body = self.rfile.read(n) if n else b""
        t = time.strftime("%H:%M:%S")
        print("[%s] %s:%d  %s %s  (%d B)" % (t, self.client_address[0], self.client_address[1],
                                            self.command, self.path, len(body)))
        for k, v in self.headers.items():
            print("    %s: %s" % (k, v))
        print("    body: %s" % body.decode("utf-8", "replace"))
        sys.stdout.flush()
        self.send_response(Sink.reply_status)
        self.send_header("Content-Length", "0")
        self.send_header("Connection", "close")
        self.end_headers()

    do_GET = do_POST = do_PUT = do_PATCH = do_DELETE = _handle

    def log_message(self, fmt, *args):
        pass


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8000)
    ap.add_argument("--reply-status", type=int, default=200)
    a = ap.parse_args()
    Sink.reply_status = a.reply_status
    print("Nghe cong %d, tra %d. Ctrl+C de dung." % (a.port, a.reply_status))
    try:
        ThreadingHTTPServer(("0.0.0.0", a.port), Sink).serve_forever()
    except KeyboardInterrupt:
        pass


main()