#!/usr/bin/env python3

import argparse
import base64
import json
import os
import re
import select
import socket
import struct
import sys
import termios
import time
from dataclasses import dataclass


@dataclass
class WGConfig:
    address: str
    private_key: str
    public_key: str
    preshared_key: str
    allowed_ips: str
    endpoint: str
    endpoint_port: int
    keepalive: int


def parse_wg_conf(path: str) -> WGConfig:
    text = open(path, "r", encoding="utf-8").read()

    def get(key: str, required: bool = True, default: str = "") -> str:
        pattern = rf"^\s*{re.escape(key)}\s*=\s*(.+?)\s*$"
        m = re.search(pattern, text, re.MULTILINE)
        if m:
            return m.group(1).strip()
        if required:
            raise ValueError(f"Missing key in conf: {key}")
        return default

    endpoint = get("Endpoint")
    endpoint_port = 51820
    if ":" in endpoint:
        host_part, port_part = endpoint.rsplit(":", 1)
        if host_part:
            endpoint = f"{host_part}:{port_part}"
        try:
            endpoint_port = int(port_part)
        except ValueError as exc:
            raise ValueError(f"Invalid endpoint port: {port_part}") from exc

    ka = get("PersistentKeepalive", required=False, default="10")
    try:
        keepalive = int(ka)
    except ValueError as exc:
        raise ValueError(f"Invalid PersistentKeepalive: {ka}") from exc

    return WGConfig(
        address=get("Address"),
        private_key=get("PrivateKey"),
        public_key=get("PublicKey"),
        preshared_key=get("PresharedKey", required=False, default=""),
        allowed_ips=get("AllowedIPs"),
        endpoint=endpoint,
        endpoint_port=endpoint_port,
        keepalive=keepalive,
    )


