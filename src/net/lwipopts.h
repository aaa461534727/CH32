#ifndef __LWIPOPTS_H__
#define __LWIPOPTS_H__

#include <stdint.h>

/* Kconfig generated configuration is auto-included via CFLAGS */

struct pbuf;
struct netif;
struct ip4_addr;
struct ip6_addr;
int orayos_lwip_ip4_input_hook(struct pbuf *p, struct netif *input_netif);
struct netif *orayos_lwip_ip4_route_src_hook(const struct ip4_addr *src,
					      const struct ip4_addr *dest);
struct netif *orayos_lwip_ip6_route_hook(const struct ip6_addr *src,
					 const struct ip6_addr *dest);

/* Random number generator for LwIP (uses hardware RNG) */
uint32_t lwip_rand(void);
#define LWIP_RAND() lwip_rand()

#define LWIP_DEBUG CONFIG_LWIP_DEBUG
/**
 * SYS_LIGHTWEIGHT_PROT==1: if you want inter-task protection for certain
 * critical regions during buffer allocation, deallocation and memory
 * allocation and deallocation.
 */
#define SYS_LIGHTWEIGHT_PROT 1

#define LWIP_TIMEVAL_PRIVATE 0

/**
 * NO_SYS==1: Provides VERY minimal functionality. Otherwise,
 * use lwIP facilities.
 */
#define NO_SYS 0

/**
 * NO_SYS_NO_TIMERS==1: Drop support for sys_timeout when NO_SYS==1
 * Mainly for compatibility to old versions.
 */
#define NO_SYS_NO_TIMERS 0

/* ---------- Memory options ---------- */
/* MEM_ALIGNMENT: should be set to the alignment of the CPU for which
   lwIP is compiled. 4 byte alignment -> define MEM_ALIGNMENT to 4, 2
   byte alignment -> define MEM_ALIGNMENT to 2. */
#define MEM_ALIGNMENT 4U

/* MEM_SIZE: the size of the heap memory. If the application will send
a lot of data that needs to be copied, this should be set high. */
#if CONFIG_LWIP_MEM_SIZE < 12288
/*
 * 4KB heap is too tight for concurrent HTTP + WebSocket JSON responses and
 * can trigger tcp_write(ERR_MEM) even when sndbuf/sndq still look healthy.
 */
#define MEM_SIZE 12288
#else
#define MEM_SIZE CONFIG_LWIP_MEM_SIZE
#endif

/* MEMP_NUM_PBUF: the number of memp struct pbufs. If the application
   sends a lot of data out of ROM (or other static memory), this
   should be set high. */
#define MEMP_NUM_PBUF CONFIG_LWIP_MEMP_NUM_PBUF
/* MEMP_NUM_UDP_PCB: the number of UDP protocol control blocks. One
   per active UDP "connection". */
#ifdef CONFIG_LWIP_UDP
#define MEMP_NUM_UDP_PCB CONFIG_LWIP_MEMP_NUM_UDP_PCB
#else
#define MEMP_NUM_UDP_PCB 0
#endif
/* MEMP_NUM_TCP_PCB: the number of simulatenously active TCP
   connections. */
#ifdef CONFIG_LWIP_TCP
#define MEMP_NUM_TCP_PCB CONFIG_LWIP_MEMP_NUM_TCP_PCB
#else
#define MEMP_NUM_TCP_PCB 0
#endif

/* MEMP_NUM_TCP_PCB_LISTEN: the number of listening TCP
   connections. */
#define MEMP_NUM_TCP_PCB_LISTEN 4
/* MEMP_NUM_TCP_SEG: the number of simultaneously queued TCP
   segments. */
/*
 * Keep this significantly larger than per-connection TCP_SND_QUEUELEN.
 * WebSocket + HTTP concurrent sockets can exhaust the global TCP_SEG pool
 * even when one pcb still has plenty of sndbuf/sndq.
 */
#define MEMP_NUM_TCP_SEG TCP_SND_QUEUELEN
/* MEMP_NUM_SYS_TIMEOUT: the number of simulateously active
   timeouts. Increase this if you enable additional features like DNS, DHCP. */
