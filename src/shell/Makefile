# src/shell/Makefile - Shell commands

obj-$(CONFIG_TINY_SHELL) += src/shell/shell.o

ifeq ($(CONFIG_TINY_SHELL),y)
    obj-$(CONFIG_USB_HOST)          += src/shell/cmd_usb.o
    obj-y                           += src/shell/cmd_crypto.o
    obj-$(CONFIG_SHELL_CMD_GPIO)    += src/shell/cmd_gpio.o
    obj-$(CONFIG_DRIVER_SPI_FLASH)  += src/shell/cmd_spiflash.o
    obj-$(CONFIG_LUA_SHELL)          += src/shell/cmd_lua.o
    ifeq ($(or $(CONFIG_FILESYSTEM_FATFS),$(CONFIG_FILESYSTEM_LITTLEFS)),y)
    obj-y += src/shell/cmd_fs.o
    endif
    obj-$(CONFIG_NVRAM_USE_FLASHDB)  += src/shell/cmd_nvram.o
    obj-$(CONFIG_DRIVER_SD_CARD)     += src/shell/cmd_sd.o
    obj-$(CONFIG_SHELL_CMD_NTP)      += src/shell/cmd_ntp.o
    obj-$(CONFIG_LWIP_DNS)           += src/shell/cmd_dns.o
    obj-$(CONFIG_CRON)               += src/shell/cmd_cron.o
    obj-$(CONFIG_DRIVER_ETH)         += src/shell/cmd_phy.o
    obj-$(CONFIG_LWIP_CORE)          += src/shell/cmd_mem.o
    obj-$(CONFIG_LWIP_CORE)          += src/shell/cmd_net.o
    obj-$(CONFIG_LWIP_NAT)           += src/shell/cmd_nat.o
    obj-$(CONFIG_APP_DHCP_SERVER)    += src/shell/cmd_dhcps.o
    obj-$(CONFIG_SHELL_CMD_IPSEC)    += src/shell/cmd_ipec.o
    obj-$(CONFIG_SHELL_CMD_FLASH)    += src/shell/cmd_flash.o
    obj-$(CONFIG_SHELL_CMD_WGET)     += src/shell/cmd_wget.o
    obj-$(CONFIG_LWIP_IPERF)         += src/shell/cmd_iperf.o
    ifeq ($(CONFIG_USB_SERIAL_GSM),y)
    obj-y                            += src/shell/cmd_usbat.o
    endif
endif

ifneq ($(filter y,$(CONFIG_LWIP_NAT) $(CONFIG_LWIP_IP_ROUTE) $(CONFIG_LWIP_IP6_ROUTE)),)
INCLUDES += -Isrc/net/route/inc -Isrc/net/nat/include -Isrc/net/nat/include/nat
endif

ifeq ($(CONFIG_SHELL_CMD_IPSEC),y)
INCLUDES += -Isrc/net -Isrc/net/ipsec
endif
