import serial
import time
import sys

def run_command(cmd, timeout=5):
    try:
        with serial.Serial('/dev/ttyUSB0', 115200, timeout=1) as ser:
            ser.write(b'\r\n')
            time.sleep(0.5)
            ser.read_all() # flush
            
            print(f"Sending command: {cmd}")
            ser.write((cmd + '\r\n').encode())
            
            start_time = time.time()
            output = ""
            while time.time() - start_time < timeout:
                line = ser.readline().decode('utf-8', errors='ignore')
                if line:
                    output += line
                    if "#" in line and cmd not in line: # shell prompt
                        break
            return output
    except Exception as e:
        return f"Error: {e}"

if __name__ == "__main__":
    print("--- ifconfig ---")
    print(run_command("ifconfig"))
    print("\n--- dhcp ---")
    print(run_command("dhcp"))
    print("\n--- netstat ---")
    print(run_command("netstat"))
