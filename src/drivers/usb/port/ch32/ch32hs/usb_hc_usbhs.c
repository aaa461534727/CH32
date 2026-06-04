/*
 * CH32 USBHS Host Controller Driver
 *
 * 适用于 CH32V305/307/317 系列 MCU 的 USB 高速主机控制器驱动。
 * 基于 CherryUSB HCD 接口，运行于 FreeRTOS 之上。
 *
 * 硬件特性：
 *   - 内嵌 USB2.0 控制器 + PHY，支持 HS/FS/LS
 *   - 单组双向主机端点（TX + RX），最大包长 1024 字节
 *   - DMA 直接访问端点缓冲区
 *   - INT_BUSY 机制：UIF_TRANSFER 未清零前 SIE 自动暂停
 *
 * 中断策略（ISR 分层设计）：
 *   WCH HPE 快速中断不切换栈指针，不能安全调用 FreeRTOS API。
 *   因此将中断事件分为两类：
 *
 *   TRANSFER（高频，每次 USB 事务触发）：
 *     ISR 仅保存 INT_ST/RX_LEN 寄存器快照，清除标志，设置 g_xfer_done。
 *     INT_BUSY=1 保证 ISR 执行时 SIE 已暂停，寄存器值稳定。
 *     任务侧通过短自旋 + taskYIELD 检测 g_xfer_done 标志。
 *
 *   DETECT（低频，仅设备插拔触发）：
 *     ISR 直接调用 usbh_hub_thread_wakeup 唤醒 Hub 线程。
 *     因为极少触发，在当前任务栈上的额外开销可控。
 *
 * 防死锁设计：
 *   等待循环中直接读硬件 MIS_ST.DEV_ATTACH 位检测设备拔除，
 *   不依赖需要 Hub 线程处理才能更新的软件状态 hport->connected。
 *
 * Copyright (c) 2026, OrayOS Team
 *
 */

#include "usbh_core.h"
#include "usbh_hub.h"
#include "usb_ch32_usbhs_reg.h"
#include "debug.h"
#include "ch32v30x.h"
#include "ch32v30x_conf.h"


/* ========================================================================
 * 常量与配置
 * ======================================================================== */

#ifndef USBHS_MAX_PACKET_SIZE
#define USBHS_MAX_PACKET_SIZE 512
#endif

/* 事务等待参数 */
#define XFER_SPIN_THRESHOLD  256   /* 自旋次数阈值，超过后 taskYIELD */
#define XFER_NO_RESPONSE_MAX 3     /* 设备无应答（res=0）最大重试次数 */
#define XFER_ERROR_RETRY_MAX 15    /* 其他错误最大重试次数 */

/* ========================================================================
 * 全局状态
 * ======================================================================== */

static struct usbh_bus *g_usbhs_bus;

/* 递归互斥锁：CH32 USBHS 只有一组主机端点，所有传输必须串行化 */
static usb_osal_mutex_t g_usbhs_mutex;
static usb_osal_mq_t g_usbhs_async_mq;
static usb_osal_thread_t g_usbhs_async_thread;
static volatile uint8_t g_usbhs_async_running;

/*
 * ISR → 任务通信（TRANSFER 事件）
 *
 * ISR 在 UIF_TRANSFER 触发时保存寄存器快照到这三个变量，
 * 然后设置 g_xfer_done=1 通知任务侧。
 * INT_BUSY=1 保证 ISR 读取时 SIE 已暂停，数据一致。
 */
static volatile uint8_t  g_xfer_done;    /* ISR 置 1，任务侧清 0 后发起下一次事务 */
static volatile uint8_t  g_xfer_int_st;  /* INT_ST 快照：应答 PID + TOG_OK */
static volatile uint16_t g_xfer_rx_len;  /* RX_LEN 快照：IN 事务接收字节数 */

/* 根 Hub 端口状态标志 —— ISR(DETECT) 设置，roothub_control 读取/清除 */
volatile uint8_t g_port_change;
volatile uint8_t g_port_reset_change;

/* usb_osal_freertos.c 通过此变量判断是否处于中断上下文 */
volatile uint8_t g_usb_irq_nesting;

/* 调试计数器（外部可见，供 shell 命令查询） */
volatile uint32_t g_usbhs_irq_cnt;
volatile uint32_t g_usbh_submit_cnt;
volatile uint32_t g_usbhs_detect_cnt;
volatile uint32_t g_usbhs_init_step;

