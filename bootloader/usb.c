#include "bootloader.h"

static void inline_memcpy(void *dest, const void *src, uint32_t n)
{
	uint8_t *d = dest;
	const uint8_t *s = src;
	while (n--)
		*d++ = *s++;
}

/* USB Defines - Matching Reference */
#define EP0_BUF_SIZE 64
#define EP2_BUF_SIZE 64
#define DEV_EP0_SIZE 64

#define isp_cmd_t ((isp_cmd *)pEP2_OUT_DataBuf)

/* Descriptors - Matching Reference */
static const uint8_t device_descriptor[] = { 0x12,
					     0x01,
					     0x10,
					     0x01,
					     0x00,
					     0x00,
					     0x00,
					     0x40,
					     (USB_VID & 0xFF),
					     (USB_VID >> 8),
					     (USB_PID & 0xFF),
					     (USB_PID >> 8),
					     0x00,
					     0x01,
					     0x01,
					     0x02,
					     0x00,
					     0x01 };

/* HID Report Descriptor (Generic Input/Output 64 bytes) */
static const uint8_t hid_report_descriptor[] = {
	0x06, 0x00, 0xFF, // Usage Page (Vendor Defined 0xFF00)
	0x09, 0x01, // Usage (0x01)
	0xA1, 0x01, // Collection (Application)
	0x15, 0x00, //   Logical Minimum (0)
	0x26, 0xFF, 0x00, //   Logical Maximum (255)
	0x75, 0x08, //   Report Size (8 bits)
	0x95, 0x40, //   Report Count (64 bytes)
	0x09, 0x01, //   Usage (0x01)
	0x81, 0x02, //   Input (Data,Var,Abs)
	0x95, 0x40, //   Report Count (64 bytes)
	0x09, 0x01, //   Usage (0x01)
	0x91, 0x02, //   Output (Data,Var,Abs)
	0xC0 // End Collection
};

static const uint8_t config_descriptor[] = {
	/* Configuration Descriptor */
	0x09, 0x02, 0x29, 0x00, 0x01, 0x01, 0x00, 0x80, 0x32,
	/* Interface Descriptor */
	0x09, 0x04, 0x00, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00,
	/* HID Descriptor */
	0x09, 0x21, 0x10, 0x01, 0x00, 0x01, 0x22,
	sizeof(hid_report_descriptor) & 0xFF,
	(sizeof(hid_report_descriptor) >> 8) & 0xFF,
	/* Endpoint 2 IN Descriptor */
	0x07, 0x05, 0x82, 0x03, 0x40, 0x00, 0x01,
	/* Endpoint 2 OUT Descriptor */
	0x07, 0x05, 0x02, 0x03, 0x40, 0x00, 0x01
};

static const uint8_t lang_descriptor[] = { 0x04, 0x03, 0x09, 0x04 };

/* Variables */
/* Endpoints */
uint8_t ep0_databuf[64] __attribute__((aligned(4)));
uint8_t ep2_rx_buffer[64 + 4] __attribute__((aligned(4))); // +4 for safety

#define ep0_databuf_ptr ep0_databuf
#define ep2_out_databuf_ptr ep2_rx_buffer
#define ep2_in_databuf_ptr ep2_rx_buffer

/* Variables */
static const uint8_t *p_descr;
static uint16_t setup_req_len;
static uint8_t setup_req_code;
static uint8_t dev_config;

/* Forward declarations */
// static void handle_setup(uint8_t len); // Defined below
void dev_ep2_in_deal(uint8_t len);

/* String Descriptors */
/* Index 0: LangID (already defined as lang_descriptor) */
/* Index 1: Manufacturer "OraySZ" */
static const uint8_t vendor_descriptor[] = { 14, 0x03, 'O', 0,	 'r', 0,   'a',
					     0,	 'y',  0,   'S', 0,   'Z', 0 };

/* Index 2: Product "OrayOS IAP HID" */
static const uint8_t product_descriptor[] = { 30,  0x03, 'O', 0, 'r', 0, 'a', 0,
					      'y', 0,	 'O', 0, 'S', 0, ' ', 0,
					      'I', 0,	 'A', 0, 'P', 0, ' ', 0,
					      'H', 0,	 'I', 0, 'D', 0 };

