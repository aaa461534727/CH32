#include "bootloader.h"

/* CH32V307: HSE=8MHz, PLL=12x => 96MHz or similar */
/* We will just use the default internal clock or simple config to save space if possible, 
   but for USB we usually need precise clock. 
   CH32V307 internal HSI is 8MHz.
   Let's try to set up 96MHz from HSI or HSE systematically.
   For compactness, we assume HSE is present (User said CH32V307EVT/CH32V317, usually has 8MHz xtal).
*/

void hw_init(void)
{
	/* Use HSE (8MHz) -> PLL (96MHz) */

	/* Flash Latency: 2 Wait States for >72MHz */
	FLASH_ACTLR = (FLASH_ACTLR & ~0x03) | 0x02;

	/* Enable HSE */
	RCC_CTLR |= RCC_HSEON;
	while (!(RCC_CTLR & RCC_HSERDY))
		; // Wait HSErdy

	/* PREDIV1 = /1 (Default) */
	/* PLLSRC = HSE (1<<16) */
	/* PLLMUL = 12 (1010 << 18) => 8*12 = 96MHz */
	/* PPRE1 = /2 (100 << 8) => 48MHz (APB1 Limit) */
	/* PPRE2 = /1 (Default) */
	/* HPRE = /1 (Default) */
	RCC_CFGR0 = (RCC_CFGR0 & ~(0xF << 18 | 1 << 17 | 1 << 16 | 7 << 8)) |
		    (1 << 16) | (10 << 18) | (4 << 8);

	/* Enable PLL */
	RCC_CTLR |= RCC_PLLON;
	while (!(RCC_CTLR & RCC_PLLRDY))
		; // Wait PLLrdy

	/* Switch SysClk to PLL */
	RCC_CFGR0 = (RCC_CFGR0 & ~0x03) | 0x02;
	while ((RCC_CFGR0 & 0x0C) != 0x08)
		; // Wait Switch Status

	/* USB Clock Configuration is handled in usb_init() */
	/* DO NOT configure RCC_CFGR2 here to avoid conflicts */

	/* Enable GPIOA, USART1, AFIO Clock */
	RCC_APB2PCENR |= RCC_IOPAEN | RCC_USART1EN | (1 << 0);

	/* SysTick Logic: 96MHz / 8 = 12MHz default HCLK/8 source */
	/* We want 1ms tick. 12,000,000 / 1000 = 12000 */
	/* SysTick->CMP is not standard, we use LOAD/VAL */
	SysTick->SR &= ~(1 << 0);
	SysTick->CMPL = 0;
	SysTick->CMPH = 0;
	SysTick->CNTL = 0;
	SysTick->CNTH = 0;
	SysTick->CTLR = 0; // Disable first

	/* Note: WCH SysTick is 64-bit upcounter usually. */
	/* But standard ARM SysTick is 24-bit downcounter. */
	/* CH32V30x uses a 64-bit upcounter (STK). */

	/* We will just use a simple busy wait on STK->CNT for simplicity */
	/* STK_CTLR bit 0: STE (Enable), bit 1: STIE (Int), bit 2: STCLK (0=HCLK/8) */
	/* HCLK=96MHz, STCLK=12MHz. 1ms = 12000 ticks. */
	SysTick->CTLR = 1; // Enable, HCLK/8
}

void systick_wait_ms(uint32_t ms)
{
	/* Read Low 32-bit of CNT (Offset 0x08) */
	volatile uint32_t *cnt_l = &SysTick->CNTL;
	uint32_t start_val = *cnt_l;
	uint32_t delta = ms * 12000;

	while ((*cnt_l - start_val) < delta)
		;
}

void jump_to_app(void)
{
	// Disable Interrupts
	__asm__ volatile("csrw mie, zero");
	__asm__ volatile("csrw mstatus, zero");

	// Reset Peripherals (APB2) - Important!
	RCC_APB2PCENR = 0;

	// Jump
	void (*app)(void) = (void (*)(void))APP_BASE;
	app();
}

void software_reset(void)
{
	/* Enable IWDG (Independent Watchdog) */
	/* IWDG_KR: Key Register */
	/* 0x5555: Enable Access to PR/RLR */
	/* 0xCCCC: Start IWDG */
	IWDG_KR = IWDG_KEY_UNLOCK;
	IWDG_PR = 0; // Prescaler /4
	IWDG_RLR = 0xFFF; // Reload value
	IWDG_KR = IWDG_KEY_ENABLE; // Start

	// Loop forever until watchdog bites
	// Loop forever until watchdog bites
	while (1)
		;
}

/* Hardware Detection */
uint32_t get_chip_id(void)
{
	return MCU_IDCODE;
}

uint32_t get_flash_size(void)
{
	return (uint32_t)ESIG_FLASHSZ * 1024;
}

/* External ASM Probe Helper */
extern uint32_t sram_probe(uint32_t *addr, uint32_t val);

#define SRAM_MAX_SIZE (256 * 1024)
#define SRAM_MAGIC 0xA5A5A5A5
#define SRAM_STEP (4 * 1024)