/* DMA 安全的哑缓冲区，用于状态阶段等不需要实际数据的传输 */
static uint8_t g_usbhs_dummy_buf[64] __attribute__((aligned(4)));

#define USBHS_ASYNC_URB_QUEUE_LEN 32

static int ch32_submit_urb_locked(struct usbh_urb *urb);
static void usbhs_async_worker(CONFIG_USB_OSAL_THREAD_SET_ARGV);

/* ========================================================================
 * 内部辅助函数
 * ======================================================================== */

/**
 * ch32_usbhs_low_level_init - 初始化 USBHS 时钟和 PHY
 *
 * CH32V30x_D8C / CH32V317 系列需要配置 USBHS PLL 和 48MHz 时钟源。
 */
static void ch32_usbhs_low_level_init(void)
{
#if defined(CH32V30x_D8C)
	RCC_USBCLK48MConfig(RCC_USBCLK48MCLKSource_USBPHY);
	RCC_USBHSPLLCLKConfig(RCC_HSBHSPLLCLKSource_HSE);
	RCC_USBHSConfig(RCC_USBPLL_Div2);
	RCC_USBHSPLLCKREFCLKConfig(RCC_USBHSPLLCKREFCLK_4M);
	RCC_USBHSPHYPLLALIVEcmd(ENABLE);
#endif
	RCC_AHBPeriphClockCmd(RCC_AHBPeriph_USBHS, ENABLE);
}

/**
 * ch32_dev_connected - 检测设备是否仍然连接
 *
 * 同时检查软件状态和硬件寄存器，避免死锁：
 * - hport->connected 由 Hub 线程在处理断开事件后清除（可能延迟）
 * - MIS_ST.DEV_ATTACH 由硬件实时更新（设备拔除瞬间变 0）
 *
 * 在等待循环中必须使用此函数而非仅检查 hport->connected，
 * 否则当 Hub 线程等待 mutex（被当前传输持有）时会形成死锁。
 */
static inline int ch32_dev_connected(struct usbh_hubport *hport)
{
	return hport->connected && (USBHSH->MIS_ST & USBHS_UMS_DEV_ATTACH);
}

/**
 * ch32_wait_xfer_done - 等待 ISR 设置 g_xfer_done 标志
 *
 * 两阶段等待策略：
 *   1. 短自旋（XFER_SPIN_THRESHOLD 次）：HS 事务通常在微秒级完成
 *   2. taskYIELD 让出 CPU：每次回来检查标志，同时递减超时
 *
 * @return 0=成功, -USB_ERR_NOTCONN=设备断开, -USB_ERR_TIMEOUT=超时
 */
static int ch32_wait_xfer_done(struct usbh_hubport *hport, uint32_t timeout)
{
	uint32_t spin = 0;

	while (!g_xfer_done) {
		if (!ch32_dev_connected(hport)) {
			USBHSH->HOST_EP_PID = 0;
			return -USB_ERR_NOTCONN;
		}
		if (++spin < XFER_SPIN_THRESHOLD)
			continue;
		taskYIELD();
		spin = 0;
		if (timeout != 0xFFFFFFFF) {
			if (timeout == 0) {
				USBHSH->HOST_EP_PID = 0;
				return -USB_ERR_TIMEOUT;
			}
			timeout--;
		}
	}
	return 0;
}

/**
 * ch32_pt_transact - 执行单次 USB 事务（SETUP/IN/OUT）
 *
 * 操作流程：
 *   1. 设置 toggle 位
 *   2. 清除 g_xfer_done，写 HOST_EP_PID 启动事务，清 UIF_TRANSFER 解除 SIE 暂停
 *   3. 等待 ISR 完成：ISR 保存 INT_ST/RX_LEN 快照 → 停止传输 → 清标志 → 设 g_xfer_done
 *   4. 解析 ISR 快照中的应答 PID，返回结果
 *
 * 重试策略：
 *   - ACK / TOG_OK / NYET → 成功返回
 *   - NAK → 返回 -USB_ERR_NAK，由调用者决定是否重试
 *   - STALL → 返回 -USB_ERR_STALL
 *   - 无应答（res=0）→ 重试最多 XFER_NO_RESPONSE_MAX 次
 *   - 其他错误 → 重试最多 XFER_ERROR_RETRY_MAX 次
 *
 * 注意：HOST_EP_PID 写入和 INT_FG 清除的顺序遵循 WCH 参考代码：
 * 先写 PID 启动传输，再清 UIF_TRANSFER 允许硬件运行。
 */
