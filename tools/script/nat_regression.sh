#!/usr/bin/env bash

set -uo pipefail

IFACE="enx00e04c6850b3"
PING_TARGET="www.qq.com"
PING_COUNT=20
DNS_SERVER="8.8.8.8"
DNS_NAME="www.qq.com"
DNS_COUNT=20
HTTPS_URL="https://www.qq.com/"
HTTPS_COUNT=20
INTERVAL_SEC="0.2"

usage() {
    cat <<'EOF'
Usage: nat_regression.sh [options]

Options:
  -i, --iface <name>         Host interface to force traffic (default: enx00e04c6850b3)
  --ping-target <host>       Ping target (default: www.qq.com)
  --ping-count <n>           Ping packet count (default: 20)
  --dns-server <ip>          DNS server for UDP test (default: 8.8.8.8)
  --dns-name <name>          DNS query name (default: www.qq.com)
  --dns-count <n>            UDP DNS query count (default: 20)
  --https-url <url>          HTTPS URL for curl test (default: https://www.qq.com/)
  --https-count <n>          HTTPS request count (default: 20)
  --interval <seconds>       Interval between DNS requests (default: 0.2)
  -h, --help                 Show this help

Example:
  ./tools/script/nat_regression.sh -i enx00e04c6850b3 --ping-count 30 --dns-count 30 --https-count 20
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        -i|--iface) IFACE="$2"; shift 2 ;;
        --ping-target) PING_TARGET="$2"; shift 2 ;;
        --ping-count) PING_COUNT="$2"; shift 2 ;;
        --dns-server) DNS_SERVER="$2"; shift 2 ;;
        --dns-name) DNS_NAME="$2"; shift 2 ;;
        --dns-count) DNS_COUNT="$2"; shift 2 ;;
        --https-url) HTTPS_URL="$2"; shift 2 ;;
        --https-count) HTTPS_COUNT="$2"; shift 2 ;;
        --interval) INTERVAL_SEC="$2"; shift 2 ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1"; usage; exit 1 ;;
    esac
done

if ! command -v ip >/dev/null 2>&1 || ! command -v ping >/dev/null 2>&1 || ! command -v curl >/dev/null 2>&1 || ! command -v python3 >/dev/null 2>&1; then
    echo "ERROR: Required tools missing (ip, ping, curl, python3)." >&2
    exit 1
fi

SRC_IP="$(ip -4 addr show dev "$IFACE" | awk '/inet /{print $2; exit}' | cut -d/ -f1)"
if [[ -z "${SRC_IP}" ]]; then
    echo "ERROR: Interface $IFACE has no IPv4 address." >&2
    exit 1
fi

echo "==== NAT Regression Start ===="
echo "Time       : $(date '+%F %T')"
echo "Interface  : $IFACE"
echo "Source IP  : $SRC_IP"
echo "Ping       : $PING_TARGET x$PING_COUNT"
echo "DNS(UDP)   : $DNS_NAME @ $DNS_SERVER x$DNS_COUNT"
echo "HTTPS      : $HTTPS_URL x$HTTPS_COUNT"
echo

PING_TMP="$(mktemp)"
DNS_TMP="$(mktemp)"
HTTPS_TMP="$(mktemp)"
trap 'rm -f "$PING_TMP" "$DNS_TMP" "$HTTPS_TMP"' EXIT

echo "[1/3] Ping test..."
if ping -I "$IFACE" -c "$PING_COUNT" "$PING_TARGET" >"$PING_TMP" 2>&1; then
    :
fi
PING_TX="$(awk -F'[, ]+' '/packets transmitted/ {print $1}' "$PING_TMP" | tail -n1)"
PING_RX="$(awk -F'[, ]+' '/packets transmitted/ {print $4}' "$PING_TMP" | tail -n1)"
PING_LOSS="$(awk -F'[, ]+' '/packet loss/ {print $7}' "$PING_TMP" | tail -n1)"
PING_RTT="$(awk -F'[=/ ]+' '/rtt min\/avg\/max/ {print $8"/"$9"/"$10" ms"}' "$PING_TMP" | tail -n1)"
[[ -z "$PING_TX" ]] && PING_TX=0
[[ -z "$PING_RX" ]] && PING_RX=0
[[ -z "$PING_LOSS" ]] && PING_LOSS="100%"
[[ -z "$PING_RTT" ]] && PING_RTT="n/a"
echo "  Ping result: tx=$PING_TX rx=$PING_RX loss=$PING_LOSS rtt(min/avg/max)=$PING_RTT"

