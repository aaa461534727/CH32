#!/usr/bin/env python3

import argparse
import base64
import http.client
import http.server
import json
import os
import random
import re
import socket
import socketserver
import struct
import subprocess
import sys
import threading
import time
import urllib.parse
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple


PAGE_TO_WS_CMDS: Dict[str, List[str]] = {
    "/index.html": ["get_dev_info", "get_fw_info", "get_net_info", "get_lte_info", "get_sys_info"],
    "/network.html": ["get_netcfg"],
    "/system.html": ["get_sys_info", "get_ntp_config"],
    "/config.html": ["get_uart_config"],
    "/terminal.html": ["get_uart_config"],
    "/mqtt.html": ["get_mqtt_config"],
    "/gps.html": ["get_gps_config", "get_gps_info"],
    "/wireguard.html": ["get_vpn_config"],
}


DEFAULT_PAGES = [
    "/index.html",
    "/network.html",
    "/system.html",
    "/config.html",
]

RESOURCE_RE = re.compile(
    r"""(?i)(?:src|href)\s*=\s*['"]([^'"#?]+(?:\?[^'"#]*)?)['"]"""
)


def now_ms() -> float:
    return time.perf_counter() * 1000.0


@dataclass
class Stats:
    sessions_ok: int = 0
    sessions_fail: int = 0
    login_ok: int = 0
    login_fail: int = 0
    http_total: int = 0
    http_2xx: int = 0
    http_4xx: int = 0
    http_5xx: int = 0
    http_err: int = 0
    http_bytes: int = 0
    ws_sent: int = 0
    ws_recv: int = 0
    ws_json_ok: int = 0
    ws_json_err: int = 0
    ws_err: int = 0
    lat_http_sum: float = 0.0
    lat_http_min: float = 0.0
    lat_http_max: float = 0.0
    lock: threading.Lock = field(default_factory=threading.Lock)

    def add_http(self, code: int, size: int, lat_ms: float) -> None:
        with self.lock:
            self.http_total += 1
            self.http_bytes += size
            self.lat_http_sum += lat_ms
            if self.lat_http_min == 0.0 or lat_ms < self.lat_http_min:
                self.lat_http_min = lat_ms
            if lat_ms > self.lat_http_max:
                self.lat_http_max = lat_ms
            if 200 <= code < 300:
                self.http_2xx += 1
            elif 400 <= code < 500:
                self.http_4xx += 1
            elif 500 <= code < 600:
                self.http_5xx += 1

    def inc(self, key: str, n: int = 1) -> None:
        with self.lock:
            setattr(self, key, getattr(self, key) + n)

    def snapshot(self) -> Dict[str, float]:
        with self.lock:
            avg_http = self.lat_http_sum / self.http_total if self.http_total else 0.0
            return {
                "sessions_ok": self.sessions_ok,
                "sessions_fail": self.sessions_fail,
                "login_ok": self.login_ok,
                "login_fail": self.login_fail,
                "http_total": self.http_total,
                "http_2xx": self.http_2xx,
                "http_4xx": self.http_4xx,
                "http_5xx": self.http_5xx,
                "http_err": self.http_err,
                "http_bytes": self.http_bytes,
                "ws_sent": self.ws_sent,
                "ws_recv": self.ws_recv,
                "ws_json_ok": self.ws_json_ok,
                "ws_json_err": self.ws_json_err,
                "ws_err": self.ws_err,
                "lat_http_avg": avg_http,
                "lat_http_min": self.lat_http_min,
                "lat_http_max": self.lat_http_max,
            }