static int ch32_pt_transact(struct usbh_urb *urb, uint8_t pid, uint8_t ep_num,
			    uint8_t toggle, uint32_t timeout)
{
	struct usbh_hubport *hport = urb->hport;
	int retry_cnt = 0;
	int ret;
	uint8_t int_st;
	uint8_t res;

	do {
		USBHSH->HOST_TX_CTRL = USBHSH->HOST_RX_CTRL = toggle;

		g_xfer_done = 0;
		USBHSH->HOST_EP_PID = (pid << 4) | (ep_num & 0x0F);
		USBHSH->INT_FG = USBHS_UIF_TRANSFER;

		ret = ch32_wait_xfer_done(hport, timeout);
		if (ret < 0)
			return ret;

		/* 从 ISR 快照解析应答 */
		int_st = g_xfer_int_st;
		res = int_st & USBHS_UH_R_RES_MASK;

		/* 成功判定 */
		if (res == USB_PID_ACK ||
		    (pid == USB_PID_IN && (int_st & USBHS_UH_R_TOG_OK)) ||
		    (pid == USB_PID_OUT && res == USBHS_UH_R_RES_NYET))
			return 0;

		if (res == USBHS_UH_R_RES_STALL)
			return -USB_ERR_STALL;

		if (res == USB_PID_NAK)
			return -USB_ERR_NAK;

		/* 设备无应答（res=0）：可能是速度协商后的短暂无响应 */
		if (res == 0) {
			if (retry_cnt++ > XFER_NO_RESPONSE_MAX)
				return -USB_ERR_TIMEOUT;
			usb_osal_msleep(1);
			if (!ch32_dev_connected(hport))
				return -USB_ERR_NOTCONN;
			USBHSH->DEV_AD = hport->dev_addr;
			continue;
		}

		/* 其他异常应答：重试 */
		if (retry_cnt++ > XFER_ERROR_RETRY_MAX) {
			USB_LOG_ERR("HCD: pid=%02x st=%02x res=%02x ep=%d retry=%d\r\n",
				    pid, int_st, res, ep_num, retry_cnt - 1);
			return -USB_ERR_IO;
		}

		usb_osal_msleep(1);
		if (!ch32_dev_connected(hport))
			return -USB_ERR_NOTCONN;
		USBHSH->DEV_AD = hport->dev_addr;

	} while (1);
}

/**
 * ch32_transact_with_nak_retry - 执行事务并自动处理 NAK 重试
 *
 * 收到 NAK 时释放 mutex 让其他任务运行（如 Hub 线程处理断开），
 * 等待 1ms 后重新获取 mutex 继续重试。
 *
 * @return 0=成功, 负值=错误码
 */
static int ch32_transact_with_nak_retry(struct usbh_urb *urb, uint8_t pid,
					uint8_t ep_num, uint8_t toggle,
					uint32_t *timeout)
{
	struct usbh_hubport *hport = urb->hport;
	int ret;

	while (1) {
		USBHSH->DEV_AD = hport->dev_addr;
		ret = ch32_pt_transact(urb, pid, ep_num, toggle, *timeout);
		if (ret != -USB_ERR_NAK)
			return ret;

		/* NAK 重试：释放锁让其他任务有机会运行 */
		usb_osal_mutex_give(g_usbhs_mutex);
		usb_osal_msleep(1);
		usb_osal_mutex_take(g_usbhs_mutex);

		if (!hport->connected)
			return -USB_ERR_NOTCONN;
		if (*timeout != 0xFFFFFFFF) {
			if (*timeout == 0)
				return -USB_ERR_TIMEOUT;
			(*timeout)--;
		}
	}
}

/**
 * ch32_control_transfer - 执行完整的控制传输（SETUP + DATA + STATUS）
 */
