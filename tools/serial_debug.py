import serial
import time
import sys
import threading

def read_from_port(ser):
    while True:
        try:
            if ser.in_waiting > 0:
                data = ser.read(ser.in_waiting)
                try:
                    print(data.decode('utf-8', errors='ignore'), end='', flush=True)
                except:
                    pass
            time.sleep(0.1)
        except OSError:
            break

def main():
    port = '/dev/ttyUSB0'
    baud = 115200
    
    try:
        ser = serial.Serial(port, baud, timeout=1)
        print(f"Connected to {port} at {baud}")
    except Exception as e:
        print(f"Failed to connect: {e}")
        return

    # Start reader thread
    reader = threading.Thread(target=read_from_port, args=(ser,), daemon=True)
    reader.start()

    # Wait for device to settle/boot
    time.sleep(2)
    
    print("\n[TEST] Sending ENTER to activate shell...")
    ser.write(b'\r\n')
    time.sleep(1)
    ser.write(b'\r\n')
    time.sleep(1)

    print("\n[TEST] Sending 'help'...")
    ser.write(b'help\r\n')
    time.sleep(2)

   # print("[TEST] Sending 'wget' command...")
# send_command(ser, "wget http://www.baidu.com")

    print("[TEST] Sending 'free' command...")
    # Assuming send_command is defined elsewhere or will be added.
    # For now, I'll use ser.write to make it syntactically correct.
    ser.write(b'free\r\n')
    time.sleep(2) # Added a sleep for the free command

    print("[TEST] Sending 'wget https' command...")
    # Correcting the syntax error from the user's instruction.
    # Assuming send_command is defined elsewhere or will be added.
    # For now, I'll use ser.write to make it syntactically correct.
    ser.write(b'wget https://www.baidu.com\r\n') 
    time.sleep(15)

    print("\n[TEST] Finished.")
    ser.close()

if __name__ == '__main__':
    main()