#define MEMP_NUM_SYS_TIMEOUT 16

/* PBUF_POOL_SIZE: the number of buffers in the pbuf pool. */
#define PBUF_POOL_SIZE CONFIG_LWIP_PBUF_POOL_SIZE

/* PBUF_POOL_BUFSIZE: the size of each pbuf in the pbuf pool. */
/* Zero-Copy DMA requires buffer size >= ETH_MAX_PACKET_SIZE (1524) */
/* Standard calculation typically yields ~1514 bytes based on TCP_MSS 1460 */
#ifdef CONFIG_ETH_ZERO_COPY
#define PBUF_POOL_BUFSIZE LWIP_MEM_ALIGN_SIZE(1536)
#else
#define PBUF_POOL_BUFSIZE                                                 \
	LWIP_MEM_ALIGN_SIZE(TCP_MSS + 40 + PBUF_LINK_ENCAPSULATION_HLEN + \
			    PBUF_LINK_HLEN)
#endif

#define LWIP_IPV4                  1

/* ---------- ARP options ---------- */
#define LWIP_ARP                1
#define ARP_TABLE_SIZE          10
#define ARP_QUEUEING            1

/* IP reassembly and segmentation.These are orthogonal even
 * if they both deal with IP fragments */
#define IP_REASSEMBLY           1
#define IP_REASS_MAX_PBUFS      (10 * ((1500 + PBUF_POOL_BUFSIZE - 1) / PBUF_POOL_BUFSIZE))
#define MEMP_NUM_REASSDATA      IP_REASS_MAX_PBUFS
#define IP_FRAG                 1

/* ---------- TCP options ---------- */
#ifdef CONFIG_LWIP_TCP
#define LWIP_TCP 1
#define TCP_TTL 255

/* Controls if TCP should queue segments that arrive out of
   order. Define to 0 if your device is low on memory. */
#define TCP_QUEUE_OOSEQ 0

/* TCP Maximum segment size. */
#define TCP_MSS CONFIG_LWIP_TCP_MSS

/* TCP sender buffer space (bytes). */
#define TCP_SND_BUF (4 * TCP_MSS)

/*  TCP_SND_QUEUELEN: TCP sender buffer space (pbufs). This must be at least
  as much as (2 * TCP_SND_BUF/TCP_MSS) for things to work. */
#define TCP_SND_QUEUELEN (2 * TCP_SND_BUF / TCP_MSS)

/* TCP receive window. */
#define TCP_WND CONFIG_LWIP_TCP_WND

#else
#define LWIP_TCP 0
#endif

/* ---------- ICMP options ---------- */
#ifdef CONFIG_LWIP_ICMP
#define LWIP_ICMP LWIP_IPV4
#define ICMP_TTL  64
#else
#define LWIP_ICMP 0
#endif

/* ---------- RAW options ---------- */
#define LWIP_RAW 1

/* ---------- UDP options ---------- */
#ifdef CONFIG_LWIP_UDP
#define LWIP_UDP 1
#define UDP_TTL 255
#else
#define LWIP_UDP 0
#endif

/* ---------- DHCP options ---------- */
/* DHCP is enabled via Kconfig CONFIG_LWIP_DHCP */
#ifdef CONFIG_LWIP_DHCP
#define LWIP_DHCP LWIP_UDP
#define LWIP_ACD 1
#define DHCP_DOES_ARP_CHECK

#define LWIP_AUTOIP            (LWIP_DHCP)
#define LWIP_DHCP_AUTOIP_COOP  (LWIP_DHCP && LWIP_AUTOIP)
#define LWIP_DHCP_AUTOIP_COOP_TRIES 10

#else
#define LWIP_DHCP 0
#endif /* CONFIG_LWIP_DHCP */


/* DNS Client - enabled via Kconfig CONFIG_LWIP_DNS */
#ifdef CONFIG_LWIP_DNS
#define LWIP_DNS LWIP_UDP
#else
#define LWIP_DNS 0
#endif

#if LWIP_DNS
#define LWIP_DHCP_PROVIDES_DNS_SERVERS 1
#endif