static int ch32_control_transfer(struct usbh_urb *urb, uint8_t ep_num,
				 uint16_t mps)
{
	uint8_t *buf = urb->transfer_buffer;
	uint8_t is_in;
	uint8_t toggle;
	uint8_t status_pid;
	uint16_t rxlen;
	uint32_t len = urb->transfer_buffer_length;
	uint32_t timeout = urb->timeout;
	uint32_t xfered;
	uint32_t pkt;
	int ret;

	/* ---- SETUP 阶段 ---- */
	USBHSH->HOST_TX_DMA = (uint32_t)urb->setup;
	USBHSH->HOST_TX_LEN = 8;
	ret = ch32_transact_with_nak_retry(urb, USB_PID_SETUP, ep_num,
					   USBHS_UH_T_TOG_DATA0, &timeout);
	if (ret < 0)
		return ret;

	/* ---- DATA 阶段 ---- */
	if (len > 0) {
		is_in = (urb->setup->bmRequestType & 0x80);
		toggle = USBHS_UH_T_TOG_DATA1;
		xfered = 0;

		while (xfered < len) {
			pkt = len - xfered;
			if (pkt > mps)
				pkt = mps;
			if (pkt > 1024)
				pkt = 1024;

			if (is_in) {
				USBHSH->HOST_RX_DMA = (uint32_t)(buf + xfered);
				USBHSH->HOST_RX_MAX_LEN = pkt;
				ret = ch32_transact_with_nak_retry(
					urb, USB_PID_IN, ep_num, toggle,
					&timeout);
				if (ret < 0)
					return ret;
				rxlen = g_xfer_rx_len;
				xfered += rxlen;
				if (rxlen < mps)
					break;
			} else {
				USBHSH->HOST_TX_DMA = (uint32_t)(buf + xfered);
				USBHSH->HOST_TX_LEN = pkt;
				ret = ch32_transact_with_nak_retry(
					urb, USB_PID_OUT, ep_num, toggle,
					&timeout);
				if (ret < 0)
					return ret;
				xfered += pkt;
			}
			toggle ^= USBHS_UH_T_TOG_DATA1;
		}
		urb->actual_length = xfered;
	}

	/* ---- STATUS 阶段 ---- */
	status_pid = (urb->setup->bmRequestType & 0x80) ?
			     USB_PID_OUT :
			     USB_PID_IN;
	USBHSH->HOST_TX_LEN = 0;
	if (status_pid == USB_PID_IN) {
		USBHSH->HOST_RX_DMA = (uint32_t)g_usbhs_dummy_buf;
		USBHSH->HOST_RX_MAX_LEN = mps;
	} else {
		USBHSH->HOST_TX_DMA = (uint32_t)g_usbhs_dummy_buf;
	}
	return ch32_transact_with_nak_retry(urb, status_pid, ep_num,
					    USBHS_UH_T_TOG_DATA1, &timeout);
}

/**
 * ch32_bulk_intr_transfer - 执行批量或中断传输
 */
static int ch32_bulk_intr_transfer(struct usbh_urb *urb, uint8_t ep_num,
				   uint8_t is_in, uint16_t mps)
{
	uint8_t *buf = urb->transfer_buffer;
	uint16_t rxlen;
	uint32_t len = urb->transfer_buffer_length;
	uint32_t timeout = urb->timeout;
	uint8_t toggle = urb->data_toggle ? USBHS_UH_T_TOG_DATA1 :
					    USBHS_UH_T_TOG_DATA0;
	uint32_t xfered = 0;
	uint32_t pkt;
	int ret;

	/* 零长度包 */
	if (len == 0 && !is_in) {
		USBHSH->HOST_TX_LEN = 0;
		ret = ch32_transact_with_nak_retry(urb, USB_PID_OUT, ep_num,
						   toggle, &timeout);
		if (ret == 0)
			urb->data_toggle ^= 1;
		return ret;
	}

	while (xfered < len) {
		pkt = len - xfered;
		if (pkt > mps)
			pkt = mps;
		if (pkt > 1024)
			pkt = 1024;

		if (is_in) {
			USBHSH->HOST_RX_DMA = (uint32_t)(buf + xfered);
			USBHSH->HOST_RX_MAX_LEN = pkt;
			ret = ch32_transact_with_nak_retry(
				urb, USB_PID_IN, ep_num, toggle, &timeout);
			if (ret < 0)
				return ret;
			rxlen = g_xfer_rx_len;
			xfered += rxlen;
			toggle ^= USBHS_UH_T_TOG_DATA1;
			if (rxlen < mps)
				break;
		} else {
			USBHSH->HOST_TX_DMA = (uint32_t)(buf + xfered);
			USBHSH->HOST_TX_LEN = pkt;
			ret = ch32_transact_with_nak_retry(
				urb, USB_PID_OUT, ep_num, toggle, &timeout);
			if (ret < 0)
				return ret;
			xfered += pkt;
			toggle ^= USBHS_UH_T_TOG_DATA1;
		}
	}

	urb->actual_length = xfered;
	urb->data_toggle = (toggle ? 1 : 0);
	return 0;
}