static void handle_setup(uint8_t len)
{
	(void)len;
	uint8_t req_type = ep0_databuf_ptr[0];
	setup_req_code = ep0_databuf_ptr[1];
	uint16_t w_value = ep0_databuf_ptr[2] | (ep0_databuf_ptr[3] << 8);
	setup_req_len = ep0_databuf_ptr[6] | (ep0_databuf_ptr[7] << 8);

	/* Setup: default results */
	uint8_t errflag = 0;

	if ((req_type & 0x60) == 0x00) { /* Standard */
		switch (setup_req_code) {
		case USB_REQ_GET_DESCRIPTOR: /* GET_DESCRIPTOR */
			switch (ep0_databuf_ptr[3]) {
			case USB_DESC_TYPE_DEVICE: /* DEVICE */
				p_descr = device_descriptor;
				setup_req_len = (setup_req_len >= 18) ?
							18 :
							setup_req_len;
				break;
			case USB_DESC_TYPE_CONFIGURATION: /* CONFIG */
				p_descr = config_descriptor;
				setup_req_len =
					(setup_req_len >=
					 sizeof(config_descriptor)) ?
						sizeof(config_descriptor) :
						setup_req_len;
				break;
			case USB_DESC_TYPE_STRING: /* STRING */
				switch (ep0_databuf_ptr[2]) {
				case 0x00: /* LANG ID */
					p_descr = lang_descriptor;
					setup_req_len = (setup_req_len >= 4) ?
								4 :
								setup_req_len;
					break;
				case 0x01: /* VENDOR */
					p_descr = vendor_descriptor;
					setup_req_len =
						(setup_req_len >=
						 sizeof(vendor_descriptor)) ?
							sizeof(vendor_descriptor) :
							setup_req_len;
					break;
				case 0x02: /* PRODUCT */
					p_descr = product_descriptor;
					setup_req_len =
						(setup_req_len >=
						 sizeof(product_descriptor)) ?
							sizeof(product_descriptor) :
							setup_req_len;
					break;
				default:
					errflag = 0xFF;
					break;
				}
				break;
			case USB_DESC_TYPE_HID_REPORT: /* HID REPORT DESCRIPTOR */
				p_descr = hid_report_descriptor;
				setup_req_len =
					(setup_req_len >=
					 sizeof(hid_report_descriptor)) ?
						sizeof(hid_report_descriptor) :
						setup_req_len;
				break;
			default:
				errflag = 0xFF;
				break;
			}
			break;

		case USB_REQ_SET_ADDRESS: /* SET_ADDRESS */
			dev_config = (uint8_t)
				w_value; /* Use dev_config as temp for Addr */
			break;

		case USB_REQ_SET_INTERFACE: /* SET_INTERFACE (HID might ask) */
			break;

		case USB_REQ_SET_CONFIGURATION: /* SET_CONFIGURATION */
			break;

		default:
			errflag = 0xff;
			break;
		}
	} else if ((req_type & 0x60) == 0x20) { /* Class Specific (HID) */
		/* For HID, we might get SetIdle (0x0A) etc. */
		/* Just verify it matches HID Interface and pretend success */
		/* HID Spec: SetIdle is mandatory for Boot Keyboards, optional here but good to ACK */
		if (setup_req_code == USB_HID_REQ_SET_IDLE) { // Set_Idle
			// Do nothing but ACK
		} else {
			// Ignore others
		}
	} else {
		errflag = 0xff;
	}

	if (errflag == 0xFF) {
		UEP0_TX_LEN = 0;
		UEP0_TX_CTRL = UEP_T_RES_STALL;
		UEP0_RX_CTRL = UEP_R_RES_STALL;
	} else {
		uint8_t len = 0;
		if (setup_req_len > 0) {
			len = (setup_req_len >= DEV_EP0_SIZE) ? DEV_EP0_SIZE :
								setup_req_len;
			inline_memcpy(ep0_databuf_ptr, p_descr, len);
			p_descr += len;
			setup_req_len -= len;
		}
		UEP0_TX_LEN = len;
		/* FS SETUP uses DATA1 (0x04) for data phase */
		UEP0_TX_CTRL = UEP_T_RES_ACK | UEP_T_TOG_DATA1;
	}
}

void usb_init(void)
{
	/* 1. USB FS Clock Setup - 96MHz / 2 = 48MHz */
	/* D8C: 00=/1, 01=/2, 10=/3. */
	RCC_CFGR0 = (RCC_CFGR0 & ~(3 << 22)) | (1 << 22);

	/* 2. Enable AHB Clock for USBFS (Bit 12) */
	RCC_AHBPCENR |= (1 << 12);

	/* 3. Configure GPIO PA11/PA12 as input floating (Reference style) */
	RCC_APB2PCENR |= (1 << 2); /* IOPA EN */
	/* GPIOA_CFGHR addr is 0x40010804. Using bitfield: Pins 11 and 12 */
	*(volatile uint32_t *)0x40010804 =
		(*(volatile uint32_t *)0x40010804 & ~0x000FF000) | 0x00044000;
}

