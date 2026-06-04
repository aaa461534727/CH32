#!/usr/bin/env python3
"""
OrayOS-Tiny Bootloader GUI Flash Tool
Supports UART and USB HID IAP modes.

Requirements:
    pip install pyserial hidapi tk
"""

import sys
import time
import struct
import threading
import queue
import tkinter as tk
from tkinter import ttk, filedialog, scrolledtext, messagebox

# Try importing dependencies
try:
    import serial
    import serial.tools.list_ports
except ImportError:
    serial = None

try:
    import hid
except ImportError:
    hid = None

# --- Protocol Constants ---
UY_SYNC1 = 0x57
UY_SYNC2 = 0xAB

CMD_IAP_PROM = 0x80
CMD_IAP_ERASE = 0x81
CMD_IAP_VERIFY = 0x82
CMD_IAP_END = 0x83
CMD_JUMP_IAP = 0x84

VID = 0x4348
PID = 0x55E0

# --- Flasher Base Class ---
class Flasher:
    def __init__(self, log_cb):
        self.log = log_cb
        self.aborted = False

    def open(self):
        raise NotImplementedError

    def close(self):
        raise NotImplementedError

    def erase(self):
        raise NotImplementedError

    def write(self, data):
        raise NotImplementedError

    def abort(self):
        self.aborted = True
        
    def enter_iap(self):
        # Default implementation does nothing
        return True

# --- UART Flasher ---
class UARTFlasher(Flasher):
    def __init__(self, port, baudrate, log_cb):
        super().__init__(log_cb)
        self.port_name = port
        self.baudrate = baudrate
        self.ser = None

    def open(self):
        if not serial:
            self.log("Error: pyserial not installed.")
            return False
        try:
            self.ser = serial.Serial(self.port_name, self.baudrate, timeout=2.0)
            self.log(f"Opened {self.port_name} at {self.baudrate}")
            return True
        except Exception as e:
            self.log(f"Failed to open port: {e}")
            return False

    def close(self):
        if self.ser:
            self.ser.close()
            self.ser = None

    def _send_packet(self, cmd, data=b''):
        # Header: SYNC1 SYNC2
        # Body: Cmd Len Data...
        # Checksum: Sum(Cmd + Len + Data)
        # Tail: CS_L CS_H SYNC2 SYNC1
        
        checksum = cmd + len(data)
        for b in data:
            checksum += b
        checksum &= 0xFFFF

        pkt = bytearray()
        pkt.append(UY_SYNC1)
        pkt.append(UY_SYNC2)
        pkt.append(cmd)
        pkt.append(len(data))
        pkt.extend(data)
        pkt.append(checksum & 0xFF)
        pkt.append((checksum >> 8) & 0xFF)
        pkt.append(UY_SYNC2)
        pkt.append(UY_SYNC1)

        self.ser.flushInput() # Flush old data before sending
        self.ser.write(pkt)

        # Response: SYNC1 SYNC2 0x00 Status 0x00 SYNC2 SYNC1
        # Robust read: search for SYNC1 SYNC2
        start_time = time.time()
        header_found = False
        while (time.time() - start_time) < 2.0: # 2s timeout
            b = self.ser.read(1)
            if not b: continue
            if b[0] == UY_SYNC1:
                b2 = self.ser.read(1)
                if b2 and b2[0] == UY_SYNC2:
                    header_found = True
                    break
        
        if not header_found:
            return False, "Timeout: Sync not found"

        # Read remaining 5 bytes (00 Status 00 SYNC2 SYNC1)
        rest = self.ser.read(5)
        if len(rest) != 5:
            return False, f"Timeout after header (Got {len(rest)})"
        
        status = rest[1]
        if status != 0:
            return False, f"Error Code {status}"
            
        return True, "OK"

    def erase(self):
        self.log("Sending UART Erase Command...")
        # UART Erase requires 4 placeholder bytes
        dummy_addr = b'\x00\x00\x00\x00'
        success, msg = self._send_packet(CMD_IAP_ERASE, dummy_addr)
        if success:
            self.log("Erase successful.")
        else:
            self.log(f"Erase failed: {msg}")
        return success

    def write(self, data):
        total = len(data)
        idx = 0
        chunk_size = 56 
        
        while idx < total:
            if self.aborted:
                return False
                
            left = total - idx
            curr = min(left, chunk_size)
            chunk = data[idx:idx+curr]
            
            success, msg = self._send_packet(CMD_IAP_PROM, chunk)
            if not success:
                self.log(f"Write failed at {idx}: {msg}")
                return False
            
            idx += curr
            yield idx / total

        # End
        self.log("Sending UART End Command...")
        self._send_packet(CMD_IAP_END)
        return True

    def enter_iap(self):
        self.log("Sending '2' to enter UART IAP Mode...")
        # Send characters to trigger menu
        for _ in range(3):
            self.ser.write(b'2')
            time.sleep(0.1)
        return True

