#ifndef __BOOTLOADER_H__
#define __BOOTLOADER_H__

#include <stdint.h>
#include <string.h>

#define RAM_FUNC

/* Helper Macros */
#define __IO volatile

/* RISC-V SysTick (STK) */
typedef struct {
	__IO uint32_t CTLR;
	__IO uint32_t SR;
	__IO uint32_t CNTL;
	__IO uint32_t CNTH;
	__IO uint32_t CMPL;
	__IO uint32_t CMPH;
} SysTick_Type;

#define SysTick ((SysTick_Type *)0xE000F000)

/* PERIPHERAL BASES */
#define RCC_BASE 0x40021000
#define FLASH_R_BASE 0x40022000
#define GPIOA_BASE 0x40010800
#define GPIOB_BASE 0x40010C00
#define USART1_BASE 0x40013800
#define IWDG_BASE 0x40003000

/* IAP Protocol Constants */
#define CMD_IAP_PROM 0x80

/* USB Configuration */
#define USB_VID 0x4348
#define USB_PID 0x55E0

/* Register Definitions */
#define CMD_IAP_ERASE 0x81
#define CMD_IAP_VERIFY 0x82
#define CMD_IAP_END 0x83
#define CMD_JUMP_IAP 0x84

#define ERR_SUCCESS 0x00
#define ERR_ERROR 0x01
#define ERR_End 0x02

/* Flash Configuration */
#define FLASH_PAGE_SIZE 256
#define FLASH_BUF_SIZE (FLASH_PAGE_SIZE + 16) /* Buffer for IAP */

/* IWDG Keys */
#define IWDG_KEY_ENABLE 0xCCCC
#define IWDG_KEY_RELOAD 0xAAAA
#define IWDG_KEY_UNLOCK 0x5555

/* USB Standard Request Codes */
#define USB_REQ_GET_STATUS 0x00
#define USB_REQ_CLEAR_FEATURE 0x01
#define USB_REQ_SET_FEATURE 0x03
#define USB_REQ_SET_ADDRESS 0x05
#define USB_REQ_GET_DESCRIPTOR 0x06
#define USB_REQ_SET_DESCRIPTOR 0x07
#define USB_REQ_GET_CONFIGURATION 0x08
#define USB_REQ_SET_CONFIGURATION 0x09
#define USB_REQ_GET_INTERFACE 0x0A
#define USB_REQ_SET_INTERFACE 0x0B
#define USB_REQ_SYNCH_FRAME 0x0C

/* USB Descriptor Types */
#define USB_DESC_TYPE_DEVICE 0x01
#define USB_DESC_TYPE_CONFIGURATION 0x02
#define USB_DESC_TYPE_STRING 0x03
#define USB_DESC_TYPE_INTERFACE 0x04
#define USB_DESC_TYPE_ENDPOINT 0x05
#define USB_DESC_TYPE_DEVICE_QUALIFIER 0x06
#define USB_DESC_TYPE_OTHER_SPEED_CONF 0x07
#define USB_DESC_TYPE_INTERFACE_POWER 0x08
#define USB_DESC_TYPE_HID 0x21
#define USB_DESC_TYPE_HID_REPORT 0x22

/* USB Class Specific Requests (HID) */
#define USB_HID_REQ_GET_REPORT 0x01
#define USB_HID_REQ_GET_IDLE 0x02
#define USB_HID_REQ_GET_PROTOCOL 0x03
#define USB_HID_REQ_SET_REPORT 0x09
#define USB_HID_REQ_SET_IDLE 0x0A
#define USB_HID_REQ_SET_PROTOCOL 0x0B

/* Peripheral Structs */
typedef struct {
	__IO uint32_t CTLR;
	__IO uint32_t CFGR0;
	__IO uint32_t CIR;
	__IO uint32_t APB2PRSTR;
	__IO uint32_t APB1PRSTR;
	__IO uint32_t AHBPCENR;
	__IO uint32_t APB2PCENR;
	__IO uint32_t APB1PCENR;
	__IO uint32_t BDCTLR;
	__IO uint32_t CSR;
	__IO uint32_t AHBRSTR;
	__IO uint32_t CFGR2;
} RCC_TypeDef;