class WSClient:
    def __init__(self, host: str, port: int, timeout: float):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.sock: Optional[socket.socket] = None

    def connect(self) -> None:
        self.sock = socket.create_connection((self.host, self.port), self.timeout)
        key = base64.b64encode(os.urandom(16)).decode("ascii")
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n"
            f"Origin: http://{self.host}\r\n\r\n"
        ).encode("ascii")
        self.sock.sendall(req)
        hdr = b""
        self.sock.settimeout(self.timeout)
        while b"\r\n\r\n" not in hdr:
            c = self.sock.recv(2048)
            if not c:
                raise RuntimeError("ws handshake closed")
            hdr += c
        if b"101 Switching Protocols" not in hdr:
            raise RuntimeError(f"ws handshake failed: {hdr[:180]!r}")

    def close(self) -> None:
        if self.sock is not None:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def send_json(self, payload: dict) -> None:
        self._send_text(json.dumps(payload, separators=(",", ":")))

    def recv_frame(self, timeout: float) -> Optional[Tuple[str, str]]:
        if self.sock is None:
            raise RuntimeError("ws not connected")
        self.sock.settimeout(timeout)
        try:
            h = self.sock.recv(2)
        except socket.timeout:
            return None
        if len(h) < 2:
            return ("closed", "")
        b1, b2 = h[0], h[1]
        opcode = b1 & 0x0F
        ln = b2 & 0x7F
        masked = (b2 >> 7) & 1
        if ln == 126:
            ln = struct.unpack("!H", self._recv_exact(2))[0]
        elif ln == 127:
            ln = struct.unpack("!Q", self._recv_exact(8))[0]
        mask = self._recv_exact(4) if masked else b""
        payload = self._recv_exact(ln) if ln > 0 else b""
        if masked:
            payload = bytes(v ^ mask[i % 4] for i, v in enumerate(payload))

        if opcode == 1:
            return ("text", payload.decode("utf-8", errors="ignore"))
        if opcode == 8:
            return ("close", "")
        if opcode == 9:
            self._send_raw(0x8A, payload, mask_client=False)
            return ("ping", "")
        if opcode == 10:
            return ("pong", "")
        return ("other", "")

    def _send_text(self, text: str) -> None:
        self._send_raw(0x81, text.encode("utf-8"), mask_client=True)

    def _send_raw(self, first_byte: int, payload: bytes, mask_client: bool) -> None:
        if self.sock is None:
            raise RuntimeError("ws not connected")
        frame = bytearray([first_byte])
        n = len(payload)
        mask_bit = 0x80 if mask_client else 0x00
        if n < 126:
            frame.append(mask_bit | n)
        elif n < 65536:
            frame.append(mask_bit | 126)
            frame.extend(struct.pack("!H", n))
        else:
            frame.append(mask_bit | 127)
            frame.extend(struct.pack("!Q", n))
        if mask_client:
            mask = os.urandom(4)
            frame.extend(mask)
            payload = bytes(v ^ mask[i % 4] for i, v in enumerate(payload))
        frame.extend(payload)
        self.sock.sendall(frame)

    def _recv_exact(self, n: int) -> bytes:
        out = b""
        while len(out) < n:
            c = self.sock.recv(n - len(out))
            if not c:
                raise RuntimeError("ws closed")
            out += c
        return out