void usb_reset(void)
{
	/* Reset SIE */
	USB_CTRL = UC_RESET_SIE | UC_CLR_ALL;
	for (volatile int i = 0; i < 10000; i++)
		;
	USB_CTRL = 0x00;
	for (volatile int i = 0; i < 10000; i++)
		;

	/* DMA Buffers */
	UEP0_DMA = (uint32_t)(uintptr_t)ep0_databuf_ptr;
	UEP2_DMA = (uint32_t)(uintptr_t)ep2_rx_buffer;

	/* Endpoint Modes: EP2 RX and TX enabled */
	USBFS_UEP2_3_MOD = 0x0C;
	USBFS_UEP4_1_MOD = 0x00;

	/* Initial States */
	UEP0_TX_LEN = 0;
	UEP0_TX_CTRL = UEP_T_RES_NAK;
	UEP0_RX_CTRL = UEP_R_RES_ACK;

	UEP2_TX_LEN = 0;
	UEP2_TX_CTRL = UEP_T_RES_NAK;
	UEP2_RX_CTRL = UEP_R_RES_ACK;

	/* Enable Interrupts */
	USB_INT_EN = UIF_TRANSFER | UIF_BUS_RST | UIF_SUSPEND;

	/* Clear Interrupts */
	USB_INT_FG = 0xFF;

	/* USB Device Address */
	USB_DEV_ADDR = 0x00;

	/* Port I/O and Pull-up */
	USB_DEV_CTRL = 0x81; /* PD_DIS | PORT_EN */
	USB_CTRL = UC_DMA_EN | UC_DEV_PU_EN | UC_INT_BUSY;
}

void dev_ep2_in_deal(uint8_t len)
{
	UEP2_TX_LEN = len;
	UEP2_TX_CTRL = (UEP2_TX_CTRL & ~0x03) | UEP_T_RES_ACK;
}

void usb_poll(void)
{
	uint8_t intflag = USB_INT_FG;
	if (intflag == 0)
		return;

	uint8_t status = USB_INT_ST;
	uint8_t token = status & UIS_TOKEN_MASK;
	uint8_t endp = status & 0x0F;

	if (intflag & UIF_TRANSFER) {
		if (token == UIS_TOKEN_SETUP) {
			handle_setup(USB_RX_LEN);
		} else if (endp == 0) {
			if (token == UIS_TOKEN_IN) {
				if (setup_req_len > 0) {
					uint8_t len = (setup_req_len >=
						       DEV_EP0_SIZE) ?
							      DEV_EP0_SIZE :
							      setup_req_len;
					inline_memcpy(ep0_databuf_ptr, p_descr,
						      len);
					p_descr += len;
					setup_req_len -= len;
					UEP0_TX_LEN = len;
					UEP0_TX_CTRL ^= UEP_T_TOG;
				} else {
					if (setup_req_code ==
					    0x05) { /* SET_ADDRESS */
						USB_DEV_ADDR = dev_config;
					}
					UEP0_TX_CTRL = UEP_T_RES_NAK;
				}
			} else { /* OUT */
				UEP0_RX_CTRL ^= UEP_R_TOG;
				UEP0_RX_CTRL = (UEP0_RX_CTRL & ~0x03) |
					       UEP_R_RES_ACK;
			}
		} else if (endp == 2) {
			if (token == UIS_TOKEN_IN) {
				UEP2_TX_CTRL = (UEP2_TX_CTRL & ~0x03) |
					       UEP_T_RES_NAK;
				UEP2_TX_CTRL ^= UEP_T_TOG;
				if (jump_pending) {
					if (jump_pending == 2)
						software_reset();
					else
						jump_to_app();
				}
			} else { /* OUT */
				if (status & 0x40) { /* TOG_OK */
					uint8_t s = rec_data_deal();
					ep2_rx_buffer[0] = 0x00;
					ep2_rx_buffer[1] = s;
					dev_ep2_in_deal(2);

					UEP2_RX_CTRL ^= UEP_R_TOG;
					UEP2_RX_CTRL = (UEP2_RX_CTRL & ~0x03) |
						       UEP_R_RES_ACK;
				}
			}
		}
		USB_INT_FG = UIF_TRANSFER;
	} else if (intflag & UIF_BUS_RST) {
		usb_reset();
		USB_INT_FG = UIF_BUS_RST;
	} else if (intflag & UIF_SUSPEND) {
		USB_INT_FG = UIF_SUSPEND;
	} else {
		USB_INT_FG = intflag;
	}
}