typedef struct {
	__IO uint32_t CFGLR;
	__IO uint32_t CFGHR;
	__IO uint32_t IDR;
	__IO uint32_t ODR;
	__IO uint32_t BSHR;
	__IO uint32_t BCR;
	__IO uint32_t LCKR;
} GPIO_TypeDef;

#define RCC ((RCC_TypeDef *)RCC_BASE)
#define GPIOA ((GPIO_TypeDef *)GPIOA_BASE)
#define GPIOB ((GPIO_TypeDef *)GPIOB_BASE)

/* RCC Register Macros */
#define RCC_CTLR (*(__IO uint32_t *)(RCC_BASE + 0x00))
#define RCC_CFGR0 (*(__IO uint32_t *)(RCC_BASE + 0x04))
#define RCC_CFGR2 (*(__IO uint32_t *)(RCC_BASE + 0x2C))
#define RCC_AHBPCENR (*(__IO uint32_t *)(RCC_BASE + 0x14))
#define RCC_APB2PCENR (*(__IO uint32_t *)(RCC_BASE + 0x18))
#define RCC_APB1PCENR (*(__IO uint32_t *)(RCC_BASE + 0x1C))

/* RCC Bits */
#define RCC_HSEON (1 << 16)
#define RCC_HSERDY (1 << 17)
#define RCC_PLLON (1 << 24)
#define RCC_PLLRDY (1 << 25)
#define RCC_IOPAEN (1 << 2)
#define RCC_IOPBEN (1 << 3)
#define RCC_IOPCEN (1 << 4)
#define RCC_IOPDEN (1 << 5)
#define RCC_USART1EN (1 << 14)
#define RCC_PCENR_USBHS (1 << 11) /* AHB Peripheral USBHS */
#define RCC_PCENR_USBFS (1 << 12) /* AHB Peripheral USBFS */

/* IWDG Register Macros */
#define IWDG_KR (*(__IO uint32_t *)(IWDG_BASE + 0x00))
#define IWDG_PR (*(__IO uint32_t *)(IWDG_BASE + 0x04))
#define IWDG_RLR (*(__IO uint32_t *)(IWDG_BASE + 0x08))
#define IWDG_SR (*(__IO uint32_t *)(IWDG_BASE + 0x0C))

/* GPIO Register Macros */
#define GPIOA_CFGHR (*(__IO uint32_t *)(GPIOA_BASE + 0x04))
#define GPIOA_ODR (*(__IO uint32_t *)(GPIOA_BASE + 0x0C))
#define GPIOA_IDR (*(__IO uint32_t *)(GPIOA_BASE + 0x08))

/* USART1 Register Macros */
#define USART1_STATR (*(__IO uint32_t *)(USART1_BASE + 0x00))
#define USART1_DATAR (*(__IO uint32_t *)(USART1_BASE + 0x04))
#define USART1_BRR (*(__IO uint32_t *)(USART1_BASE + 0x08))
#define USART1_CTLR1 (*(__IO uint32_t *)(USART1_BASE + 0x0C))

/* UART Bits */
#define USART_TXE (1 << 7)
#define USART_RXNE (1 << 5)
#define USART_UE (1 << 13)
#define USART_TE (1 << 3)
#define USART_RE (1 << 2)

/* FLASH Registers */
#define FLASH_ACTLR (*(__IO uint32_t *)(FLASH_R_BASE + 0x00))
#define FLASH_KEYR (*(__IO uint32_t *)(FLASH_R_BASE + 0x04))
#define FLASH_OBKEYR (*(__IO uint32_t *)(FLASH_R_BASE + 0x08))
#define FLASH_STATR (*(__IO uint32_t *)(FLASH_R_BASE + 0x0C))
#define FLASH_CTLR (*(__IO uint32_t *)(FLASH_R_BASE + 0x10))
#define FLASH_ADDR (*(__IO uint32_t *)(FLASH_R_BASE + 0x14))
#define FLASH_OBR (*(__IO uint32_t *)(FLASH_R_BASE + 0x1C))
#define FLASH_WPR (*(__IO uint32_t *)(FLASH_R_BASE + 0x20))
#define FLASH_MODEKEYR (*(__IO uint32_t *)(FLASH_R_BASE + 0x24))