/* ---------- Statistics options ---------- */
#ifdef CONFIG_LWIP_STATS
#define LWIP_STATS 1
#else
#define LWIP_STATS 0
#endif

#define LWIP_PROVIDE_ERRNO 1

/* ---------- link callback options ---------- */
/* LWIP_NETIF_LINK_CALLBACK==1: Support a callback function from an interface
 * whenever the link changes (i.e., link down)
 */
#define LWIP_NETIF_LINK_CALLBACK 0
#define LWIP_NETIF_STATUS_CALLBACK 1
#define ETHARP_SUPPORT_STATIC_ENTRIES 1
#define LWIP_CHECKSUM_CTRL_PER_NETIF 1

/*
   --------------------------------------
   ---------- Checksum options ----------
   --------------------------------------
*/

/*
 * 默认使用软件校验和 + LWIP_CHECKSUM_CTRL_PER_NETIF 控制。
 * USB ECM/RNDIS等虚拟网卡需要软件校验和，有线以太网通过标志禁用软件校验和（由硬件完成）。
 */
#define CHECKSUM_GEN_IP 1
#define CHECKSUM_GEN_UDP 1
#define CHECKSUM_GEN_TCP 1
#define CHECKSUM_CHECK_IP 1
#define CHECKSUM_CHECK_UDP 1
#define CHECKSUM_CHECK_TCP 1
#define CHECKSUM_GEN_ICMP 1


/*
   ----------------------------------------------
   ---------- Sequential layer options ----------
   ----------------------------------------------
*/
/**
 * LWIP_NETCONN==1: Enable Netconn API (require to use api_lib.c)
 */
#ifdef CONFIG_LWIP_NETCONN
#define LWIP_NETCONN 1
#else
#define LWIP_NETCONN 0
#endif

/*
   ------------------------------------
   ---------- Socket options ----------
   ------------------------------------
*/
/**
 * LWIP_SOCKET==1: Enable Socket API (require to use sockets.c)
 */
#ifdef CONFIG_LWIP_SOCKET
#define LWIP_SOCKET 1

#else
#define LWIP_SOCKET 0
#endif

#define LWIP_CALLBACK_API 1
#define LWIP_SO_RCVTIMEO  1
#define LWIP_SO_RCVBUF    1
#define SO_REUSE          1

/*
   ---------------------------------
   ---------- OS options ----------
   ---------------------------------
*/

#define DEFAULT_UDP_RECVMBOX_SIZE 16
#define DEFAULT_TCP_RECVMBOX_SIZE 16
#define DEFAULT_ACCEPTMBOX_SIZE 16
#define DEFAULT_THREAD_STACKSIZE 1024

#define TCPIP_THREAD_NAME "lwip"
#define TCPIP_THREAD_STACKSIZE 4096
#define TCPIP_MBOX_SIZE 16
#define TCPIP_THREAD_PRIO 14

#if defined(CONFIG_SHELL_CMD_WGET_SSL) || defined(CONFIG_APP_MQTT_TLS)
#define LWIP_ALTCP 1
#define LWIP_ALTCP_TLS 1
#define LWIP_ALTCP_TLS_MBEDTLS 1
#ifdef CONFIG_MBEDTLS_AUTHMODE_REQUIRED
#define ALTCP_MBEDTLS_AUTHMODE 2
#elif defined(CONFIG_MBEDTLS_AUTHMODE_NONE)
#define ALTCP_MBEDTLS_AUTHMODE 0
#else
#define ALTCP_MBEDTLS_AUTHMODE 1
#endif
#else
#define LWIP_ALTCP 0
#define LWIP_ALTCP_TLS 0
#define LWIP_ALTCP_TLS_MBEDTLS 0
#endif

#define LWIP_NETIF_HOSTNAME 1

//#define MEM_ALIGNMENT               4
//#define MEMP_NUM_TCP_SEG            32
//#define MEMP_NUM_ARP_QUEUE          10
//#define MEMP_NUM_NETBUF         2
//#define MEMP_NUM_NETCONN               32

//#define IPERF_SERVER_THREAD_NAME            "iperf_server"
//#define IPERF_SERVER_THREAD_STACKSIZE        1024
//#define IPERF_SERVER_THREAD_PRIO             0

