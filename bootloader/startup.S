/*
 * Startup Code for CH32V307 Bootloader sram
 */

	.section .init
	.globl _start
	.type _start, @function

_start:
	/* Jump to absolute address to ensure PC is in Flash (0x0800xxxx) */
	/* This fixes issues when booting from aliased 0x00000000 */
	lui t0, %hi(_abs_start)
	addi t0, t0, %lo(_abs_start)
	jr t0

_abs_start:
	/* Disable Interrupts */
	csrw mstatus, zero
	csrw mie, zero

	/* Initialize Global Pointer (Optional, but good for code density) */
.option push
.option norelax
	la gp, _sdata
	li t0, 0x800
	add gp, gp, t0
.option pop

	/* Initialize Stack Pointer */
	la sp, _estack

	/* Load data section from flash to RAM */
	la a0, _sdata
	la a1, _edata
	la a2, _sidata
	bge a0, a1, 2f
1:
	lw t0, 0(a2)
	sw t0, 0(a0)
	addi a0, a0, 4
	addi a2, a2, 4
	blt a0, a1, 1b
2:

	/* Load text section from flash to RAM */
	la a0, _stext
	la a1, _etext
	la a2, _sitext
	bge a0, a1, 4f
3:
	lw t0, 0(a2)
	sw t0, 0(a0)
	addi a0, a0, 4
	addi a2, a2, 4
	blt a0, a1, 3b
4:

	/* Clear bss section */
	la a0, _sbss
	la a1, _ebss
	bge a0, a1, 4f
	li t0, 0
3:
	sw t0, 0(a0)
	addi a0, a0, 4
	blt a0, a1, 3b
4:

	/* Jump to C main */
	call main

	/* Should not return */
loop:
	j loop

/*
 * uint32_t sram_probe(uint32_t *addr, uint32_t val)
 * Returns: 1 if success (write+read verify), 0 if fault or mismatch
 */
	.global sram_probe
	.align 4
sram_probe:
	addi sp, sp, -16
	sw s0, 0(sp)
	sw s1, 4(sp)
	sw ra, 8(sp)

	/* Save current mtvec */
	csrr s0, mtvec

	/* Set new mtvec to fault_handler (must be aligned) */
	la s1, probe_fault
	/* Ensure alignment (bits 0-1 must be 0 for Direct mode) */
	andi s1, s1, -4
	csrw mtvec, s1

	/* Try Write */
	sw a1, 0(a0)

	/* Try Read */
	lw t0, 0(a0)

	/* Verify */
	bne t0, a1, probe_fail

	/* Success path */
	csrw mtvec, s0
	li a0, 1
	j probe_exit

probe_fail:
	csrw mtvec, s0
	li a0, 0
	j probe_exit

	.align 4
probe_fault:
	/* Exception handler */
	/* Restore mtvec */
	csrw mtvec, s0
	/* Return 0 */
	li a0, 0
	/* Cleanup and return directly (breaking exception context) */
	j probe_exit

probe_exit:
	lw s0, 0(sp)
	lw s1, 4(sp)
	lw ra, 8(sp)
	addi sp, sp, 16
	ret
