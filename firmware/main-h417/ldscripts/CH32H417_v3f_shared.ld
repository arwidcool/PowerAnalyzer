/*
 * CH32H417 V3F (Core 0) linker script.
 *
 * Based on the vendor/PlatformIO Link_CH32H417_v3f.ld, with two changes:
 *
 * 1. FLASH is widened from the vendor example's 64K to 128K, AND RAM_CODE
 *    is widened from 64K to 128K to match. Both matter: RM §1.2.1
 *    describes the whole 960KB Code FLASH user area as ONE region shared by
 *    both cores - it gives per-block sizing guidance for SRAM (ITCM/DTCM/
 *    shared, "recommended... 128KB increments") but never partitions flash
 *    per core, and neither startup_ch32h417_v3f.S nor system_ch32h417.c set
 *    up any PMP fencing to enforce one, so the 0x0/0x10000, 64K/128K vendor
 *    example split was just that vendor example's convention, not a
 *    hardware boundary. BUT: widening FLASH alone would have been cosmetic.
 *    The .highcode output section below (.vector/.text/.rodata - i.e.
 *    nearly all code and constant data) is placed with its LMA in FLASH
 *    but its VMA in RAM_CODE: the startup code copies it out of flash into
 *    zero-wait SRAM before running it, because flash itself is NOT
 *    zero-wait on this chip (RM §1.2.1: "960K-byte NON-zero-wait program
 *    flash", ~25MHz equivalent access speed at DBMODE=1). So RAM_CODE, not
 *    FLASH length, is what actually caps how much code+rodata this core
 *    can run - see DUAL_CORE.md section 2 for the full derivation.
 *    RAM_CODE's extra 64K here is taken out of this core's own 512KB
 *    shared-SRAM budget (one of RM's suggested 128KB increments), so RAM
 *    below shrinks by the same 64K to compensate - nothing is double
 *    counted. RAM_LOAD's origin, hardcoded at 0x20110000 in the vendor
 *    script (only valid for a 64K RAM_CODE), is recomputed below relative
 *    to the new RAM_CODE size so it can't silently overlap it.
 *
 * 2. The last 256 bytes of the 512KB cross-core shared SRAM
 *    (0x20100000-0x2017FFFF) are carved out into a fixed-address MAILBOX
 *    region used to exchange data with the V5F core. See
 *    ldscripts/CH32H417_v5f_shared.ld for the matching region on the other
 *    core's linker script - both place MAILBOX at the exact same physical
 *    address so a struct placed in the ".mailbox" section resolves to the
 *    same memory on both cores.
 *
 * V5F's matching linker script (CH32H417_v5f_shared.ld) starts its own
 * FLASH region right where this one ends (0x00020000), so the two never
 * overlap; see that file for why V5F's RAM_CODE (ITCM) was NOT similarly
 * widened - it already sits at its physical hardware maximum.
 */
ENTRY( _start )

__stack_size = 2048;

PROVIDE( _stack_size = __stack_size );


