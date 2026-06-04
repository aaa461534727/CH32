#!/usr/bin/env python3

import argparse
import base64
import concurrent.futures
import json
import os
import random
import socket
import struct
import threading
import time
import urllib.error
import urllib.request
from dataclasses import dataclass, field
from typing import Dict, List


DEFAULT_PATHS = [
    "/",
    "/index.html",
    "/login.html",
    "/network.html",
    "/system.html",
]

def ws_login(host: str, ws_port: int, user: str, password: str, timeout_s: float) -> bool:
    sock = socket.create_connection((host, ws_port), timeout_s)
    try:
        key = base64.b64encode(os.urandom(16)).decode("ascii")
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {host}:{ws_port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        ).encode("ascii")
        sock.sendall(req)

        resp = b""
        sock.settimeout(timeout_s)
        while b"\r\n\r\n" not in resp:
            chunk = sock.recv(2048)
            if not chunk:
                return False
            resp += chunk
        if b"101 Switching Protocols" not in resp:
            return False

        payload = json.dumps({"cmd": "login", "user": user, "pass": password}, separators=(",", ":")).encode("utf-8")
        frame = bytearray([0x81])
        n = len(payload)
        if n < 126:
            frame.append(0x80 | n)
        elif n < 65536:
            frame.append(0x80 | 126)
            frame.extend(struct.pack("!H", n))
        else:
            frame.append(0x80 | 127)
            frame.extend(struct.pack("!Q", n))
        mask = os.urandom(4)
        frame.extend(mask)
        frame.extend(bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))
        sock.sendall(frame)

        # Wait for login reply
        sock.settimeout(timeout_s)
        h = sock.recv(2)
        if len(h) < 2:
            return False
        b1, b2 = h[0], h[1]
        opcode = b1 & 0x0F
        n = b2 & 0x7F
        if n == 126:
            n = struct.unpack("!H", sock.recv(2))[0]
        elif n == 127:
            n = struct.unpack("!Q", sock.recv(8))[0]
        if (b2 >> 7) & 1:
            _ = sock.recv(4)
        data = b""
        while len(data) < n:
            chunk = sock.recv(n - len(data))
            if not chunk:
                return False
            data += chunk
        if opcode != 1:
            return False
        text = data.decode("utf-8", errors="ignore")
        return "login_ok" in text
    finally:
        try:
            sock.close()
        except OSError:
            pass


@dataclass
class Stats:
    total: int = 0
    ok_2xx: int = 0
    err_4xx: int = 0
    err_5xx: int = 0
    net_err: int = 0
    bytes_recv: int = 0
    lat_min_ms: float = 0.0
    lat_max_ms: float = 0.0
    lat_sum_ms: float = 0.0
    status_codes: Dict[int, int] = field(default_factory=dict)
    lock: threading.Lock = field(default_factory=threading.Lock)

    def add_result(self, code: int, latency_ms: float, size: int) -> None:
        with self.lock:
            self.total += 1
            self.bytes_recv += size
            self.lat_sum_ms += latency_ms
            if self.lat_min_ms == 0.0 or latency_ms < self.lat_min_ms:
                self.lat_min_ms = latency_ms
            if latency_ms > self.lat_max_ms:
                self.lat_max_ms = latency_ms
            self.status_codes[code] = self.status_codes.get(code, 0) + 1
            if 200 <= code < 300:
                self.ok_2xx += 1
            elif 400 <= code < 500:
                self.err_4xx += 1
            elif 500 <= code < 600:
                self.err_5xx += 1

    def add_net_error(self) -> None:
        with self.lock:
            self.total += 1
            self.net_err += 1

    def snapshot(self) -> Dict[str, float]:
        with self.lock:
            avg = self.lat_sum_ms / self.total if self.total > 0 else 0.0
            return {
                "total": self.total,
                "ok_2xx": self.ok_2xx,
                "err_4xx": self.err_4xx,
                "err_5xx": self.err_5xx,
                "net_err": self.net_err,
                "bytes_recv": self.bytes_recv,
                "lat_min_ms": self.lat_min_ms,
                "lat_max_ms": self.lat_max_ms,
                "lat_avg_ms": avg,
            }


def build_opener(timeout_s: float) -> urllib.request.OpenerDirector:
    # Force close per request to avoid client-side keepalive pooling artifacts.
    opener = urllib.request.build_opener()
    opener.addheaders = [
        ("User-Agent", "OrayOS-Tiny-HTTP-Stress/1.0"),
        ("Connection", "close"),
    ]
    opener.timeout = timeout_s
    return opener


def one_request(opener: urllib.request.OpenerDirector, url: str, timeout_s: float) -> tuple:
    t0 = time.perf_counter()
    with opener.open(url, timeout=timeout_s) as resp:
        body = resp.read()
        code = int(resp.getcode() or 0)
        latency_ms = (time.perf_counter() - t0) * 1000.0
        return code, latency_ms, len(body)


