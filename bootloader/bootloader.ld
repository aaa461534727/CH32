/*
 * Linker script for OrayOS-Tiny Bootloader (4KB Limit)
 * Target: CH32V307/CH32V317
 * Author: Antigravity
 */

ENTRY(_start)

MEMORY
{
	FLASH (rx) : ORIGIN = 0x08000000, LENGTH = 8K
	RAM  (xrw) : ORIGIN = 0x20000000, LENGTH = 32K
}

SECTIONS
{
	.init :
	{
		KEEP(*(SORT_NONE(.init)))
		. = ALIGN(4);
	} > FLASH

	.text : ALIGN(4)
	{
		_stext = .;
		*(.text)
		*(.text*)
		*(.rodata)
		*(.rodata*)
		*(.srodata*)
		. = ALIGN(4);
		_etext = .;
	} > RAM AT > FLASH

	_sitext = LOADADDR(.text);

	.data : ALIGN(4)
	{
		_sdata = .;
		*(.data)
		*(.data*)
		*(.sdata)
		*(.sdata*)
		. = ALIGN(4);
		_edata = .;
	} > RAM AT > FLASH

	_sidata = LOADADDR(.data);

	.bss : ALIGN(4)
	{
		_sbss = .;
		*(.bss)
		*(.bss*)
		*(.sbss)
		*(.sbss*)
		*(COMMON)
		. = ALIGN(4);
		_ebss = .;
	} > RAM

	/* Stack at the end of RAM */
	.stack ORIGIN(RAM) + LENGTH(RAM) :
	{
		_estack = .;
	}
}
