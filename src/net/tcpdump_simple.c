#include "tcpdump_simple.h"

#if defined(CONFIG_LWIP_TCPDUMP_SIMPLE)

#include <stdio.h>
#include <string.h>

#include "lwip/prot/ethernet.h"
#include "lwip/prot/ip4.h"
#include "lwip/prot/ip.h"

#ifndef CONFIG_LWIP_TCPDUMP_SNAPLEN_DEFAULT
#define CONFIG_LWIP_TCPDUMP_SNAPLEN_DEFAULT 128
#endif

static tcpdump_simple_rule_t g_tcpdump_rule = {
	.enabled = 0,
	.dir = TCPDUMP_DIR_BOTH,
	.proto = TCPDUMP_PROTO_ALL,
	.port = 0,
	.snaplen = CONFIG_LWIP_TCPDUMP_SNAPLEN_DEFAULT,
	.match_count = 0,
};

static u16_t read_be16(const u8_t *p)
{
	return (u16_t)(((u16_t)p[0] << 8) | p[1]);
}

static const char *proto_name(u8_t proto)
{
	switch (proto) {
	case TCPDUMP_PROTO_ARP:
		return "ARP";
	case TCPDUMP_PROTO_IP:
		return "IP";
	case TCPDUMP_PROTO_TCP:
		return "TCP";
	case TCPDUMP_PROTO_UDP:
		return "UDP";
	case TCPDUMP_PROTO_ICMP:
		return "ICMP";
	default:
		return "ALL";
	}
}

static int packet_match(const u8_t *buf, u16_t len, const tcpdump_simple_rule_t *rule,
			u8_t *out_l4_proto, u16_t *out_sport, u16_t *out_dport)
{
	u16_t eth_type;
	u8_t ip_proto = 0;

	*out_l4_proto = 0;
	*out_sport = 0;
	*out_dport = 0;

	if (len < 14) {
		return 0;
	}
	eth_type = read_be16(&buf[12]);

	if (rule->proto == TCPDUMP_PROTO_ARP) {
		return eth_type == 0x0806;
	}

	if (eth_type != 0x0800) {
		/* Only IPv4 parsing for now. */
		return (rule->proto == TCPDUMP_PROTO_ALL) ? 1 : 0;
	}

	if (len < (14 + 20)) {
		return 0;
	}

	{
		const u8_t *iph = &buf[14];
		u8_t ihl = (u8_t)((iph[0] & 0x0F) * 4);
		u16_t l4_off;
		if (ihl < 20 || len < (14 + ihl)) {
			return 0;
		}
		ip_proto = iph[9];
		*out_l4_proto = ip_proto;
		l4_off = (u16_t)(14 + ihl);

		if ((ip_proto == IP_PROTO_TCP || ip_proto == IP_PROTO_UDP) &&
		    (len >= (u16_t)(l4_off + 4))) {
			*out_sport = read_be16(&buf[l4_off]);
			*out_dport = read_be16(&buf[l4_off + 2]);
		}
	}

	switch (rule->proto) {
	case TCPDUMP_PROTO_ALL:
		break;
	case TCPDUMP_PROTO_IP:
		break;
	case TCPDUMP_PROTO_TCP:
		if (ip_proto != IP_PROTO_TCP)
			return 0;
		break;
	case TCPDUMP_PROTO_UDP:
		if (ip_proto != IP_PROTO_UDP)
			return 0;
		break;
	case TCPDUMP_PROTO_ICMP:
		if (ip_proto != IP_PROTO_ICMP)
			return 0;
		break;
	default:
		break;
	}

	if (rule->port != 0) {
		if (!(ip_proto == IP_PROTO_TCP || ip_proto == IP_PROTO_UDP)) {
			return 0;
		}
		if (!((*out_sport == rule->port) || (*out_dport == rule->port))) {
			return 0;
		}
	}

	return 1;
}

static void print_hex_dump(const u8_t *buf, u16_t len)
{
	u16_t i;
	for (i = 0; i < len; i++) {
		if ((i % 16) == 0) {
			printf("    %04u: ", i);
		}
		printf("%02X ", buf[i]);
		if ((i % 16) == 15 || i == (u16_t)(len - 1)) {
			printf("\r\n");
		}
	}
}

void tcpdump_simple_capture(struct netif *netif, struct pbuf *p, u8_t is_tx)
{
	tcpdump_simple_rule_t rule;
	u8_t l4_proto;
	u16_t sport, dport;
	u16_t cap_len;
	u8_t buf[512];
	u16_t total_len;
	u8_t *iph;
	char src_ip[20] = "--";
	char dst_ip[20] = "--";

	if (p == NULL || netif == NULL) {
		return;
	}

	rule = g_tcpdump_rule;
	if (!rule.enabled) {
		return;
	}
	if ((rule.dir == TCPDUMP_DIR_RX && is_tx) ||
	    (rule.dir == TCPDUMP_DIR_TX && !is_tx)) {
		return;
	}

	total_len = p->tot_len;
	cap_len = total_len;
	if (cap_len > rule.snaplen) {
		cap_len = rule.snaplen;
	}
	if (cap_len > sizeof(buf)) {
		cap_len = sizeof(buf);
	}
	if (cap_len == 0) {
		return;
	}

	pbuf_copy_partial(p, buf, cap_len, 0);
	if (!packet_match(buf, cap_len, &rule, &l4_proto, &sport, &dport)) {
		return;
	}

	/* Best-effort IPv4 address extraction for readable logs. */
	if (cap_len >= 34 && read_be16(&buf[12]) == 0x0800) {
		iph = &buf[14];
		snprintf(src_ip, sizeof(src_ip), "%u.%u.%u.%u",
			 iph[12], iph[13], iph[14], iph[15]);
		snprintf(dst_ip, sizeof(dst_ip), "%u.%u.%u.%u",
			 iph[16], iph[17], iph[18], iph[19]);
	}

	g_tcpdump_rule.match_count++;
	printf("[tcpdump] %s %c%c%d len=%u cap=%u filter=%s",
	       is_tx ? "TX" : "RX",
	       netif->name[0], netif->name[1], netif->num,
	       (unsigned)total_len, (unsigned)cap_len, proto_name(rule.proto));
	if (l4_proto == IP_PROTO_TCP || l4_proto == IP_PROTO_UDP) {
		printf(" %s:%u -> %s:%u",
		       src_ip, (unsigned)sport, dst_ip, (unsigned)dport);
	} else if (read_be16(&buf[12]) == 0x0800) {
		printf(" %s -> %s", src_ip, dst_ip);
	}
	printf("\r\n");
	print_hex_dump(buf, cap_len);
}

void tcpdump_simple_set_rule(const tcpdump_simple_rule_t *rule)
{
	if (rule == NULL) {
		return;
	}
	g_tcpdump_rule = *rule;
	if (g_tcpdump_rule.snaplen < 32) {
		g_tcpdump_rule.snaplen = 32;
	}
	if (g_tcpdump_rule.snaplen > 512) {
		g_tcpdump_rule.snaplen = 512;
	}
}

void tcpdump_simple_get_rule(tcpdump_simple_rule_t *rule)
{
	if (rule == NULL) {
		return;
	}
	*rule = g_tcpdump_rule;
}

void tcpdump_simple_stop(void)
{
	g_tcpdump_rule.enabled = 0;
}

#endif /* CONFIG_LWIP_TCPDUMP_SIMPLE */