/* ========================================================================
 * 端口复位
 * ======================================================================== */

/**
 * usbh_reset_port - 复位 USB 端口并检测设备速度
 *
 * 复位流程：
 *   1. 将主机速度设为 HS（探测默认值）
 *   2. 发送 USB 总线复位信号（≥10ms）
 *   3. 清除复位期间产生的虚假 DETECT 标志
 *   4. 读取 SPEED_TYPE 寄存器，将主机速度调整为设备实际速度
 *      （HS 主机连接 FS 设备时必须降速，否则握手会死锁）
 */
static int usbh_reset_port(const uint8_t port)
{
	uint8_t spd;

	(void)port;

	USBHSH->CONTROL = (USBHSH->CONTROL & ~USBHS_UC_SPEED_TYPE) |
			  USBHS_UC_SPEED_HIGH;
	usb_osal_msleep(1);

	USBHSH->DEV_AD = 0x00;

	USBHSH->HOST_CTRL |= USBHS_UH_TX_BUS_RESET;
	usb_osal_msleep(11);
	USBHSH->HOST_CTRL &= ~USBHS_UH_TX_BUS_RESET;

	/* 清除复位期间的虚假 DETECT（仅在设备仍连接时清除） */
	if ((USBHSH->INT_FG & USBHS_UIF_DETECT) &&
	    (USBHSH->MIS_ST & USBHS_UMS_DEV_ATTACH))
		USBHSH->INT_FG = USBHS_UIF_DETECT;

	usb_osal_msleep(2);

	/* 根据实际协商速度调整主机 MAC 工作速率 */
	if (USBHSH->MIS_ST & USBHS_UMS_DEV_ATTACH) {
		spd = USBHSH->SPEED_TYPE & 0x03;
		if (spd == 2) /* Low Speed */
			USBHSH->CONTROL = (USBHSH->CONTROL & ~USBHS_UC_SPEED_TYPE) |
					  USBHS_UC_SPEED_LOW;
		else if (spd == 0) /* Full Speed */
			USBHSH->CONTROL = (USBHSH->CONTROL & ~USBHS_UC_SPEED_TYPE) |
					  USBHS_UC_SPEED_FULL;
		/* spd == 1 (High Speed) 已在函数开头设置 */
	}

	return 0;
}

/* ========================================================================
 * CherryUSB HCD 接口实现
 * ======================================================================== */

/**
 * usb_hc_init - 初始化 USB 主机控制器
 *
 * 初始化顺序：
 *   1. 使能时钟和 PHY
 *   2. 软复位 SIE
 *   3. 配置主机模式、HS、DMA、INT_BUSY
 *   4. 设置 DMA 地址和端点配置
 *   5. 使能 DETECT + TRANSFER 中断
 *   6. 创建互斥锁，使能 NVIC
 *   7. 检查是否已有设备连接
 */
