/*
 * Lua Shell Command for OrayOS-Tiny
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "shell.h"
#include "console.h"

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#define LUA_PROMPT "> "
#define LUA_PROMPT2 ">> "
#define LUA_MAX_INPUT 256

/* Simple error reporter */
static void report(lua_State *L, int status)
{
	if (status != LUA_OK) {
		const char *msg = lua_tostring(L, -1);
		printf("Error: %s\r\n", msg);
		lua_pop(L, 1);
	}
}

/* Simple read-line implementation */
static int lua_readline(const char *prompt, char *buffer, int max_len)
{
	int pos = 0;
	int c;

	printf("%s", prompt);
	fflush(stdout);

	while (1) {
		c = console_getc();
		if (c == -1) {
			vTaskDelay(10);
			continue;
		}

		/* Handle Enter */
		if (c == '\r' || c == '\n') {
			printf("\r\n");
			buffer[pos] = 0;
			return 1; /* Line read */
		}

		/* Handle Backspace */
		if (c == 0x08 || c == 0x7F) {
			if (pos > 0) {
				pos--;
				printf("\b \b");
				fflush(stdout);
			}
			continue;
		}

		/* Handle Normal Chars */
		if (c >= ' ' && c <= '~') {
			if (pos < max_len - 1) {
				buffer[pos++] = (char)c;
				printf("%c", c);
				fflush(stdout);
			}
		}
	}
}

struct lua_output_ctx {
	char *buf;
	size_t size;
	size_t pos;
};

/* Custom print function for Web */
static int web_print(lua_State *L)
{
	int n = lua_gettop(L); /* number of arguments */
	int i;
	struct lua_output_ctx *ctx =
		(struct lua_output_ctx *)lua_touserdata(L, lua_upvalueindex(1));

	lua_getglobal(L, "tostring");
	for (i = 1; i <= n; i++) {
		const char *s;
		size_t l;
		lua_pushvalue(L, -1); /* function to be called */
		lua_pushvalue(L, i); /* value to print */
		lua_call(L, 1, 1);
		s = lua_tolstring(L, -1, &l); /* get result */
		if (s == NULL)
			return luaL_error(
				L,
				"'tostring' must return a string to 'print'");
		if (i > 1) {
			if (ctx->pos < ctx->size - 1)
				ctx->buf[ctx->pos++] = '\t';
		}
		if (ctx->pos + l < ctx->size - 1) {
			memcpy(ctx->buf + ctx->pos, s, l);
			ctx->pos += l;
		}
		lua_pop(L, 1); /* pop result */
	}
	if (ctx->pos < ctx->size - 1)
		ctx->buf[ctx->pos++] = '\n';
	ctx->buf[ctx->pos] = '\0';
	return 0;
}

int lua_run_string(const char *code, char *out_buf, size_t buf_len)
{
	lua_State *L = luaL_newstate();
	if (L == NULL)
		return -1;

	luaL_openlibs(L);

	/* Override print if buffer provided */
	if (out_buf && buf_len > 0) {
		struct lua_output_ctx ctx;
		ctx.buf = out_buf;
		ctx.size = buf_len;
		ctx.pos = 0;
		memset(out_buf, 0, buf_len);

		/* Push context as upvalue */
		lua_pushlightuserdata(L, &ctx);
		lua_pushcclosure(L, web_print, 1);
		lua_setglobal(L, "print");
	}

	int status = luaL_dostring(L, code);
	if (status != LUA_OK) {
		const char *msg = lua_tostring(L, -1);
		if (out_buf && buf_len > 0) {
			snprintf(out_buf + strlen(out_buf),
				 buf_len - strlen(out_buf), "Error: %s", msg);
		} else {
			printf("Lua Error: %s\r\n", msg);
		}
		lua_pop(L, 1);
	}

	lua_close(L);
	return status;
}

int cmd_lua(int argc, char **argv)
{
	int status;
	lua_State *L;

	if (argc > 1) {
		/* Execute one-liner via new helper (std output) */
		char code[256] = { 0 };
		for (int i = 1; i < argc; i++) {
			strncat(code, argv[i], sizeof(code) - strlen(code) - 1);
			strncat(code, " ", sizeof(code) - strlen(code) - 1);
		}
		/* Pass NULL to use standard stdout (not captured) 
		   Wait, lua_run_string implementation above only overrides print if buffer is provided.
		   If buffer is NULL, it uses standard print? No, standard print is loaded by openlibs.
		   So passing NULL buffer means standard print behavior (console). */
		return lua_run_string(code, NULL, 0);

	} else {
		printf("Starting Lua REPL...\r\n");
		L = luaL_newstate();
		if (L == NULL) {
			printf("Error: Cannot create Lua state (no memory)\r\n");
			return 0;
		}

		/* Load standard libraries */
		luaL_openlibs(L);

		/* Interactive REPL */
		char buffer[LUA_MAX_INPUT];

		printf("Lua 5.4.6 REPL on OrayOS-Tiny\r\n");
		printf("Type 'exit' or Ctrl+C to quit\r\n");

		while (1) {
			if (lua_readline(LUA_PROMPT, buffer, sizeof(buffer))) {
				if (strcmp(buffer, "exit") == 0)
					break;

				status = luaL_dostring(L, buffer);
				report(L, status);
			}
		}
		lua_close(L);
	}

	printf("Lua closed.\r\n");
	return 0;
}
