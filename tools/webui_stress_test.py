#!/usr/bin/env python3
"""
WebUI WebSocket stress test tool.

Features:
- Multi-thread concurrent pressure test
- Repeated read commands (get_netcfg/get_lte_info/get_sys_info/get_net_info)
- Optional write pressure with set_netcfg
- Latency and success rate statistics (avg/p50/p95/p99)

Only Python standard library is required.
"""

from __future__ import annotations

import argparse
import base64
import json
import os
import random
import socket
import struct
import threading
import time
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple


def _percentile(values: List[float], pct: float) -> float:
    if not values:
        return 0.0
    if pct <= 0:
        return min(values)
    if pct >= 100:
        return max(values)
    s = sorted(values)
    idx = (len(s) - 1) * (pct / 100.0)
    lo = int(idx)
    hi = min(lo + 1, len(s) - 1)
    frac = idx - lo
    return s[lo] * (1.0 - frac) + s[hi] * frac


class WsClient:
    def __init__(self, host: str, port: int, timeout: float) -> None:
        self.host = host
        self.port = port
        self.timeout = timeout
        self.sock: Optional[socket.socket] = None

    def connect(self) -> None:
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.settimeout(self.timeout)
        s.connect((self.host, self.port))

        key = base64.b64encode(os.urandom(16)).decode()
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\n"
            "Sec-WebSocket-Version: 13\r\n\r\n"
        )
        s.sendall(req.encode("utf-8"))
        resp = s.recv(2048).decode("utf-8", errors="ignore")
        if "101 Switching Protocols" not in resp:
            s.close()
            raise RuntimeError(f"websocket handshake failed: {resp!r}")

        self.sock = s

    def close(self) -> None:
        if self.sock:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def _recv_exact(self, n: int) -> bytes:
        if not self.sock:
            raise RuntimeError("socket not connected")
        buf = bytearray()
        while len(buf) < n:
            chunk = self.sock.recv(n - len(buf))
            if not chunk:
                raise RuntimeError("peer closed")
            buf.extend(chunk)
        return bytes(buf)

    def send_text(self, text: str) -> None:
        if not self.sock:
            raise RuntimeError("socket not connected")

        payload = text.encode("utf-8")
        n = len(payload)
        b0 = 0x81
        mask_bit = 0x80
        if n <= 125:
            header = bytes([b0, mask_bit | n])
        elif n <= 65535:
            header = bytes([b0, mask_bit | 126]) + struct.pack("!H", n)
        else:
            header = bytes([b0, mask_bit | 127]) + struct.pack("!Q", n)
        mask = os.urandom(4)
        masked = bytes(ch ^ mask[i % 4] for i, ch in enumerate(payload))
        self.sock.sendall(header + mask + masked)

    def recv_text(self) -> str:
        if not self.sock:
            raise RuntimeError("socket not connected")

        b1, b2 = self._recv_exact(2)
        opcode = b1 & 0x0F
        masked = (b2 >> 7) & 0x01
        n = b2 & 0x7F
        if n == 126:
            n = struct.unpack("!H", self._recv_exact(2))[0]
        elif n == 127:
            n = struct.unpack("!Q", self._recv_exact(8))[0]

        mask = self._recv_exact(4) if masked else b""
        payload = bytearray(self._recv_exact(n))
        if masked:
            for i in range(n):
                payload[i] ^= mask[i % 4]

        if opcode != 0x1:
            raise RuntimeError(f"unexpected opcode: {opcode}")
        return payload.decode("utf-8", errors="ignore")

    def rpc(self, obj: Dict) -> Dict:
        self.send_text(json.dumps(obj, ensure_ascii=False))
        rsp = self.recv_text()
        return json.loads(rsp)


@dataclass
class WorkerStat:
    connect_ok: int = 0
    login_ok: int = 0
    sent: int = 0
    recv_ok: int = 0
    errors: int = 0
    latencies_ms: List[float] = field(default_factory=list)


def _build_set_payload(rng: random.Random) -> Dict:
    apn = rng.choice(["", "cmnet", "3gnet", "internet"])
    return {
        "cmd": "set_netcfg",
        "dhcp": 1,
        "ip": "192.168.1.10",
        "mask": "255.255.255.0",
        "gw": "192.168.1.1",
        "dns1": "223.5.5.5",
        "dns2": "114.114.114.114",
        "net_priority": rng.choice(["eth", "lte"]),
        "modem_auto_dial": rng.choice([0, 1]),
        "modem_sim_slot": rng.choice(["internal", "external"]),
        "modem_apn": apn,
        "modem_sim_pin": "" if apn == "" else "1234",
        "modem_dial_mode": rng.choice(["ecm", "rndis"]),
    }


