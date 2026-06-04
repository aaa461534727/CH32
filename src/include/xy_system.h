#ifndef XY_SYSTEM_H
#define XY_SYSTEM_H

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

#ifndef INFO_LOG
#define INFO_LOG 0
#endif
#ifndef WARN_LOG
#define WARN_LOG 1
#endif
#ifndef PLATFORM_AP
#define PLATFORM_AP 0
#endif

#ifndef osWaitForever
#define osWaitForever 0xFFFFFFFFU
#endif

typedef SemaphoreHandle_t osMutexId_t;
typedef QueueHandle_t osMessageQueueId_t;
typedef TaskHandle_t osThreadId_t;
typedef void (*osThreadFunc_t)(void *argument);

typedef struct {
    const char *name;
    uint32_t stack_size;
    UBaseType_t priority;
} osThreadAttr_t;

#ifndef osPriorityHigh
#define osPriorityHigh (tskIDLE_PRIORITY + 3U)
#endif

static inline TickType_t xy_os_ticks(uint32_t timeout)
{
    if (timeout == osWaitForever) {
        return portMAX_DELAY;
    }
    return pdMS_TO_TICKS(timeout);
}

static inline void *xy_malloc(size_t sz)
{
    return pvPortMalloc(sz);
}

static inline void xy_free(void *p)
{
    vPortFree(p);
}

static inline void xy_assert(int expr)
{
    configASSERT(expr);
}

static inline int xy_printf(int level, int module, int log_level, const char *fmt, ...)
{
    int ret;
    va_list ap;
    (void)level;
    (void)module;
    (void)log_level;
    va_start(ap, fmt);
    ret = vprintf(fmt, ap);
    va_end(ap);
    return ret;
}

static inline osMutexId_t osMutexNew(const void *attr)
{
    (void)attr;
    return xSemaphoreCreateMutex();
}

static inline int osMutexAcquire(osMutexId_t mutex_id, uint32_t timeout)
{
    return (xSemaphoreTake(mutex_id, xy_os_ticks(timeout)) == pdTRUE) ? 0 : -1;
}

static inline int osMutexRelease(osMutexId_t mutex_id)
{
    return (xSemaphoreGive(mutex_id) == pdTRUE) ? 0 : -1;
}

static inline osMessageQueueId_t osMessageQueueNew(uint32_t msg_count, uint32_t msg_size,
                                                   const void *attr)
{
    (void)attr;
    return xQueueCreate(msg_count, msg_size);
}

static inline int osMessageQueuePut(osMessageQueueId_t queue_id, const void *msg_ptr,
                                    uint8_t msg_prio, uint32_t timeout)
{
    (void)msg_prio;
    return (xQueueSend(queue_id, msg_ptr, xy_os_ticks(timeout)) == pdTRUE) ? 0 : -1;
}

static inline int osMessageQueueGet(osMessageQueueId_t queue_id, void *msg_ptr,
                                    uint8_t *msg_prio, uint32_t timeout)
{
    (void)msg_prio;
    return (xQueueReceive(queue_id, msg_ptr, xy_os_ticks(timeout)) == pdTRUE) ? 0 : -1;
}

static inline osThreadId_t osThreadNew(osThreadFunc_t func, void *argument,
                                       const osThreadAttr_t *attr)
{
    TaskHandle_t handle = NULL;
    const char *name = (attr && attr->name) ? attr->name : "xy_thread";
    UBaseType_t prio = (attr) ? attr->priority : (tskIDLE_PRIORITY + 1U);
    uint32_t stack_words = (attr && attr->stack_size) ?
        (attr->stack_size / sizeof(StackType_t)) : (1024U / sizeof(StackType_t));
    if (stack_words == 0) {
        stack_words = 256U;
    }
    if (xTaskCreate((TaskFunction_t)func, name, stack_words, argument, prio, &handle) != pdPASS) {
        return NULL;
    }
    return handle;
}

static inline void osThreadExit(void)
{
    vTaskDelete(NULL);
}

static inline uint32_t osKernelGetTickCount(void)
{
    return (uint32_t)xTaskGetTickCount();
}

#endif /* XY_SYSTEM_H */