MEMORY
{
	/*FLASH, RAM, and RAM-CODE can be freely configured according to project
	requirements;Please refer to the datasheet manual for specific allocation*/
	FLASH (rx) : ORIGIN = 0x00000000, LENGTH = 128K                          /* V3F image; V5F image from 0x20000 */
	RAM_CODE (xrw) : ORIGIN = 0x20100000, LENGTH = 64K                       /* code + rodata, run from RAM: WCH EVT Link_v3f.ld map */
	RAM_LOAD (xrw) : ORIGIN = 0x20110000, LENGTH = 256                       /* .load (_load_base): WCH EVT map */
	RAM (xrw) : ORIGIN = (0x20110000+256), LENGTH = (448K-256-256-512)      /* .data .bss heap stack: WCH EVT map, less MAILBOX and RETAIN */
	RETAIN (xrw) : ORIGIN = 0x2017FD00, LENGTH = 512                         /* board/Retain, in the V5F image since 2026-12-14: reserved here so V3F data never overlaps it */
	MAILBOX (xrw) : ORIGIN = 0x2017FF00, LENGTH = 256                        /* fixed-address cross-core mailbox, shared with the V5F image */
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

    .loadcodelalign :
    {
        . = ALIGN(4);
        PROVIDE(_loadcode_lma = .);
    } >FLASH AT>FLASH

	.loadcode :
	{
		. = ALIGN(4);
        PROVIDE(_loadcode_vma_start = .);
		*(.load);
		. = ALIGN(4);
		PROVIDE(_loadcode_vma_end = .);
	}>RAM_LOAD AT>FLASH

    .highcodelalign :
    {
        . = ALIGN(4);
        PROVIDE(_highcode_lma = .);
    } >FLASH AT>FLASH

    .highcode :
    {
        . = ALIGN(4);
        PROVIDE(_highcode_vma_start = .);
        *(.vector);
		KEEP(*(SORT_NONE(.vector_handler)))
		*(.text)
		*(.text.*)
		*(.rodata)
		*(.rodata*)
        *(.sdata2.*)
		*(.glue_7)
		*(.glue_7t)
		*(.gnu.linkonce.t.*)
		. = ALIGN(4);
        PROVIDE(_highcode_vma_end = .);
    } >RAM_CODE AT>FLASH

	.text :
	{
		. = ALIGN(4);
		KEEP(*(SORT_NONE(.handle_reset)))
		. = ALIGN(4);
	} >FLASH AT>FLASH

    .highcodelalign1 :
    {
        . = ALIGN(4);
        PROVIDE(_highcode_lma1 = .);
    } >FLASH AT>FLASH

	.fini :
	{
	    . = ALIGN(4);
        PROVIDE(_highcode_vma_start1 = .);
		KEEP(*(SORT_NONE(.fini)))
		. = ALIGN(4);
	} >RAM_CODE AT>FLASH

	PROVIDE( _etext = . );
	PROVIDE( _eitcm = . );

	.preinit_array  :
	{
	  PROVIDE_HIDDEN (__preinit_array_start = .);
	  KEEP (*(.preinit_array))
	  PROVIDE_HIDDEN (__preinit_array_end = .);
	} >RAM_CODE AT>FLASH

	.init_array     :
	{
	  PROVIDE_HIDDEN (__init_array_start = .);
	  KEEP (*(SORT_BY_INIT_PRIORITY(.init_array.*) SORT_BY_INIT_PRIORITY(.ctors.*)))
	  KEEP (*(.init_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .ctors))
	  PROVIDE_HIDDEN (__init_array_end = .);
	} >RAM_CODE AT>FLASH

	.fini_array     :
	{
	  PROVIDE_HIDDEN (__fini_array_start = .);
	  KEEP (*(SORT_BY_INIT_PRIORITY(.fini_array.*) SORT_BY_INIT_PRIORITY(.dtors.*)))
	  KEEP (*(.fini_array EXCLUDE_FILE (*crtbegin.o *crtbegin?.o *crtend.o *crtend?.o ) .dtors))
	  PROVIDE_HIDDEN (__fini_array_end = .);
	} >RAM_CODE AT>FLASH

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
	} >RAM_CODE AT>FLASH

	.dtors          :
	{
	  KEEP (*crtbegin.o(.dtors))
	  KEEP (*crtbegin?.o(.dtors))
	  KEEP (*(EXCLUDE_FILE (*crtend.o *crtend?.o ) .dtors))
	  KEEP (*(SORT(.dtors.*)))
	  KEEP (*(.dtors))
	  . = ALIGN(4);
      PROVIDE(_highcode_vma_end1 = .);
	} >RAM_CODE AT>FLASH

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
		. = ALIGN(4);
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
    } >RAM

	/* board/Retain: NOLOAD and outside .bss, so the startup neither copies nor zeroes it. Only
	   variables with NO initialiser belong here. Retain checks a magic pair before trusting it. */
	.noinit (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE(_snoinit = .);
		*(.noinit .noinit.*)
		. = ALIGN(4);
		PROVIDE(_enoinit = .);
	} >RETAIN

	/* Cross-core shared mailbox: NOLOAD so it is not zero-filled by the flash
	   image on every reset - V3F (this core) boots first and explicitly
	   initializes it before releasing V5F. */
	.mailbox (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE(_mailbox_start = .);
		*(.mailbox)
		. = ALIGN(4);
		PROVIDE(_mailbox_end = .);
	} >MAILBOX

}
