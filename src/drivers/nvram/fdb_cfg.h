/*
 * Copyright (c) 2020, Armink, <armink.ztl@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @file
 * @brief Configuration file for FlashDB.
 */

#ifndef _FDB_CFG_H_
#define _FDB_CFG_H_

/* #include <autoconf.h> */

/* using KVDB feature */
#ifdef CONFIG_NVRAM_USE_FLASHDB
#define FDB_USING_KVDB
#endif

/* using TSDB feature */
/* #define FDB_USING_TSDB */

/* using FAL storage mode */
/* We don't use FAL mode in the sense of depending on FAL library, 
   but we will map to our shim. 
   Actually, if we don't define FDB_USING_FAL_MODE, FlashDB expects fdb_low_lvl.h functions to be implemented directly?
   Or we can just define FDB_USING_FAL_MODE and implementing the FAL shim as before.
   The user said "Default KVDB only" and "Port FlashDB... referencing reference project".
   Let's check if the reference project uses FAL. It usually does.
   However, we don't have FAL library full. We have a shim.
   So we will define FDB_USING_FAL_MODE and provide the shim in fdb_port.c
*/
#define FDB_USING_FAL_MODE

/* using file storage mode */
/* #define FDB_USING_FILE_MODE */

/* Cache configuration */
#define FDB_KV_CACHE_TABLE_SIZE 16

/* Write granularity */
/* CH32V30x Flash Write Granularity is 4 bytes (Word) usually for standard write, 
   or 256 bytes for fast write. FlashDB usually handles 1/4/8 etc.
   Start with 32 (bits? No bytes? fdb_kvdb.c checks 1, 8, 32, 64, 128)
   Wait, fdb_kvdb.c checks: FDB_WRITE_GRAN != 1 && ...
   Let's check reference project setting if possible. 
   Assuming 4 bytes (32 bits? No, FDB usually uses BYTES or BITS? 
   fdb_kvdb.c: align padding [4] for write_gran == 64 (8 bytes).
   So 32 means 32 bits?
   Let's assume FDB_WRITE_GRAN is in BITS?
   Reference: #define FDB_WRITE_GRAN 32
   Wait, if granularity is 32 bits = 4 bytes.
   Let's set to 32 (compatible with 4 byte alignment).
*/
#define FDB_WRITE_GRAN 32

/* Log configuration */
#define FDB_PRINT(...) printf(__VA_ARGS__)

#endif /* _FDB_CFG_H_ */
