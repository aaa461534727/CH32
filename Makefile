# Default target — must be first to avoid gen-builtin-rule targets
# from becoming the default.
.DEFAULT_GOAL := all

# Kconfig support
KCONFIG_CONFIG = .config
KCONFIG_AUTOHEADER = src/include/generated/autoconf.h
KCONFIG_AUTOCONFIG = tmp/include/config/auto.conf

# Include kconfig generated configuration
-include $(KCONFIG_CONFIG)

# Project Name
PROJECT := $(patsubst "%",%,$(CONFIG_PROJECT_NAME))
ifndef PROJECT
PROJECT = OrayOS-Tiny
endif

RELEASE_VERSION := $(patsubst "%",%,$(CONFIG_RELEASE_VERSION))

# Toolchain configuration from Kconfig (remove quotes from config values)
TOOLCHAIN_ROOT_CFG := $(patsubst "%",%,$(CONFIG_TOOLCHAIN_ROOT))
TOOLCHAIN_PREFIX_CFG := $(patsubst "%",%,$(CONFIG_TOOLCHAIN_PREFIX))

# Use Kconfig values or fallback to defaults
ifdef TOOLCHAIN_ROOT_CFG
TOOLCHAIN_ROOT := $(TOOLCHAIN_ROOT_CFG)/bin
else
TOOLCHAIN_ROOT := "./toolchain/Toolchain/RISC-V Embedded GCC/bin“
endif

ifdef TOOLCHAIN_PREFIX_CFG
TOOLCHAIN_PREFIX := $(TOOLCHAIN_PREFIX_CFG)
else
TOOLCHAIN_PREFIX := riscv-none-embed-
endif

# OpenOCD path
OPENOCD_ROOT := ./toolchain/OpenOCD/OpenOCD/bin

###############################################################################
# Kbuild-style built-in.o infrastructure
#
# Each sub-directory Makefile appends to obj-y / obj-zw-y / asm-y.
# After including a sub-Makefile we snapshot the delta, then use
# "ld -r" to merge each directory's objects into a single built-in.o,
# exactly like U-Boot / Linux.
#
# obj-y     — normal objects (may be compiled with LTO)
# obj-zw-y  — objects destined for FLASH_ZW (compiled with -fno-lto)
# asm-y     — assembly sources
###############################################################################

obj-y    :=
obj-zw-y :=
asm-y    :=

# Accumulator: list of per-directory built-in.o targets
BUILTIN_TARGETS :=

# ---------------------------------------------------------------------------
# Helper: include a sub-directory Makefile and capture its obj-y / obj-zw-y /
# asm-y contributions.  After the include we record per-tag lists and two
# built-in.o paths (ZW and NZW) so the linker script can place them in
# different Flash regions.
#
# Usage: $(eval $(call include-subdir,<dir-path>,<tag>))
#   <dir-path> : e.g. src/bsp/       (must end with /)
#   <tag>      : short unique id     (e.g. bsp, core, freertos …)
# ---------------------------------------------------------------------------
define include-subdir
  _saved_obj    := $$(obj-y)
  _saved_objzw  := $$(obj-zw-y)
  _saved_asm    := $$(asm-y)

  include $(1)Makefile

  $(2)-obj-y    := $$(filter-out $$(_saved_obj),   $$(obj-y))
  $(2)-obj-zw-y := $$(filter-out $$(_saved_objzw), $$(obj-zw-y))
  $(2)-asm-y    := $$(filter-out $$(_saved_asm),   $$(asm-y))
  $(2)-builtin-zw  := $$(BUILD_DIR)/$(1)built-in.o
  $(2)-builtin-nzw := $$(BUILD_DIR)/$(1)built-in-nzw.o
endef

BUILD_DIR = build

# --- Descend into sub-directories ---
$(eval $(call include-subdir,src/bsp/,bsp))
$(eval $(call include-subdir,src/core/,core))
$(eval $(call include-subdir,src/drivers/,drivers))
$(eval $(call include-subdir,src/FreeRTOS/,freertos))
$(eval $(call include-subdir,src/net/,net))
$(eval $(call include-subdir,src/main/,main))
$(eval $(call include-subdir,src/application/,app))
$(eval $(call include-subdir,src/libs/,libs))
$(eval $(call include-subdir,src/crypto/,crypto))
$(eval $(call include-subdir,src/filesystem/,fs))
$(eval $(call include-subdir,src/shell/,shell))

