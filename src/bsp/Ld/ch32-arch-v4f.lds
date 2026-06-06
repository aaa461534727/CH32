#include <config.h>

ENTRY( _start )

__stack_size = 2048;

PROVIDE( _stack_size = __stack_size );

/*
 *  OrayOS-Tiny 在 CH32V30X MCU 的 Flash 分区表
 *
 *  FLASH_ZW  = Zero-Wait (0-等待) Flash，用于系统关键代码，CPU 零等待访问
 *  FLASH_NZW = Non-Zero-Wait Flash，默认代码区域，访问有等待周期
 *
 *  地址范围 (Offset)      分区名称          大小 (KB)     说明 / 用途
 *  +-------------------+-----------------+----------+-----------------------+
 *  | 0x0000 0000       |                 |          |                       |
 *  |       |           |   Bootloader    |    4K    |       引导程序         |
 *  | 0x0000 0FFF       |                 |          |                       |
 *  +-------------------+-----------------+----------+-----------------------+
 *  | 0x0000 1000       |                 |          |                       |
 *  |       |           |   FLASH_ZW      |  124K    | 系统内核/驱动(零等待)   |
 *  | 0x0001 FFFF       |                 |          |                       |
 *  +-------------------+-----------------+----------+-----------------------+
 *  | 0x0002 0000       |                 |          |                       |
 *  |       |           |   FLASH_NZW     |  335K    | 默认代码区(非零等待)    |
 *  | 0x0007 3BFF       |                 |          |                       |
 *  +-------------------+-----------------+----------+-----------------------+
 *  | 0x0007 3C00       |                 |          |                       |
 *  |       |           |      NVRAM      |   16K    | 配置参数(非易失性参数存储)|
 *  | 0x0007 7BFF       |                 |          |                       |
 *  +-------------------+-----------------+----------+-----------------------+
 *  | 0x0007 7C00       |                 |          |                       |
 *  |       |           |   ProductInfo   |    1K    | 产品出厂信息 (只读)      |
 *  | 0x0007 7FFF       |                 |          |                       |
 *  +-------------------+-----------------+----------+-----------------------+
 *
 */
MEMORY
{
    FLASH_ZW (rx)  : ORIGIN = 0x08002000, LENGTH = 0x0001E000   /* 120KB */
    FLASH_NZW (rx) : ORIGIN = 0x08020000, LENGTH = 0x0003F400   /* 253KB */
    LITTLEFS_STORAGE (rw) : ORIGIN = 0x0805F400, LENGTH = 0x0000C000   /* 48KB */
	NVRAM (rw) : ORIGIN = CONFIG_NVRAM_OFFSET, LENGTH = CONFIG_NVRAM_SIZE
	ProductInfo (rw) : ORIGIN = CONFIG_PRODUCT_CONFIG_OFFSET, LENGTH = 0x400 /* 1KB */
	RAM (xrw) : ORIGIN = 0x20000000, LENGTH = CONFIG_MCU_SRAM_SIZE  /* CONFIG_MCU_SRAM_SIZE = 192K */
}