//#define BLOCK_TIME                            250
//#define BLOCK_TIME_WAITING_FOR_INPUT  ( ( portTickType ) 100 )

/*
   ----------------------------------------
   ---------- Kconfig controlled options ---
   ----------------------------------------
*/

/* IPv6 - enabled via Kconfig CONFIG_LWIP_IPV6 */
#ifdef CONFIG_LWIP_IPV6
#define LWIP_IPV6 1
#ifdef CONFIG_LWIP_IPV6_DHCP6
#define LWIP_IPV6_DHCP6 1
#define IPV6_FRAG_COPYHEADER    1
#else
#define LWIP_IPV6_DHCP6 0
#endif
#else
#define LWIP_IPV6 0
#endif

#ifdef CONFIG_LWIP_IP_FORWARD
#define IP_FORWARD 1
#else
#define IP_FORWARD 0
#endif

#ifdef CONFIG_LWIP_IP_ROUTE
#define IP_ROUTE 1
#define LWIP_HOOK_IP4_ROUTE_SRC(src, dest) \
	orayos_lwip_ip4_route_src_hook((src), (dest))
#else
#define IP_ROUTE 0
#endif

#ifdef CONFIG_LWIP_IP6_ROUTE
#define IP6_ROUTE 1
#define LWIP_HOOK_IP6_ROUTE(src, dest) orayos_lwip_ip6_route_hook((src), (dest))
#else
#define IP6_ROUTE 0
#endif

#ifdef CONFIG_LWIP_NAT
#define LWIP_NAT 1
#define LWIP_NAT_ICMP 1
#define LWIP_NAT_TCP_MAX 256
#define LWIP_NAT_UDP_MAX 256
#define LWIP_NAT_ICMP4_MAX 16
/*
 * Timeout tuning to reduce conntrack occupancy:
 * - TCP: 5 min (aggressive)
 * - UDP: 60 s (aggressive)
 * - ICMP: 30 s
 */
#define LWIP_NAT_TCP_TICKS (5 * 60 * 1000 / LWIP_NAT_TICK_PERIOD_MS)
#define LWIP_NAT_UDP_TICKS (30 * 1000 / LWIP_NAT_TICK_PERIOD_MS)
#define LWIP_NAT_ICMP_TICKS (15 * 1000 / LWIP_NAT_TICK_PERIOD_MS)
/* Keep oldest-entry recycling enabled when tables are full. */
#define LWIP_NAT_USE_OLDEST 1
#define LWIP_NAT_TCP_USE_OLDEST_LIMIT 3
#define LWIP_NAT_UDP_USE_OLDEST_LIMIT 3
#define LWIP_NAT_ICMP_USE_OLDEST_LIMIT 1
#define IP_NAT LWIP_NAT
#define LWIP_HOOK_IP4_INPUT(pbuf, input_netif) \
	orayos_lwip_ip4_input_hook((pbuf), (input_netif))
#else
#define LWIP_NAT 0
#define IP_NAT LWIP_NAT
#endif

/* SNMP Agent - enabled via Kconfig CONFIG_LWIP_SNMP */
#ifdef CONFIG_LWIP_SNMP
#define LWIP_SNMP LWIP_UDP
#else
#define LWIP_SNMP 0
#endif

/* SNTP Client - enabled via Kconfig CONFIG_LWIP_SNTP */
#ifdef CONFIG_LWIP_SNTP
#define SNTP_SERVER_DNS 1
#define SNTP_MAX_SERVERS 2
#define SNTP_UPDATE_DELAY 3600000 /* 1 hour */
#define SNTP_STARTUP_DELAY 1
#define SNTP_STARTUP_DELAY_FUNC (5000) /* 5 seconds after boot */
/* Time setting callback - implemented in ntp_client.c */
void sntp_set_system_time_impl(uint32_t sec);
#define SNTP_SET_SYSTEM_TIME(sec) sntp_set_system_time_impl(sec)
#endif

