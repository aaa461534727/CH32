# src/net/Makefile - Network stack (LwIP) and interface adapters
#
# LwIP core/protocols/API → obj-zw-y  (FLASH_ZW, compiled with -fno-lto)
# LwIP apps & adapters    → obj-y     (FLASH_NZW, default)

LWIP_ROOT = src/net/lwip/src

###############################################################################
# LwIP Core (zero-wait)
###############################################################################

# --- Core ---
obj-zw-$(CONFIG_LWIP_CORE) += $(LWIP_ROOT)/core/def.o \
                              $(LWIP_ROOT)/core/inet_chksum.o \
                              $(LWIP_ROOT)/core/init.o \
                              $(LWIP_ROOT)/core/ip.o \
                              $(LWIP_ROOT)/core/mem.o \
                              $(LWIP_ROOT)/core/memp.o \
                              $(LWIP_ROOT)/core/netif.o \
                              $(LWIP_ROOT)/core/pbuf.o \
                              $(LWIP_ROOT)/core/raw.o \
                              $(LWIP_ROOT)/core/sys.o \
                              $(LWIP_ROOT)/core/timeouts.o \
                              $(LWIP_ROOT)/netif/ethernet.o \
                              $(LWIP_ROOT)/../contrib/ports/freertos/sys_arch.o \
                              src/net/ethernetif.o

# --- TCP ---
obj-zw-$(CONFIG_LWIP_TCP) += $(LWIP_ROOT)/core/tcp_in.o \
                             $(LWIP_ROOT)/core/tcp_out.o \
                             $(LWIP_ROOT)/core/tcp.o

obj-$(CONFIG_LWIP_ALTCP) += $(LWIP_ROOT)/core/altcp.o \
                             $(LWIP_ROOT)/core/altcp_tcp.o \
                             $(LWIP_ROOT)/core/altcp_alloc.o

# --- UDP / ICMP / IGMP ---
obj-$(CONFIG_LWIP_UDP)  += $(LWIP_ROOT)/core/udp.o
obj-$(CONFIG_LWIP_ICMP) += $(LWIP_ROOT)/core/ipv4/icmp.o
obj-$(CONFIG_LWIP_IGMP) += $(LWIP_ROOT)/core/ipv4/igmp.o

# --- IPv4 ---
obj-zw-$(CONFIG_LWIP_CORE) +=$(LWIP_ROOT)/core/ipv4/etharp.o \
                              $(LWIP_ROOT)/core/ipv4/ip4_addr.o \
                              $(LWIP_ROOT)/core/ipv4/ip4_frag.o

obj-zw-$(CONFIG_LWIP_CORE) += $(LWIP_ROOT)/core/ipv4/ip4.o


obj-$(CONFIG_LWIP_STATS) += $(LWIP_ROOT)/core/stats.o

# --- Netconn / Socket API ---
obj-zw-$(CONFIG_LWIP_NETCONN) += $(LWIP_ROOT)/api/api_lib.o \
                                 $(LWIP_ROOT)/api/api_msg.o \
                                 $(LWIP_ROOT)/api/err.o \
                                 $(LWIP_ROOT)/api/if_api.o \
                                 $(LWIP_ROOT)/api/netbuf.o \
                                 $(LWIP_ROOT)/api/netdb.o \
                                 $(LWIP_ROOT)/api/netifapi.o \
                                 $(LWIP_ROOT)/api/tcpip.o

obj-zw-$(CONFIG_LWIP_SOCKET) += $(LWIP_ROOT)/api/sockets.o

# --- DHCP / DNS (core services) ---

obj-zw-$(CONFIG_LWIP_DHCP) += $(LWIP_ROOT)/core/ipv4/acd.o \
                              $(LWIP_ROOT)/core/ipv4/dhcp.o \
                              $(LWIP_ROOT)/core/ipv4/autoip.o

obj-zw-$(CONFIG_LWIP_DNS)  += $(LWIP_ROOT)/core/dns.o

# --- IPv6 ---
obj-zw-$(CONFIG_LWIP_IPV6) += $(LWIP_ROOT)/core/ipv6/dhcp6.o \
                              $(LWIP_ROOT)/core/ipv6/ethip6.o \
                              $(LWIP_ROOT)/core/ipv6/icmp6.o \
                              $(LWIP_ROOT)/core/ipv6/inet6.o \
                              $(LWIP_ROOT)/core/ipv6/ip6_addr.o \
                              $(LWIP_ROOT)/core/ipv6/ip6_frag.o \
                              $(LWIP_ROOT)/core/ipv6/ip6.o \
                              $(LWIP_ROOT)/core/ipv6/mld6.o \
                              $(LWIP_ROOT)/core/ipv6/nd6.o

# --- Route / NAT extensions ---
obj-zw-$(CONFIG_LWIP_IP_ROUTE) += src/net/route/src/ip4_route.o \
                               src/net/route/src/ip4_route_api.o

obj-zw-$(CONFIG_LWIP_IP6_ROUTE) += src/net/route/src/ip6_route_table.o \
                                src/net/route/src/ip6_route_api.o