class WSClient:
    def __init__(self, host: str, port: int, timeout: float = 5.0):
        self.host = host
        self.port = port
        self.timeout = timeout
        self.sock = None

    def connect(self) -> None:
        self.sock = socket.create_connection((self.host, self.port), self.timeout)
        ws_key = base64.b64encode(os.urandom(16)).decode("ascii")
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {self.host}:{self.port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {ws_key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        )
        self.sock.sendall(req.encode("ascii"))
        resp = self.sock.recv(4096).decode(errors="ignore")
        if "101 Switching Protocols" not in resp:
            raise RuntimeError(f"WebSocket handshake failed: {resp[:200]}")

    def close(self) -> None:
        if self.sock:
            try:
                self.sock.close()
            except OSError:
                pass
            self.sock = None

    def send_json(self, payload: dict) -> None:
        data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        frame = bytearray([0x81])  # FIN + text
        n = len(data)
        if n < 126:
            frame.append(0x80 | n)
        elif n < 65536:
            frame.extend([0x80 | 126])
            frame.extend(struct.pack("!H", n))
        else:
            frame.extend([0x80 | 127])
            frame.extend(struct.pack("!Q", n))
        mask = os.urandom(4)
        frame.extend(mask)
        frame.extend(bytes(b ^ mask[i % 4] for i, b in enumerate(data)))
        self.sock.sendall(frame)

    def recv_text(self, timeout: float = 3.0) -> str:
        self.sock.settimeout(timeout)
        h = self._recv_exact(2)
        b1, b2 = h[0], h[1]
        n = b2 & 0x7F
        if n == 126:
            n = struct.unpack("!H", self._recv_exact(2))[0]
        elif n == 127:
            n = struct.unpack("!Q", self._recv_exact(8))[0]
        masked = (b2 >> 7) & 1
        mask = self._recv_exact(4) if masked else b""
        payload = self._recv_exact(n)
        if masked:
            payload = bytes(x ^ mask[i % 4] for i, x in enumerate(payload))
        opcode = b1 & 0x0F
        if opcode != 1:
            return ""
        return payload.decode("utf-8", errors="ignore")

    def _recv_exact(self, n: int) -> bytes:
        out = b""
        while len(out) < n:
            chunk = self.sock.recv(n - len(out))
            if not chunk:
                raise RuntimeError("Socket closed")
            out += chunk
        return out


class SerialShell:
    def __init__(self, dev: str, baud: int = 115200):
        self.dev = dev
        self.baud = baud
        self.fd = None

    def open(self) -> None:
        self.fd = os.open(self.dev, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = 0
        attrs[1] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[3] = 0
        attrs[4] = termios.B115200
        attrs[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)

    def close(self) -> None:
        if self.fd is not None:
            os.close(self.fd)
            self.fd = None

    def run_cmd(self, cmd: str, wait_s: float = 2.0) -> str:
        os.write(self.fd, f"\r\n{cmd}\r\n".encode("utf-8"))
        end = time.time() + wait_s
        out = ""
        while time.time() < end:
            r, _, _ = select.select([self.fd], [], [], 0.1)
            if self.fd in r:
                data = os.read(self.fd, 4096)
                if data:
                    out += data.decode("utf-8", errors="ignore").replace("\x00", "")
        return out

    def wait_boot(self, seconds: float) -> None:
        end = time.time() + seconds
        while time.time() < end:
            r, _, _ = select.select([self.fd], [], [], 0.2)
            if self.fd in r:
                _ = os.read(self.fd, 4096)


def first_allowed_ip(cidr_text: str) -> str:
    first = cidr_text.split(",")[0].strip()
    return first.split("/")[0]


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Apply WireGuard config to OrayOS-Tiny over WebSocket."
    )
    parser.add_argument(
        "--conf",
        default="wireguard_test.conf",
        help="WireGuard config file path (default: wireguard_test.conf)",
    )
    parser.add_argument("--host", default="192.168.1.10", help="Device IP")
    parser.add_argument("--ws-port", type=int, default=8080, help="WebSocket port")
    parser.add_argument("--user", default="admin", help="Web login user")
    parser.add_argument("--password", default="admin", help="Web login password")
    parser.add_argument("--disable-vpn", action="store_true", help="Disable VPN only")
    parser.add_argument("--reboot", action="store_true", help="Reboot after apply")
    parser.add_argument(
        "--verify-serial",
        action="store_true",
        help="Verify ping via serial shell after apply/reboot",
    )
    parser.add_argument(
        "--serial-dev", default="/dev/ttyUSB0", help="Serial device for verify"
    )
    parser.add_argument("--ping-target", default="", help="Ping target for verify")
    parser.add_argument("--ping-count", type=int, default=6, help="Ping count")
    args = parser.parse_args()

    if not os.path.exists(args.conf):
        print(f"ERROR: config file not found: {args.conf}", file=sys.stderr)
        return 1

    cfg = parse_wg_conf(args.conf)
    target = args.ping_target or first_allowed_ip(cfg.allowed_ips)

    ws = WSClient(args.host, args.ws_port)
    try:
        ws.connect()
        print(f"[OK] WS connected: ws://{args.host}:{args.ws_port}")

        ws.send_json({"cmd": "login", "user": args.user, "pass": args.password})
        login_resp = ws.recv_text(4)
        print(f"[WS] login -> {login_resp}")
        if "login_ok" not in login_resp:
            print("ERROR: login failed", file=sys.stderr)
            return 2

        if args.disable_vpn:
            payload = {"cmd": "set_vpn_config", "enable": 0}
        else:
            payload = {
                "cmd": "set_vpn_config",
                "enable": 1,
                "ip": cfg.address,
                "priv_key": cfg.private_key,
                "peer_pub": cfg.public_key,
                "preshared_key": cfg.preshared_key,
                "endpoint": cfg.endpoint,
                "port": cfg.endpoint_port,
                "keepalive": cfg.keepalive,
                "allowed_ips": cfg.allowed_ips,
            }
        ws.send_json(payload)
        set_resp = ws.recv_text(4)
        print(f"[WS] set_vpn_config -> {set_resp}")
        if '"type":"ok"' not in set_resp and '"type": "ok"' not in set_resp:
            print("ERROR: set_vpn_config failed", file=sys.stderr)
            return 3

        if args.reboot:
            ws.send_json({"cmd": "reboot"})
            try:
                reboot_resp = ws.recv_text(2)
                if reboot_resp:
                    print(f"[WS] reboot -> {reboot_resp}")
            except Exception:
                pass
            print("[OK] reboot command sent")

    finally:
        ws.close()

    if args.verify_serial:
        ser = SerialShell(args.serial_dev)
        try:
            ser.open()
            if args.reboot:
                print("[INFO] waiting for boot...")
                ser.wait_boot(12.0)
            out = ser.run_cmd(f"ping {target} {args.ping_count}", 2.0 + args.ping_count * 2.0)
            print("[SERIAL] ping output:")
            print(out[-2000:])
            if "0 received" in out:
                print("ERROR: ping verify failed", file=sys.stderr)
                return 4
            print("[OK] serial ping verify passed")
        finally:
            ser.close()

    print("[DONE] WireGuard config applied.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
