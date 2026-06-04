# src/drivers/Makefile - Hardware drivers

# Ethernet
obj-zw-$(CONFIG_DRIVER_ETH)        += src/drivers/net/eth_driver.o

# SD Card
obj-zw-$(CONFIG_DRIVER_SD_CARD)    += src/drivers/sdio/sd_card.o

# Misc
obj-zw-$(CONFIG_DRIVER_CHIPID)     += src/drivers/misc/chipid.o

# RTC
obj-zw-$(CONFIG_DRIVER_RTC)        += src/drivers/rtc/rtc.o

# Watchdog
obj-zw-$(CONFIG_DRIVER_WDT)        += src/drivers/watchdog/wdt.o

# Console & Serial
obj-zw-$(CONFIG_TINY_SHELL)        += src/drivers/console/console.o
obj-zw-$(CONFIG_TINY_SHELL)        += src/drivers/serial/uart_driver.o

# Flash (MTD)
obj-zw-$(CONFIG_DRIVER_FLASH)      += src/drivers/mtd/flash.o
obj-zw-$(CONFIG_DRIVER_SPI_FLASH)  += src/drivers/mtd/spi_flash.o

# GPIO
obj-zw-$(CONFIG_DRIVER_GPIO_LED)   += src/drivers/gpio/led_driver.o
obj-zw-$(CONFIG_DRIVER_GPIO_KEY)   += src/drivers/gpio/key_driver.o

# NVRAM (FlashDB port + core)
obj-zw-$(CONFIG_NVRAM_USE_FLASHDB) += src/drivers/nvram/fdb_port.o \
                                   src/drivers/nvram/fdb.o \
                                   src/drivers/nvram/fdb_kvdb.o \
                                   src/drivers/nvram/fdb_utils.o \
                                   src/drivers/nvram/nvram_api.o \
                                   src/drivers/nvram/defaults.o

obj-zw-$(CONFIG_FDB_USING_TSDB)    += src/drivers/nvram/fdb_tsdb.o

# --- USB (CherryUSB) ---
include src/drivers/usb/Makefile