class BrowserSession:
    def __init__(self, host: str, http_port: int, ws_port: int, timeout: float):
        self.host = host
        self.http_port = http_port
        self.ws_port = ws_port
        self.timeout = timeout
        self.conn = http.client.HTTPConnection(host, http_port, timeout=timeout)
        self.ws = WSClient(host, ws_port, timeout=timeout)
        self.cookies: Dict[str, str] = {}

    def close(self) -> None:
        try:
            self.conn.close()
        except Exception:
            pass
        self.ws.close()

    def reconnect_http(self) -> None:
        try:
            self.conn.close()
        except Exception:
            pass
        self.conn = http.client.HTTPConnection(self.host, self.http_port, timeout=self.timeout)

    def reconnect_ws(self) -> None:
        self.ws.close()
        self.ws = WSClient(self.host, self.ws_port, timeout=self.timeout)

    def http_get(self, path: str, referer: str = "") -> Tuple[int, int, float, bytes]:
        # Normalize input path to "/xxx"
        if not path:
            path = "/"
        if "://" in path:
            u = urllib.parse.urlparse(path)
            path = u.path or "/"
            if u.query:
                path += "?" + u.query
        elif not path.startswith("/"):
            path = "/" + path

        headers = {
            "Host": self.host,
            "User-Agent": (
                "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 "
                "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36"
            ),
            "Accept": (
                "text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,"
                "image/webp,*/*;q=0.8"
            ),
            "Accept-Language": "zh-CN,zh;q=0.9,en;q=0.8",
            "Cache-Control": "no-cache",
            "Pragma": "no-cache",
            "Connection": "keep-alive",
            "Upgrade-Insecure-Requests": "1",
        }
        if referer:
            headers["Referer"] = referer
        if self.cookies:
            headers["Cookie"] = "; ".join(f"{k}={v}" for k, v in self.cookies.items())
        t0 = now_ms()
        self.conn.request("GET", path, headers=headers)
        resp = self.conn.getresponse()
        body = resp.read()
        set_cookie = resp.getheader("Set-Cookie")
        if set_cookie:
            # Keep first cookie pair only: name=value
            kv = set_cookie.split(";", 1)[0]
            if "=" in kv:
                k, v = kv.split("=", 1)
                self.cookies[k.strip()] = v.strip()
        lat = now_ms() - t0
        return int(resp.status), len(body), lat, body

    def login(self, user: str, password: str) -> bool:
        self.ws.connect()
        self.ws.send_json({"cmd": "login", "user": user, "pass": password})
        end = time.time() + 2.0
        while time.time() < end:
            fr = self.ws.recv_frame(0.2)
            if fr is None:
                continue
            typ, txt = fr
            if typ == "text" and "login_ok" in txt:
                return True
            if typ in ("close", "closed"):
                return False
        return False


def extract_same_origin_resources(base_page: str, html_bytes: bytes) -> List[str]:
    out: List[str] = []
    try:
        text = html_bytes.decode("utf-8", errors="ignore")
    except Exception:
        return out
    for m in RESOURCE_RE.finditer(text):
        raw = m.group(1).strip()
        if not raw:
            continue
        # Skip external/data/javascript links
        low = raw.lower()
        if low.startswith("http://") or low.startswith("https://") or low.startswith("data:") or low.startswith("javascript:"):
            continue
        abs_path = urllib.parse.urljoin(base_page, raw)
        u = urllib.parse.urlparse(abs_path)
        p = u.path or "/"
        if u.query:
            p += "?" + u.query
        if p not in out:
            out.append(p)
    return out


def fetch_page_and_resources(sess: BrowserSession, host: str, page: str, stats: Stats) -> None:
    code, size, lat, body = sess.http_get(page, referer=f"http://{host}{page}")
    stats.add_http(code, size, lat)
    if code < 200 or code >= 300:
        return
    resources = extract_same_origin_resources(page, body)
    for r in resources:
        try:
            scode, ssize, slat, _ = sess.http_get(r, referer=f"http://{host}{page}")
            stats.add_http(scode, ssize, slat)
        except Exception:
            stats.inc("http_err")


