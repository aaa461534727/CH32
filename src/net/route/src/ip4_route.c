#include "lwip/opt.h"

#if IP_ROUTE
#include <string.h>
#include "lwip/ip4.h"
#include "ip4_route.h"

#define MAX_ROUTES 10

static ip4_route_entry_t* ip4_rt_table = NULL;
static int ip4_route_num = 0;

uint32_t mask2clidr(ip4_addr_t *mask) {
	uint32_t clidr;

	uint32_t m = mask->addr;
	for (clidr = 0; m; m <<= 1, clidr++)
		;
	return clidr;
}

static int ip4_find_and_change_route_by_addr(ip4_addr_t *ip, ip4_addr_t *mask,
		ip4_addr_t *gw, u32_t metric, char *out_if_name) {
	ip4_route_entry_t* entry;

	entry = ip4_rt_table;
	while (entry) {
		if (ip4_addr_cmp(ip, &entry->ip) && ip4_addr_cmp(mask, &entry->mask)) {
			entry->gw.addr = gw->addr;
			entry->metric = metric;
			strcpy(entry->out_if_name, out_if_name);
			return 0;
		}
		entry = entry->next;
	}

	return -1;
}

err_t ip4_route_do_add(ip4_addr_t *ip, ip4_addr_t *mask, ip4_addr_t *gw,
		u32_t metric, char *out_if_name) {
	ip4_route_entry_t* prev = NULL;
	ip4_route_entry_t* entry;
	ip4_route_entry_t* new_entry;

	// change it if already existing
	if (ip4_find_and_change_route_by_addr(ip, mask, gw, metric, out_if_name) == 0)
		return ERR_OK;

	if (ip4_route_num >= MAX_ROUTES) {
		return ERR_MEM;
	}

	new_entry = mem_malloc(sizeof(ip4_route_entry_t));
	new_entry->next = NULL;
	new_entry->ip.addr = ip->addr & mask->addr;
	new_entry->mask.addr = mask->addr;
	new_entry->gw.addr = gw->addr;
	new_entry->metric = metric;
	strcpy(new_entry->out_if_name, out_if_name);

	entry = ip4_rt_table;
	while (entry) {
		u32_t entry_plen = mask2clidr(&entry->mask);
		u32_t new_plen = mask2clidr(mask);
		if ((entry_plen < new_plen) ||
		    ((entry_plen == new_plen) && (entry->metric > metric))) {
			if (prev) {
				prev->next = new_entry;
			} else {
				ip4_rt_table = new_entry;
			}
			new_entry->next = entry;
			break;
		}
		prev = entry;
		entry = entry->next;
	}
	if (entry == NULL) {
		if (prev) {
			prev->next = new_entry;
		} else {
			ip4_rt_table = new_entry;
		}
	}

	ip4_route_num++;
	return ERR_OK;
}

err_t ip4_route_do_remove(ip4_addr_t *ip, ip4_addr_t *mask) {
	ip4_route_entry_t** pp;
	ip4_route_entry_t* entry;
	err_t ret = ERR_ARG;
	ip4_addr_t ip_temp;

	pp = &ip4_rt_table;
	ip_temp.addr = ip->addr & mask->addr;

	while ((entry = *pp) != NULL) {
		if (ip4_addr_cmp(&ip_temp,
				&entry->ip) && ip4_addr_cmp(mask, &entry->mask)) {
			*pp = entry->next;
			ip4_route_num--;
			mem_free(entry);
			ret = ERR_OK;
			break;
		}
		pp = &entry->next;
	}
	if (ip4_route_num == 0) {
		ip4_rt_table = NULL;
	}

	return ret;
}

err_t ip4_route_do_remove_by_if_name(char* if_name) {
	ip4_route_entry_t** pp;
	ip4_route_entry_t* entry;
	err_t ret = ERR_ARG;

	pp = &ip4_rt_table;
	while ((entry = *pp) != NULL) {
		if (strcmp(entry->out_if_name, if_name) == 0) {
			*pp = entry->next;
			mem_free(entry);
			ip4_route_num--;
			ret = ERR_OK;
			continue;
		}
		pp = &entry->next;
	}

	if (ip4_route_num == 0) {
		ip4_rt_table = NULL;
	}

	return ret;
}

struct netif* ip4_find_route_if(ip4_addr_t *ip) {
	ip4_route_entry_t* entry;

	entry = ip4_rt_table;

	while (entry) {
		ip4_addr_t ip_temp;
		ip_temp.addr = ip->addr & entry->mask.addr;
		if (ip4_addr_cmp(&ip_temp, &entry->ip)) {
			struct netif *netif = netif_find(entry->out_if_name);
			if (netif != NULL && netif_is_up(netif) && netif_is_link_up(netif)) {
				return netif;
			}
		}
		entry = entry->next;
	}

	return NULL;
}

void ip4_route_do_clear(void) {
	ip4_route_entry_t* entry;
	ip4_route_entry_t* temp;

	entry = ip4_rt_table;

	while (entry) {
		temp = entry->next;
		mem_free(entry);
		entry = temp;
	}

	ip4_route_num = 0;
	ip4_rt_table = NULL;

}

bool ip4_get_route(uint32_t no, ip_addr_t *ip, ip_addr_t *mask, ip_addr_t *gw,
		   u32_t *metric, char *ifname, u32_t ifname_len)
{
	uint32_t idx = 0;
	ip4_route_entry_t *entry = ip4_rt_table;

	while (entry != NULL && idx < no) {
		entry = entry->next;
		idx++;
	}

	if (entry == NULL) {
		return false;
	}

	IP_SET_TYPE_VAL(*ip, IPADDR_TYPE_V4);
	ip_2_ip4(ip)->addr = entry->ip.addr;

	IP_SET_TYPE_VAL(*mask, IPADDR_TYPE_V4);
	ip_2_ip4(mask)->addr = entry->mask.addr;

	IP_SET_TYPE_VAL(*gw, IPADDR_TYPE_V4);
	ip_2_ip4(gw)->addr = entry->gw.addr;

	if (metric != NULL) {
		*metric = entry->metric;
	}
	if (ifname != NULL && ifname_len > 0) {
		strncpy(ifname, entry->out_if_name, ifname_len - 1);
		ifname[ifname_len - 1] = '\0';
	}

	return true;
}

#endif /* IP_ROUTE */