/* FLASH Bits */
/* FLASH Bits in ch32v30x.h */
#define FLASH_BSY (1 << 0)
#define FLASH_WR_BSY (1 << 1)

#define FLASH_PG (1 << 0)
#define FLASH_PER (1 << 1)
#define FLASH_STRT (1 << 6)
#define FLASH_LOCK (1 << 7)

#define FLASH_FLOCK (1 << 15) /* CR_FLOCK_Set */
#define FLASH_FTPG (1 << 16) /* CR_PAGE_PG */
#define FLASH_FTER (1 << 17) /* CR_PAGE_ER */
#define FLASH_PGSTRT (1 << 21) /* CR_PG_STRT */

#define FLASH_KEY1 0x45670123
#define FLASH_KEY2 0xCDEF89AB

/* USBFS Registers (CH32V307: 0x50000000) */
#define USB_BASE 0x50000000

#define USB_CTRL (*(__IO uint8_t *)(USB_BASE + 0x00)) /* BASE_CTRL */
#define USB_DEV_CTRL (*(__IO uint8_t *)(USB_BASE + 0x01)) /* UDEV_CTRL */
#define USB_INT_EN (*(__IO uint8_t *)(USB_BASE + 0x02))
#define USB_DEV_ADDR (*(__IO uint8_t *)(USB_BASE + 0x03))
#define USB_INT_FG (*(__IO uint8_t *)(USB_BASE + 0x06))
#define USB_INT_ST (*(__IO uint8_t *)(USB_BASE + 0x07))
#define USB_RX_LEN (*(__IO uint16_t *)(USB_BASE + 0x08))

#define USBFS_UEP4_1_MOD (*(__IO uint8_t *)(USB_BASE + 0x0C))
#define USBFS_UEP2_3_MOD (*(__IO uint8_t *)(USB_BASE + 0x0D))
#define USBFS_UEP5_6_MOD (*(__IO uint8_t *)(USB_BASE + 0x0E))
#define USBFS_UEP7_MOD (*(__IO uint8_t *)(USB_BASE + 0x0F))

#define UEP0_DMA (*(__IO uint32_t *)(USB_BASE + 0x10))
#define UEP1_DMA (*(__IO uint32_t *)(USB_BASE + 0x14))
#define UEP2_DMA (*(__IO uint32_t *)(USB_BASE + 0x18))

#define UEP0_TX_LEN (*(__IO uint16_t *)(USB_BASE + 0x30))
#define UEP0_TX_CTRL (*(__IO uint8_t *)(USB_BASE + 0x32))
#define UEP0_RX_CTRL (*(__IO uint8_t *)(USB_BASE + 0x33))

#define UEP1_TX_LEN (*(__IO uint16_t *)(USB_BASE + 0x34))
#define UEP1_TX_CTRL (*(__IO uint8_t *)(USB_BASE + 0x36))
#define UEP1_RX_CTRL (*(__IO uint8_t *)(USB_BASE + 0x37))

#define UEP2_TX_LEN (*(__IO uint16_t *)(USB_BASE + 0x38))
#define UEP2_TX_CTRL (*(__IO uint8_t *)(USB_BASE + 0x3A))
#define UEP2_RX_CTRL (*(__IO uint8_t *)(USB_BASE + 0x3B))

/* USBFS Bits */
#define UEP_T_RES_ACK 0x00
#define UEP_T_RES_NAK 0x02
#define UEP_T_RES_STALL 0x03

#define UEP_R_RES_ACK 0x00
#define UEP_R_RES_NAK 0x01 /* Reference says 0x01 for FS RX NAK? */
#define UEP_R_RES_STALL 0x03

#define UEP_T_TOG 0x04
#define UEP_R_TOG 0x04
#define UEP_T_TOG_DATA0 0x00
#define UEP_T_TOG_DATA1 0x04
#define UEP_R_TOG_DATA0 0x00
#define UEP_R_TOG_DATA1 0x04

#define UC_DMA_EN (1 << 0)
#define UC_CLR_ALL (1 << 1)
#define UC_RESET_SIE (1 << 2)
#define UC_INT_BUSY (1 << 3)
#define UC_DEV_PU_EN (1 << 5) /* USBFS bit 5 is PU_EN */