SECTIONS
{

	/* ================================================================
	 * FLASH_ZW region: startup, vectors, and critical system code
	 * Only explicitly listed modules go here for zero-wait access.
	 * ================================================================ */

	.init :
	{
		_sinit = .;
		. = ALIGN(4);
		KEEP(*(SORT_NONE(.init)))
		. = ALIGN(4);
		_einit = .;
	} >FLASH_ZW AT>FLASH_ZW

	.vector :
	{
		*(.vector);
		. = ALIGN(64);
	} >FLASH_ZW AT>FLASH_ZW

	/*
	 * .text_zw: Critical code placed in FLASH_ZW (zero-wait).
	 *
	 * Each sub-directory produces up to two relocatable objects:
	 *   built-in.o     — obj-zw-y + asm-y  (zero-wait, -fno-lto)
	 *   built-in-nzw.o — obj-y             (non-zero-wait, default)
	 * Only built-in.o is matched here; built-in-nzw.o falls through
	 * to the default .text section in FLASH_NZW.
	 */
	.text_zw :
	{
		. = ALIGN(4);
		*(.text_zw)
		*(.text_zw.*)

		/* BSP: startup, core, peripheral HAL drivers */
		*bsp/built-in.o(.text .text.* .rodata .rodata.*)

		/* Core: interrupt handlers, system init */
		*core/built-in.o(.text .text.* .rodata .rodata.*)

		/* FreeRTOS kernel */
		*FreeRTOS/built-in.o(.text .text.* .rodata .rodata.*)

		/* Board-level drivers */
		*drivers/built-in.o(.text .text.* .rodata .rodata.*)

		/* LwIP core (TCP/IP stack, protocols, API, DHCP, DNS) */
		*net/built-in.o(.text .text.* .rodata .rodata.*)

		/* Main: system init, network task entry */
		*main/built-in.o(.text .text.* .rodata .rodata.*)

		. = ALIGN(4);
	} >FLASH_ZW AT>FLASH_ZW

	.fini :
	{
		KEEP(*(SORT_NONE(.fini)))
		. = ALIGN(4);
	} >FLASH_ZW AT>FLASH_ZW

	PROVIDE( _etext = . );
	PROVIDE( _eitcm = . );

	.preinit_array :
	{
		PROVIDE_HIDDEN (__preinit_array_start = .);
		KEEP (*(.preinit_array))
		PROVIDE_HIDDEN (__preinit_array_end = .);
	} >FLASH_ZW AT>FLASH_ZW

	.init_array :
	{
		PROVIDE_HIDDEN (__init_array_start = .);
		KEEP (*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
		KEEP (*(.init_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .ctors))
		PROVIDE_HIDDEN (__init_array_end = .);
	} >FLASH_ZW AT>FLASH_ZW

	.fini_array :
	{
		PROVIDE_HIDDEN (__fini_array_start = .);
		KEEP (*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
		KEEP (*(.fini_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .dtors))
		PROVIDE_HIDDEN (__fini_array_end = .);
	} >FLASH_ZW AT>FLASH_ZW

	.ctors :
	{
		KEEP (*crtbegin.o(.ctors))
		KEEP (*crtbegin?.o(.ctors))
		KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .ctors))
		KEEP (*(SORT(.ctors.*)))
		KEEP (*(.ctors))
	} >FLASH_ZW AT>FLASH_ZW

	.dtors :
	{
		KEEP (*crtbegin.o(.dtors))
		KEEP (*crtbegin?.o(.dtors))
		KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
		KEEP (*(SORT(.dtors.*)))
		KEEP (*(.dtors))
	} >FLASH_ZW AT>FLASH_ZW

	/* ================================================================
	 * FLASH_NZW region: default code destination.
	 * All code not explicitly placed in FLASH_ZW lands here.
	 * ================================================================ */

	.text :
	{
		. = ALIGN(4);
		*(.text_nw)
		*(.text_nw.*)
		*(.text_nzw)
		*(.text_nzw.*)
		*(.text)
		*(.text.*)
		*(.rodata)
		*(.rodata*)
		*(.gnu.linkonce.t.*)

		/* CherryUSB Host class info table */
		. = ALIGN(4);
		__usbh_class_info_start__ = .;
		KEEP(*(.usbh_class_info))
		KEEP(*(usbh_class_info))
		. = ALIGN(4);
		__usbh_class_info_end__ = .;

		. = ALIGN(4);
	} >FLASH_NZW AT>FLASH_NZW

	/* 保留 LittleFS 存储区，不分配任何内容 */
	.littlefs_storage (NOLOAD) :
	{
	. = ABSOLUTE(ORIGIN(LITTLEFS_STORAGE));
	. = ABSOLUTE(ORIGIN(LITTLEFS_STORAGE) + LENGTH(LITTLEFS_STORAGE));
	} > LITTLEFS_STORAGE

	.dma_buffer (NOLOAD) :
	{
		. = ALIGN(4);
		*(.dma_buffer)
		*(.dma_buffer.*)
		. = ALIGN(4);
	} >RAM AT>FLASH_NZW

	/* ================================================================
	 * RAM sections: .data is loaded from FLASH_ZW (fast copy at boot)
	 * ================================================================ */

	.dalign :
	{
		. = ALIGN(4);
		PROVIDE(_data_vma = .);
	} >RAM AT>FLASH_ZW

	.dlalign :
	{
		. = ALIGN(4);
		PROVIDE(_data_lma = .);
	} >FLASH_ZW AT>FLASH_ZW

	.data :
	{
		*(.gnu.linkonce.r.*)
		*(.data .data.*)
		*(.gnu.linkonce.d.*)
		. = ALIGN(8);
		PROVIDE( __global_pointer$ = . + 0x800 );
		*(.sdata .sdata.*)
		*(.sdata2.*)
		*(.gnu.linkonce.s.*)
		. = ALIGN(8);
		*(.srodata.cst16)
		*(.srodata.cst8)
		*(.srodata.cst4)
		*(.srodata.cst2)
		*(.srodata .srodata.*)
		. = ALIGN(4);
		PROVIDE( _edata = .);
	} >RAM AT>FLASH_ZW

	.bss :
	{
		. = ALIGN(4);
		PROVIDE( _sbss = .);
		*(.sbss*)
		*(.gnu.linkonce.sb.*)
		*(.bss*)
		*(.gnu.linkonce.b.*)
		*(COMMON*)
		. = ALIGN(4);
		PROVIDE( _ebss = .);
	} >RAM AT>FLASH_ZW

	PROVIDE( _end = _ebss);
	PROVIDE( end = . );

	.stack ORIGIN(RAM) + LENGTH(RAM) - __stack_size :
	{
		PROVIDE( _heap_end = . );
		. = ALIGN(4);
		PROVIDE(_susrstack = . );
		. = . + __stack_size;
		PROVIDE( _eusrstack = .);
		__freertos_irq_stack_top = .;
	} >RAM

}