int usb_hc_init(struct usbh_bus *bus)
{
	g_usbhs_bus = bus;

	ch32_usbhs_low_level_init();
	usb_osal_msleep(1);

	/* 软复位 SIE 和 FIFO */
	USBHSH->CONTROL = USBHS_UC_CLR_ALL | USBHS_UC_RESET_SIE;
	usb_osal_msleep(1);
	USBHSH->CONTROL = 0;
	USBHSH->HOST_CTRL = 0;
	usb_osal_msleep(1);

	/*
	 * 主机模式 | 高速 | INT_BUSY | DMA
	 *
	 * INT_BUSY (bit3) 关键作用：
	 *   UIF_TRANSFER 置位后 SIE 自动暂停，保证 ISR 读取 INT_ST/RX_LEN 时
	 *   寄存器值不会被后续总线活动覆盖。ISR 清除 UIF_TRANSFER 后暂停解除。
	 */
	USBHSH->CONTROL = USBHS_UC_HOST_MODE | USBHS_UC_SPEED_HIGH |
			  USBHS_UC_INT_BUSY | USBHS_UC_DMA_EN;

	USBHSH->HOST_RX_DMA = (uint32_t)g_usbhs_dummy_buf;
	USBHSH->HOST_TX_DMA = (uint32_t)g_usbhs_dummy_buf;
	USBHSH->HOST_EP_CONFIG = USBHS_UH_EP_TX_EN | USBHS_UH_EP_RX_EN;
	USBHSH->HOST_RX_MAX_LEN = USBHS_MAX_PACKET_SIZE;

	USBHSH->INT_FG = 0xFF;
	USBHSH->INT_EN = USBHS_UIE_DETECT | USBHS_UIE_TRANSFER;

	USBHSH->HOST_CTRL = USBHS_UH_PHY_SUSPENDM;

	if (!g_usbhs_mutex)
		g_usbhs_mutex = usb_osal_mutex_create();
	if (!g_usbhs_async_mq)
		g_usbhs_async_mq =
			usb_osal_mq_create(USBHS_ASYNC_URB_QUEUE_LEN);
	if (!g_usbhs_async_thread && g_usbhs_async_mq) {
		g_usbhs_async_running = 1;
		g_usbhs_async_thread = usb_osal_thread_create(
			"usbhs_async", 1024, CONFIG_USBHOST_PSC_PRIO,
			usbhs_async_worker, NULL);
	}

	NVIC_EnableIRQ(USBHS_IRQn);

	/* 如果设备在初始化前已插入，主动触发枚举 */
	if (USBHSH->MIS_ST & USBHS_UMS_DEV_ATTACH) {
		g_port_change = 1;
		if (g_usbhs_bus) {
			g_usbhs_bus->hcd.roothub_intbuf[0] = (1 << 1);
			usbh_hub_thread_wakeup(&g_usbhs_bus->hcd.roothub);
		}
	}

	return 0;
}

int usb_hc_deinit(struct usbh_bus *bus)
{
	(void)bus;
	if (g_usbhs_async_thread) {
		g_usbhs_async_running = 0;
		usb_osal_thread_delete(g_usbhs_async_thread);
		g_usbhs_async_thread = NULL;
	}
	if (g_usbhs_async_mq) {
		usb_osal_mq_delete(g_usbhs_async_mq);
		g_usbhs_async_mq = NULL;
	}
	NVIC_DisableIRQ(USBHS_IRQn);
	USBHSH->INT_EN = 0;
	USBHSH->CONTROL = USBHS_UC_CLR_ALL | USBHS_UC_RESET_SIE;
	g_usbhs_bus = NULL;
	return 0;
}

uint16_t usbh_get_frame_number(struct usbh_bus *bus)
{
	(void)bus;
	return USBHSH->FRAME_NO;
}

/**
 * usbh_roothub_control - 处理根 Hub 标准控制请求
 *
 * CherryUSB 核心通过此接口查询/控制虚拟根 Hub 的端口状态。
 * 端口状态由硬件寄存器和 ISR 设置的软件标志共同构成。
 */
