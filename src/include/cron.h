#ifndef __CRON_H
#define __CRON_H

#include <stdint.h>

#define CRON_MAX_JOBS 4

/* Cron Job Actions */
enum {
	CRON_ACTION_REBOOT = 0,
	CRON_ACTION_RESTART_NET,
	CRON_ACTION_NTP_SYNC,
	/* Future expansions */
};

/* Cron Job Type */
enum {
	CRON_TYPE_ONCE = 0,
	CRON_TYPE_DAILY,
	CRON_TYPE_WEEKLY,
	CRON_TYPE_MONTHLY,
	CRON_TYPE_HOURLY,
	CRON_TYPE_MINUTELY,
};

typedef struct {
	uint8_t id;
	uint8_t enabled;
	uint8_t type;
	uint8_t hour; // 0-23
	uint8_t minute; // 0-59
	uint8_t wday; // 0-6 (Sun-Sat), 0xFF=Everyday
	uint8_t mday; // 1-31 (For Monthly)
	uint8_t action; // CRON_ACTION_*
} cron_job_t;

void cron_init(void);

// Core API
int cron_add(cron_job_t *job);
int cron_del(uint8_t id);
int cron_set(uint8_t id, cron_job_t *job);
int cron_get(uint8_t id, cron_job_t *job);
int cron_list(void (*cb)(cron_job_t *job));
int cron_save(void);
int cron_load(void);

// Internal usage
void cron_execute(cron_job_t *job);

#endif /* __CRON_H */