def worker_main(
    idx: int,
    args: argparse.Namespace,
    stop_at: float,
    out_stats: List[Tuple[int, WorkerStat]],
) -> None:
    rng = random.Random(args.seed + idx)
    stat = WorkerStat()
    client = WsClient(args.host, args.port, args.timeout)
    read_cmds = ["get_netcfg", "get_lte_info", "get_sys_info", "get_net_info"]

    try:
        client.connect()
        stat.connect_ok += 1

        login_rsp = client.rpc(
            {"cmd": "login", "user": args.user, "pass": args.password}
        )
        if login_rsp.get("type") != "login_ok":
            stat.errors += 1
            out_stats.append((idx, stat))
            return
        stat.login_ok += 1

        op_idx = 0
        while time.time() < stop_at:
            op_idx += 1
            do_write = (
                args.write_every > 0 and (op_idx % args.write_every == 0)
            )
            req = (
                _build_set_payload(rng)
                if do_write
                else {"cmd": rng.choice(read_cmds)}
            )

            t0 = time.perf_counter()
            try:
                stat.sent += 1
                rsp = client.rpc(req)
                stat.recv_ok += 1
                if "type" not in rsp and "cmd" not in rsp:
                    stat.errors += 1
                dt = (time.perf_counter() - t0) * 1000.0
                stat.latencies_ms.append(dt)
            except Exception:
                stat.errors += 1
                # reconnect and re-login after errors
                try:
                    client.close()
                    client.connect()
                    stat.connect_ok += 1
                    login_rsp = client.rpc(
                        {
                            "cmd": "login",
                            "user": args.user,
                            "pass": args.password,
                        }
                    )
                    if login_rsp.get("type") == "login_ok":
                        stat.login_ok += 1
                    else:
                        break
                except Exception:
                    stat.errors += 1
                    break

            if args.interval_ms > 0:
                time.sleep(args.interval_ms / 1000.0)
    except Exception:
        stat.errors += 1
    finally:
        client.close()
        out_stats.append((idx, stat))


def run(args: argparse.Namespace) -> int:
    threads: List[threading.Thread] = []
    stats: List[Tuple[int, WorkerStat]] = []
    stop_at = time.time() + args.duration

    print(
        f"[INFO] start stress test host={args.host}:{args.port}, "
        f"clients={args.clients}, duration={args.duration}s, "
        f"write_every={args.write_every}"
    )

    for i in range(args.clients):
        t = threading.Thread(
            target=worker_main, args=(i, args, stop_at, stats), daemon=True
        )
        threads.append(t)
        t.start()

    for t in threads:
        t.join()

    # aggregate
    agg = WorkerStat()
    for _, s in stats:
        agg.connect_ok += s.connect_ok
        agg.login_ok += s.login_ok
        agg.sent += s.sent
        agg.recv_ok += s.recv_ok
        agg.errors += s.errors
        agg.latencies_ms.extend(s.latencies_ms)

    qps = agg.recv_ok / max(args.duration, 1e-6)
    succ_rate = (
        (agg.recv_ok / agg.sent) * 100.0 if agg.sent > 0 else 0.0
    )

    print("\n=== Stress Test Result ===")
    print(f"total_sent         : {agg.sent}")
    print(f"total_recv_ok      : {agg.recv_ok}")
    print(f"total_errors       : {agg.errors}")
    print(f"connect_ok         : {agg.connect_ok}")
    print(f"login_ok           : {agg.login_ok}")
    print(f"success_rate       : {succ_rate:.2f}%")
    print(f"throughput         : {qps:.2f} req/s")
    if agg.latencies_ms:
        avg = sum(agg.latencies_ms) / len(agg.latencies_ms)
        print(f"latency_avg_ms     : {avg:.2f}")
        print(f"latency_p50_ms     : {_percentile(agg.latencies_ms, 50):.2f}")
        print(f"latency_p95_ms     : {_percentile(agg.latencies_ms, 95):.2f}")
        print(f"latency_p99_ms     : {_percentile(agg.latencies_ms, 99):.2f}")
        print(f"latency_max_ms     : {max(agg.latencies_ms):.2f}")
    else:
        print("latency            : no samples")

    # Return non-zero if severe errors happened
    if agg.sent == 0:
        return 2
    if succ_rate < args.min_success_rate:
        return 3
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        description="OrayOS-Tiny WebUI WebSocket stress tool"
    )
    p.add_argument("--host", default="192.168.192.121", help="WebUI device IP")
    p.add_argument("--port", type=int, default=8080, help="WebSocket port")
    p.add_argument("--user", default="admin", help="WebUI username")
    p.add_argument("--password", default="admin", help="WebUI password")
    p.add_argument("--clients", type=int, default=10, help="Concurrent clients")
    p.add_argument("--duration", type=int, default=60, help="Test seconds")
    p.add_argument(
        "--interval-ms",
        type=int,
        default=0,
        help="Sleep milliseconds between each request per client",
    )
    p.add_argument(
        "--write-every",
        type=int,
        default=0,
        help="Every N requests send one set_netcfg write (0=read only)",
    )
    p.add_argument(
        "--timeout",
        type=float,
        default=3.0,
        help="Socket timeout seconds",
    )
    p.add_argument(
        "--seed",
        type=int,
        default=20260309,
        help="Random seed",
    )
    p.add_argument(
        "--min-success-rate",
        type=float,
        default=90.0,
        help="Exit non-zero when success rate below this value",
    )
    return p


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()
    return run(args)


if __name__ == "__main__":
    raise SystemExit(main())