int usbh_roothub_control(struct usbh_bus *bus, struct usb_setup_packet *setup,
			 uint8_t *buf)
{
	uint32_t status;
	uint8_t spd;

	(void)bus;

	if (usb_osal_mutex_take(g_usbhs_mutex) < 0)
		return -USB_ERR_IO;

	if (setup->bmRequestType & USB_REQUEST_RECIPIENT_DEVICE) {
		switch (setup->bRequest) {
		case USB_REQUEST_GET_STATUS:
			buf[0] = buf[1] = 0;
			break;
		case USB_REQUEST_SET_ADDRESS:
			USBHSH->DEV_AD = setup->wValue;
			break;
		case USB_REQUEST_GET_DESCRIPTOR:
			break;
		}
	} else if (setup->bmRequestType & USB_REQUEST_RECIPIENT_OTHER) {
		switch (setup->bRequest) {
		case USB_REQUEST_CLEAR_FEATURE:
			if (setup->wValue == HUB_PORT_FEATURE_C_CONNECTION) {
				g_port_change = 0;
				USBHSH->INT_FG = USBHS_UIF_DETECT;
			} else if (setup->wValue == HUB_PORT_FEATURE_C_RESET) {
				g_port_reset_change = 0;
			}
			break;

		case USB_REQUEST_SET_FEATURE:
			if (setup->wValue == HUB_PORT_FEATURE_RESET) {
				usbh_reset_port(setup->wIndex);
				g_port_reset_change = 1;
				USBHSH->HOST_CTRL |= USBHS_UH_SOF_EN;
			} else if (setup->wValue == HUB_PORT_FEATURE_ENABLE) {
				USBHSH->HOST_CTRL |= USBHS_UH_SOF_EN;
			}
			break;

		case USB_REQUEST_GET_STATUS: {
			status = HUB_PORT_STATUS_POWER;

			/*
			 * 硬件防抖：速度协商期间 DEV_ATTACH 可能短暂消失。
			 * 首次读取为 0 时延迟 20ms 重试，避免误判断开。
			 */
			if (USBHSH->MIS_ST & USBHS_UMS_DEV_ATTACH) {
				status |= HUB_PORT_STATUS_CONNECTION;
			} else {
				usb_osal_msleep(20);
				if (USBHSH->MIS_ST & USBHS_UMS_DEV_ATTACH)
					status |= HUB_PORT_STATUS_CONNECTION;
			}

			if (USBHSH->HOST_CTRL & USBHS_UH_SOF_EN)
				status |= HUB_PORT_STATUS_ENABLE;

			spd = USBHSH->SPEED_TYPE & 0x03;
			if (spd == 2)
				status |= HUB_PORT_STATUS_LOW_SPEED;
			else if (spd == 1)
				status |= HUB_PORT_STATUS_HIGH_SPEED;

			if (g_port_change)
				status |= (uint32_t)HUB_PORT_STATUS_C_CONNECTION << 16;
			if (g_port_reset_change)
				status |= (uint32_t)HUB_PORT_STATUS_C_RESET << 16;

			*(uint32_t *)buf = status;
			break;
		}
		}
	}

	usb_osal_mutex_give(g_usbhs_mutex);
	return 0;
}

/**
 * usbh_submit_urb - 提交 USB 请求块
 *
 * CherryUSB 核心的统一传输入口。根据端点类型分发到对应的传输函数。
 * 整个传输过程持有 g_usbhs_mutex，保证对 SIE 寄存器的独占访问。
 */
static int ch32_submit_urb_locked(struct usbh_urb *urb)
{
	struct usbh_hubport *hport = urb->hport;
	uint8_t ep_addr = urb->ep->bEndpointAddress;
	uint8_t ep_num  = ep_addr & 0x7F;
	uint8_t ep_type = urb->ep->bmAttributes & USB_ENDPOINT_TYPE_MASK;
	uint16_t mps = USB_GET_MAXPACKETSIZE(urb->ep->wMaxPacketSize);
	int ret;

	USBHSH->DEV_AD = hport->dev_addr;

	if (ep_type == USB_ENDPOINT_TYPE_CONTROL && urb->setup) {
		ret = ch32_control_transfer(urb, ep_num, mps);
	} else if (ep_type == USB_ENDPOINT_TYPE_BULK ||
		   ep_type == USB_ENDPOINT_TYPE_INTERRUPT) {
		ret = ch32_bulk_intr_transfer(urb, ep_num,
					      (ep_addr & 0x80), mps);
	} else {
		ret = -USB_ERR_INVAL;
	}

	return ret;
}

