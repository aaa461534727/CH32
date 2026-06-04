#include "lwip/opt.h"

#if IP_NAT

#include <string.h>

#include "ip_nat_api.h"
#include "lwip/mem.h"
#include "lwip/netif.h"
#include "lwip/priv/tcpip_priv.h"
#include "nat/nat.h"

struct ip_nat_rule_node {
	struct nat_rule rule;
	ip_nat_entry_t entry;
	struct ip_nat_rule_node *next;
};

struct ipnatapi_msg {
	struct tcpip_api_call_data call;
	u32_t idx;
	int found;
	ip_nat_entry_t entry;
	ip_nat_conn_entry_t conn;
	const struct netif *remove_if;
};

static struct ip_nat_rule_node *g_ip_nat_rules;
static u8_t g_nat_inited;

static void ip_nat_fill_conn_entry(const struct nat_conn_info *info,
				   ip_nat_conn_entry_t *out)
{
	struct netif *in_if;
	struct netif *out_if;

	memset(out, 0, sizeof(*out));
	out->proto = info->proto;
	out->ttl = (s32_t)info->timeout_ticks;
	if (IP_IS_V4_VAL(info->nat_local_ip)) {
		out->source.addr = ip_2_ip4(&info->nat_local_ip)->addr;
	}
	if (IP_IS_V4_VAL(info->remote_ip)) {
		out->dest.addr = ip_2_ip4(&info->remote_ip)->addr;
	}
	out->sport = lwip_htons(info->nat_local_port);
	out->dport = lwip_htons(info->remote_port);
	out->nport = lwip_htons(info->local_port);
	out_if = netif_get_by_index(info->ext_netif_idx);
	in_if = netif_get_by_index(info->int_netif_idx);
	out->out_if = out_if;
	out->in_if = in_if;
}

void ip_nat_init(void)
{
	if (!g_nat_inited) {
		nat_init();
		g_nat_inited = 1;
	}
}

static err_t ip_nat_add_apicall(struct tcpip_api_call_data *m)
{
	struct ipnatapi_msg *msg;
	struct ip_nat_rule_node *node;
	struct ip_nat_rule_node *it;
	err_t err;

	msg = (struct ipnatapi_msg *)(void *)m;
	ip_nat_init();
	if ((msg->entry.out_if == NULL) || (msg->entry.in_if == NULL) ||
	    (msg->entry.out_if == msg->entry.in_if)) {
		return ERR_ARG;
	}

	node = (struct ip_nat_rule_node *)mem_malloc(sizeof(*node));
	if (node == NULL) {
		return ERR_MEM;
	}
	memset(node, 0, sizeof(*node));
	node->entry = msg->entry;
	node->rule.inp = msg->entry.in_if;
	node->rule.outp = msg->entry.out_if;
	err = nat_rule_add(&node->rule);
	if (err == ERR_OK) {
		node->next = g_ip_nat_rules;
		g_ip_nat_rules = node;
		return ERR_OK;
	}

	if (err == ERR_ALREADY) {
		for (it = g_ip_nat_rules; it != NULL; it = it->next) {
			if ((it->entry.in_if == msg->entry.in_if) &&
			    (it->entry.out_if == msg->entry.out_if)) {
				it->entry = msg->entry;
				break;
			}
		}
		mem_free(node);
		return ERR_OK;
	}

	mem_free(node);
	return err;
}

err_t ip_nat_add(const ip_nat_entry_t *new_entry)
{
	struct ipnatapi_msg msg;

	memset(&msg, 0, sizeof(msg));
	if (new_entry != NULL) {
		msg.entry = *new_entry;
	}
	return tcpip_api_call(ip_nat_add_apicall, &msg.call);
}

static err_t ip_nat_remove_apicall(struct tcpip_api_call_data *m)
{
	struct ipnatapi_msg *msg;
	struct ip_nat_rule_node *it;
	struct ip_nat_rule_node *next;
	struct ip_nat_rule_node **pp;

	msg = (struct ipnatapi_msg *)(void *)m;
	pp = &g_ip_nat_rules;
	it = g_ip_nat_rules;
	while (it != NULL) {
		next = it->next;
		if (it->entry.out_if == msg->remove_if) {
			(void)nat_rule_remove(&it->rule);
			*pp = next;
			mem_free(it);
		} else {
			pp = &it->next;
		}
		it = next;
	}
	return ERR_OK;
}

void ip_nat_remove(const struct netif *remove_netif)
{
	struct ipnatapi_msg msg;

	memset(&msg, 0, sizeof(msg));
	msg.remove_if = remove_netif;
	(void)tcpip_api_call(ip_nat_remove_apicall, &msg.call);
}

static err_t ip_nat_clear_apicall(struct tcpip_api_call_data *m)
{
	struct ip_nat_rule_node *it;
	struct ip_nat_rule_node *next;

	LWIP_UNUSED_ARG(m);
	it = g_ip_nat_rules;
	while (it != NULL) {
		next = it->next;
		(void)nat_rule_remove(&it->rule);
		mem_free(it);
		it = next;
	}
	g_ip_nat_rules = NULL;
	return ERR_OK;
}

void ip_nat_clear(void)
{
	(void)tcpip_api_call(ip_nat_clear_apicall, NULL);
}

static err_t ip_nat_get_apicall(struct tcpip_api_call_data *m)
{
	struct ipnatapi_msg *msg;
	u32_t idx;
	struct ip_nat_rule_node *it;

	msg = (struct ipnatapi_msg *)(void *)m;
	msg->found = 0;
	idx = 0;
	for (it = g_ip_nat_rules; it != NULL; it = it->next) {
		if (idx == msg->idx) {
			msg->entry = it->entry;
			msg->found = 1;
			break;
		}
		idx++;
	}
	return ERR_OK;
}

int ip_nat_get(u32_t no, ip_nat_entry_t *entry)
{
	struct ipnatapi_msg msg;

	memset(&msg, 0, sizeof(msg));
	msg.idx = no;
	(void)tcpip_api_call(ip_nat_get_apicall, &msg.call);
	if (msg.found && (entry != NULL)) {
		*entry = msg.entry;
	}
	return msg.found;
}

static err_t ip_nat_get_conn_apicall(struct tcpip_api_call_data *m)
{
	struct ipnatapi_msg *msg;
	struct nat_conn_info info;

	msg = (struct ipnatapi_msg *)(void *)m;
	msg->found = 0;
	memset(&info, 0, sizeof(info));
	if (nat_conn_get(msg->idx, &info)) {
		ip_nat_fill_conn_entry(&info, &msg->conn);
		msg->found = 1;
	}
	return ERR_OK;
}

int ip_nat_get_conn(u32_t no, ip_nat_conn_entry_t *entry)
{
	struct ipnatapi_msg msg;

	memset(&msg, 0, sizeof(msg));
	msg.idx = no;
	(void)tcpip_api_call(ip_nat_get_conn_apicall, &msg.call);
	if (msg.found && (entry != NULL)) {
		*entry = msg.conn;
	}
	return msg.found;
}

#endif