#define UIF_BUS_RST 0x01
#define UIF_TRANSFER 0x02
#define UIF_SUSPEND 0x04
#define UIF_HST_SOF 0x08
#define UIF_FIFO_OV 0x10
#define UIS_TOKEN_MASK 0x30
#define UIS_TOKEN_OUT 0x00
#define UIS_TOKEN_SOF 0x10
#define UIS_TOKEN_IN 0x20
#define UIS_TOKEN_SETUP 0x30

/* Common Definitions */
/* Common Definitions in ch32v30x.h */

/* Constants */
#define CPU_FREQ (96 * 1000 * 1000)

/* Memory Map */
#define SRAM_BASE 0x20000000
#define SRAM_MAX_SIZE (256 * 1024)

#define FLASH_BASE (0x08000000)
#define FLASH_SIZE (480 * 1024)
#define FLASH_END (FLASH_BASE + FLASH_SIZE)

/* Memory Map in ch32v30x.h (Partial) */
#define BOOTLOADER_SIZE (8 * 1024)
#define APP_BASE (FLASH_BASE + BOOTLOADER_SIZE)

typedef union __attribute__((aligned(4))) _isp_cmd {
	struct {
		uint8_t cmd;
		uint8_t len;
		uint8_t data[64];
	} uart;
	struct {
		uint8_t cmd;
		uint8_t len;
		uint8_t data[62];
	} program;
	struct {
		uint8_t cmd;
		uint8_t len;
		uint8_t addr[4];
		uint8_t data[56];
	} verify;
	struct {
		uint8_t buf[68];
	} other;
} isp_cmd;

extern uint32_t program_addr;
extern uint32_t verify_addr;
extern uint8_t verify_star_flag;
extern uint16_t code_len;
extern uint8_t jump_pending;
extern uint8_t ep2_rx_buffer[];

uint8_t rec_data_deal(void);

/* Hardware Functions */

void hw_init(void);
void flash_unlock(void);
void flash_unlock_fast(void);
void flash_lock(void);
void flash_lock_fast(void);
void flash_erase_page(uint32_t addr);

void flash_erase_page_fast(uint32_t addr);
void flash_write_word(uint32_t addr, uint32_t data);
void flash_program_page_fast(uint32_t addr, uint32_t *pbuf);
void jump_to_app(void);
void software_reset(void);
void systick_wait_ms(uint32_t ms);

/* UART Functions */
void uart_init(uint32_t baud_rate);
void uart_putc(char c);
void uart_puts(const char *s);
int uart_getc_timeout(uint32_t timeout);
uint8_t uart_get_byte(void);

/* IAP Protocol defines */
#define UY_SYNC1 0x57
#define UY_SYNC2 0xAB

#define CMD_IAP_PROM 0x80
#define CMD_IAP_ERASE 0x81
#define CMD_IAP_VERIFY 0x82
#define CMD_IAP_END 0x83
#define CMD_JUMP_IAP 0x84

/* Debug MCU (DBGMCU) */
#define MCU_IDCODE (*(__IO uint32_t *)(0x1FFFF704))

/* Electronic Signature (ESIG) */
#define ESIG_FLASHSZ (*(__IO uint16_t *)(0x1FFFF7E0))
#define ESIG_UID ((uint32_t *)0x1FFFF7E8)

/* Hardware Functions */
void hw_init(void);
void hw_uart_init(void);
void uart_putc(char c);
void uart_puts(const char *s);
void uart_print_hex(uint32_t v);
void uart_print_dec(uint32_t v);
uint32_t get_flash_size(void);
uint32_t get_sram_size(void);
uint32_t get_chip_id(void);
int hw_check_app(void);
void jump_to_app(void);
void hw_key_led_init(void);
int hw_chk_key(void);
void hw_set_led(int state);

#define ERR_OK 0x00
#define ERR_FAIL 0x01

/* IAP Function */
void uart_iap_loop(void);

/* USB Functions */
#ifdef ENABLE_USB
void usb_init(void);
void usb_reset(void);
void usb_poll(void);
#else
#define usb_init()
#define usb_poll()
#endif

#endif