def worker(
    wid: int,
    host: str,
    http_port: int,
    ws_port: int,
    user: str,
    password: str,
    pages: List[str],
    page_interval: float,
    recv_window: float,
    timeout: float,
    stop_evt: threading.Event,
    stats: Stats,
) -> None:
    rnd = random.Random(wid + int(time.time()))
    sess = BrowserSession(host, http_port, ws_port, timeout=timeout)
    backoff_s = max(0.05, page_interval if page_interval > 0 else 0.1)
    ws_ready = False
    try:
        # Browser boot sequence
        try:
            fetch_page_and_resources(sess, host, "/login.html", stats)
        except Exception:
            stats.inc("http_err")
            stats.inc("sessions_fail")
            return
        if not sess.login(user, password):
            stats.inc("login_fail")
            stats.inc("sessions_fail")
            return
        ws_ready = True
        stats.inc("login_ok")
        stats.inc("sessions_ok")

        for p in ("/index.html", "/sidebar.html"):
            fetch_page_and_resources(sess, host, p, stats)

        while not stop_evt.is_set():
            page = rnd.choice(pages)
            try:
                fetch_page_and_resources(sess, host, page, stats)
            except Exception:
                stats.inc("http_err")
                sess.reconnect_http()
                time.sleep(backoff_s)
                continue

            if not ws_ready:
                try:
                    sess.reconnect_ws()
                    if not sess.login(user, password):
                        stats.inc("login_fail")
                        time.sleep(backoff_s)
                        continue
                    stats.inc("login_ok")
                    ws_ready = True
                except Exception:
                    stats.inc("ws_err")
                    time.sleep(backoff_s)
                    continue

            cmds = PAGE_TO_WS_CMDS.get(page, [])
            for c in cmds:
                try:
                    sess.ws.send_json({"cmd": c})
                    stats.inc("ws_sent")
                except Exception:
                    stats.inc("ws_err")
                    ws_ready = False
                    break

            t_end = time.time() + recv_window
            while time.time() < t_end and not stop_evt.is_set():
                try:
                    fr = sess.ws.recv_frame(0.03)
                    if fr is None:
                        continue
                    typ, txt = fr
                    if typ == "text":
                        stats.inc("ws_recv")
                        try:
                            json.loads(txt)
                            stats.inc("ws_json_ok")
                        except Exception:
                            stats.inc("ws_json_err")
                    elif typ in ("close", "closed"):
                        stats.inc("ws_err")
                        ws_ready = False
                        break
                except Exception:
                    stats.inc("ws_err")
                    ws_ready = False
                    break

            if page_interval > 0:
                time.sleep(page_interval)
    finally:
        sess.close()


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Browser-like web stress for OrayOS-Tiny")
    p.add_argument("--host", default="192.168.1.10", help="device IP")
    p.add_argument("--http-port", type=int, default=80, help="HTTP port")
    p.add_argument("--ws-port", type=int, default=8080, help="WebSocket port")
    p.add_argument("--user", default="admin", help="login user")
    p.add_argument("--password", default="admin", help="login password")
    p.add_argument("--clients", type=int, default=2, help="concurrent browser sessions")
    p.add_argument("--duration", type=int, default=60, help="test duration seconds")
    p.add_argument("--timeout", type=float, default=2.0, help="socket timeout seconds")
    p.add_argument("--page-interval", type=float, default=0.4, help="delay between page actions")
    p.add_argument("--recv-window", type=float, default=0.25, help="ws receive window after each action")
    p.add_argument(
        "--pages",
        default=",".join(DEFAULT_PAGES),
        help="comma-separated pages, e.g. /index.html,/network.html,/system.html",
    )
    p.add_argument("--report-interval", type=float, default=2.0, help="progress report interval")
    p.add_argument(
        "--max-http-err-rate",
        type=float,
        default=0.05,
        help="failure threshold: http_err / (http_total + http_err)",
    )
    p.add_argument("--self-test", action="store_true", help="run local mock server self test")
    return p.parse_args()