static void usbhs_async_worker(CONFIG_USB_OSAL_THREAD_SET_ARGV)
{
	uintptr_t msg;
	struct usbh_urb *urb;
	int ret;
	int cb_ret;
	uint8_t async_mode;

	(void)CONFIG_USB_OSAL_THREAD_GET_ARGV;
	while (g_usbhs_async_running) {
		msg = 0;
		if (usb_osal_mq_recv(g_usbhs_async_mq, &msg,
				     USB_OSAL_WAITING_FOREVER) < 0) {
			continue;
		}
		urb = (struct usbh_urb *)msg;
		if (!urb) {
			continue;
		}
		async_mode = (urb->timeout == 0) ? 1 : 0;

		if (!urb->hport || !urb->ep || !urb->hport->connected) {
			ret = -USB_ERR_NOTCONN;
		} else {
			if (usb_osal_mutex_take(g_usbhs_mutex) < 0) {
				ret = -USB_ERR_IO;
			} else {
				if (async_mode) {
					urb->timeout = 5;
				}
				ret = ch32_submit_urb_locked(urb);
				if (async_mode) {
					urb->timeout = 0;
				}
				usb_osal_mutex_give(g_usbhs_mutex);
			}
		}

		if (async_mode &&
		    (ret == -USB_ERR_TIMEOUT || ret == -USB_ERR_NAK)) {
			/*
			 * 异步短轮询下，NAK/超时视为“本轮无数据”，
			 * 通过 0 字节回调让上层决定是否重提交流程。
			 */
			ret = 0;
			urb->actual_length = 0;
		}

		urb->errorcode = ret;
		cb_ret = (ret < 0) ? ret : (int)urb->actual_length;
		if (urb->complete) {
			urb->complete(urb->arg, cb_ret);
		}
	}
}

int usbh_submit_urb(struct usbh_urb *urb)
{
	int ret;

	if (!urb)
		return -USB_ERR_INVAL;
	g_usbh_submit_cnt++;
	if (!urb->hport->connected)
		return -USB_ERR_NOTCONN;

	/*
	 * CherryUSB 约定 timeout=0 表示异步提交。
	 * 这里入队后立即返回，由异步线程完成真实传输。
	 */
	if (urb->timeout == 0) {
		if (!urb->complete) {
			return -USB_ERR_INVAL;
		}
		urb->errorcode = 0;
		ret = usb_osal_mq_send(g_usbhs_async_mq, (uintptr_t)urb);
		return ret < 0 ? ret : 0;
	}

	if (usb_osal_mutex_take(g_usbhs_mutex) < 0)
		return -USB_ERR_IO;
	ret = ch32_submit_urb_locked(urb);
	usb_osal_mutex_give(g_usbhs_mutex);
	return ret;
}

int usbh_kill_urb(struct usbh_urb *urb)
{
	if (urb) {
		/* 异步路径的尽力取消：清除回调，避免后续触发。 */
		urb->complete = NULL;
		urb->arg = NULL;
	}
	return 0;
}

/* ========================================================================
 * 中断处理
 * ======================================================================== */

/**
 * USBHS_IRQHandler - USBHS 中断服务程序
 *
 * 使用 WCH HPE 快速中断属性（硬件压栈，不切换栈指针）。
 *
 * TRANSFER 事件（每次 USB 事务完成触发）：
 *   INT_BUSY=1 保证此刻 SIE 已暂停，INT_ST 和 RX_LEN 值稳定。
 *   操作顺序：保存快照 → 停止传输 → 清标志（解除暂停）→ 设 g_xfer_done。
 *   不调用任何 FreeRTOS API，避免栈溢出风险。
 *
 * DETECT 事件（设备插拔触发，极低频率）：
 *   必须立即唤醒 Hub 线程启动枚举/断开处理。
 *   通过 g_usb_irq_nesting 标记中断上下文，使 usb_osal_mq_send
 *   走 xQueueSendFromISR 路径。因为极少触发，栈开销可控。
 */
void USBHS_IRQHandler(void) __attribute__((interrupt("WCH-Interrupt-fast")));
void USBHS_IRQHandler(void)
{
	g_usbhs_irq_cnt++;

	if (USBHSH->INT_FG & USBHS_UIF_TRANSFER) {
		g_xfer_int_st = USBHSH->INT_ST;
		g_xfer_rx_len = USBHSH->RX_LEN;
		USBHSH->HOST_EP_PID = 0;
		USBHSH->INT_FG = USBHS_UIF_TRANSFER;
		g_xfer_done = 1;
	}

	if (USBHSH->INT_FG & USBHS_UIF_DETECT) {
		USBHSH->INT_FG = USBHS_UIF_DETECT;
		g_usbhs_detect_cnt++;
		g_port_change = 1;
		g_usb_irq_nesting++;
		if (g_usbhs_bus) {
			g_usbhs_bus->hcd.roothub_intbuf[0] = (1 << 1);
			usbh_hub_thread_wakeup(&g_usbhs_bus->hcd.roothub);
		}
		g_usb_irq_nesting--;
	}
}

