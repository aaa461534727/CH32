#!/usr/bin/env python3

import argparse
import base64
import json
import os
import select
import socket
import struct
import threading
import time
from dataclasses import dataclass, field
from typing import List, Optional


DEFAULT_COMMANDS = [
    "get_dev_info",
    "get_fw_info",
    "get_net_info",
    "get_lte_info",
    "get_sys_info",
]


class WSClient:
    def __init__(self, host: str, port: int, timeout: float = 3.0):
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
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        ).encode("ascii")
        self.sock.sendall(req)
        resp = self._recv_http_headers()
        if b"101 Switching Protocols" not in resp:
            raise RuntimeError(f"handshake failed: {resp[:160]!r}")

    def close(self) -> None:
        if self.sock is not None:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def send_json(self, payload: dict) -> None:
        if self.sock is None:
            raise RuntimeError("socket not connected")
        self._send_text(json.dumps(payload, separators=(",", ":")))

    def recv_frame(self, timeout: float) -> Optional[tuple]:
        if self.sock is None:
            raise RuntimeError("socket not connected")
        r, _, _ = select.select([self.sock], [], [], timeout)
        if not r:
            return None

        h = self._recv_exact(2)
        if not h:
            return ("closed", b"")
        b1, b2 = h[0], h[1]
        opcode = b1 & 0x0F
        masked = (b2 >> 7) & 1
        n = b2 & 0x7F
        if n == 126:
            n = struct.unpack("!H", self._recv_exact(2))[0]
        elif n == 127:
            n = struct.unpack("!Q", self._recv_exact(8))[0]
        mask = self._recv_exact(4) if masked else b""
        payload = self._recv_exact(n)
        if masked:
            payload = bytes(v ^ mask[i % 4] for i, v in enumerate(payload))

        if opcode == 1:
            return ("text", payload)
        if opcode == 8:
            return ("close", payload)
        if opcode == 9:
            # Ping: immediate pong reply
            self._send_raw(0x8A, payload)
            return ("ping", payload)
        if opcode == 10:
            return ("pong", payload)
        return ("other", payload)

    def _send_text(self, text: str) -> None:
        payload = text.encode("utf-8")
        self._send_raw(0x81, payload, client_mask=True)

    def _send_raw(self, first_byte: int, payload: bytes, client_mask: bool = False) -> None:
        if self.sock is None:
            raise RuntimeError("socket not connected")
        frame = bytearray([first_byte])
        n = len(payload)
        mask_flag = 0x80 if client_mask else 0x00
        if n < 126:
            frame.append(mask_flag | n)
        elif n < 65536:
            frame.append(mask_flag | 126)
            frame.extend(struct.pack("!H", n))
        else:
            frame.append(mask_flag | 127)
            frame.extend(struct.pack("!Q", n))

        if client_mask:
            mask = os.urandom(4)
            frame.extend(mask)
            payload = bytes(v ^ mask[i % 4] for i, v in enumerate(payload))
        frame.extend(payload)
        self.sock.sendall(frame)

    def _recv_http_headers(self) -> bytes:
        data = b""
        self.sock.settimeout(self.timeout)
        while b"\r\n\r\n" not in data:
            chunk = self.sock.recv(2048)
            if not chunk:
                break
            data += chunk
        return data

    def _recv_exact(self, n: int) -> bytes:
        out = b""
        while len(out) < n:
            chunk = self.sock.recv(n - len(out))
            if not chunk:
                raise RuntimeError("socket closed")
            out += chunk
        return out


@dataclass
class Stats:
    connected: int = 0
    disconnected: int = 0
    sent: int = 0
    recv_text: int = 0
    recv_json_ok: int = 0
    recv_json_err: int = 0
    send_err: int = 0
    recv_err: int = 0
    login_ok: int = 0
    login_fail: int = 0
    lock: threading.Lock = field(default_factory=threading.Lock)

    def add(self, key: str, value: int = 1) -> None:
        with self.lock:
            setattr(self, key, getattr(self, key) + value)

    def snapshot(self) -> dict:
        with self.lock:
            return {
                "connected": self.connected,
                "disconnected": self.disconnected,
                "sent": self.sent,
                "recv_text": self.recv_text,
                "recv_json_ok": self.recv_json_ok,
                "recv_json_err": self.recv_json_err,
                "send_err": self.send_err,
                "recv_err": self.recv_err,
                "login_ok": self.login_ok,
                "login_fail": self.login_fail,
            }


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="WebSocket stress tool for OrayOS-Tiny")
    p.add_argument("--host", default="192.168.1.10", help="device IP")
    p.add_argument("--port", type=int, default=8080, help="websocket port")
    p.add_argument("--clients", type=int, default=1, help="concurrent websocket clients")
    p.add_argument("--duration", type=int, default=60, help="test duration in seconds")
    p.add_argument("--interval", type=float, default=0.2, help="sleep after one command batch")
    p.add_argument("--recv-window", type=float, default=0.25, help="receive poll window after send batch")
    p.add_argument("--report-interval", type=float, default=2.0, help="progress report interval")
    p.add_argument("--user", default="admin", help="login user")
    p.add_argument("--password", default="admin", help="login password")
    p.add_argument("--no-login", action="store_true", help="skip login command")
    p.add_argument(
        "--commands",
        default=",".join(DEFAULT_COMMANDS),
        help="comma-separated cmd list, e.g. get_sys_info,get_net_info",
    )
    return p.parse_args()


