# Makefile for OrayOS-Tiny Bootloader
# Target: CH32V307/CH317

# Kconfig Support
KCONFIG_CONFIG = ../.config
-include $(KCONFIG_CONFIG)

# Toolchain path (relative to project-root bootloader/)
TOOLCHAIN_ROOT := ../toolchain/Toolchain/RISC-V Embedded GCC/bin
TOOLCHAIN_PREFIX := riscv-none-embed-

CC = "$(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)gcc"
OBJCOPY = "$(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)objcopy"
SIZE = "$(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)size"

CFLAGS = -std=gnu99 -march=rv32imac -mabi=ilp32 -Os -flto \
	 -Wall -Wextra -ffreestanding -nostdlib \
	 -I.

# Feature Config -> CFLAGS
ifeq ($(CONFIG_BOOTLOADER_USB_ENABLE),y)
CFLAGS += -DENABLE_USB
SRCS_USB = usb.c
else
SRCS_USB =
endif

ifeq ($(CONFIG_BOOTLOADER_KEY_ENABLE),y)
CFLAGS += -DBOOTLOADER_KEY_ENABLE
CFLAGS += -DBOOTLOADER_KEY_PIN=$(CONFIG_BOOTLOADER_KEY_PIN)
ifeq ($(CONFIG_BOOTLOADER_KEY_ACTIVE_LOW),y)
CFLAGS += -DBOOTLOADER_KEY_ACTIVE_LOW
endif
# Port Mapping
ifeq ($(CONFIG_BOOTLOADER_KEY_PORT_A),y)
CFLAGS += -DBOOTLOADER_KEY_PORT=0
else ifeq ($(CONFIG_BOOTLOADER_KEY_PORT_B),y)
CFLAGS += -DBOOTLOADER_KEY_PORT=1
else ifeq ($(CONFIG_BOOTLOADER_KEY_PORT_C),y)
CFLAGS += -DBOOTLOADER_KEY_PORT=2
else ifeq ($(CONFIG_BOOTLOADER_KEY_PORT_D),y)
CFLAGS += -DBOOTLOADER_KEY_PORT=3
endif
endif

ifeq ($(CONFIG_BOOTLOADER_LED_ENABLE),y)
CFLAGS += -DBOOTLOADER_LED_ENABLE
CFLAGS += -DBOOTLOADER_LED_PIN=$(CONFIG_BOOTLOADER_LED_PIN)
ifeq ($(CONFIG_BOOTLOADER_LED_ACTIVE_LOW),y)
CFLAGS += -DBOOTLOADER_LED_ACTIVE_LOW
endif
# Port Mapping
ifeq ($(CONFIG_BOOTLOADER_LED_PORT_A),y)
CFLAGS += -DBOOTLOADER_LED_PORT=0
else ifeq ($(CONFIG_BOOTLOADER_LED_PORT_B),y)
CFLAGS += -DBOOTLOADER_LED_PORT=1
else ifeq ($(CONFIG_BOOTLOADER_LED_PORT_C),y)
CFLAGS += -DBOOTLOADER_LED_PORT=2
else ifeq ($(CONFIG_BOOTLOADER_LED_PORT_D),y)
CFLAGS += -DBOOTLOADER_LED_PORT=3
endif
endif

LDFLAGS = -Tbootloader.ld -nostartfiles -Wl,--print-memory-usage -Wl,--gc-sections -flto -fuse-linker-plugin

BUILD_DIR = ../build/bootloader

SRCS = startup.S main.c hw.c flash.c uart.c uart_iap.c iap.c $(SRCS_USB)
OBJS = $(SRCS:.c=.o)
OBJS := $(OBJS:.S=.o)
OBJS := $(addprefix $(BUILD_DIR)/, $(OBJS))

TARGET = bootloader
BIN_FILE = $(BUILD_DIR)/$(TARGET).bin   # 新增

all: $(BUILD_DIR)/$(TARGET).bin size
	@$(MAKE) upload           # 编译成功后立即上传

$(BUILD_DIR)/$(TARGET).elf: $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^

$(BUILD_DIR)/$(TARGET).bin: $(BUILD_DIR)/$(TARGET).elf
	$(OBJCOPY) -O binary -S $< $@

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/%.o: %.S
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c -o $@ $<

size: $(BUILD_DIR)/$(TARGET).elf
	@echo "Size Check:"
	@$(SIZE) $(BUILD_DIR)/$(TARGET).elf
	@if [ $$(stat -c%s $(BUILD_DIR)/$(TARGET).bin) -gt 8192 ]; then \
		echo "ERROR: Bootloader exceeds 8KB limit!"; \
		exit 1; \
	else \
		echo "SUCCESS: Bootloader is within 8KB."; \
	fi

WLINK = ../tools/wlink/target/release/wlink

flash_bootloader:
	@echo "[FLASH] Programming Bootloader..."
	$(WLINK) flash $(BUILD_DIR)/bootloader.bin

menuconfig:
	kconfig-mconf Kconfig

clean:
	rm -rf $(BUILD_DIR) *.o
flash_info:
	$(WLINK) flash --info

# Test App Rule
test_app: $(BUILD_DIR)/test_app.bin

$(BUILD_DIR)/test_app.elf: test_app.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -Ttest_app.ld -nostartfiles -o $@ $<

$(BUILD_DIR)/test_app.bin: $(BUILD_DIR)/test_app.elf
	$(OBJCOPY) -O binary -S $< $@

.PHONY: all clean size flash_bootloader flash_info test_app

PC_IP   ?= 10.0.200.29
PC_USER ?= Administrator
# 家目录中的临时文件名（避免重复）
TMPFILE  = bootloader.bin
# 最终桌面目标目录（DOS 风格，用于 move 命令）
DESK_DOS = C:\Users\Administrator\Desktop\WCH-LinkUtility

.PHONY: upload
upload: $(BIN_FILE)
	@echo "Uploading to home directory..."
	scp $(BIN_FILE) $(PC_USER)@$(PC_IP):$(TMPFILE)
	@echo "Moving to $(DESK_DOS)..."
	ssh $(PC_USER)@$(PC_IP) "move /Y $(TMPFILE) \"$(DESK_DOS)\$(TMPFILE)\""
	@echo "Done. Binary is now at $(DESK_DOS)\\$(TMPFILE)"