echo "[2/3] UDP DNS test..."
python3 - "$IFACE" "$SRC_IP" "$DNS_SERVER" "$DNS_NAME" "$DNS_COUNT" "$INTERVAL_SEC" >"$DNS_TMP" <<'PY'
import os
import random
import socket
import struct
import sys
import time

iface, src_ip, dns_server, dns_name, count_s, interval_s = sys.argv[1:7]
count = int(count_s)
interval = float(interval_s)

def dns_query(name: str):
    tid = random.randint(0, 65535)
    header = struct.pack("!HHHHHH", tid, 0x0100, 1, 0, 0, 0)
    qname = b"".join(bytes([len(part)]) + part.encode() for part in name.split(".")) + b"\x00"
    qtail = struct.pack("!HH", 1, 1)
    return tid, header + qname + qtail

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.settimeout(2.0)
try:
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_BINDTODEVICE, (iface + "\x00").encode())
except OSError:
    # Continue without hard fail: bind(source-ip) still narrows path.
    pass
sock.bind((src_ip, 0))

ok = 0
bad = 0
rtt_sum = 0.0
for i in range(count):
    tid, pkt = dns_query(dns_name)
    t0 = time.time()
    sock.sendto(pkt, (dns_server, 53))
    try:
        data, _ = sock.recvfrom(1500)
        if len(data) >= 2 and struct.unpack("!H", data[:2])[0] == tid:
            ok += 1
            rtt_sum += (time.time() - t0) * 1000.0
        else:
            bad += 1
    except Exception:
        bad += 1
    if i != count - 1:
        time.sleep(interval)

avg_rtt = (rtt_sum / ok) if ok > 0 else 0.0
print(f"DNS_SUMMARY total={count} ok={ok} fail={bad} avg_rtt_ms={avg_rtt:.1f}")
PY
DNS_SUMMARY_LINE="$(awk '/DNS_SUMMARY/ {print; exit}' "$DNS_TMP")"
DNS_TOTAL="$(echo "$DNS_SUMMARY_LINE" | awk -F'[= ]+' '{print $3}')"
DNS_OK="$(echo "$DNS_SUMMARY_LINE" | awk -F'[= ]+' '{print $5}')"
DNS_FAIL="$(echo "$DNS_SUMMARY_LINE" | awk -F'[= ]+' '{print $7}')"
DNS_RTT="$(echo "$DNS_SUMMARY_LINE" | awk -F'[= ]+' '{print $9}')"
[[ -z "$DNS_TOTAL" ]] && DNS_TOTAL=0
[[ -z "$DNS_OK" ]] && DNS_OK=0
[[ -z "$DNS_FAIL" ]] && DNS_FAIL="$DNS_COUNT"
[[ -z "$DNS_RTT" ]] && DNS_RTT="n/a"
echo "  DNS result : total=$DNS_TOTAL ok=$DNS_OK fail=$DNS_FAIL avg_rtt=${DNS_RTT}ms"

echo "[3/3] HTTPS curl test..."
HTTPS_OK=0
HTTPS_FAIL=0
HTTPS_SUM=0
for _ in $(seq 1 "$HTTPS_COUNT"); do
    T="$(curl --interface "$IFACE" -o /dev/null -sS -m 8 -w '%{time_total}' "$HTTPS_URL" 2>>"$HTTPS_TMP" || true)"
    if [[ -n "$T" && "$T" != "0.000000" ]]; then
        HTTPS_OK=$((HTTPS_OK + 1))
        HTTPS_SUM="$(awk -v a="$HTTPS_SUM" -v b="$T" 'BEGIN{printf "%.6f", a+b}')"
    else
        HTTPS_FAIL=$((HTTPS_FAIL + 1))
    fi
done
if [[ "$HTTPS_OK" -gt 0 ]]; then
    HTTPS_AVG="$(awk -v s="$HTTPS_SUM" -v n="$HTTPS_OK" 'BEGIN{printf "%.3f", s/n}')"
else
    HTTPS_AVG="n/a"
fi
echo "  HTTPS result: total=$HTTPS_COUNT ok=$HTTPS_OK fail=$HTTPS_FAIL avg_time=${HTTPS_AVG}s"

echo
echo "==== NAT Regression Summary ===="
echo "PING : success=$PING_RX/$PING_TX  loss=$PING_LOSS  rtt=$PING_RTT"
echo "DNS  : success=$DNS_OK/$DNS_TOTAL fail=$DNS_FAIL avg_rtt=${DNS_RTT}ms"
echo "HTTPS: success=$HTTPS_OK/$HTTPS_COUNT fail=$HTTPS_FAIL avg_time=${HTTPS_AVG}s"
echo "Done at: $(date '+%F %T')"