# --- USB Flasher ---
class USBFlasher(Flasher):
    def __init__(self, log_cb):
        super().__init__(log_cb)
        self.dev = None

    def open(self):
        if not hid:
            self.log("Error: hidapi not installed.")
            return False
        try:
            self.dev = hid.device()
            self.dev.open(VID, PID)
            self.dev.set_nonblocking(0)
            self.log(f"Opened USB Device {hex(VID)}:{hex(PID)}")
            try:
                self.log(f"Product: {self.dev.get_product_string()}")
            except:
                pass
            return True
        except Exception as e:
            self.log(f"Failed to open USB device: {e}")
            return False

    def close(self):
        if self.dev:
            self.dev.close()

    def _send_command(self, cmd, data=None, timeout=2000):
        buf = [0] * 64
        buf[0] = cmd
        payload_len = 0
        if data:
            payload_len = len(data)
        buf[1] = payload_len
        if data:
            for i in range(payload_len):
                buf[2+i] = data[i]
        
        pkt = [0x00] + buf # Report ID
        res = self.dev.write(pkt)
        if res < 0:
            return False, "Write Error"
        
        # Read response
        try:
            data = self.dev.read(64, timeout_ms=timeout)
            if not data:
                return False, "Timeout"
            if data[1] != 0: # ERR_SUCCESS
                return False, f"Error {data[1]}"
            return True, "OK"
        except Exception as e:
            return False, str(e)

    def erase(self):
        self.log("Unlocking Flash (USB)...")
        # Timeout 5000ms as per optimization
        success, msg = self._send_command(CMD_IAP_ERASE, timeout=5000)
        if success:
            self.log("Unlock/Erase setup done.")
        else:
            self.log(f"Erase failed: {msg}")
        return success

    def write(self, data):
        total = len(data)
        idx = 0
        chunk_size = 60 # Safe size
        
        while idx < total:
            if self.aborted: return False
            left = total - idx
            curr = min(left, chunk_size)
            chunk = data[idx:idx+curr]
            
            # send_command expects list of ints/bytes
            success, msg = self._send_command(CMD_IAP_PROM, list(chunk))
            if not success:
                self.log(f"Write failed at {idx}: {msg}")
                return False
                
            idx += curr
            yield idx / total

        self.log("Sending USB End Command...")
        self._send_command(CMD_IAP_END)
        return True
    
    def enter_iap(self):
         self.log("Sending USB Jump to Bootloader (0x84)...")
         success, msg = self._send_command(CMD_JUMP_IAP)
         if success:
             self.log("Jump command sent.")
         else:
             self.log(f"Jump command failed: {msg}")
         return success