# === LUA (Lua Language) ===
ifeq ($(CONFIG_TINY_SHELL),y)
LUA_DIR = src/application/lua/src
ifneq ($(wildcard $(LUA_DIR)),)
    LUA_SRCS_ALL = $(wildcard $(LUA_DIR)/*.c)
    LUA_SRCS = $(filter-out $(LUA_DIR)/lua.c $(LUA_DIR)/luac.c, $(LUA_SRCS_ALL))

    ifeq ($(CONFIG_LUA_32BITS),y)
        CFLAGS += -DLUA_32BITS
    endif
    ifeq ($(CONFIG_LUA_LIB_BASE),y)
        CFLAGS += -DCONFIG_LUA_LIB_BASE
    endif
    ifeq ($(CONFIG_LUA_LIB_PACKAGE),y)
        CFLAGS += -DCONFIG_LUA_LIB_PACKAGE
    endif
    ifeq ($(CONFIG_LUA_LIB_COROUTINE),y)
        CFLAGS += -DCONFIG_LUA_LIB_COROUTINE
    endif
    ifeq ($(CONFIG_LUA_LIB_TABLE),y)
        CFLAGS += -DCONFIG_LUA_LIB_TABLE
    endif
    ifeq ($(CONFIG_LUA_LIB_IO),y)
        CFLAGS += -DCONFIG_LUA_LIB_IO
    endif
    ifeq ($(CONFIG_LUA_LIB_OS),y)
        CFLAGS += -DCONFIG_LUA_LIB_OS
    endif
    ifeq ($(CONFIG_LUA_LIB_STRING),y)
        CFLAGS += -DCONFIG_LUA_LIB_STRING
    endif
    ifeq ($(CONFIG_LUA_LIB_MATH),y)
        CFLAGS += -DCONFIG_LUA_LIB_MATH
    endif
    ifeq ($(CONFIG_LUA_LIB_UTF8),y)
        CFLAGS += -DCONFIG_LUA_LIB_UTF8
    endif
    ifeq ($(CONFIG_LUA_LIB_DEBUG),y)
        CFLAGS += -DCONFIG_LUA_LIB_DEBUG
    endif
    ifeq ($(CONFIG_LUA_LIB_NET),y)
        CFLAGS += -DCONFIG_LUA_LIB_NET
    endif
    app-obj-$(CONFIG_LIB_LUA) += $(LUA_SRCS:.c=.o)
endif
endif


# Toolchain binaries
CC      = $(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)gcc
LD_PART = $(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)ld
AR      = $(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)ar
DB      = $(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)gdb
SIZE    = $(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)size
OBJCOPY = $(TOOLCHAIN_ROOT)/$(TOOLCHAIN_PREFIX)objcopy

# Project Includes (common paths not owned by any sub-Makefile)
INCLUDES += -Isrc/include \
            -Isrc/include/generated \
            -Isrc/application/lua/src \
            -Isrc/drivers/cpu/ch32v30x \
            -Isrc/drivers/nvram \
            -Isrc/drivers/mtd \
            -Isrc/drivers/net \
            -Isrc/drivers/misc \
            -Isrc/drivers/console \
            -Isrc/drivers/serial \
            -Isrc/drivers/rtc \
            -Isrc/drivers/watchdog \
            -Isrc/drivers/sdio \
            -Isrc/drivers/gpio \
            -Isrc/shell \
            -Isrc/main

# Linker Script Generation
BSP_ROOT = src/bsp
LD_GEN_DIR = $(BUILD_DIR)/ld
ifeq ($(CONFIG_CPU_ARCH_V4F),y)
LD_SCRIPT_SRC = $(BSP_ROOT)/Ld/ch32-arch-v4f.lds
else
LD_SCRIPT_SRC = $(BSP_ROOT)/Ld/ch32-arch-v4c.lds
endif

LD_SCRIPT = $(LD_GEN_DIR)/link.ld

# Custom flags from Kconfig (remove quotes)
CUSTOM_CFLAGS_CFG := $(patsubst "%",%,$(CONFIG_CUSTOM_CFLAGS))
CUSTOM_LDFLAGS_CFG := $(patsubst "%",%,$(CONFIG_CUSTOM_LDFLAGS))

# Compiler Flags - Architecture selection based on Kconfig
ifeq ($(CONFIG_HARD_FLOAT),y)
CFLAGS = -march=rv32imafcxw -mabi=ilp32f
else
CFLAGS = -march=rv32imacxw -mabi=ilp32
endif

#CFLAGS = rv32imac_zve64x_zvbb -mabi=ilp32
#-O3 -ftree-vectorize

CFLAGS += -msmall-data-limit=8 -msave-restore -fmax-errors=20 -Os
CFLAGS += -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -fno-common -Wunused -Wuninitialized
CFLAGS += -MMD -MP -MF"$(@:%.o=%.d)" -MT"$(@)"
CFLAGS += -include $(KCONFIG_AUTOHEADER)
CFLAGS += $(INCLUDES)
CFLAGS += -DORAYOS_TINY_VERSION=\"$(RELEASE_VERSION)\"
CFLAGS += -DGIT_VER=\"$(shell git rev-parse --short HEAD)\"
CFLAGS += -DLWIP_HTTPD_SSI_INCLUDE_TAG=0

ifneq ($(CUSTOM_CFLAGS_CFG),)
CFLAGS += $(CUSTOM_CFLAGS_CFG)
endif

ifeq ($(CONFIG_ENABLE_LTO),y)
CFLAGS += -flto -ffat-lto-objects
endif

# CFLAGS without LTO (for ZW objects)
CFLAGS_NOLTO = $(filter-out -flto -ffat-lto-objects,$(CFLAGS)) -fno-lto

# Assembler Flags
ASMFLAGS = -x assembler-with-cpp

# Linker Flags
LFLAGS = -T $(LD_SCRIPT) -u _printf_float -nostartfiles -Xlinker --gc-sections -Wl,--print-memory-usage -Wl,-Map,$(MAP_FILE) --specs=nano.specs --specs=nosys.specs -static -lm
ifeq ($(CONFIG_FREERTOS_LIBC_HEAP_WRAP),y)
LFLAGS += -Wl,--wrap=malloc -Wl,--wrap=free -Wl,--wrap=calloc -Wl,--wrap=realloc
LFLAGS += -Wl,--wrap=_malloc_r -Wl,--wrap=_free_r -Wl,--wrap=_calloc_r -Wl,--wrap=_realloc_r
endif

ifneq ($(CUSTOM_LDFLAGS_CFG),)
LFLAGS += $(CUSTOM_LDFLAGS_CFG)
endif

ifeq ($(CONFIG_ENABLE_LTO),y)
LFLAGS += -flto -fuse-linker-plugin
endif

###############################################################################
# Per-directory object file expansion
#
# For each <tag> registered by include-subdir we expand the source paths
# into build-directory paths and define a built-in.o rule.
# Uses ":=" for immediate expansion so static pattern rules work correctly.
###############################################################################

ALL_TAGS := bsp core drivers freertos net main app libs crypto fs shell

# Expand per-tag object lists (immediate)
$(foreach t,$(ALL_TAGS),\
  $(eval $(t)_OBJ    := $(patsubst %,$(BUILD_DIR)/%,$($(t)-obj-y))) \
  $(eval $(t)_OBJ_ZW := $(patsubst %,$(BUILD_DIR)/%,$($(t)-obj-zw-y))) \
  $(eval $(t)_ASM    := $(patsubst %,$(BUILD_DIR)/%,$($(t)-asm-y:.S=.o))) \
  $(eval $(t)_ALL_ZW := $($(t)_ASM) $($(t)_OBJ_ZW)) \
  $(eval $(t)_ALL_NZW:= $($(t)_OBJ)) \
)

# Generate static pattern rule: ZW objects use -fno-lto
define gen-zw-rule
ifneq ($$($(1)_OBJ_ZW),)
$$($(1)_OBJ_ZW): $$(BUILD_DIR)/%.o: %.c $$(KCONFIG_AUTOHEADER) | $$(BUILD_DIR)
	@mkdir -p $$(dir $$@)
	@echo "[CC-ZW] $$<"
	@$$(CC) $$(CFLAGS_NOLTO) -MMD -MP -c $$< -o $$@
endif
endef

$(foreach t,$(ALL_TAGS),$(eval $(call gen-zw-rule,$(t))))

# Generate ld -r rules.  Each tag may produce up to two built-in files:
#   built-in.o     — ZW objects (asm + obj-zw-y), placed in FLASH_ZW
#   built-in-nzw.o — normal objects (obj-y), placed in FLASH_NZW
define gen-ldr-rule
ifneq ($$(strip $$($(1)_ALL_ZW)),)
$$($(1)-builtin-zw): $$($(1)_ALL_ZW)
	@echo "[LD-R] $$@"
	@$$(LD_PART) -r -o $$@ $$^
endif
ifneq ($$(strip $$($(1)_ALL_NZW)),)
$$($(1)-builtin-nzw): $$($(1)_ALL_NZW)
	@echo "[LD-R] $$@"
	@$$(LD_PART) -r -o $$@ $$^
endif
endef

$(foreach t,$(ALL_TAGS),$(eval $(call gen-ldr-rule,$(t))))

# Collect all built-in targets (skip empty)
BUILTIN_TARGETS := $(foreach t,$(ALL_TAGS),\
  $(if $(strip $($(t)_ALL_ZW)),$($(t)-builtin-zw)) \
  $(if $(strip $($(t)_ALL_NZW)),$($(t)-builtin-nzw)) \
)

# Output files
TARGET   = $(BUILD_DIR)/$(PROJECT).elf
HEX_FILE = $(BUILD_DIR)/$(PROJECT).hex
BIN_FILE = $(BUILD_DIR)/$(PROJECT).bin
MAP_FILE = $(BUILD_DIR)/$(PROJECT).map

# Collect all individual .o paths for mkdir
_ALL_INDIVIDUAL_OBJS := $(foreach t,$(ALL_TAGS),$($(t)_ALL_ZW) $($(t)_ALL_NZW))

###############################################################################
# Build rules
###############################################################################

.PHONY: clean prog gdb-server_openocd gdb-client menuconfig oldconfig savedefconfig defconfig syncconfig all

all: $(TARGET) $(HEX_FILE)
	@echo "[DONE] Build finished."
	@$(MAKE) upload           # 编译成功后立即上传

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(shell mkdir -p $(sort $(dir $(_ALL_INDIVIDUAL_OBJS))))

# Compile assembly files
$(BUILD_DIR)/%.o: %.S | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@echo "[ASM] $<"
	@$(CC) $(CFLAGS) $(ASMFLAGS) -c $< -o $@

# Compile C files (default — may include LTO)
$(BUILD_DIR)/%.o: %.c $(KCONFIG_AUTOHEADER) | $(BUILD_DIR)
	@mkdir -p $(dir $@)
	@echo "[CC] $<"
	@$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# Generate Linker Script
$(LD_SCRIPT): $(LD_SCRIPT_SRC) $(KCONFIG_AUTOHEADER) | $(BUILD_DIR)
	@mkdir -p $(LD_GEN_DIR)
	@echo "[LD] Generating linker script $@"
	@mkdir -p $(LD_GEN_DIR)/include
	@ln -sf $(abspath $(KCONFIG_AUTOHEADER)) $(LD_GEN_DIR)/include/config.h
	@$(CC) -E -P -x c -I$(LD_GEN_DIR)/include -Isrc/include $(LD_SCRIPT_SRC) -o $@

# Final link — only built-in.o files
$(TARGET): $(BUILTIN_TARGETS) $(LD_SCRIPT)
	@echo "[LD] $@"
	@$(CC) $(CFLAGS) $(LFLAGS) $(BUILTIN_TARGETS) -lm -o $@
	@$(SIZE) $@

# Generate hex file
$(HEX_FILE): $(TARGET)
	@echo "[HEX] $@"
	@$(OBJCOPY) -O ihex $< $@
	@echo "[BIN] $(BIN_FILE)"
	@$(OBJCOPY) -O binary $< $(BIN_FILE)

# Flash target
firmware: $(HEX_FILE)


###############################################################################
# Kconfig targets
###############################################################################
# 板级默认配置（方案一：仿 Linux 内核 defconfig）
.PHONY: %_defconfig list_defconfigs

%_defconfig:
	@if [ ! -f configs/$@ ]; then \
		echo "Error: configs/$@ not found."; \
		exit 1; \
	fi
	@echo "[DEFCONFIG] Loading $@ ..."
	@cp configs/$@ .config
	@$(MAKE) syncconfig
	@echo "[DEFCONFIG] Configuration ready. You can now run 'make menuconfig' or 'make'."

list_defconfigs:
	@echo "Available board configurations:"
	@ls -1 configs/*_defconfig 2>/dev/null | sed 's|configs/||;s|_defconfig||' || echo "None"

menuconfig config oldconfig savedefconfig defconfig alldefconfig allyesconfig allnoconfig:
	@$(MAKE) -f scripts/Makefile $@

syncconfig: $(KCONFIG_CONFIG)
	@$(MAKE) -f scripts/Makefile syncconfig

$(KCONFIG_AUTOHEADER):
	@$(MAKE) -f scripts/Makefile syncconfig

###############################################################################

# Clean
clean:
	@rm -rf $(BUILD_DIR)

distclean: clean
	@$(MAKE) -f scripts/Makefile clean
	@rm -f $(KCONFIG_CONFIG) $(KCONFIG_CONFIG).old
	@rm -f $(KCONFIG_AUTOHEADER) $(KCONFIG_AUTOCONFIG)

###############################################################################
# Webs build
###############################################################################
WEB_SRC_DIR = src/application/dtu/web
WEB_MIN_DIR = build/web_minified
WEB_HTML_FILES = index.html login.html network.html config.html system.html sidebar.html terminal.html

ifeq ($(CONFIG_APP_MQTT),y)
WEB_HTML_FILES += mqtt.html
endif

ifeq ($(CONFIG_CRON),y)
WEB_HTML_FILES += cron.html
endif

ifeq ($(CONFIG_APP_DTU_GPS_ENABLE),y)
WEB_HTML_FILES += gps.html
endif

ifeq ($(CONFIG_APP_WIREGUARD),y)
WEB_HTML_FILES += wireguard.html
endif

ifeq ($(CONFIG_HTTPD_COMPRESSION_ZSTD),y)
COMPRESSION_FLAG = -zstd
else ifeq ($(CONFIG_HTTPD_COMPRESSION_BROTLI),y)
COMPRESSION_FLAG = -br
else ifeq ($(CONFIG_HTTPD_COMPRESSION_GZIP),y)
COMPRESSION_FLAG = -defl
else
COMPRESSION_FLAG = -e
endif

web-minify:
	@mkdir -p $(WEB_MIN_DIR)
	@echo "[WEB] Minifying web files..."
	@echo "[WEB] HTML include list: $(WEB_HTML_FILES)"
	@./scripts/minify_web.sh $(WEB_SRC_DIR) $(WEB_MIN_DIR) "$(WEB_HTML_FILES)"

src/application/dtu/dtu_web_fs.h: tools-makefsdata web-minify
	@echo "[WEB] Generating dtu_web_fs.h"
	@echo "[WEB] Compressing web assets (Zstd/Gzip/None)..."
	@./tools/makefsdata/makefsdata $(WEB_MIN_DIR) $(COMPRESSION_FLAG) -nossi -f:src/application/dtu/dtu_web_fs.h

$(BUILD_DIR)/src/net/lwip/src/apps/http/fs.o: src/application/dtu/dtu_web_fs.h

###############################################################################
# Tools build targets
###############################################################################

MINICHLINK_DIR = tools/minichlink
WLINK_DIR = tools/wlink

.PHONY: tools tools-minichlink tools-wlink tools-clean

tools: tools-minichlink tools-wlink tools-makefsdata
	@echo "All tools built successfully"

tools-minichlink:
	@echo "[BUILD] minichlink"
	@$(MAKE) -C $(MINICHLINK_DIR)

tools-wlink:
	@echo "[BUILD] wlink (requires Rust/Cargo)"
	@cd $(WLINK_DIR) && cargo build --release
	@echo "[INFO] wlink binary: $(WLINK_DIR)/target/release/wlink"

tools-makefsdata:
	@mkdir -p tools/makefsdata
	@echo "[BUILD] makefsdata"
ifneq ($(CONFIG_HTTPD_COMPRESSION_ZSTD),)
	@echo "[BUILD] makefsdata with Zstd support"
	@gcc tools/makefsdata/makefsdata.c -o tools/makefsdata/makefsdata -DMAKEFS_SUPPORT_ZSTD=1 -lzstd -I src/net/lwip/src/include -I src/net -I src/net/lwip/src/apps/http
else ifneq ($(CONFIG_HTTPD_COMPRESSION_BROTLI),)
	@echo "[BUILD] makefsdata with Brotli support"
	@gcc tools/makefsdata/makefsdata.c -o tools/makefsdata/makefsdata -DMAKEFS_SUPPORT_BROTLI=1 -lbrotlienc -I src/net/lwip/src/include -I src/net -I src/net/lwip/src/apps/http
else ifneq ($(CONFIG_HTTPD_COMPRESSION_GZIP),)
	@echo "[BUILD] makefsdata with Gzip support (using zlib)"
	@gcc tools/makefsdata/makefsdata.c -o tools/makefsdata/makefsdata -DMAKEFS_SUPPORT_DEFLATE=1 -DMAKEFS_SUPPORT_DEFLATE_ZLIB=1 -lz -I src/net/lwip/src/include -I src/net -I src/net/lwip/src/apps/http
else
	@echo "[BUILD] makefsdata"
	@gcc tools/makefsdata/makefsdata.c -o tools/makefsdata/makefsdata -I src/net/lwip/src/include -I src/net -I src/net/lwip/src/apps/http
endif

tools-clean:
	@echo "[CLEAN] minichlink"
	@$(MAKE) -C $(MINICHLINK_DIR) clean
	@echo "[CLEAN] wlink"
	@cd $(WLINK_DIR) && cargo clean

tools-install: tools
	@echo "[INSTALL] Installing tools to /usr/local/bin"
	@sudo cp $(MINICHLINK_DIR)/minichlink /usr/local/bin/ 2>/dev/null || true
	@sudo cp $(WLINK_DIR)/target/release/wlink /usr/local/bin/ 2>/dev/null || true
	@echo "[INFO] Tools installed"

###############################################################################
# Programming and Debug targets
###############################################################################

WLINK = ./tools/wlink/target/release/wlink

.PHONY: flash openocd_flash reset halt erase regs_dump flash_info

flash: $(TARGET) $(HEX_FILE)
	@echo "[FLASH] Programming with wlink..."
	$(WLINK) --speed medium flash $(HEX_FILE)

openocd_flash: $(TARGET) $(HEX_FILE)
	@echo "[FLASH] Programming with OpenOCD..."
	sudo $(OPENOCD_ROOT)/openocd -f $(OPENOCD_ROOT)/wch-riscv.cfg -c init -c halt -c "program $(HEX_FILE)" -c "resume 0" -c exit

reset:
	@echo "[RESET] Resetting target..."
	$(WLINK) reset

halt:
	@echo "[HALT] Halting target..."
	$(WLINK) halt

erase:
	@echo "[ERASE] Erasing flash..."
	$(WLINK) erase

regs_dump:
	@echo "[REGS] Dumping registers..."
	$(WLINK) regs

flash_info:
	@echo "[INFO] Flash information..."
	$(WLINK) flash --info

gdb:
	sudo $(OPENOCD_ROOT)/openocd -f $(OPENOCD_ROOT)/wch-riscv.cfg

toolchain:
	@echo "Extracting toolchain..."
	@mkdir -p toolchain
	@tar -xJf tools/toolchain/MRS_Toolchain_Linux_X64_V240.tar.xz -C toolchain
	@echo "Toolchain extracted to toolchain/"

###############################################################################
# Bootloader targets
###############################################################################

.PHONY: bootloader flash_bootloader

bootloader:
	@echo "[BUILD] Building bootloader..."
	@$(MAKE) -C bootloader

flash_bootloader:
	@echo "[FLASH] Flashing bootloader..."
	@$(MAKE) -C bootloader flash_bootloader

PC_IP   ?= 10.0.200.29
PC_USER ?= Administrator
# 家目录中的临时文件名（避免重复）
TMPFILE  = OrayOS-Tiny.bin
# 最终桌面目标目录（DOS 风格，用于 move 命令）
DESK_DOS = C:\Users\Administrator\Desktop\WCH-LinkUtility

.PHONY: upload
upload: $(BIN_FILE)
	@echo "Uploading to home directory..."
	scp $(BIN_FILE) $(PC_USER)@$(PC_IP):$(TMPFILE)
	@echo "Moving to $(DESK_DOS)..."
	ssh $(PC_USER)@$(PC_IP) "move /Y $(TMPFILE) \"$(DESK_DOS)\$(TMPFILE)\""
	@echo "Done. Binary is now at $(DESK_DOS)\\$(TMPFILE)"
