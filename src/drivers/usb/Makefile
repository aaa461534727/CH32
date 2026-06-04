# src/drivers/usb/Makefile - CherryUSB stack

ifeq ($(CONFIG_DRIVER_USB),y)
USB_ROOT = src/drivers/usb

# Common includes (always needed when USB is enabled)
INCLUDES += -I$(USB_ROOT) -I$(USB_ROOT)/common -I$(USB_ROOT)/osal
INCLUDES += -I$(USB_ROOT)/port/ch32 -I$(USB_ROOT)/port/ch32/ch32fs -I$(USB_ROOT)/port/ch32/ch32hs

# OSAL (always needed)
obj-zw-y += $(USB_ROOT)/osal/usb_osal_freertos.o

# --- Device Stack ---
ifeq ($(CONFIG_USB_DEVICE),y)
INCLUDES += -I$(USB_ROOT)/core
obj-y += $(USB_ROOT)/core/usbd_core.o

# Device port drivers
obj-$(CONFIG_USB_DC_CH32_FS) += $(USB_ROOT)/port/ch32/ch32fs/usb_dc_usbfs.o
obj-$(CONFIG_USB_DC_CH32_HS) += $(USB_ROOT)/port/ch32/ch32hs/usb_dc_usbhs.o

# Device classes
INCLUDES += -I$(USB_ROOT)/class/cdc -I$(USB_ROOT)/class/hid -I$(USB_ROOT)/class/msc
INCLUDES += -I$(USB_ROOT)/class/wireless -I$(USB_ROOT)/class/audio -I$(USB_ROOT)/class/video
INCLUDES += -I$(USB_ROOT)/class/adb -I$(USB_ROOT)/class/dfu -I$(USB_ROOT)/class/gamepad
obj-$(CONFIG_USB_DEVICE_CDC_ACM)  += $(USB_ROOT)/class/cdc/usbd_cdc.o
obj-$(CONFIG_USB_DEVICE_HID)      += $(USB_ROOT)/class/hid/usbd_hid.o
obj-$(CONFIG_USB_DEVICE_MSC)      += $(USB_ROOT)/class/msc/usbd_msc.o
obj-$(CONFIG_USB_DEVICE_RNDIS)    += $(USB_ROOT)/class/wireless/usbd_rndis.o
obj-$(CONFIG_USB_DEVICE_ECM)      += $(USB_ROOT)/class/cdc/usbd_cdc_ecm.o
obj-$(CONFIG_USB_DEVICE_ADB)      += $(USB_ROOT)/class/adb/usbd_adb.o
obj-$(CONFIG_USB_DEVICE_AUDIO)    += $(USB_ROOT)/class/audio/usbd_audio.o
obj-$(CONFIG_USB_DEVICE_DFU)      += $(USB_ROOT)/class/dfu/usbd_dfu.o
obj-$(CONFIG_USB_DEVICE_GAMEPAD)  += $(USB_ROOT)/class/gamepad/usbd_gamepad.o
obj-$(CONFIG_USB_DEVICE_VIDEO)    += $(USB_ROOT)/class/video/usbd_video.o
endif

# --- Host Stack ---
ifeq ($(CONFIG_USB_HOST),y)
INCLUDES += -I$(USB_ROOT)/core
obj-y += $(USB_ROOT)/core/usbh_core.o

# Host port drivers
obj-zw-$(CONFIG_USB_HC_CH32_FS) += $(USB_ROOT)/port/ch32/ch32fs/usb_hc_usbfs.o
obj-zw-$(CONFIG_USB_HC_CH32_HS) += $(USB_ROOT)/port/ch32/ch32hs/usb_hc_usbhs.o

# Host classes
INCLUDES += -I$(USB_ROOT)/class/hub -I$(USB_ROOT)/class/hid -I$(USB_ROOT)/class/msc
INCLUDES += -I$(USB_ROOT)/class/cdc -I$(USB_ROOT)/class/wireless
INCLUDES += -I$(USB_ROOT)/class/audio -I$(USB_ROOT)/class/video -I$(USB_ROOT)/class/aoa
INCLUDES += -I$(USB_ROOT)/class/serial
INCLUDES += -I$(USB_ROOT)/class/vendor/net -I$(USB_ROOT)/class/vendor/xbox
obj-$(CONFIG_USB_HOST_HUB)       += $(USB_ROOT)/class/hub/usbh_hub.o
obj-$(CONFIG_USB_HOST_MSC)       += $(USB_ROOT)/class/msc/usbh_msc.o
obj-$(CONFIG_USB_HOST_HID)       += $(USB_ROOT)/class/hid/usbh_hid.o
obj-$(CONFIG_USB_HOST_CDC_ACM)   += $(USB_ROOT)/class/serial/usbh_cdc_acm.o
obj-$(CONFIG_USB_HOST_CDC_ECM)   += $(USB_ROOT)/class/cdc/usbh_cdc_ecm.o
obj-$(CONFIG_USB_HOST_CDC_NCM)   += $(USB_ROOT)/class/cdc/usbh_cdc_ncm.o
obj-$(CONFIG_USB_HOST_RNDIS)     += $(USB_ROOT)/class/wireless/usbh_rndis.o
obj-$(CONFIG_USB_HOST_AUDIO)     += $(USB_ROOT)/class/audio/usbh_audio.o
obj-$(CONFIG_USB_HOST_VIDEO)     += $(USB_ROOT)/class/video/usbh_video.o
obj-$(CONFIG_USB_HOST_BLUETOOTH) += $(USB_ROOT)/class/wireless/usbh_bluetooth.o
obj-$(CONFIG_USB_HOST_AOA)       += $(USB_ROOT)/class/aoa/usbh_aoa.o

# Serial converters
obj-$(CONFIG_USB_SERIAL)         += $(USB_ROOT)/class/serial/usbh_serial.o
obj-$(CONFIG_USB_SERIAL_CH34X)   += $(USB_ROOT)/class/serial/usbh_ch34x.o
obj-$(CONFIG_USB_SERIAL_CP210X)  += $(USB_ROOT)/class/serial/usbh_cp210x.o
obj-$(CONFIG_USB_SERIAL_FTDI)    += $(USB_ROOT)/class/serial/usbh_ftdi.o
obj-$(CONFIG_USB_SERIAL_PL2303)  += $(USB_ROOT)/class/serial/usbh_pl2303.o
obj-$(CONFIG_USB_SERIAL_GSM)     += $(USB_ROOT)/class/serial/usbh_gsm.o

# Vendor classes
obj-$(CONFIG_USB_HOST_ASIX)      += $(USB_ROOT)/class/vendor/net/usbh_asix.o
obj-$(CONFIG_USB_HOST_RTL8152)   += $(USB_ROOT)/class/vendor/net/usbh_rtl8152.o
obj-$(CONFIG_USB_HOST_XBOX)      += $(USB_ROOT)/class/vendor/xbox/usbh_xbox.o
endif

SRC_DIRS += $(USB_ROOT)
endif