class _SelfTestHandler(http.server.BaseHTTPRequestHandler):
    _HTML_LOGIN = b"""<html><head><link rel="stylesheet" href="/style.css"></head>
<body><script src="/i18n.js"></script><h1>login</h1></body></html>"""
    _HTML_INDEX = b"""<html><head><link rel="stylesheet" href="/style.css"></head>
<body><script src="/i18n.js"></script><script src="/app.js"></script><h1>index</h1></body></html>"""
    _HTML_GENERIC = b"""<html><head><link rel="stylesheet" href="/style.css"></head><body>ok</body></html>"""

    def do_GET(self) -> None:  # noqa: N802
        path = self.path.split("?", 1)[0]
        body = b"ok"
        ctype = "text/plain"
        if path in ("/", "/login.html"):
            body = self._HTML_LOGIN
            ctype = "text/html"
        elif path in ("/index.html", "/sidebar.html", "/network.html", "/system.html", "/config.html"):
            body = self._HTML_INDEX if path == "/index.html" else self._HTML_GENERIC
            ctype = "text/html"
        elif path == "/style.css":
            body = b"body{font-family:sans-serif;}"
            ctype = "text/css"
        elif path in ("/i18n.js", "/app.js"):
            body = b"console.log('ok');"
            ctype = "application/javascript"
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Set-Cookie", "sid=test123; Path=/")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt: str, *args) -> None:
        _ = fmt, args
        return


def _self_test() -> int:
    # Start local HTTP mock
    httpd = socketserver.ThreadingTCPServer(("127.0.0.1", 0), _SelfTestHandler)
    http_port = int(httpd.server_address[1])
    t = threading.Thread(target=httpd.serve_forever, daemon=True)
    t.start()

    # Start tiny WS mock in subprocess (keeps this file dependency-free)
    ws_code = r"""
import json, socket, struct, threading
srv=socket.socket(); srv.bind(("127.0.0.1", 0)); srv.listen(64)
print(srv.getsockname()[1], flush=True)
def recv_exact(c,n):
    b=b""
    while len(b)<n:
        x=c.recv(n-len(b))
        if not x: raise RuntimeError("closed")
        b+=x
    return b
def send_text(c, s):
    p=s.encode()
    h=bytearray([0x81])
    n=len(p)
    if n<126: h.append(n)
    elif n<65536: h.extend([126]); h.extend(struct.pack("!H", n))
    else: h.extend([127]); h.extend(struct.pack("!Q", n))
    c.sendall(h+p)
def handle(c):
    data=b""
    while b"\r\n\r\n" not in data:
        x=c.recv(2048)
        if not x: return
        data+=x
    c.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: test\r\n\r\n")
    while True:
        h=recv_exact(c,2); b1,b2=h[0],h[1]
        op=b1&0x0F; n=b2&0x7F; m=(b2>>7)&1
        if n==126: n=struct.unpack("!H", recv_exact(c,2))[0]
        elif n==127: n=struct.unpack("!Q", recv_exact(c,8))[0]
        mk=recv_exact(c,4) if m else b""
        p=recv_exact(c,n) if n>0 else b""
        if m: p=bytes(v ^ mk[i%4] for i,v in enumerate(p))
        if op==8: return
        if op!=1: continue
        t=p.decode("utf-8","ignore")
        if '"cmd":"login"' in t:
            send_text(c, '{"type":"login_ok"}')
        else:
            send_text(c, '{"type":"ok"}')
while True:
    c,_=srv.accept()
    threading.Thread(target=handle,args=(c,),daemon=True).start()
"""
    ws_proc = subprocess.Popen(
        [sys.executable, "-c", ws_code],
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
    )
    try:
        port_line = ws_proc.stdout.readline().strip()
        ws_port = int(port_line)
        cmd = [
            sys.executable,
            os.path.abspath(__file__),
            "--host",
            "127.0.0.1",
            "--http-port",
            str(http_port),
            "--ws-port",
            str(ws_port),
            "--clients",
            "2",
            "--duration",
            "4",
            "--report-interval",
            "1",
            "--page-interval",
            "0.1",
        ]
        cp = subprocess.run(cmd, capture_output=True, text=True)
        print(cp.stdout)
        if cp.returncode != 0:
            if cp.stderr:
                print(cp.stderr)
            return cp.returncode
        return 0
    finally:
        httpd.shutdown()
        httpd.server_close()
        try:
            ws_proc.kill()
        except Exception:
            pass


