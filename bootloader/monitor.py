#!/usr/bin/env python3
import serial
import sys
import time

port = "/dev/ttyUSB0"
if len(sys.argv) > 1:
    port = sys.argv[1]

try:
    ser = serial.Serial(port, 115200, timeout=0.1)
    print(f"Listening on {port}...")
    while True:
        line = ser.read(1024)
        if line:
            print(line.decode('utf-8', errors='ignore'), end='', flush=True)
except Exception as e:
    print(e)
