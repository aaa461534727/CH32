# src/bsp/Makefile - Board Support Package (CH32V30x vendor code)

BSP_ROOT  = src/bsp
CORE_DIR  = $(BSP_ROOT)/Core
DEBUG_DIR = $(BSP_ROOT)/Debug
PERIPHERAL_DIR = $(BSP_ROOT)/Peripheral
STARTUP_DIR    = $(BSP_ROOT)/Startup

# Core & Debug — zero-wait (critical startup code)
obj-zw-y += $(CORE_DIR)/core_riscv.o
obj-zw-y += $(DEBUG_DIR)/debug.o

# Peripheral drivers — zero-wait (HAL, interrupt-driven)
obj-zw-$(CONFIG_DRIVER_ADC)    += $(PERIPHERAL_DIR)/src/ch32v30x_adc.o
obj-zw-$(CONFIG_DRIVER_RTC)    += $(PERIPHERAL_DIR)/src/ch32v30x_bkp.o
obj-zw-$(CONFIG_DRIVER_CAN)    += $(PERIPHERAL_DIR)/src/ch32v30x_can.o
obj-zw-$(CONFIG_MCU_HAS_HW_CRC) += $(PERIPHERAL_DIR)/src/ch32v30x_crc.o
obj-zw-$(CONFIG_DRIVER_DAC)    += $(PERIPHERAL_DIR)/src/ch32v30x_dac.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_dbgmcu.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_dma.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_exti.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_flash.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_gpio.o
obj-zw-$(CONFIG_DRIVER_I2C)    += $(PERIPHERAL_DIR)/src/ch32v30x_i2c.o
obj-zw-$(CONFIG_DRIVER_WDT)    += $(PERIPHERAL_DIR)/src/ch32v30x_iwdg.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_misc.o
obj-zw-$(CONFIG_DRIVER_OPA)    += $(PERIPHERAL_DIR)/src/ch32v30x_opa.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_pwr.o
obj-zw-y                       += $(PERIPHERAL_DIR)/src/ch32v30x_rcc.o
obj-zw-$(CONFIG_MCU_HAS_HW_RNG) += $(PERIPHERAL_DIR)/src/ch32v30x_rng.o
obj-zw-$(CONFIG_DRIVER_RTC)    += $(PERIPHERAL_DIR)/src/ch32v30x_rtc.o
obj-zw-$(CONFIG_DRIVER_SDIO)   += $(PERIPHERAL_DIR)/src/ch32v30x_sdio.o
obj-zw-$(CONFIG_DRIVER_SPI)    += $(PERIPHERAL_DIR)/src/ch32v30x_spi.o
obj-zw-$(CONFIG_DRIVER_PWM)    += $(PERIPHERAL_DIR)/src/ch32v30x_tim.o
obj-zw-$(CONFIG_DRIVER_UART)   += $(PERIPHERAL_DIR)/src/ch32v30x_usart.o
obj-zw-$(CONFIG_DRIVER_WWDG)   += $(PERIPHERAL_DIR)/src/ch32v30x_wwdg.o
obj-zw-$(CONFIG_DRIVER_ETH)    += $(PERIPHERAL_DIR)/src/ch32v30x_eth.o
obj-zw-$(CONFIG_DRIVER_FSMC)   += $(PERIPHERAL_DIR)/src/ch32v30x_fsmc.o
obj-zw-$(CONFIG_DRIVER_DVP)    += $(PERIPHERAL_DIR)/src/ch32v30x_dvp.o

# Startup assembly
asm-y += $(STARTUP_DIR)/startup_ch32v30x_D8C.S

# Includes
INCLUDES += -I$(CORE_DIR) -I$(DEBUG_DIR) -I$(PERIPHERAL_DIR)/inc
