import hid

print("Listing HID devices:")
for d in hid.enumerate():
    print(f"VID=0x{d['vendor_id']:04x} PID=0x{d['product_id']:04x} Product={d['product_string']}")
    
print("Done.")
