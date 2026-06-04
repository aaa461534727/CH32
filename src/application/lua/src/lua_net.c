
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include <string.h>
#include <stdlib.h>

#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include "lwip/inet.h"

/*
 * Network Library for Lua on OrayOS-Tiny
 * Bindings for LwIP BSD Sockets
 */

/* Helper to get socket from user data or argument */
static int get_socket(lua_State *L, int index)
{
	if (lua_isinteger(L, index)) {
		return (int)lua_tointeger(L, index);
	}
	return -1;
}

static int check_socket(lua_State *L, int index)
{
	int sock = get_socket(L, index);
	if (sock < 0) {
		luaL_error(L, "Invalid socket descriptor");
	}
	return sock;
}

/* net.create(param) - Create a TCP socket */
/* Added param checking for eventual UDP support */
static int l_net_create(lua_State *L)
{
	int type = SOCK_STREAM;
	if (lua_gettop(L) > 0) {
		/* Optional type argument */
		const char *t = lua_tostring(L, 1);
		if (t && t[0] == 'u')
			type = SOCK_DGRAM; /* simple check */
	}

	int sock = socket(AF_INET, type, 0);
	if (sock < 0) {
		lua_pushnil(L);
		lua_pushstring(L, "Failed to create socket");
		return 2;
	}
	lua_pushinteger(L, sock);
	return 1;
}

/* net.connect(sock, ip, port) */
static int l_net_connect(lua_State *L)
{
	int sock = check_socket(L, 1);
	const char *ip = luaL_checkstring(L, 2);
	int port = (int)luaL_checkinteger(L, 3);

	struct sockaddr_in addr;
	memset(&addr, 0, sizeof(addr));
	addr.sin_family = AF_INET;
	addr.sin_port = htons(port);

	if (inet_pton(AF_INET, ip, &addr.sin_addr) <= 0) {
		/* Try DNS resolution if inet_pton fails? For now simple IP */
		/* Optional: insert gethostbyname here */
		lua_pushboolean(L, 0);
		lua_pushstring(L, "Invalid IP address");
		return 2;
	}

	if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
		lua_pushboolean(L, 0);
		lua_pushstring(L, "Connect failed");
		return 2;
	}

	lua_pushboolean(L, 1);
	return 1;
}

/* net.send(sock, data) */
static int l_net_send(lua_State *L)
{
	int sock = check_socket(L, 1);
	size_t len;
	const char *data = luaL_checklstring(L, 2, &len);

	int sent = send(sock, data, len, 0);
	if (sent < 0) {
		lua_pushnil(L);
		lua_pushstring(L, "Send failed");
		return 2;
	}
	lua_pushinteger(L, sent);
	return 1;
}

/* net.recv(sock, [len]) */
static int l_net_recv(lua_State *L)
{
	int sock = check_socket(L, 1);
	int len = 1024; /* Default read size */
	if (lua_gettop(L) >= 2) {
		len = (int)luaL_checkinteger(L, 2);
	}

	// Safety check
	if (len <= 0)
		len = 1;
	if (len > 4096)
		len = 4096;

	char *buffer = (char *)malloc(len);
	if (!buffer) {
		luaL_error(L, "Out of memory");
		return 0;
	}

	int received = recv(sock, buffer, len, 0);
	if (received < 0) {
		free(buffer);
		lua_pushnil(L);
		lua_pushstring(L, "Recv failed");
		return 2;
	} else if (received == 0) {
		free(buffer);
		lua_pushnil(L);
		lua_pushstring(L, "Connection closed");
		return 2;
	}

	lua_pushlstring(L, buffer, received);
	free(buffer);
	return 1;
}

/* net.close(sock) */
static int l_net_close(lua_State *L)
{
	int sock = check_socket(L, 1);
	close(sock);
	lua_pushboolean(L, 1);
	return 1;
}

#if LWIP_DNS
/* net.resolve(hostname) -> ip_string */
static int l_net_resolve(lua_State *L)
{
	const char *hostname = luaL_checkstring(L, 1);
	ip_addr_t addr;

	/* Using LwIP DNS (blocking for simplicity in this demo, though non-blocking is preferred) */
	/* Note: netconn_gethostbyname is high level, but we are in socket land. */
	/* gethostbyname is available if LWIP_DNS is on */

	struct hostent *h = gethostbyname(hostname);
	if (h && h->h_addr_list[0]) {
		char buf[16];
		/* Convert to string */
		/* Assuming IPv4 */
		unsigned char *ip = (unsigned char *)h->h_addr_list[0];
		snprintf(buf, sizeof(buf), "%d.%d.%d.%d", ip[0], ip[1], ip[2],
			 ip[3]);
		lua_pushstring(L, buf);
		return 1;
	}

	lua_pushnil(L);
	return 1;
}
#endif

static const struct luaL_Reg net_funcs[] = { { "create", l_net_create },
					     { "connect", l_net_connect },
					     { "send", l_net_send },
					     { "recv", l_net_recv },
					     { "close", l_net_close },
#if LWIP_DNS
					     { "resolve", l_net_resolve },
#endif
					     { NULL, NULL } };

int luaopen_net(lua_State *L)
{
	luaL_newlib(L, net_funcs);
	return 1;
}