def worker(
    worker_id: int,
    base_url: str,
    paths: List[str],
    stop_evt: threading.Event,
    timeout_s: float,
    stats: Stats,
) -> None:
    rnd = random.Random(worker_id + int(time.time()))
    opener = build_opener(timeout_s)
    while not stop_evt.is_set():
        p = rnd.choice(paths)
        if not p.startswith("/"):
            p = "/" + p
        url = f"{base_url}{p}"
        try:
            code, lat_ms, size = one_request(opener, url, timeout_s)
            stats.add_result(code, lat_ms, size)
        except urllib.error.HTTPError as e:
            lat_ms = 0.0
            if hasattr(e, "code") and e.code is not None:
                stats.add_result(int(e.code), lat_ms, 0)
            else:
                stats.add_net_error()
        except Exception:
            stats.add_net_error()


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="HTTP web page stress tool for OrayOS-Tiny")
    p.add_argument("--host", default="192.168.1.10", help="device IP")
    p.add_argument("--port", type=int, default=80, help="HTTP port")
    p.add_argument("--https", action="store_true", help="use https://")
    p.add_argument("--clients", type=int, default=8, help="concurrent clients")
    p.add_argument("--duration", type=int, default=60, help="test duration seconds")
    p.add_argument("--timeout", type=float, default=2.0, help="request timeout seconds")
    p.add_argument("--ws-port", type=int, default=8080, help="WebSocket port for login")
    p.add_argument("--user", default="admin", help="web login username")
    p.add_argument("--password", default="admin", help="web login password")
    p.add_argument("--skip-login", action="store_true", help="skip websocket login")
    p.add_argument(
        "--paths",
        default=",".join(DEFAULT_PATHS),
        help="comma-separated paths, e.g. /,/index.html,/network.html",
    )
    p.add_argument("--report-interval", type=float, default=2.0, help="progress report interval seconds")
    return p.parse_args()


def main() -> int:
    args = parse_args()
    proto = "https" if args.https else "http"
    base_url = f"{proto}://{args.host}:{args.port}"
    paths = [x.strip() for x in args.paths.split(",") if x.strip()]
    if not paths:
        paths = DEFAULT_PATHS[:]

    if not args.skip_login:
        ok = ws_login(args.host, args.ws_port, args.user, args.password, args.timeout)
        if not ok:
            print(
                f"[error] websocket login failed: ws://{args.host}:{args.ws_port} "
                f"user={args.user}"
            )
            return 2
        print(f"[ok] websocket login success: ws://{args.host}:{args.ws_port}")

    stop_evt = threading.Event()
    stats = Stats()

    print(
        f"[start] {base_url} clients={args.clients} duration={args.duration}s "
        f"timeout={args.timeout}s paths={len(paths)}"
    )
    t0 = time.time()
    t_end = t0 + args.duration

    with concurrent.futures.ThreadPoolExecutor(max_workers=args.clients) as pool:
        futures = [
            pool.submit(worker, i, base_url, paths, stop_evt, args.timeout, stats)
            for i in range(args.clients)
        ]
        last = 0.0
        while time.time() < t_end:
            now = time.time()
            if now - last >= args.report_interval:
                snap = stats.snapshot()
                elapsed = max(now - t0, 0.001)
                rps = snap["total"] / elapsed
                print(
                    f"[{elapsed:6.1f}s] req={int(snap['total'])} rps={rps:.1f} "
                    f"2xx={int(snap['ok_2xx'])} 4xx={int(snap['err_4xx'])} "
                    f"5xx={int(snap['err_5xx'])} net_err={int(snap['net_err'])} "
                    f"lat(ms) min/avg/max={snap['lat_min_ms']:.1f}/{snap['lat_avg_ms']:.1f}/{snap['lat_max_ms']:.1f}"
                )
                last = now
            time.sleep(0.1)
        stop_evt.set()
        for f in futures:
            try:
                f.result(timeout=2.0)
            except Exception:
                pass

    snap = stats.snapshot()
    elapsed = max(time.time() - t0, 0.001)
    rps = snap["total"] / elapsed
    print("\n=== Final Summary ===")
    print(f"elapsed_s      : {elapsed:.2f}")
    print(f"total_requests : {int(snap['total'])}")
    print(f"avg_rps        : {rps:.2f}")
    print(f"2xx            : {int(snap['ok_2xx'])}")
    print(f"4xx            : {int(snap['err_4xx'])}")
    print(f"5xx            : {int(snap['err_5xx'])}")
    print(f"net_err        : {int(snap['net_err'])}")
    print(f"bytes_recv     : {int(snap['bytes_recv'])}")
    print(
        "latency_ms     : "
        f"min={snap['lat_min_ms']:.2f} avg={snap['lat_avg_ms']:.2f} max={snap['lat_max_ms']:.2f}"
    )
    if stats.status_codes:
        print("status_codes   : " + ", ".join(f"{k}:{v}" for k, v in sorted(stats.status_codes.items())))

    return 0 if (snap["net_err"] == 0 and snap["err_5xx"] == 0) else 1


if __name__ == "__main__":
    raise SystemExit(main())

