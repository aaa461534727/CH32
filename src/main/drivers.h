#ifndef __DRIVERS_H
#define __DRIVERS_H

#ifdef CONFIG_DRIVER_USB
#include "usbd_core.h"
#endif

void drivers_init(void);

#endif /* __DRIVERS_H */
