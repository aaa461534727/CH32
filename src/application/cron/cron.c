#include "cron.h"
#include "nvram_api.h"
#include "rtc.h"
#include "FreeRTOS.h"
#include "task.h"
#include "debug.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ch32v30x.h"

extern void ntp_sync_now(void);

static cron_job_t g_cron_jobs[CRON_MAX_JOBS];
static uint8_t g_cron_initialized = 0;

/* Helper to convert timestamp to tm struct with timezone */
static void time_to_tm(uint32_t t, struct tm *tm)
{
	int tz = nvram_get_int("timezone", 8); /* Default UTC+8 */
	time_t time_val = (time_t)t + tz * 3600;
	struct tm *tmp = gmtime(&time_val);
	if (tmp)
		*tm = *tmp;
}

void cron_task(void *pvParameters);

void cron_init(void)
{
	if (g_cron_initialized)
		return;

	memset(g_cron_jobs, 0, sizeof(g_cron_jobs));

	cron_load();

	xTaskCreate(cron_task, "cron", 1024, NULL, 2, NULL);

	g_cron_initialized = 1;
	// printf("[CRON] Initialized\r\n");
}

int cron_add(cron_job_t *job)
{
	if (job->id >= CRON_MAX_JOBS)
		return -1;
	g_cron_jobs[job->id] = *job;
	return cron_save();
}

int cron_del(uint8_t id)
{
	if (id >= CRON_MAX_JOBS)
		return -1;
	g_cron_jobs[id].enabled = 0;
	return cron_save();
}

int cron_set(uint8_t id, cron_job_t *job)
{
	if (id >= CRON_MAX_JOBS)
		return -1;
	g_cron_jobs[id] = *job;
	return cron_save();
}

int cron_get(uint8_t id, cron_job_t *job)
{
	if (id >= CRON_MAX_JOBS)
		return -1;
	*job = g_cron_jobs[id];
	return 0;
}

int cron_list(void (*cb)(cron_job_t *job))
{
	for (int i = 0; i < CRON_MAX_JOBS; i++) {
		/* Return all slots, enabled or not, or just enabled? */
		/* Let's return all so UI knows slot status */
		cb(&g_cron_jobs[i]);
	}
	return 0;
}

int cron_save(void)
{
	char key[16];
	char val[64];
	for (int i = 0; i < CRON_MAX_JOBS; i++) {
		snprintf(key, sizeof(key), "cron_%d", i);
		if (g_cron_jobs[i].enabled) {
			snprintf(val, sizeof(val), "%d:%d:%d:%d:%d:%d:%d",
				 g_cron_jobs[i].enabled, g_cron_jobs[i].type,
				 g_cron_jobs[i].hour, g_cron_jobs[i].minute,
				 g_cron_jobs[i].wday, g_cron_jobs[i].mday,
				 g_cron_jobs[i].action);
			nvram_set_string(key, val);
		} else {
			nvram_set_string(key, "");
		}
	}
	return 0;
}

int cron_load(void)
{
	char key[16];
	char val[64];
	int e, t, h, m, wd, md, act;

	for (int i = 0; i < CRON_MAX_JOBS; i++) {
		snprintf(key, sizeof(key), "cron_%d", i);
		g_cron_jobs[i].id = i; /* Ensure ID is set */

		if (nvram_get_string(key, val, sizeof(val), NULL) == 0) {
			if (sscanf(val, "%d:%d:%d:%d:%d:%d:%d", &e, &t, &h, &m,
				   &wd, &md, &act) == 7) {
				g_cron_jobs[i].enabled = e;
				g_cron_jobs[i].type = t;
				g_cron_jobs[i].hour = h;
				g_cron_jobs[i].minute = m;
				g_cron_jobs[i].wday = wd;
				g_cron_jobs[i].mday = md;
				g_cron_jobs[i].action = act;
			} else {
				g_cron_jobs[i].enabled = 0;
			}
		} else {
			g_cron_jobs[i].enabled = 0;
		}
	}
	return 0;
}

void cron_execute(cron_job_t *job)
{
	// printf("[CRON] Executing Job %d (Action %d)\r\n", job->id, job->action);
	switch (job->action) {
	case CRON_ACTION_REBOOT:
		// printf("[CRON] System Rebooting...\r\n");
		vTaskDelay(100);
		NVIC_SystemReset();
		break;
	case CRON_ACTION_RESTART_NET:
		// printf("[CRON] Restarting Network...\r\n");
		/* Placeholder for network restart */
		break;
	case CRON_ACTION_NTP_SYNC:
		// printf("[CRON] Triggering NTP Sync...\r\n");
		ntp_sync_now();
		break;
	}
}

void cron_task(void *pvParameters)
{
	uint32_t last_min = 61; /* Force initial check fail/skip */

	/* Delay start to wait for time sync? */
	vTaskDelay(5000 / portTICK_PERIOD_MS);

	while (1) {
		/* Use rtc_get_time() which is defined in rtc.h */
		uint32_t now = rtc_get_time();

		if (now > 0) {
			struct tm tm = { 0 };
			time_to_tm(now, &tm);

			if (tm.tm_min != last_min) {
				last_min = tm.tm_min;

				// printf("[CRON] Tick %02d:%02d\r\n", tm.tm_hour, tm.tm_min);

				for (int i = 0; i < CRON_MAX_JOBS; i++) {
					cron_job_t *job = &g_cron_jobs[i];
					if (!job->enabled)
						continue;

					int match = 0;

					switch (job->type) {
					case CRON_TYPE_MINUTELY:
						match = 1;
						break;
					case CRON_TYPE_HOURLY:
						if (job->minute == tm.tm_min)
							match = 1;
						break;
					case CRON_TYPE_DAILY:
						if (job->minute == tm.tm_min &&
						    job->hour == tm.tm_hour)
							match = 1;
						break;
					case CRON_TYPE_WEEKLY:
						if (job->minute == tm.tm_min &&
						    job->hour == tm.tm_hour &&
						    (job->wday == tm.tm_wday ||
						     job->wday == 255))
							match = 1;
						break;
					case CRON_TYPE_MONTHLY:
						if (job->minute == tm.tm_min &&
						    job->hour == tm.tm_hour &&
						    job->mday == tm.tm_mday)
							match = 1;
						break;
					case CRON_TYPE_ONCE:
						// TODO: Handle One-shot removal logic if needed
						if (job->minute == tm.tm_min &&
						    job->hour == tm.tm_hour)
							match = 1;
						break;
					}

					if (match) {
						cron_execute(job);
					}
				}
			}
		}
		vTaskDelay(5000 / portTICK_PERIOD_MS); /* Check every 5s */
	}
}
