ENTRY( _start )

__stack_size = 2048;

PROVIDE( _stack_size = __stack_size );


MEMORY
{
	/* 
	   CH32V317VCT6: 
	   Flash: 480KB
	   SRAM: 128KB
	   
	   Memory Layout:
	   - Code Flash (Boot/Critical): 192KB
	   - Data/App Flash (FLASH_NW): Remainder
	   - NVRAM: Last 16KB 
	   - ProductInfo: Last 1KB (Reserved)
	*/
	FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 128K   /* 零等待区调整为128K */
	FLASH_NW (rx) : ORIGIN = 0x00020000, LENGTH = 335K /* 非零等待区，地址和大小相应调整 */
	NVRAM (rw) : ORIGIN = 0x00073C00, LENGTH = 16K
	ProductInfo (rw) : ORIGIN = 0x00077C00, LENGTH = 1K
	RAM (xrw) : ORIGIN = 0x20000000, LENGTH = 192K    /* 从128K扩容至192K */
}


SECTIONS
{

	.init :
	{
		_sinit = .;
		. = ALIGN(4);
		KEEP(*(SORT_NONE(.init)))
		. = ALIGN(4);
		_einit = .;
	} >FLASH AT>FLASH

  .vector :
  {
      *(.vector);
	  . = ALIGN(64);
  } >FLASH AT>FLASH

	.text_nw :
	{
		. = ALIGN(4);
		*(.text_nw)
		*(.text_nw.*)

		/* Moved non-critical code to FLASH_NW */
		*shell.o(.text .text.* .rodata .rodata.*)
		*cmd_*.o(.text .text.* .rodata .rodata.*)
		*websocket.o(.text .text.* .rodata .rodata.*)
		*httpd.o(.text .text.* .rodata .rodata.*)
		/* LwIP in FLASH_NW */
		*http_client.o(.text .text.* .rodata .rodata.*)
		*sntp.o(.text .text.* .rodata .rodata.*)
		/* Lua 5.4 in FLASH_NW */
		*lapi.o(.text .text.* .rodata .rodata.*)
		*lauxlib.o(.text .text.* .rodata .rodata.*)
		*lbaselib.o(.text .text.* .rodata .rodata.*)
		*lcode.o(.text .text.* .rodata .rodata.*)
		*lcorolib.o(.text .text.* .rodata .rodata.*)
		*lctype.o(.text .text.* .rodata .rodata.*)
		*ldblib.o(.text .text.* .rodata .rodata.*)
		*ldebug.o(.text .text.* .rodata .rodata.*)
		*ldo.o(.text .text.* .rodata .rodata.*)
		*ldump.o(.text .text.* .rodata .rodata.*)
		*lfunc.o(.text .text.* .rodata .rodata.*)
		*lgc.o(.text .text.* .rodata .rodata.*)
		*linit.o(.text .text.* .rodata .rodata.*)
		*liolib.o(.text .text.* .rodata .rodata.*)
		*llex.o(.text .text.* .rodata .rodata.*)
		*lmathlib.o(.text .text.* .rodata .rodata.*)
		*lmem.o(.text .text.* .rodata .rodata.*)
		*loadlib.o(.text .text.* .rodata .rodata.*)
		*lobject.o(.text .text.* .rodata .rodata.*)
		*lopcodes.o(.text .text.* .rodata .rodata.*)
		*loslib.o(.text .text.* .rodata .rodata.*)
		*lparser.o(.text .text.* .rodata .rodata.*)
		*lstate.o(.text .text.* .rodata .rodata.*)
		*lstring.o(.text .text.* .rodata .rodata.*)
		*lstrlib.o(.text .text.* .rodata .rodata.*)
		*ltable.o(.text .text.* .rodata .rodata.*)
		*ltablib.o(.text .text.* .rodata .rodata.*)
		*ltm.o(.text .text.* .rodata .rodata.*)
		*lundump.o(.text .text.* .rodata .rodata.*)
		*lutf8lib.o(.text .text.* .rodata .rodata.*)
		*lvm.o(.text .text.* .rodata .rodata.*)
		*lzio.o(.text .text.* .rodata .rodata.*)
		*lua_net.o(.text .text.* .rodata .rodata.*)
		*dtu_web.o(.text .text.* .rodata .rodata.*)

		/* Move MbedTLS to FLASH_NW */
		*mbedtls*.o(.text .text.* .rodata .rodata.*)
		*aes*.o(.text .text.* .rodata .rodata.*)
		*sha*.o(.text .text.* .rodata .rodata.*)
		*bignum.o(.text .text.* .rodata .rodata.*)
		*ecp*.o(.text .text.* .rodata .rodata.*)
		*ctr_drbg.o(.text .text.* .rodata .rodata.*)
		*entropy*.o(.text .text.* .rodata .rodata.*)
		*pk*.o(.text .text.* .rodata .rodata.*)
		*asn1*.o(.text .text.* .rodata .rodata.*)
		*oid.o(.text .text.* .rodata .rodata.*)
		*cipher*.o(.text .text.* .rodata .rodata.*)
		*ssl*.o(.text .text.* .rodata .rodata.*)
		*x509*.o(.text .text.* .rodata .rodata.*)
		*pem*.o(.text .text.* .rodata .rodata.*)
		*gcm.o(.text .text.* .rodata .rodata.*)
		*ccm.o(.text .text.* .rodata .rodata.*)
		*platform*.o(.text .text.* .rodata .rodata.*)
		*altcp_tls_mbedtls.o(.text .text.* .rodata .rodata.*)

		. = ALIGN(4);
	} >FLASH_NW

	.text :
	{
		. = ALIGN(4);
		*(.text)
		*(.text.*)
		*(.rodata)
		*(.rodata*)
		*(.gnu.linkonce.t.*)
		. = ALIGN(4);
	} >FLASH AT>FLASH

	.fini :
	{
		KEEP(*(SORT_NONE(.fini)))
		. = ALIGN(4);
	} >FLASH AT>FLASH

	PROVIDE( _etext = . );
	PROVIDE( _eitcm = . );	

	.preinit_array  :
	{
	  PROVIDE_HIDDEN (__preinit_array_start = .);
	  KEEP (*(.preinit_array))
	  PROVIDE_HIDDEN (__preinit_array_end = .);
	} >FLASH AT>FLASH 
	
	.init_array     :
	{
	  PROVIDE_HIDDEN (__init_array_start = .);
	  KEEP (*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
	  KEEP (*(.init_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .ctors))
	  PROVIDE_HIDDEN (__init_array_end = .);
	} >FLASH AT>FLASH 
	
	.fini_array     :
	{
	  PROVIDE_HIDDEN (__fini_array_start = .);
	  KEEP (*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
	  KEEP (*(.fini_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .dtors))
	  PROVIDE_HIDDEN (__fini_array_end = .);
	} >FLASH AT>FLASH 
	
	.ctors          :
	{
	  /* gcc uses crtbegin.o to find the start of
	     the constructors, so we make sure it is
	     first.  Because this is a wildcard, it
	     doesn't matter if the user does not
	     actually link against crtbegin.o; the
	     linker won't look for a file to match a
	     wildcard.  The wildcard also means that it
	     doesn't matter which directory crtbegin.o
	     is in.  */
	  KEEP (*crtbegin.o(.ctors))
	  KEEP (*crtbegin?.o(.ctors))
	  /* We don't want to include the .ctor section from
	     the crtend.o file until after the sorted ctors.
	     The .ctor section from the crtend file contains the
	     end of ctors marker and it must be last */
	  KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .ctors))
	  KEEP (*(SORT(.ctors.*)))
	  KEEP (*(.ctors))
	} >FLASH AT>FLASH 
	
	.dtors          :
	{
	  KEEP (*crtbegin.o(.dtors))
	  KEEP (*crtbegin?.o(.dtors))
	  KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
	  KEEP (*(SORT(.dtors.*)))
	  KEEP (*(.dtors))
	} >FLASH AT>FLASH 

	.dalign :
	{
		. = ALIGN(4);
		PROVIDE(_data_vma = .);
	} >RAM AT>FLASH	

	.dlalign :
	{
		. = ALIGN(4); 
		PROVIDE(_data_lma = .);
	} >FLASH AT>FLASH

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
	} >RAM AT>FLASH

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
	} >RAM AT>FLASH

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