def main() -> int:
    args = parse_args()
    if args.self_test:
        return _self_test()
    pages = [x.strip() for x in args.pages.split(",") if x.strip()]
    if not pages:
        pages = DEFAULT_PAGES[:]
    pages = [p if p.startswith("/") else ("/" + p) for p in pages]

    stop_evt = threading.Event()
    stats = Stats()
    t0 = time.time()
    t_end = t0 + args.duration

    print(
        f"[start] browser-like stress host={args.host} http={args.http_port} ws={args.ws_port} "
        f"clients={args.clients} duration={args.duration}s"
    )

    threads: List[threading.Thread] = []
    for i in range(args.clients):
        t = threading.Thread(
            target=worker,
            args=(
                i,
                args.host,
                args.http_port,
                args.ws_port,
                args.user,
                args.password,
                pages,
                args.page_interval,
                args.recv_window,
                args.timeout,
                stop_evt,
                stats,
            ),
            daemon=True,
        )
        t.start()
        threads.append(t)

    last = 0.0
    while time.time() < t_end and not stop_evt.is_set():
        now = time.time()
        if now - last >= args.report_interval:
            s = stats.snapshot()
            elapsed = max(now - t0, 0.001)
            rps = s["http_total"] / elapsed
            print(
                f"[{elapsed:6.1f}s] sessions(ok/fail)={s['sessions_ok']}/{s['sessions_fail']} "
                f"http={s['http_total']} rps={rps:.1f} 2xx={s['http_2xx']} 4xx={s['http_4xx']} "
                f"5xx={s['http_5xx']} h_err={s['http_err']} ws(s/r/e)={s['ws_sent']}/{s['ws_recv']}/{s['ws_err']} "
                f"lat_http(ms)={s['lat_http_min']:.1f}/{s['lat_http_avg']:.1f}/{s['lat_http_max']:.1f}"
            )
            last = now
        time.sleep(0.1)

    stop_evt.set()
    for t in threads:
        t.join(timeout=2.0)

    s = stats.snapshot()
    elapsed = max(time.time() - t0, 0.001)
    print("\n=== Final Summary ===")
    print(f"elapsed_s      : {elapsed:.2f}")
    print(f"sessions_ok    : {s['sessions_ok']}")
    print(f"sessions_fail  : {s['sessions_fail']}")
    print(f"login_ok       : {s['login_ok']}")
    print(f"login_fail     : {s['login_fail']}")
    print(f"http_total     : {s['http_total']}")
    print(f"http_2xx       : {s['http_2xx']}")
    print(f"http_4xx       : {s['http_4xx']}")
    print(f"http_5xx       : {s['http_5xx']}")
    print(f"http_err       : {s['http_err']}")
    print(f"http_bytes     : {s['http_bytes']}")
    print(f"ws_sent        : {s['ws_sent']}")
    print(f"ws_recv        : {s['ws_recv']}")
    print(f"ws_json_ok     : {s['ws_json_ok']}")
    print(f"ws_json_err    : {s['ws_json_err']}")
    print(f"ws_err         : {s['ws_err']}")
    print(
        f"http_lat_ms    : min={s['lat_http_min']:.2f} avg={s['lat_http_avg']:.2f} max={s['lat_http_max']:.2f}"
    )
    print(f"http_avg_rps   : {s['http_total'] / elapsed:.2f}")
    total_http_attempt = s["http_total"] + s["http_err"]
    http_err_rate = (s["http_err"] / total_http_attempt) if total_http_attempt > 0 else 0.0
    print(f"http_err_rate  : {http_err_rate:.4f}")

    # Consider failure if any session/login error or 5xx/net errors appear.
    if s["sessions_ok"] == 0:
        return 2
    if s["sessions_fail"] > 0 or s["login_fail"] > 0 or s["http_5xx"] > 0 or s["ws_err"] > 0:
        return 1
    if http_err_rate > args.max_http_err_rate:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

