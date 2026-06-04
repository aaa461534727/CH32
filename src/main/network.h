#ifndef __NETWORK_H
#define __NETWORK_H

#include "lwipopts.h"

#include <lwip/init.h>
#include <lwip/netif.h>
#include <lwip/tcpip.h>
#include <lwip/netif.h>
#include <lwip/ip_addr.h>
#include <lwip/dhcp.h>

#include <netif/bridgeif.h>

#include "ethernetif.h"

#ifdef CONFIG_LWIP_DNS
#include "lwip/dns.h"
#endif

#ifdef CONFIG_DRIVER_ETH
#include "eth_driver.h"
#endif
#include "eth_driver.h"

#ifdef CONFIG_LWIP_CORE

extern struct netif lwip_eth_netif;
extern struct netif lwip_bridge_netif;
extern struct netif *current_main_netif;

void network_init(void);

#endif /* CONFIG_LWIP_CORE */

#endif /* __NETWORK_H */
