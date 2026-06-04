# src/FreeRTOS/Makefile - FreeRTOS kernel (zero-wait)

FREERTOS_ROOT = src/FreeRTOS

obj-zw-y += $(FREERTOS_ROOT)/croutine.o
obj-zw-y += $(FREERTOS_ROOT)/event_groups.o
obj-zw-y += $(FREERTOS_ROOT)/list.o
obj-zw-y += $(FREERTOS_ROOT)/queue.o
obj-zw-y += $(FREERTOS_ROOT)/stream_buffer.o
obj-zw-y += $(FREERTOS_ROOT)/tasks.o
obj-zw-y += $(FREERTOS_ROOT)/timers.o
obj-zw-y += $(FREERTOS_ROOT)/portable/GCC/RISC-V-WCH/port.o
obj-zw-y += $(FREERTOS_ROOT)/portable/MemMang/heap_4.o

# Assembly source
asm-y += $(FREERTOS_ROOT)/portable/GCC/RISC-V-WCH/portASM.S

# Includes
INCLUDES += -I$(FREERTOS_ROOT)/include \
            -I$(FREERTOS_ROOT)/portable/GCC/RISC-V-WCH \
            -I$(FREERTOS_ROOT)/portable/GCC/RISC-V-WCH/chip_specific_extensions/RV32I_PFIC_no_extensions
