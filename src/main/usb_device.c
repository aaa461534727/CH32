#include <stdint.h>

#include "network.h"

#include "usbd_core.h"
#include "usbd_rndis.h"
#include "usb_cdc.h"

/*!< endpoint address */
#define RNDIS_IN_EP 0x81
#define RNDIS_OUT_EP 0x02
#define RNDIS_INT_EP 0x83

#define USBD_VID 0x3344
#define USBD_PID 0x1001
#define USBD_MAX_POWER 100
#define USBD_LANGID_STRING 1033

/*!< config descriptor size */
#define USB_CONFIG_SIZE (9 + CDC_RNDIS_DESCRIPTOR_LEN)

#ifdef CONFIG_USB_HS
#define RNDIS_MAX_MPS 512
#else
#define RNDIS_MAX_MPS 64
#endif

#define USBD_MANUFACTURER_STRING "OrayOS"
#define USBD_PRODUCT_STRING "OrayOS-Tiny RNDIS"
#define USBD_SERIAL_STRING "20240405"

#ifdef CONFIG_USB_DEVICE_RNDIS
struct netif rndis_netif;

extern err_t rndisif_init(struct netif *netif);
extern void rndisif_input(struct netif *netif);

#include "semphr.h"

static SemaphoreHandle_t rndis_rx_sem = NULL;
SemaphoreHandle_t rndis_tx_sem = NULL;

void usbd_rndis_data_recv_done(uint32_t len)
{
	/*printf("usb: rx done %lu\n", (unsigned long)len);*/
	if (rndis_rx_sem != NULL) {
		BaseType_t xHigherPriorityTaskWoken = pdFALSE;
		xSemaphoreGiveFromISR(rndis_rx_sem, &xHigherPriorityTaskWoken);
		portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
	}
}

void usbd_rndis_data_send_done(uint32_t len)
{
	(void)len;

	if (rndis_tx_sem != NULL) {
		BaseType_t xHigherPriorityTaskWoken = pdFALSE;
		xSemaphoreGiveFromISR(rndis_tx_sem, &xHigherPriorityTaskWoken);
		portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
	}
}

static void rndis_rx_thread(void *arg)
{
	(void)arg;
	/*printf("[RNDIS] RX thread started\n");*/
	while (1) {
		if (xSemaphoreTake(rndis_rx_sem, portMAX_DELAY) == pdTRUE) {
			/*printf("usb: processing\n");*/
			rndisif_input(&rndis_netif);
		}
	}
}

int rndis_init(void)
{
	/* Create RNDIS RX and TX Semaphores */
	rndis_rx_sem = xSemaphoreCreateBinary();
	rndis_tx_sem = xSemaphoreCreateBinary();

	if (rndis_rx_sem != NULL) {
		xTaskCreate(rndis_rx_thread, "rndis_rx", 1024, NULL,
			    configMAX_PRIORITIES - 2, NULL);
	}

	/* Add RNDIS port (usb0) - No IP */
	netif_add(&rndis_netif, IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4,
		  NULL, &rndisif_init, &tcpip_input);
	netif_set_up(&rndis_netif);

}

int add_rndis_to_bridgeif(struct netif *lwip_bridge_netif)
{
	if (bridgeif_add_port(lwip_bridge_netif, &rndis_netif) != ERR_OK) {
		printf("[LwIP] Error adding usb0 to bridge!\r\n");
		return -1;
	}

	return 0;
}

#endif

uint8_t g_rndis_mac[6] = { 0 };

static const uint8_t device_descriptor[] = { USB_DEVICE_DESCRIPTOR_INIT(
	USB_2_0, 0xEF, 0x02, 0x01, USBD_VID, USBD_PID, 0x0100, 0x01) };

static const uint8_t config_descriptor[] = {
	USB_CONFIG_DESCRIPTOR_INIT(USB_CONFIG_SIZE, 0x02, 0x01,
				   USB_CONFIG_BUS_POWERED, USBD_MAX_POWER),
	CDC_RNDIS_DESCRIPTOR_INIT(0x00, RNDIS_INT_EP, RNDIS_OUT_EP, RNDIS_IN_EP,
				  RNDIS_MAX_MPS, 0x02)
};