obj-zw-$(CONFIG_LWIP_NAT) += src/net/nat/nat.o \
                          src/net/nat/ip4_input_nat.o \
                          src/net/nat/ip4_prerouting_hook.o \
                          src/net/nat/nat_proto_ip4.o \
                          src/net/nat/nat_proto_tcp.o \
                          src/net/nat/nat_proto_udp.o \
                          src/net/nat/nat_proto_icmp4.o \
                          src/net/nat/ip_nat_api.o

ifneq ($(filter y,$(CONFIG_LWIP_NAT) $(CONFIG_LWIP_IP_ROUTE) $(CONFIG_LWIP_IP6_ROUTE)),)
obj-y += src/net/route/src/lwip_route_hooks.o
endif

obj-$(CONFIG_LWIP_TCPDUMP_SIMPLE) += src/net/tcpdump_simple.o
obj-$(CONFIG_LWIP_IPSEC) += src/net/ipsec_if.o

# --- IPsec / IKE extensions ---
obj-$(CONFIG_LWIP_IPSEC) += src/net/ipsec/common_ipsec.o \
                            src/net/ipsec/esp.o \
                            src/net/ipsec/ipsec.o \
                            src/net/ipsec/ipsec_proc.o \
                            src/net/ipsec/sa.o \
                            src/net/ipsec/sad.o \
                            src/net/ipsec/spd.o \
                            src/net/ipsec/spd_conf.o \
                            src/net/ipsec/transforms/encr.o \
                            src/net/ipsec/transforms/integ.o \
                            src/net/ipsec/transforms/aes-ctr.o \
                            src/net/ipsec/transforms/aes-xcbc-mac.o

ifeq ($(CONFIG_LWIP_IKE_CORE),y)
ifeq ($(CONFIG_MBEDTLS_DHM_C),y)
obj-y += src/net/ipsec/ike/auth.o \
         src/net/ipsec/ike/common_ike.o \
         src/net/ipsec/ike/ike.o \
         src/net/ipsec/ike/initiator.o \
         src/net/ipsec/ike/machine.o \
         src/net/ipsec/ike/prf.o
endif
endif

###############################################################################
# LwIP Apps & Interface Adapters (non-zero-wait)
###############################################################################

# Bridge
obj-$(CONFIG_LWIP_BRIDGE_IF) += $(LWIP_ROOT)/netif/bridgeif.o \
                           $(LWIP_ROOT)/netif/bridgeif_fdb.o

# USB network interface adapters
obj-$(CONFIG_USB_DEVICE_RNDIS) += src/net/usbd_rndis_if.o
obj-$(CONFIG_USB_HOST_RTL8152) += src/net/usbh_usbnet_if.o
obj-zw-$(CONFIG_USB_HOST_CDC_ECM) += src/net/usbh_ecm_if.o

# --- Apps ---
obj-$(CONFIG_LWIP_HTTPD)   += $(LWIP_ROOT)/apps/http/httpd.o
obj-$(CONFIG_LWIP_HTTPD)   += $(LWIP_ROOT)/apps/http/fs.o
obj-$(CONFIG_LWIP_MQTT)    += $(LWIP_ROOT)/apps/mqtt/mqtt.o

# --- Optional protocols / apps ---
obj-$(CONFIG_LWIP_SNMP) += $(patsubst %.c,%.o,$(wildcard $(LWIP_ROOT)/apps/snmp/*.c))
obj-$(CONFIG_LWIP_PPP)  += $(patsubst %.c,%.o,$(wildcard $(LWIP_ROOT)/netif/ppp/*.c)) \
                           $(patsubst %.c,%.o,$(wildcard $(LWIP_ROOT)/netif/ppp/polarssl/*.c))

obj-$(CONFIG_LWIP_TFTP)    += $(LWIP_ROOT)/apps/tftp/tftp.o
obj-$(CONFIG_LWIP_SNTP)    += $(LWIP_ROOT)/apps/sntp/sntp.o
obj-$(CONFIG_LWIP_NETBIOS) += $(LWIP_ROOT)/apps/netbiosns/netbiosns.o
obj-$(CONFIG_LWIP_IPERF)   += $(LWIP_ROOT)/apps/lwiperf/lwiperf.o
obj-$(CONFIG_SHELL_CMD_WGET) += $(LWIP_ROOT)/apps/http/http_client.o

ifeq ($(CONFIG_SHELL_CMD_WGET_SSL),y)
obj-zw-y += $(LWIP_ROOT)/apps/altcp_tls/altcp_tls_mbedtls.o \
         $(LWIP_ROOT)/apps/altcp_tls/altcp_tls_mbedtls_mem.o
endif

# Includes
INCLUDES += -Isrc/net \
            -I$(LWIP_ROOT) \
            -I$(LWIP_ROOT)/../contrib/ports/freertos/include \
            -I$(LWIP_ROOT)/include \
            -I$(LWIP_ROOT)/arch \
            -Isrc/net/route/inc \
            -Isrc/net/nat/include \
            -Isrc/net/nat/include/nat

ifneq ($(filter y,$(CONFIG_LWIP_IPSEC) $(CONFIG_LWIP_IKE) $(CONFIG_LWIP_IKE_CORE)),)
INCLUDES += -Isrc/net/ipsec \
            -Isrc/net/ipsec/transforms \
            -Isrc/net/ipsec/ike
endif
