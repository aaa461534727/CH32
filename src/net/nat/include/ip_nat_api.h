#ifndef __LWIP_IP_NAT_API_H__
#define __LWIP_IP_NAT_API_H__

#include "lwip/opt.h"

#if IP_NAT

#include "ipv4_nat.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"

void ip_nat_init(void);
err_t ip_nat_add(const ip_nat_entry_t *new_entry);
void ip_nat_remove(const struct netif *remove_netif);
void ip_nat_clear(void);
int ip_nat_get(u32_t no, ip_nat_entry_t *entry);
int ip_nat_get_conn(u32_t no, ip_nat_conn_entry_t *entry);

#endif /* IP_NAT */

#endif /* __LWIP_IP_NAT_API_H__ */
#ifndef __LWIP_IP_NAT_API_H__
#define __LWIP_IP_NAT_API_H__

#include "lwip/opt.h"

#if IP_NAT

#include "ipv4_nat.h"
#include "lwip/ip_addr.h"
#include "lwip/netif.h"

void ip_nat_init(void);
err_t ip_nat_add(const ip_nat_entry_t *new_entry);
void ip_nat_remove(const struct netif *remove_netif);
void ip_nat_clear(void);
int ip_nat_get(u32_t no, ip_nat_entry_t *entry);
int ip_nat_get_conn(u32_t no, ip_nat_conn_entry_t *entry);

#endif /* IP_NAT */

#endif /* __LWIP_IP_NAT_API_H__ */