def worker(worker_id: int, args: argparse.Namespace, stop_evt: threading.Event, stats: Stats) -> None:
    cmds = [c.strip() for c in args.commands.split(",") if c.strip()]
    client = WSClient(args.host, args.port, timeout=3.0)
    try:
        client.connect()
        stats.add("connected")

        if not args.no_login:
            try:
                client.send_json({"cmd": "login", "user": args.user, "pass": args.password})
                stats.add("sent")
                deadline = time.time() + 2.0
                got = False
                while time.time() < deadline:
                    fr = client.recv_frame(0.1)
                    if fr is None:
                        continue
                    typ, payload = fr
                    if typ == "text":
                        stats.add("recv_text")
                        text = payload.decode("utf-8", errors="ignore")
                        try:
                            obj = json.loads(text)
                            stats.add("recv_json_ok")
                            if obj.get("type") == "login_ok":
                                stats.add("login_ok")
                                got = True
                                break
                        except Exception:
                            stats.add("recv_json_err")
                    elif typ in ("close", "closed"):
                        break
                if not got:
                    stats.add("login_fail")
            except Exception:
                stats.add("send_err")

        while not stop_evt.is_set():
            for c in cmds:
                try:
                    client.send_json({"cmd": c})
                    stats.add("sent")
                except Exception:
                    stats.add("send_err")
                    stop_evt.set()
                    break

            end = time.time() + args.recv_window
            while time.time() < end and not stop_evt.is_set():
                try:
                    fr = client.recv_frame(0.02)
                    if fr is None:
                        continue
                    typ, payload = fr
                    if typ == "text":
                        stats.add("recv_text")
                        text = payload.decode("utf-8", errors="ignore")
                        try:
                            json.loads(text)
                            stats.add("recv_json_ok")
                        except Exception:
                            stats.add("recv_json_err")
                    elif typ in ("close", "closed"):
                        stop_evt.set()
                        break
                except Exception:
                    stats.add("recv_err")
                    stop_evt.set()
                    break

            if args.interval > 0:
                time.sleep(args.interval)
    except Exception as e:
        print(f"[worker-{worker_id}] connect/error: {e}")
        stats.add("recv_err")
    finally:
        client.close()
        stats.add("disconnected")


def main() -> int:
    args = parse_args()
    stop_evt = threading.Event()
    stats = Stats()
    threads: List[threading.Thread] = []

    t_start = time.time()
    t_end = t_start + args.duration

    for i in range(args.clients):
        t = threading.Thread(target=worker, args=(i, args, stop_evt, stats), daemon=True)
        t.start()
        threads.append(t)

    print(
        f"[start] ws://{args.host}:{args.port} clients={args.clients} "
        f"duration={args.duration}s interval={args.interval}s cmds={args.commands}"
    )

    last_report = 0.0
    while time.time() < t_end and not stop_evt.is_set():
        now = time.time()
        if now - last_report >= args.report_interval:
            snap = stats.snapshot()
            elapsed = now - t_start
            qps = snap["sent"] / elapsed if elapsed > 0 else 0.0
            print(
                f"[{elapsed:6.1f}s] sent={snap['sent']} recv={snap['recv_text']} "
                f"json_ok={snap['recv_json_ok']} json_err={snap['recv_json_err']} "
                f"send_err={snap['send_err']} recv_err={snap['recv_err']} qps={qps:.1f}"
            )
            last_report = now
        time.sleep(0.1)

    stop_evt.set()
    for t in threads:
        t.join(timeout=2.0)

    snap = stats.snapshot()
    elapsed = time.time() - t_start
    print("\n=== Final Summary ===")
    print(f"elapsed_s      : {elapsed:.2f}")
    print(f"connected      : {snap['connected']}")
    print(f"disconnected   : {snap['disconnected']}")
    print(f"login_ok       : {snap['login_ok']}")
    print(f"login_fail     : {snap['login_fail']}")
    print(f"sent           : {snap['sent']}")
    print(f"recv_text      : {snap['recv_text']}")
    print(f"recv_json_ok   : {snap['recv_json_ok']}")
    print(f"recv_json_err  : {snap['recv_json_err']}")
    print(f"send_err       : {snap['send_err']}")
    print(f"recv_err       : {snap['recv_err']}")
    if elapsed > 0:
        print(f"avg_send_qps   : {snap['sent'] / elapsed:.2f}")

    return 0 if (snap["send_err"] == 0 and snap["recv_err"] == 0) else 1


if __name__ == "__main__":
    raise SystemExit(main())

