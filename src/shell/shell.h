/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __SHELL_H
#define __SHELL_H

#include <stdint.h>

/* Shell command handler type */
typedef int (*shell_cmd_handler)(int argc, char **argv);

/* Shell command structure */
typedef struct {
  const char *cmd;
  const char *desc;
  shell_cmd_handler handler;
} shell_cmd_t;

/* Shell API */
void shell_init(void);
void shell_task(void *pvParameters);

/* Execute a shell command (for telnetd integration) */
int shell_execute(const char *cmdline);

/* Get command table (for telnetd help) */
const shell_cmd_t *shell_get_commands(void);

#endif /* __SHELL_H */
