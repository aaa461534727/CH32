#!/usr/bin/env python3
import sys
import re
import os

def parse_map_file(map_file):
    """
    Parses a GCC map file and returns a dictionary of modules and their sizes.
    """
    modules = {}
    
    in_linker_map = False
    pending_section = None
    
    with open(map_file, 'r') as f:
        for line in f:
            line = line.strip()
            
            # Start of Linker Script and Memory Map section
            if line.startswith("Linker script and memory map"):
                in_linker_map = True
                continue
                
            if not in_linker_map:
                continue
            
            parts = line.split()
            
            # Handle split lines (Section name on one line, details on next)
            # Example:
            # .text.func
            #                 0x...    0x...   file.o
            
            current_section = None
            size_hex = None
            filepath = None
            
            if len(parts) == 1 and parts[0].startswith('.'):
                # Potential start of a split line
                pending_section = parts[0]
                continue
                
            if pending_section and len(parts) >= 3:
                # Continuation of split line
                # Expect: address size file
                current_section = pending_section
                size_hex = parts[1]
                if len(parts) >= 3:
                     # Check if the last part looks like a file path
                     # Sometimes map file has address size file
                     # but sometimes just address size (e.g. alignment)
                     if parts[-1].endswith('.o') or parts[-1].endswith(')'):
                         filepath = parts[-1]
                
                pending_section = None # Reset
            elif len(parts) >= 4 and parts[0].startswith('.'):
                # Single line entry
                current_section = parts[0]
                size_hex = parts[2]
                filepath = parts[3]
                pending_section = None
            else:
                pending_section = None
                continue
                
            if not filepath or not current_section:
                continue
            
            try:
                # Check if file path is relevant (object file or library)
                if not (filepath.endswith('.o') or filepath.endswith(')')):
                    continue
                    
                size = int(size_hex, 16)
                if size == 0:
                    continue
                    
                # Normalize module name
                # build/src/main/main.o -> src/main/main.c
                # .../libc_nano.a(lib_a-printf.o) -> libc_nano
                
                if '(' in filepath: # Archive
                    module = os.path.basename(filepath.split('(')[0])
                else: # Object file
                    module = filepath.replace('build/', '').replace('.o', '')
                    
                if module not in modules:
                    modules[module] = {'text': 0, 'data': 0, 'bss': 0, 'rodata': 0}
                    
                # Categorize sections
                if current_section.startswith('.text'):
                    modules[module]['text'] += size
                elif current_section.startswith('.data') or current_section.startswith('.sdata'):
                    modules[module]['data'] += size
                elif current_section.startswith('.bss') or current_section.startswith('.sbss'):
                    modules[module]['bss'] += size
                elif current_section.startswith('.rodata') or current_section.startswith('.srodata'):
                    modules[module]['rodata'] += size
                    
            except (IndexError, ValueError):
                pass

    return modules

def format_size(size):
    return f"{size:6d}"

def analyze_size(map_file):
    if not os.path.exists(map_file):
        print(f"Error: Map file '{map_file}' not found.")
        return
        
    modules = parse_map_file(map_file)
    
    print("-" * 80)
    print(f"{'Module':<40} | {'Flash (Text+Rodata+Data)':<24} | {'RAM (Data+Bss)':<12}")
    print("-" * 80)
    
    total_flash = 0
    total_ram = 0
    
    # Sort by total Flash usage
    sorted_modules = sorted(modules.items(), key=lambda x: (x[1]['text'] + x[1]['rodata'] + x[1]['data']), reverse=True)
    
    for name, sizes in sorted_modules:
        flash_usage = sizes['text'] + sizes['rodata'] + sizes['data']
        ram_usage = sizes['data'] + sizes['bss']
        
        if flash_usage == 0 and ram_usage == 0:
            continue
            
        total_flash += flash_usage
        total_ram += ram_usage
        
        print(f"{name:<40} | {format_size(flash_usage)} ({format_size(sizes['text'])}+{format_size(sizes['rodata'])}+{format_size(sizes['data'])})   | {format_size(ram_usage)}")

    print("-" * 80)
    print(f"{'TOTAL':<40} | {format_size(total_flash):<24} | {format_size(total_ram)}")
    print("-" * 80)

if __name__ == "__main__":
    if len(sys.argv) > 1:
        map_path = sys.argv[1]
    else:
        map_path = "build/OrayOS-Tiny.map"
        
    print(f"Analyzing {map_path}...")
    analyze_size(map_path)
