/*
 * CH32H417 V3F (Core 0) linker script.
 *
 * Based on the vendor/PlatformIO Link_CH32H417_v3f.ld, with two changes:
 *
 * 1. FLASH is widened from the vendor example's 64K to 128K (RM 1.2.1: one code flash area, no per-core split).
 *    RAM_CODE stays at the WCH EVT 64K: .highcode (.vector/.text/.rodata) has its LMA in FLASH and its VMA in
 *    RAM_CODE, copied out at startup because flash is not zero-wait. RAM_CODE is what caps this core's code;
 *    tools/size_budget.py fails the build over 85 %. RAM below leaves room for RETAIN and MAILBOX.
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
	FLASH (rx) : ORIGIN = 0x00002100, LENGTH = (128K-0x2100)                 /* BOOT_V3F_ADDR: behind the update loader (include/boot_map.h); V5F image from 0x20000 */
	RAM_CODE (xrw) : ORIGIN = 0x20100000, LENGTH = 56K                       /* code + rodata, run from RAM: WCH EVT Link_v3f.ld map */
	V5FMSG (xrw) : ORIGIN = 0x2010E000, LENGTH = 8K                          /* V5F web messages, update lists, logic lines (.v5fmsg): reserved here so V3F code never overlaps it */
	RAM_LOAD (xrw) : ORIGIN = 0x20110000, LENGTH = 256                       /* .load (_load_base): WCH EVT map */
	RAM (xrw) : ORIGIN = (0x20110000+256), LENGTH = (448K-256-256-512-40K)  /* .data .bss heap stack: WCH EVT map, less MAILBOX, RETAIN and V5FNET */
	V5FNET (xrw) : ORIGIN = 0x20175D00, LENGTH = 40K                        /* V5F web server rings (net/Services .v5fnet): reserved here so V3F data never overlaps it */
	RETAIN (xrw) : ORIGIN = 0x2017FD00, LENGTH = 496                         /* board/Retain, in the V5F image since 2026-12-14: reserved here so V3F data never overlaps it */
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

	/* Cold code runs and stays in flash (MEMORY_MAP rule 2, include/pa_cold.h): what a key press or the start runs, never
	   per-frame or every-pass code. No cache on this core. Must come before .highcode: the first match wins. */
	.flashcode :
	{
		. = ALIGN(4);
		PROVIDE(_flashcode_start = .);
		*(.text.cold .text.cold.*)
		*(.text.unlikely .text.unlikely.*)   /* what the compiler finds only cold code calls */
		*(.text.GPIO_Init .text.GPIO_PinAFConfig .text.GPIO_EXTILineConfig .text.FMC_NORSRAMInit .text.FMC_NORSRAMCmd)   /* SDK, pins and bus at the start */
		*(.rodata.cold .rodata.cold.*)
		*PanelScreen.o(.rodata.str1.* .rodata.*.str1.*)   /* its texts: copied once when a page is made, drawn from RAM */
		/* SDK setup calls: only the start before the wake and LcdBus::begin() call them. SystemInit stays in RAM: it sets
		   the flash clock. */
		*(.text.GPIO_IPD_Unused .text.GPIO_Init .text.FMC_NORSRAMInit .text.FMC_NORSRAMCmd .text.FMC_NORSRAMStructInit)
		*(.text.SystemAndCoreClockUpdate)
		. = ALIGN(4);
		PROVIDE(_flashcode_end = .);
	} >FLASH AT>FLASH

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
		*ch32h417_rcc.o(.sdata .sdata.*)       /* SDK clock tables, read at the start only: no place near gp */
		*system_ch32h417.o(.sdata .sdata.*)
		. = ALIGN(8);
		_small = .;   /* gp reaches from here to the end of .near */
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

	/* The variables most code uses, within one instruction of gp (4 B less a use). A section of its own with gp in it: for a
	   variable in another section than gp the linker takes the largest alignment of all (512 B) off its reach, which is why
	   gp stays that far below 0x800. The list only places them: tools/near_data.py writes it. Zeroed with .bss. */
	.near (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE( _sbss = .);
		PROVIDE( __global_pointer$ = . + (ABSOLUTE(_small) - ABSOLUTE(.) + 0x5F8) );
		INCLUDE ldscripts/near_v3f.ld
		. = ALIGN(4);
	} >RAM

	.bss :
	{
		. = ALIGN(4);
		/* The card's buffers (SdIo.o) stay behind the big ones: not in the 64 KB page of SdCard.cpp's s_away, or every write
		   to the card is refused, firmware uploads too (0.1.21 on the unit, 12-28). tools/v3f_ram.py checks it. */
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
