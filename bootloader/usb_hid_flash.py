#!/usr/bin/env python3
"""
USB HID IAP Firmware Flash Tool for CH32V307 Bootloader
Requires: pip install hidapi
"""
import hid
import sys
import time
import argparse
import struct

# Match VID/PID from device_descriptor in usb.c
VID = 0x4348
PID = 0x55E0

# IAP Protocol Constants (matching bootloader.h)
CMD_IAP_PROM = 0x80    # Program data
CMD_IAP_ERASE = 0x81   # Erase flash and unlock
CMD_IAP_VERIFY = 0x82  # Flush remaining buffer / Verify (Legacy)
CMD_IAP_END = 0x83     # End and jump to app

ERR_SUCCESS = 0x00
ERR_ERROR = 0x01

def find_device():
    try:
        h = hid.device()
        h.open(VID, PID)
        h.set_nonblocking(0)
        return h
    except IOError as e:
        print(f"Error opening device: {e}")
        return None

def send_command(dev, cmd, data=None):
    # Packet format:
    # [Cmd, Len, Data...]
    # Cmd: 1 byte
    # Len: 1 byte (Length of Data)
    # Data: up to 62 bytes
    
    buf = [0] * 64
    buf[0] = cmd
    
    payload_len = 0
    if data:
        payload_len = len(data)
        
    buf[1] = payload_len
    
    if data:
        for i in range(payload_len):
            buf[2+i] = data[i]
            
    # For HIDAPI, prepend Report ID 0x00
    pkt = [0x00] + buf
    
    res = dev.write(pkt)
    if res < 0:
        print("Write error")
        return False
        
    try:
        resp = dev.read(64, timeout_ms=2000)
        if not resp:
            # Some commands might not reply immediately?
            # RecData_Deal always replies via EP2 IN.
            print("No response")
            return False
            
        status = resp[1]
        
        if status != ERR_SUCCESS:
            print(f"Command failed with status: 0x{status:02X}")
            return False
            
        return True
    except Exception as e:
        print(f"Read error: {e}")
        return False

def main():
    parser = argparse.ArgumentParser(description="USB HID Flash Tool")
    parser.add_argument("filename", help="Binary file to flash")
    parser.add_argument("--addr", type=lambda x: int(x, 0), default=0x08001000, help="Start address (ignored by protocol, default logic uses APP_BASE)")
    args = parser.parse_args()

    print("Waiting for device (VID=0x{:04X} PID=0x{:04X})...".format(VID, PID))
    
    dev = None
    while dev is None:
        dev = find_device()
        if dev is None:
            time.sleep(1)
            
    print("Device found!")
    try:
        print(f"Manufacturer: {dev.get_manufacturer_string()}")
        print(f"Product: {dev.get_product_string()}")
    except:
        pass
    
    try:
        with open(args.filename, "rb") as f:
            firmware = f.read()
    except FileNotFoundError:
        print("File not found")
        sys.exit(1)
        
    print(f"Firmware size: {len(firmware)} bytes")
    
    # 1. Erase / Unlock
    print("Unlocking Flash...")
    if not send_command(dev, CMD_IAP_ERASE):
        print("Erase/Unlock failed")
        sys.exit(1)
    
    total = len(firmware)
    idx = 0
    
    # Chunk size: 64 - 2 (Cmd, Len) = 62 max.
    # Safe to use 60.
    CHUNK_SIZE = 60
    
    while idx < total:
        left = total - idx
        if left < CHUNK_SIZE:
            curr_chunk_len = left
        else:
            curr_chunk_len = CHUNK_SIZE
            
        chunk = firmware[idx : idx+curr_chunk_len]
        data_list = list(chunk)
        
        # Send write command
        # Note: Address is managed internally by Bootloader (Program_addr)
        if not send_command(dev, CMD_IAP_PROM, data_list):
            print(f"\nWrite failed at offset {idx}")
            sys.exit(1)
            
        idx += curr_chunk_len
        print(f"\rWriting: {idx}/{total} ({idx/total*100:.1f}%)", end="")
        
    print("\nWrite complete.")
    
    # End Command
    print("Sending End/Reset command...")
    send_command(dev, CMD_IAP_END)
    
    print("Done. Device should reset.")
    dev.close()

if __name__ == "__main__":
    main()