uint32_t get_sram_size(void)
{
	/* Probing SRAM size by R/W using Safe Probe */
	/* Base: 0x20000000 */

	/* Skip Aliasing Check against 0x20000000 since we run code there! */
	/* We rely on sram_probe catching HardFaults for non-existent memory. */

	uint8_t *base = (uint8_t *)SRAM_BASE;
	/* Start Step: 4KB. Max: 256KB */
	uint32_t max_size = SRAM_MAX_SIZE;
	uint32_t step = SRAM_STEP;
	uint32_t size = 0;

	for (uint32_t len = step; len <= max_size; len += step) {
		uint32_t *ptr = (uint32_t *)(base + len - 4);

		/* Use Safe Probe (Write pattern) */
		/* Note: sram_probe returns 1 on Success, 0 on Fault/Mismatch */
		if (!sram_probe(ptr, SRAM_MAGIC)) {
			break; /* Probe failed (Fault or Mismatch) */
		}

		size = len;
	}

	return size > 0 ? size : step;
}

/* Key & LED Support */
void hw_key_led_init(void)
{
	/* Enable Clocks for GPIO ports used by Key/LED */
	uint32_t rcc_apb2pcenr = RCC->APB2PCENR;

#ifdef BOOTLOADER_KEY_ENABLE
	/* Key Port Clock: IOPAEN(bit2) + Port Index */
	rcc_apb2pcenr |= (1 << (2 + BOOTLOADER_KEY_PORT));
#endif

#ifdef BOOTLOADER_LED_ENABLE
	/* LED Port Clock: IOPAEN(bit2) + Port Index */
	rcc_apb2pcenr |= (1 << (2 + BOOTLOADER_LED_PORT));
#endif

	RCC->APB2PCENR = rcc_apb2pcenr;

#ifdef BOOTLOADER_KEY_ENABLE
	/* Init Key Pin as Input Pull-Up (or Pull-Down depends on Active Low) */
	/* If Active Low, we need Pull-up. If Active High, Pull-down. */
	GPIO_TypeDef *key_port =
		((GPIO_TypeDef *)(GPIOA_BASE + (BOOTLOADER_KEY_PORT * 0x400)));
	uint32_t key_pin = BOOTLOADER_KEY_PIN;

	/* CNF=10 (Input IPD/IPU), MODE=00 (Input) */
	uint32_t cfg = 0x8;
	/* Configure Pull-Up/Down logic below */

	if (key_pin < 8) {
		key_port->CFGLR &= ~(0xF << (key_pin * 4));
		key_port->CFGLR |= (cfg << (key_pin * 4));
	} else {
		key_port->CFGHR &= ~(0xF << ((key_pin - 8) * 4));
		key_port->CFGHR |= (cfg << ((key_pin - 8) * 4));
	}

#ifdef BOOTLOADER_KEY_ACTIVE_LOW
	key_port->BSHR = (1 << key_pin); /* Pull-Up */
#else
	key_port->BCR = (1 << key_pin); /* Pull-Down */
#endif
#endif

#ifdef BOOTLOADER_LED_ENABLE
	/* Init LED Pin as Output Push-Pull */
	GPIO_TypeDef *led_port =
		((GPIO_TypeDef *)(GPIOA_BASE + (BOOTLOADER_LED_PORT * 0x400)));
	uint32_t led_pin = BOOTLOADER_LED_PIN;

	/* CNF=00 (Push-Pull), MODE=10 (2MHz) -> 0x2 */
	uint32_t lcfg = 0x2;

	if (led_pin < 8) {
		led_port->CFGLR &= ~(0xF << (led_pin * 4));
		led_port->CFGLR |= (lcfg << (led_pin * 4));
	} else {
		led_port->CFGHR &= ~(0xF << ((led_pin - 8) * 4));
		led_port->CFGHR |= (lcfg << ((led_pin - 8) * 4));
	}

	/* Default OFF state */
#ifdef BOOTLOADER_LED_ACTIVE_LOW
	led_port->BSHR = (1 << led_pin); /* High = OFF */
#else
	led_port->BCR = (1 << led_pin); /* Low = OFF */
#endif
#endif
}

int hw_chk_key(void)
{
#ifdef BOOTLOADER_KEY_ENABLE
	GPIO_TypeDef *key_port =
		((GPIO_TypeDef *)(GPIOA_BASE + (BOOTLOADER_KEY_PORT * 0x400)));
	uint8_t val = (key_port->IDR >> BOOTLOADER_KEY_PIN) & 1;
#ifdef BOOTLOADER_KEY_ACTIVE_LOW
	return (val == 0);
#else
	return (val == 1);
#endif
#else
	return 0; /* Not enabled */
#endif
}

void hw_set_led(int state)
{
#ifdef BOOTLOADER_LED_ENABLE
	GPIO_TypeDef *led_port =
		((GPIO_TypeDef *)(GPIOA_BASE + (BOOTLOADER_LED_PORT * 0x400)));
#ifdef BOOTLOADER_LED_ACTIVE_LOW
	if (state)
		led_port->BCR = (1 << BOOTLOADER_LED_PIN); /* ON = Low */
	else
		led_port->BSHR = (1 << BOOTLOADER_LED_PIN); /* OFF = High */
#else
	if (state)
		led_port->BSHR = (1 << BOOTLOADER_LED_PIN); /* ON = High */
	else
		led_port->BCR = (1 << BOOTLOADER_LED_PIN); /* OFF = Low */
#endif
#endif
}

/* Check if Application is Valid */
int hw_check_app(void)
{
	uint32_t *app_base = (uint32_t *)APP_BASE;
	/* Check Stack Pointer (First Word) - Should be in SRAM */
	/* SRAM is 0x20000000. Stack usually starts at end of SRAM. */
	/* We check if it looks roughly like a RAM address (0x20xxxxxx) */
	if ((*app_base & 0xFF000000) == 0x20000000) {
		return 0; /* Valid */
	}
	return -1; /* Invalid */
}
