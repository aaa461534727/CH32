#ifndef __NVRAM_API_H
#define __NVRAM_API_H

#include "flashdb.h"
#include "defaults.h"

/* Global KVDB Instance */
extern struct fdb_kvdb kvdb;

/**
 * @brief Initialize NVRAM (FlashDB)
 * @return 0 on success, <0 on failure
 */
int nvram_init(void);

/**
 * @brief Reset NVRAM to default state
 */
void nvram_reset(void);

/**
 * @brief Get value from NVRAM
 * @param key Key name
 * @param value Buffer to store value
 * @param len Pointer to length (input: buffer size, output: read size)
 * @return 0 on success, <0 on failure
 */
int nvram_get(const char *key, void *value, size_t *len);

/**
 * @brief Set value in NVRAM
 * @param key Key name
 * @param value Pointer to data
 * @param len Length of data
 * @return 0 on success, <0 on failure
 */
int nvram_set(const char *key, const void *value, size_t len);

/* Helper functions for Basic Types (String-based KV) */
int nvram_get_int(const char *key, int default_val);
int nvram_set_int(const char *key, int val);
int nvram_get_string(const char *key, char *out_buf, int max_len,
		     const char *default_val);
int nvram_set_string(const char *key, const char *val);

#endif /* __NVRAM_API_H */
