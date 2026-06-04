import serial
import time
import sys

print("Opening serial port...")
try:
    ser = serial.Serial('/dev/ttyUSB0', 115200, timeout=0.05)
except Exception as e:
    print(f"Failed to open serial: {e}")
    sys.exit(1)

print("Waiting for bootloader execution...")
start = time.time()
sent = False

while time.time() - start < 10:
    try:
        data = ser.read(100)
    except:
        continue
        
    if data:
        text = data.decode(errors='ignore')
        sys.stdout.write(text)
        sys.stdout.flush()
        
        if "Booting in" in text and not sent:
            # Send '3' multiple times to be sure
            print("\n[TEST] Detecting countdown, sending '3'...")
            ser.write(b'3')
            ser.flush()
            time.sleep(0.05)
            ser.write(b'3')
            sent = True
            
        if "USB Mode" in text:
            print("\n[TEST] SUCCESS: System entered USB Mode!")
            ser.close()
            sys.exit(0)

print("\n[TEST] TIMEOUT: Did not detect 'USB Mode'")
ser.close()
sys.exit(1)