# --- Language Strings ---
STRINGS = {
    'en': {
        'title': "OrayOS IAP Tool",
        'config': "Configuration",
        'interface': "Interface:",
        'port': "Port:",
        'baud': "Baud:",
        'refresh': "Refresh",
        'firmware': "Firmware",
        'browse': "Browse...",
        'enter_iap': "Enter IAP",
        'download': "Download Program",
        'log': "Log",
        'language': "Language:",
        'err_pyserial': "Error: pyserial not installed.",
        'err_hidapi': "Error: hidapi not installed.",
        'opened_port': "Opened {} at {}",
        'failed_port': "Failed to open port: {}",
        'opened_usb': "Opened USB Device {}:{}",
        'failed_usb': "Failed to open USB device: {}",
        'usb_iap_na': "Enter IAP for USB not applicable (Auto).",
        'iap_sent': "Enter IAP command sent.",
        'erase_sent': "Sending UART Erase Command...",
        'erase_ok': "Erase successful.",
        'erase_fail': "Erase failed: {}",
        'unlock_usb': "Unlocking Flash (USB)...",
        'unlock_done': "Unlock/Erase setup done.",
        'write_fail': "Write failed at {}: {}",
        'usb_end': "Sending USB End Command...",
        'uart_end': "Sending UART End Command...",
        'select_firmware': "Please select a firmware file.",
        'read_err': "Failed to read file: {}",
        'start_flash': "Starting Flash: {} bytes",
        'padded': "Padded firmware with {} bytes to align to 256 bytes.",
        'flash_ok': "Flash Complete!",
        'flash_fail': "Flash Failed.",
        'success': "Success",
        'prog_ok': "Programming Successful!",
        'error': "Error",
        'prog_fail': "Programming Failed.",
        'help': "Help",
        'about': "About",
        'about_title': "About OrayOS IAP Tool",
        'about_info': "Version: v0.1\nCopyright: Oray SZ 2026\nAuthor: lintel<lintel@oray.com>",
    },
    'cn': {
        'title': "OrayOS IAP 刷机工具",
        'config': "配置",
        'interface': "接口:",
        'port': "端口:",
        'baud': "波特率:",
        'refresh': "刷新",
        'firmware': "固件文件",
        'browse': "浏览...",
        'enter_iap': "进入 IAP",
        'download': "开始下载",
        'log': "日志",
        'language': "语言:",
        'err_pyserial': "错误: 未安装 pyserial。",
        'err_hidapi': "错误: 未安装 hidapi。",
        'opened_port': "已打开端口 {} 波特率 {}",
        'failed_port': "打开端口失败: {}",
        'opened_usb': "已打开 USB 设备 {}:{}",
        'failed_usb': "打开 USB 设备失败: {}",
        'usb_iap_na': "USB 模式无需手动进入 IAP (自动)。",
        'iap_sent': "已发送进入 IAP 指令。",
        'erase_sent': "发送 UART 擦除指令...",
        'erase_ok': "擦除成功。",
        'erase_fail': "擦除失败: {}",
        'unlock_usb': "正在解锁 Flash (USB)...",
        'unlock_done': "解锁/擦除 设置完成。",
        'write_fail': "写入失败 (位置 {}): {}",
        'usb_end': "发送 USB 结束指令...",
        'uart_end': "发送 UART 结束指令...",
        'select_firmware': "请选择固件文件。",
        'read_err': "读取文件失败: {}",
        'start_flash': "开始烧录: {} 字节",
        'padded': "固件已填充 {} 字节以对齐到 256 字节。",
        'flash_ok': "烧录完成!",
        'flash_fail': "烧录失败。",
        'success': "成功",
        'prog_ok': "程序烧录成功!",
        'error': "错误",
        'prog_fail': "程序烧录失败。",
        'help': "帮助",
        'about': "关于",
        'about_title': "关于 OrayOS IAP 刷机工具",
        'about_info': "版本: v0.1\n版权: Oray SZ 2026\n作者: lintel<lintel@oray.com>",
    }
}