static const uint8_t device_quality_descriptor[] = {
	///////////////////////////////////////
	/// device qualifier descriptor
	///////////////////////////////////////
	0x0a, USB_DESCRIPTOR_TYPE_DEVICE_QUALIFIER,
	0x00, 0x02,
	0x00, 0x00,
	0x00, 0x40,
	0x00, 0x00,
};

static const char *string_descriptors[] = {
	(const char[]){ 0x09, 0x04 }, /* Langid */
	USBD_MANUFACTURER_STRING, /* Manufacturer */
	USBD_PRODUCT_STRING, /* Product */
	USBD_SERIAL_STRING, /* Serial Number */
};

static const uint8_t *device_descriptor_callback(uint8_t speed)
{
	return device_descriptor;
}

static const uint8_t *config_descriptor_callback(uint8_t speed)
{
	return config_descriptor;
}

static const uint8_t *device_quality_descriptor_callback(uint8_t speed)
{
	return device_quality_descriptor;
}

static const char *string_descriptor_callback(uint8_t speed, uint8_t index)
{
	if (index > 3) {
		return NULL;
	}
	return string_descriptors[index];
}

const struct usb_descriptor rndis_descriptor = {
	.device_descriptor_callback = device_descriptor_callback,
	.config_descriptor_callback = config_descriptor_callback,
	.device_quality_descriptor_callback =
		device_quality_descriptor_callback,
	.string_descriptor_callback = string_descriptor_callback
};

static void usbd_event_handler(uint8_t busid, uint8_t event)
{
	switch (event) {
	case USBD_EVENT_RESET:
		printf("[USB] Reset\r\n");
		break;
	case USBD_EVENT_CONNECTED:
		printf("[USB] Connected\r\n");
		break;
	case USBD_EVENT_DISCONNECTED:
		printf("[USB] Disconnected\r\n");
		break;
	case USBD_EVENT_RESUME:
		printf("[USB] Resume\r\n");
		break;
	case USBD_EVENT_SUSPEND:
		printf("[USB] Suspend\r\n");
		break;
	case USBD_EVENT_CONFIGURED:
		printf("[USB] Configured\r\n");
		usbd_rndis_set_connect(true);
		break;
	case USBD_EVENT_SET_INTERFACE:
		printf("[USB] Set Interface\r\n");
		break;

	default:
		break;
	}
}

/* USBHS Clock Initialization */
#if defined(CONFIG_USB_DEVICE)
void usb_dc_low_level_init(void)
{
	RCC_USBCLK48MConfig(RCC_USBCLK48MCLKSource_USBPHY);
	RCC_USBHSPLLCLKConfig(RCC_HSBHSPLLCLKSource_HSE);
	RCC_USBHSConfig(RCC_USBPLL_Div2);
	RCC_USBHSPLLCKREFCLKConfig(RCC_USBHSPLLCKREFCLK_4M);
	RCC_USBHSPHYPLLALIVEcmd(ENABLE);

	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_USBHS, ENABLE);
	NVIC_SetPriority(USBHS_IRQn, 0x80); // Modified
	NVIC_EnableIRQ(USBHS_IRQn);

	/* Also enable FS for compatibility if needed */
	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_OTG_FS, ENABLE);
	NVIC_EnableIRQ(OTG_FS_IRQn);

	/* Wait for PLL to stabilize using OS delay */
	vTaskDelay(pdMS_TO_TICKS(10));
}

void usb_dc_low_level_deinit(void)
{
	NVIC_DisableIRQ(USBHS_IRQn);
	NVIC_DisableIRQ(OTG_FS_IRQn);
}
#endif

static struct usbd_interface intf0;

void usb_device_init(void)
{
	eth_get_mac_addr(g_rndis_mac);
	g_rndis_mac[5] ^=
		0x01; /* Invert last bit to avoid collision with eth0/br0 */

	rndis_init();

	usbd_desc_register(0, &rndis_descriptor);
	usbd_add_interface(0, usbd_rndis_init_intf(&intf0, RNDIS_OUT_EP,
						   RNDIS_IN_EP, RNDIS_INT_EP,
						   g_rndis_mac));

#ifndef USBHS_BASE
#define USBHS_BASE ((uint32_t)(0x40000000 + 0x23400))
#endif

	usbd_initialize(0, USBHS_BASE, usbd_event_handler);
}
