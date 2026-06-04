/* SPDX-License-Identifier: Apache-2.0 */
/*
 * WireGuard Demo
 *
 * CAUTION: This file contains HARDCODED KEYS for demonstration purposes.
 * DO NOT USE IN PRODUCTION.
 */

#include "wireguard_cli.h"
#include "wireguard.h"
#include "wireguardif.h"
#include "lwip/netif.h"
#include "lwip/ip_addr.h"
#include <stdio.h>
#include "nvram_api.h"
#include <string.h>
#include <stdlib.h>

#define WG_DEMO_PORT 51820
#define WG_DEMO_PEER_IP "10.10.0.1"
#define WG_DEMO_LOCAL_IP "10.10.0.2"
#define WG_DEMO_ENDPOINT_IP "192.168.1.100" // Peer external IP
#define WG_DEMO_ENDPOINT_PORT 51820

static struct netif wg_netif;
static struct wireguardif_init_data wg_interface;

static int parse_ipv4_with_cidr(const char *input, ip_addr_t *ip,
				ip_addr_t *mask, int default_prefix)
{
	char buf[64];
	char *slash;
	int prefix = default_prefix;
	uint32_t m;
	ip4_addr_t m4;

	if (!input || !*input) {
		return 0;
	}

	strncpy(buf, input, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = '\0';

	slash = strchr(buf, '/');
	if (slash) {
		char *endptr = NULL;
		long p;

		*slash = '\0';
		p = strtol(slash + 1, &endptr, 10);
		if (endptr == (slash + 1) || *endptr != '\0' || p < 0 || p > 32) {
			return 0;
		}
		prefix = (int)p;
	}

	if (!ipaddr_aton(buf, ip)) {
		return 0;
	}

	if (prefix == 0) {
		m = 0;
	} else {
		m = 0xFFFFFFFFu << (32 - prefix);
	}

	IP4_ADDR(&m4, (m >> 24) & 0xFF, (m >> 16) & 0xFF, (m >> 8) & 0xFF,
		 m & 0xFF);
	ip_addr_copy_from_ip4(*mask, m4);

	return 1;
}

static int parse_endpoint_ip_port(const char *input, int fallback_port,
				  ip4_addr_t *ip, int *port)
{
	char buf[80];
	char *colon;
	long p = fallback_port;
	char *endptr = NULL;
	ip_addr_t tmp_ip;

	if (!input || !*input) {
		return 0;
	}

	strncpy(buf, input, sizeof(buf) - 1);
	buf[sizeof(buf) - 1] = '\0';

	colon = strrchr(buf, ':');
	if (colon) {
		*colon = '\0';
		p = strtol(colon + 1, &endptr, 10);
		if (endptr == (colon + 1) || *endptr != '\0' || p <= 0 ||
		    p > 65535) {
			return 0;
		}
	}

	if (!ipaddr_aton(buf, &tmp_ip)) {
		return 0;
	}

	ip4_addr_copy(*ip, *ip_2_ip4(&tmp_ip));
	*port = (int)p;
	return 1;
}

static void first_allowed_cidr(const char *src, char *dst, size_t dst_len)
{
	size_t i = 0;

	if (dst_len == 0) {
		return;
	}

	while (*src == ' ' || *src == '\t') {
		src++;
	}

	while (*src && *src != ',' && i < dst_len - 1) {
		dst[i++] = *src++;
	}
	dst[i] = '\0';
}

void wireguard_cli_init(void)
{
	int enable = nvram_get_int("vpn_enable", 0);
	if (!enable) {
		printf("[WireGuard] Disabled in NVRAM\r\n");
		return;
	}

	ip_addr_t ipaddr, netmask, gateway;
	err_t err;

	printf("[WireGuard] Starting VPN...\r\n");

	/* Get Config from NVRAM */
	char ip_str[32] = { 0 };
	char priv_key[64] = { 0 };
	char pub_key[64] = { 0 };
	char psk_key[64] = { 0 };
	char endpoint[64] = { 0 };
	char allowed[64] = { 0 };
	char allowed_first[64] = { 0 };
	ip4_addr_t endpoint_ip;
	int endpoint_port = nvram_get_int("vpn_port", WG_DEMO_ENDPOINT_PORT);
	int listen_port = nvram_get_int("vpn_listen_port", WG_DEMO_PORT);
	int keepalive = nvram_get_int("vpn_keepalive", 25);

	nvram_get_string("vpn_ip", ip_str, sizeof(ip_str), "10.10.0.2/24");
	nvram_get_string("vpn_privkey", priv_key, sizeof(priv_key), "");
	nvram_get_string("vpn_peer_pub", pub_key, sizeof(pub_key), "");
	nvram_get_string("vpn_preshared_key", psk_key, sizeof(psk_key), "");
	nvram_get_string("vpn_endpoint", endpoint, sizeof(endpoint), "");
	nvram_get_string("vpn_allowed_ips", allowed, sizeof(allowed),
			 "0.0.0.0/0");
	first_allowed_cidr(allowed, allowed_first, sizeof(allowed_first));

	if (strlen(priv_key) == 0 || strlen(pub_key) == 0) {
		printf("[WireGuard] Missing keys, aborting.\r\n");
		return;
	}

	/* Initialize WireGuard interface structure */
	/* Note: Keys must be persistent or copied. WireGuard interface likely keeps pointer.
       Ideally we should have static buffers if this function returns. 
       Since private_key and peer_public_key were static const char*, we need static buffers here too.
    */
	static char s_priv_key[64];
	static char s_pub_key[64];
	static char s_psk_key[64];
	strncpy(s_priv_key, priv_key, 64);
	strncpy(s_pub_key, pub_key, 64);
	s_priv_key[sizeof(s_priv_key) - 1] = '\0';
	s_pub_key[sizeof(s_pub_key) - 1] = '\0';
	strncpy(s_psk_key, psk_key, sizeof(s_psk_key));
	s_psk_key[sizeof(s_psk_key) - 1] = '\0';

	wg_interface.private_key = s_priv_key;
	wg_interface.listen_port = listen_port;
	wg_interface.bind_netif = NULL; /* Bind to all interfaces */

	/* Set up IP for the VPN interface */
	if (!parse_ipv4_with_cidr(ip_str, &ipaddr, &netmask, 24)) {
		printf("[WireGuard] Invalid vpn_ip: %s\r\n", ip_str);
		return;
	}
	ip4_addr_set_u32(&gateway, ipaddr_addr("0.0.0.0"));

	if (!parse_endpoint_ip_port(endpoint, endpoint_port, &endpoint_ip,
				    &endpoint_port)) {
		printf("[WireGuard] Invalid endpoint: %s\r\n", endpoint);
		return;
	}

	/* Add the network interface */
	if (netif_add(&wg_netif, &ipaddr, &netmask, &gateway, &wg_interface,
		      wireguardif_init, ip_input) == NULL) {
		printf("[WireGuard] netif_add failed\r\n");
		return;
	}

	/* Bring the interface up */
	netif_set_up(&wg_netif);

	/* Configure Peer */
	struct wireguardif_peer peer;
	uint8_t peer_index;

	wireguardif_peer_init(&peer);
	peer.public_key = s_pub_key;
	peer.preshared_key = strlen(s_psk_key) ? s_psk_key : NULL;
	if (!parse_ipv4_with_cidr(allowed_first, &peer.allowed_ip,
				  &peer.allowed_mask, 0)) {
		printf("[WireGuard] Invalid allowed_ips: %s\r\n", allowed);
		return;
	}
	ip4_addr_copy(peer.endpoint_ip, endpoint_ip);
	peer.endport_port = endpoint_port;
	peer.keep_alive = keepalive;

	/* Add peer */
	err = wireguardif_add_peer(&wg_netif, &peer, &peer_index);
	if (err != ERR_OK) {
		printf("[WireGuard] Add peer failed: %d\r\n", err);
		return;
	}

	/* Initiate connection */
	if ((peer_index != WIREGUARDIF_INVALID_INDEX) &&
	    !ip_addr_isany(&peer.endpoint_ip)) {
		printf("[WireGuard] Connecting peer=%d endpoint=%s:%d listen=%d "
		       "keepalive=%d allowed=%s psk=%s\r\n",
		       peer_index, ip4addr_ntoa(&endpoint_ip), endpoint_port,
		       listen_port, keepalive, allowed_first,
		       peer.preshared_key ? "set" : "none");
		wireguardif_connect(&wg_netif, peer_index);
	}
}