# --- Main Application ---
class App:
    def __init__(self, root):
        self.root = root
        self.root.geometry("620x500")
        
        self.lang = 'cn' # Default
        self.is_flashing = False

        # Build UI
        self._build_ui()
        self._build_menu()
        self._update_text() # Init text
        
    def _t(self, key):
        return STRINGS[self.lang].get(key, key)

    def _build_menu(self):
        self.menubar = tk.Menu(self.root)
        self.help_menu = tk.Menu(self.menubar, tearoff=0)
        self.help_menu.add_command(label="About", command=self._show_about)
        self.menubar.add_cascade(label="Help", menu=self.help_menu)
        self.root.config(menu=self.menubar)

    def _show_about(self):
        messagebox.showinfo(self._t('about_title'), self._t('about_info'))

    def _build_ui(self):
        # Config Frame
        cf = ttk.LabelFrame(self.root, text="")
        self.cf_frame = cf # Store ref for update
        cf.pack(fill="x", padx=10, pady=5)
        
        # Row 0: Language & Refresh
        ttk.Label(cf, text="Language:").grid(row=0, column=0, padx=5, pady=5)
        self.lang_var = tk.StringVar(value="Chinese")
        
        lang_frame = tk.Frame(cf)
        lang_frame.grid(row=0, column=1, columnspan=2, sticky="w", padx=5)
        
        ttk.Radiobutton(lang_frame, text="English", variable=self.lang_var, value="English", command=self._on_lang_click).pack(side="left", padx=2)
        ttk.Radiobutton(lang_frame, text="中文", variable=self.lang_var, value="Chinese", command=self._on_lang_click).pack(side="left", padx=2)

        self.btn_refresh = ttk.Button(cf, text="", command=self._refresh_ports)
        self.btn_refresh.grid(row=1, column=6, padx=5)

        # Row 1: Interface & Port
        self.lbl_iface = ttk.Label(cf, text="")
        self.lbl_iface.grid(row=1, column=0, padx=5, pady=5)
        
        self.iface_var = tk.StringVar(value="USB")
        ttk.Combobox(cf, textvariable=self.iface_var, values=["USB", "UART"], state="readonly", width=10).grid(row=1, column=1, padx=5)
        self.iface_var.trace('w', self._on_iface_change)
        
        self.lbl_port = ttk.Label(cf, text="")
        self.lbl_port.grid(row=1, column=2, padx=5)
        
        self.port_var = tk.StringVar()
        self.port_cb = ttk.Combobox(cf, textvariable=self.port_var, width=20)
        self.port_cb.grid(row=1, column=3, padx=5)
        
        # Baudrate (Hidden for USB)
        self.baud_lbl = ttk.Label(cf, text="")
        self.baud_var = tk.StringVar(value="115200")
        self.baud_cb = ttk.Combobox(cf, textvariable=self.baud_var, values=["9600", "115200", "460800", "921600"], width=10)
        
        # File Frame
        ff = ttk.LabelFrame(self.root, text="")
        self.ff_frame = ff
        ff.pack(fill="x", padx=10, pady=5)
        
        self.file_path = tk.StringVar()
        ttk.Entry(ff, textvariable=self.file_path).pack(side="left", fill="x", expand=True, padx=5, pady=5)
        self.btn_browse = ttk.Button(ff, text="", command=self._browse_file)
        self.btn_browse.pack(side="left", padx=5)
        
        # Action Frame
        af = tk.Frame(self.root)
        af.pack(fill="x", padx=10, pady=5)
        
        self.btn_enter_iap = ttk.Button(af, text="", command=self._enter_iap_mode)
        self.btn_enter_iap.pack(side="left", padx=5)
        
        self.btn_flash = ttk.Button(af, text="", command=self._start_flash)
        self.btn_flash.pack(side="right", padx=5)
        
        self.progress = ttk.Progressbar(af, orient="horizontal", mode="determinate")
        self.progress.pack(side="left", fill="x", expand=True, padx=5)
        
        # Log Frame
        lf = ttk.LabelFrame(self.root, text="")
        self.lf_frame = lf
        lf.pack(fill="both", expand=True, padx=10, pady=5)
        
        self.log_text = scrolledtext.ScrolledText(lf, height=10, state="disabled")
        self.log_text.pack(fill="both", expand=True, padx=5, pady=5)

        # Init state
        self._on_iface_change()
        self._refresh_ports()

    def _on_lang_click(self):
        sel = self.lang_var.get()
        if sel == "Chinese":
            self.lang = 'cn'
        else:
            self.lang = 'en'
        self._update_text()

    def _update_text(self):
        self.root.title(self._t('title'))
        self.cf_frame.config(text=self._t('config'))
        self.ff_frame.config(text=self._t('firmware'))
        self.lf_frame.config(text=self._t('log'))
        
        self.lbl_iface.config(text=self._t('interface'))
        self.lbl_port.config(text=self._t('port'))
        self.baud_lbl.config(text=self._t('baud'))
        
        self.btn_refresh.config(text=self._t('refresh'))
        self.btn_browse.config(text=self._t('browse'))
        self.btn_enter_iap.config(text=self._t('enter_iap'))
        self.btn_flash.config(text=self._t('download'))
        
        # Update Menu
        try:
            self.menubar.entryconfigure(1, label=self._t('help')) # cascade index 1? No, 0 maybe? Check creation.
            # actually add_cascade returns nothing. We access by index.
            self.menubar.entryconfigure(0, label=self._t('help')) # Assuming it's the first menu
            self.help_menu.entryconfigure(0, label=self._t('about'))
        except:
            pass

    def log(self, msg, end_line=False):
        self.root.after(0, self._log_main_thread, msg)

    def _log_main_thread(self, msg):
        self.log_text.config(state="normal")
        self.log_text.insert("end", msg + "\n")
        self.log_text.see("end")
        self.log_text.config(state="disabled")

    def _on_iface_change(self, *args):
        if self.iface_var.get() == "UART":
            self.baud_lbl.grid(row=1, column=4, padx=5)
            self.baud_cb.grid(row=1, column=5, padx=5)
            self.btn_enter_iap.pack(side="left", padx=5, before=self.progress)
        else:
            self.baud_lbl.grid_forget()
            self.baud_cb.grid_forget()
            self.btn_enter_iap.pack_forget()
        self._refresh_ports()

    def _refresh_ports(self):
        mode = self.iface_var.get()
        ports = []
        if mode == "UART" and serial:
            pts = serial.tools.list_ports.comports()
            for p in pts:
                ports.append(p.device)
        elif mode == "USB" and hid:
            try:
                devs = hid.enumerate(VID, PID)
                for d in devs:
                    ports.append(f"HID Device ({d['path'].decode() if isinstance(d['path'], bytes) else d['path']})")
            except:
                pass
            if not ports:
                ports.append("Auto-Detect")
        
        self.port_cb['values'] = ports
        if ports:
            self.port_cb.current(0)

    def _browse_file(self):
        fn = filedialog.askopenfilename(filetypes=[(self._t('firmware'), "*.bin"), ("All Files", "*.*")])
        if fn:
            self.file_path.set(fn)

    def _start_flash(self):
        if self.is_flashing:
            return
        
        path = self.file_path.get()
        if not path:
            messagebox.showerror(self._t('error'), self._t('select_firmware'))
            return

        try:
            with open(path, "rb") as f:
                data = f.read()
        except Exception as e:
            messagebox.showerror(self._t('error'), self._t('read_err').format(e))
            return
            
        self.is_flashing = True
        self.btn_flash.config(state="disabled")
        self.progress['value'] = 0
        self.log("-" * 20)
        
        # Padding to 256 bytes to workaround old bootloader bug (missing flush)
        if len(data) % 256 != 0:
            pad_len = 256 - (len(data) % 256)
            data += b'\xff' * pad_len
            self.log(self._t('padded').format(pad_len))
            
        self.log(self._t('start_flash').format(len(data)))
        
        mode = self.iface_var.get()
        port = self.port_var.get()
        baud = self.baud_var.get()
        
        threading.Thread(target=self._flash_thread, args=(mode, port, baud, data)).start()

    def _flash_thread(self, mode, port, baud, data):
        flasher = None
        # We pass app reference to allow flasher to access _t if we wanted deep integration
        # For now, just logging strings.
        if mode == "UART":
            flasher = UARTFlasher(port, int(baud), self.log)
        else:
            flasher = USBFlasher(self.log)
            
        if not flasher.open():
            self._finish_flash(False)
            return

        if not flasher.erase():
            flasher.close()
            self._finish_flash(False)
            return
            
        success = False
        for progress in flasher.write(data):
            self.root.after(0, lambda p=progress: self.progress.configure(value=p*100))
        
        # If loop finished naturally
        success = True
        flasher.close()
        self._finish_flash(success)
        
    def _enter_iap_mode(self):
        if self.is_flashing: return
        mode = self.iface_var.get()
        port = self.port_var.get()
        baud = self.baud_var.get()
        
        threading.Thread(target=self._enter_iap_thread, args=(mode, port, baud)).start()

    def _enter_iap_thread(self, mode, port, baud):
        flasher = None
        if mode == "UART":
            flasher = UARTFlasher(port, int(baud), self.log)
        else:
            flasher = USBFlasher(self.log)
            
        if flasher.open():
            flasher.enter_iap()
            flasher.close()
            self.log(self._t('iap_sent'))
        else:
            self.log(self._t('failed_port').format("Enter IAP"))


    def _finish_flash(self, success):
        self.root.after(0, self._reset_ui, success)
        
    def _reset_ui(self, success):
        self.is_flashing = False
        self.btn_flash.config(state="normal")
        if success:
            self.log(self._t('flash_ok'))
            messagebox.showinfo(self._t('success'), self._t('prog_ok'))
        else:
            self.log(self._t('flash_fail'))
            messagebox.showerror(self._t('error'), self._t('prog_fail'))

if __name__ == "__main__":
    root = tk.Tk()
    app = App(root)
    root.mainloop()