/* NetBIOS - enabled via Kconfig CONFIG_LWIP_NETBIOS */
#ifdef CONFIG_LWIP_NETBIOS
#define LWIP_NETBIOS_RESPOND_NAME_QUERY 1
#endif

/* HTTP Server options - only if enabled via Kconfig */
#ifdef CONFIG_LWIP_HTTPD
#define LWIP_HTTPD_CGI 1
#define LWIP_HTTPD_SSI 0
#define LWIP_HTTPD_SSI_INCLUDE_TAG 0
#define LWIP_HTTPD_DYNAMIC_HEADERS 1
#ifdef CONFIG_APP_DTU
#define LWIP_HTTPD_CUSTOM_FILES 1
#endif
#define LWIP_HTTPD_SUPPORT_11_KEEPALIVE 1
#define LWIP_HTTPD_SUPPORT_POST 0
#define LWIP_HTTPD_DYNAMIC_HEADERS 1
#endif

#ifdef CONFIG_LWIP_MQTT
#define LWIP_MQTT 1
#endif

#ifdef LWIP_BRIDGE_IF
#define LWIP_BRIDGEIF 1
#define BRIDGEIF_MAX_PORTS 4
#endif

#ifdef CONFIG_LWIP_VLAN
#define ETHARP_SUPPORT_VLAN 1
#endif

#define LWIP_NUM_NETIF_CLIENT_DATA 1


/*
   ----------------------------------------
   ---------- Lwip Debug options ----------
   ----------------------------------------
*/
#if LWIP_DEBUG
#define LWIP_DBG_MIN_LEVEL         0
#define BRIDGEIF_DEBUG LWIP_DBG_ON
#define BRIDGEIF_FDB_DEBUG LWIP_DBG_ON
#define BRIDGEIF_FW_DEBUG LWIP_DBG_ON
#define PPP_DEBUG                  LWIP_DBG_ON
#define MEM_DEBUG                  LWIP_DBG_ON
#define MEMP_DEBUG                 LWIP_DBG_ON
#define PBUF_DEBUG                 LWIP_DBG_ON
#define API_LIB_DEBUG              LWIP_DBG_ON
#define API_MSG_DEBUG              LWIP_DBG_ON
#define TCPIP_DEBUG                LWIP_DBG_ON
#define NETIF_DEBUG                LWIP_DBG_ON
#define SOCKETS_DEBUG              LWIP_DBG_ON
#define DNS_DEBUG                  LWIP_DBG_ON
#define AUTOIP_DEBUG               LWIP_DBG_ON
#define DHCP_DEBUG                 LWIP_DBG_ON
#define IP_DEBUG                   LWIP_DBG_ON
#define IP_REASS_DEBUG             LWIP_DBG_ON
#define ICMP_DEBUG                 LWIP_DBG_ON
#define IGMP_DEBUG                 LWIP_DBG_ON
#define UDP_DEBUG                  LWIP_DBG_ON
#define TCP_DEBUG                  LWIP_DBG_ON
#define TCP_INPUT_DEBUG            LWIP_DBG_ON
#define TCP_OUTPUT_DEBUG           LWIP_DBG_ON
#define TCP_RTO_DEBUG              LWIP_DBG_ON
#define TCP_CWND_DEBUG             LWIP_DBG_ON
#define TCP_WND_DEBUG              LWIP_DBG_ON
#define TCP_FR_DEBUG               LWIP_DBG_ON
#define TCP_QLEN_DEBUG             LWIP_DBG_ON
#define TCP_RST_DEBUG              LWIP_DBG_ON
#endif

#define LWIP_DBG_TYPES_ON         (LWIP_DBG_ON|LWIP_DBG_TRACE|LWIP_DBG_STATE|LWIP_DBG_FRESH|LWIP_DBG_HALT)

/* ---------- HTTPD options ---------- */
#define LWIP_HTTPD_DYNAMIC_FILE_READ 1
/* Use the generated web filesystem */
#define HTTPD_FSDATA_FILE "dtu_web_fs.h"
#define LWIP_HTTPD_MAX_TAG_INSERT_LEN 1536
#define LWIP_HTTPD_MAX_TAG_NAME_LEN 16

#endif /* __LWIPOPTS_H__ */
