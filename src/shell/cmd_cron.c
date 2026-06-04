#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cron.h"

static void cron_list_cb(cron_job_t *job)
{
	if (job->enabled) {
		printf("[%d] %s %02d:%02d ", job->id,
		       (job->type == 1) ? "Daily" :
		       (job->type == 2) ? "Weekly" :
		       (job->type == 3) ? "Monthly" :
		       (job->type == 4) ? "Hourly" :
		       (job->type == 5) ? "Minutely" :
					  "Once",
		       job->hour, job->minute);

		if (job->type == 2)
			printf("WDay:%d ", job->wday);
		if (job->type == 3)
			printf("MDay:%d ", job->mday);

		printf("Action: %s\r\n",
		       (job->action == CRON_ACTION_REBOOT)	? "Reboot" :
		       (job->action == CRON_ACTION_RESTART_NET) ? "NetRestart" :
								  "NTPSync");
	}
}

int cmd_cron(int argc, char *argv[])
{
	if (argc < 2) {
		printf("Usage:\r\n");
		printf("  cron list\r\n");
		printf("  cron add <type> <h> <m> <wday> <mday> <action>\r\n");
		printf("       type: 0=Once, 1=Daily, 2=Weekly, 3=Monthly, 4=Hourly, 5=Minutely\r\n");
		printf("       action: 0=Reboot, 1=NetRestart, 2=NTPSync\r\n");
		printf("  cron del <id>\r\n");
		return 0;
	}

	if (strcmp(argv[1], "list") == 0) {
		cron_list(cron_list_cb);
	} else if (strcmp(argv[1], "add") == 0) {
		if (argc < 8) {
			printf("Error: Missing args\r\n");
			return -1;
		}
		cron_job_t job;
		job.type = atoi(argv[2]);
		job.hour = atoi(argv[3]);
		job.minute = atoi(argv[4]);
		job.wday = atoi(argv[5]);
		job.mday = atoi(argv[6]);
		job.action = atoi(argv[7]);
		job.enabled = 1;

		/* Find free ID */
		int id = -1;
		for (int i = 0; i < CRON_MAX_JOBS; i++) {
			cron_job_t temp;
			cron_get(i, &temp);
			if (!temp.enabled) {
				id = i;
				break;
			}
		}
		if (id < 0) {
			printf("Error: Table full (Max %d)\r\n", CRON_MAX_JOBS);
			return -1;
		}
		job.id = id;
		cron_add(&job);
		printf("Cron Job %d added\r\n", id);

	} else if (strcmp(argv[1], "del") == 0) {
		if (argc < 3) {
			printf("Error: Missing ID\r\n");
			return -1;
		}
		int id = atoi(argv[2]);
		cron_del(id);
		printf("Cron Job %d deleted\r\n", id);
	} else {
		printf("Unknown command: %s\r\n", argv[1]);
	}

	return 0;
}
