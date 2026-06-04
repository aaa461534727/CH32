#include "nvram_api.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Global KVDB Instance */
struct fdb_kvdb kvdb = { 0 };

extern void fdb_lock(fdb_db_t db);
extern void fdb_unlock(fdb_db_t db);

int nvram_init(void)
{
	fdb_err_t result;
	struct fdb_default_kv default_kv;

	default_kv.kvs = NULL;
	default_kv.num = 0;

	/* Use "fdb_kvdb1" partition defined in fdb_port.c */
	result = fdb_kvdb_init(&kvdb, "env", "fdb_kvdb1", &default_kv, NULL);

	if (result != FDB_NO_ERR) {
		return -1;
	}

	/* Register Lock/Unlock manually */
	fdb_kvdb_control(&kvdb, FDB_KVDB_CTRL_SET_LOCK, (void *)fdb_lock);
	fdb_kvdb_control(&kvdb, FDB_KVDB_CTRL_SET_UNLOCK, (void *)fdb_unlock);

	return 0;
}

void nvram_reset(void)
{
	fdb_kv_set_default(&kvdb);
}

int nvram_get(const char *key, void *value, size_t *len)
{
	struct fdb_blob blob;
	size_t read_len;

	/* Initialize blob info */
	fdb_blob_make(&blob, value, *len);

	read_len = fdb_kv_get_blob(&kvdb, key, &blob);

	if (read_len > 0) {
		*len = read_len;
		return 0;
	}
	return -1;
}

int nvram_set(const char *key, const void *value, size_t len)
{
	struct fdb_blob blob;
	fdb_err_t result;

	fdb_blob_make(&blob, (void *)value, len);

	result = fdb_kv_set_blob(&kvdb, key, &blob);
	return (result == FDB_NO_ERR) ? 0 : -1;
}

int nvram_set_int(const char *key, int val)
{
	char buf[16];
	snprintf(buf, sizeof(buf), "%d", val);
	return fdb_kv_set(&kvdb, key, buf) == FDB_NO_ERR ? 0 : -1;
}

int nvram_get_int(const char *key, int default_val)
{
	char *val_str = fdb_kv_get(&kvdb, key);
	if (val_str) {
		return atoi(val_str);
	}
	return default_val;
}

int nvram_get_string(const char *key, char *out_buf, int max_len,
		     const char *default_val)
{
	char *val_str = fdb_kv_get(&kvdb, key);
	if (val_str) {
		strncpy(out_buf, val_str, max_len);
		out_buf[max_len - 1] = '\0';
		return 0; /* Found */
	}
	if (default_val) {
		strncpy(out_buf, default_val, max_len);
		out_buf[max_len - 1] = '\0';
	}
	return -1; /* Used Default */
}

int nvram_set_string(const char *key, const char *val)
{
	if (val == NULL)
		return -1;
	return fdb_kv_set(&kvdb, key, val) == FDB_NO_ERR ? 0 : -1;
}
