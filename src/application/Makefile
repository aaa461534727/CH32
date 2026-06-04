# src/application/Makefile - Application modules

# Net utilities
obj-$(CONFIG_LWIP_IPERF)           += src/application/net/iperf_task.o
obj-$(CONFIG_APP_SER2NET)          += src/application/net/ser2net.o
obj-$(CONFIG_LWIP_TELNETD)        += src/application/net/telnetd.o
obj-$(CONFIG_APP_HTTPD_WEBSOCKET)  += src/application/net/websocket.o
obj-$(CONFIG_APP_MCM)              += src/application/net/modem_manager.o
obj-$(CONFIG_APP_NET_POLICY)       += src/application/net/net_policy_manager.o
obj-$(CONFIG_APP_DHCP_SERVER)      += src/application/net/dhcp_server.o
obj-$(CONFIG_APP_DNSPROXY)         += src/application/net/dnsproxy.o
obj-$(CONFIG_LWIP_SNTP)            += src/application/net/ntp_client.o
obj-$(CONFIG_CRON)                 += src/application/cron/cron.o

# DTU
obj-$(CONFIG_APP_DTU)              += src/application/dtu/dtu_main.o \
                                      src/application/dtu/dtu_web.o
obj-$(CONFIG_APP_DTU_GPS_ENABLE)   += src/application/dtu/dtu_gps.o
obj-$(CONFIG_APP_DTU_ADC_ENABLE)   += src/application/dtu/dtu_adc.o
obj-$(CONFIG_APP_DTU_MODBUS_ENABLE) += src/application/dtu/dtu_modbus.o

# WireGuard
ifeq ($(CONFIG_APP_WIREGUARD),y)
SRC_DIRS += src/application/wireguard
INCLUDES += -Isrc/application/wireguard -Isrc/application/wireguard/crypto
obj-y += src/application/wireguard/wireguard.o \
         src/application/wireguard/wireguardif.o \
         src/application/wireguard/crypto/crypto.o \
         src/application/wireguard/wireguard-platform.o \
         src/application/wireguard/wireguard_cli.o
obj-$(CONFIG_APP_WIREGUARD_CRYPTO_MBEDTLS) += src/application/wireguard/crypto/crypto_mbedtls.o
endif

# Serial Server
obj-$(CONFIG_APP_SERIAL_SERVER) += src/application/serial_server/serial_server.o \
                                   src/application/serial_server/serial_server_web.o

# MQTT
obj-$(CONFIG_APP_MQTT) += src/application/mqtt/mqtt_client.o

# Includes
INCLUDES += -Isrc/application/net -Isrc/application/dtu
