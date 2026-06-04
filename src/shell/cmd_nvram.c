/* Shell Command Implementation */
/* Already written correctly, focusing on Makefile Fix */

#include <stdio.h>

#include <string.h>
#include <stdlib.h>
#include <stdbool.h>
#include <flashdb.h>
#include "shell.h"

extern void fdb_lock(fdb_db_t db);
extern void fdb_unlock(fdb_db_t db);

/* FlashDB KVDB Instance */
/* FlashDB KVDB Instance */
#include "nvram_api.h"

/* kvdb and nvram_init are now in nvram_api.c */

int cmd_nvram(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage: nvram [set|get|del|reset|show] [key] [value]\r\n");
		return 0;
	}

	/* Initialize if not ready? Assume initialized in main or do lazy init */
	if (!kvdb.parent.init_ok) {
		nvram_init();
	}

	if (strcmp(argv[1], "set") == 0) {
		if (argc < 4) {
			printf("Usage: nvram set [key] [value]\r\n");
			return 0;
		}
		fdb_err_t err = fdb_kv_set(&kvdb, argv[2], argv[3]);
		if (err == FDB_NO_ERR) {
			printf("Saved.\r\n");
		} else {
			printf("Fail: %d\r\n", err);
		}
	} else if (strcmp(argv[1], "get") == 0) {
		if (argc < 3) {
			printf("Usage: nvram get [key]\r\n");
			return 0;
		}
		char *val = fdb_kv_get(&kvdb, argv[2]);
		if (val) {
			printf("%s\r\n", val);
		} else {
			printf("(null)\r\n");
		}
	} else if (strcmp(argv[1], "del") == 0) {
		if (argc < 3) {
			printf("Usage: nvram del [key]\r\n");
			return 0;
		}
		fdb_err_t err = fdb_kv_del(&kvdb, argv[2]);
		if (err == FDB_NO_ERR) {
			printf("Deleted.\r\n");
		} else {
			printf("Fail: %d\r\n", err);
		}
	} else if (strcmp(argv[1], "reset") == 0) {
		nvram_reset();
		printf("NVRAM Reset.\r\n");
	} else if (strcmp(argv[1], "show") == 0) {
		fdb_kv_print(&kvdb);
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}

	return 0;
}

/* End of file */
