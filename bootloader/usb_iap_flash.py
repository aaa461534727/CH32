#!/usr/bin/env python3
"""USB IAP Firmware Flash Tool for CH32V307 Bootloader"""
import usb.core
import usb.util
import sys
import time
import argparse

# Match VID/PID from device_descriptor in usb.c
VID = 0x4348
PID = 0x55E0

# IAP Protocol Constants (matching usb.c)
CMD_IAP_PROM = 0x80    # Program data
CMD_IAP_ERASE = 0x81   # Erase flash and unlock
CMD_IAP_VERIFY = 0x82  # Flush remaining buffer
CMD_IAP_END = 0x83     # End and jump to app

ERR_SUCCESS = 0x00
ERR_ERROR = 0x01
ERR_End = 0x02

# Max data per packet: 64 bytes total - 2 bytes header (CMD + LEN) = 62 bytes
MAX_DATA_PER_PACKET = 62

class USBIAPFlasher:
    def __init__(self, verbose=False):
        self.dev = None
        self.ep_out = None
        self.ep_in = None
        self.verbose = verbose
        
    def log(self, msg):
        if self.verbose:
            print(msg)
    
    def connect(self):
        """Find and connect to the bootloader device"""
        self.dev = usb.core.find(idVendor=VID, idProduct=PID)
        if self.dev is None:
            print(f"[ERROR] Device {VID:04x}:{PID:04x} not found")
            return False
        print(f"[OK] Found device: {VID:04x}:{PID:04x}")
        
        try:
            if self.dev.is_kernel_driver_active(0):
                self.dev.detach_kernel_driver(0)
        except:
            pass
        
        self.dev.set_configuration()
        cfg = self.dev.get_active_configuration()
        intf = cfg[(0, 0)]
        
        self.ep_out = usb.util.find_descriptor(
            intf, 
            custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_OUT
        )
        self.ep_in = usb.util.find_descriptor(
            intf, 
            custom_match=lambda e: usb.util.endpoint_direction(e.bEndpointAddress) == usb.util.ENDPOINT_IN
        )
        
        print(f"[OK] EP OUT: 0x{self.ep_out.bEndpointAddress:02x}")
        print(f"[OK] EP IN:  0x{self.ep_in.bEndpointAddress:02x}")
        return True
    
    def send_cmd(self, cmd, data=b'', timeout=2000):
        """Send an IAP command and wait for response"""
        # Build packet: CMD + LEN + DATA, padded to 64 bytes
        packet = bytes([cmd, len(data)]) + data
        packet = packet.ljust(64, b'\x00')
        
        self.log(f"  TX: CMD=0x{cmd:02x} LEN={len(data)}")
        self.ep_out.write(packet)
        
        # Read response
        try:
            response = self.ep_in.read(64, timeout=timeout)
            status = response[0] if len(response) > 0 else 0xFF
            err = response[1] if len(response) > 1 else 0xFF
            self.log(f"  RX: STATUS=0x{status:02x} ERR=0x{err:02x}")
            return (status, err, bytes(response))
        except usb.core.USBError as e:
            print(f"[RX ERROR] {e}")
            return None
    
    def erase(self):
        """Send ERASE command to unlock flash and reset address"""
        print("[ERASE] Sending erase command...")
        result = self.send_cmd(CMD_IAP_ERASE)
        if result and result[0] == 0x00:
            print("[ERASE] OK")
            return True
        print("[ERASE] FAILED")
        return False
    
    def program(self, data):
        """Send firmware data in chunks"""
        total_size = len(data)
        sent = 0
        packet_count = 0
        
        print(f"[PROGRAM] Sending {total_size} bytes...")
        
        while sent < total_size:
            # Get chunk (max 62 bytes per packet)
            chunk_size = min(MAX_DATA_PER_PACKET, total_size - sent)
            chunk = data[sent:sent + chunk_size]
            
            result = self.send_cmd(CMD_IAP_PROM, chunk)
            if result is None or result[0] != 0x00:
                print(f"[PROGRAM] FAILED at offset 0x{sent:x}")
                return False
            
            sent += chunk_size
            packet_count += 1
            
            # Progress update every 4KB or so
            if packet_count % 64 == 0:
                progress = (sent * 100) // total_size
                print(f"[PROGRAM] {progress}% ({sent}/{total_size} bytes)")
        
        print(f"[PROGRAM] OK - Sent {sent} bytes in {packet_count} packets")
        return True
    
    def verify(self):
        """Send VERIFY command to flush remaining buffer"""
        print("[VERIFY] Flushing remaining buffer...")
        result = self.send_cmd(CMD_IAP_VERIFY)
        if result and result[0] == 0x00:
            print("[VERIFY] OK")
            return True
        print("[VERIFY] FAILED")
        return False
    
    def end(self):
        """Send END command to lock flash and jump to app"""
        print("[END] Sending end command...")
        result = self.send_cmd(CMD_IAP_END)
        if result and result[1] == ERR_End:
            print("[END] OK - Device will jump to application")
            return True
        elif result and result[0] == 0x00:
            print("[END] OK")
            return True
        print("[END] FAILED")
        return False
    
    def flash_firmware(self, filepath):
        """Flash a firmware file via USB IAP"""
        print(f"\n=== Flashing {filepath} ===\n")
        
        # Read firmware file
        try:
            with open(filepath, 'rb') as f:
                firmware = f.read()
        except Exception as e:
            print(f"[ERROR] Cannot read file: {e}")
            return False
        
        print(f"[INFO] Firmware size: {len(firmware)} bytes")
        
        # Connect
        if not self.connect():
            return False
        
        print()
        
        # Erase
        if not self.erase():
            return False
        
        # Program
        start_time = time.time()
        if not self.program(firmware):
            return False
        elapsed = time.time() - start_time
        print(f"[INFO] Programming time: {elapsed:.2f}s ({len(firmware)/elapsed/1024:.1f} KB/s)")
        
        # Verify (flush remaining)
        if not self.verify():
            return False
        
        # End
        if not self.end():
            return False
        
        print("\n=== Flash Complete! ===\n")
        return True


def main():
    parser = argparse.ArgumentParser(description='USB IAP Flash Tool for CH32V307')
    parser.add_argument('firmware', help='Path to firmware .bin file')
    parser.add_argument('-v', '--verbose', action='store_true', help='Verbose output')
    args = parser.parse_args()
    
    flasher = USBIAPFlasher(verbose=args.verbose)
    success = flasher.flash_firmware(args.firmware)
    
    return 0 if success else 1


if __name__ == "__main__":
    sys.exit(main())
