/*
 * CH32H417 V5F (Core 1) linker script.
 *
 * Based on the vendor/PlatformIO Link_CH32H417_v5f.ld, with two changes:
 *
 * 1. FLASH is widened from the vendor example's 128K to 384K (12-23, was 256K) and moved to
 *    start at 0x00020000 (right where V3F's now-128K FLASH region in
 *    CH32H417_v3f_shared.ld ends), instead of the vendor default
 *    0x00010000. Like V3F, this only widens the non-volatile *storage*
 *    (and the amount of .data initializer image space); it does NOT raise
 *    this core's runnable code+rodata ceiling. Below, .highcode
 *    (.vector/.text/.rodata) is loaded from FLASH but executes out of
 *    RAM_CODE (this core's ITCM) for zero-wait access - see the header
 *    comment in CH32H417_v3f_shared.ld for the full reasoning.
 *
 *    RAM_CODE is deliberately left at 128K here, UNLIKE V3F's. That's not
 *    an oversight: RAM_CODE for V5F is backed by ITCM, and RM §1.2.1 gives
 *    ITCM's total physical size as exactly 128KB ("128KB ITCM core 1
 *    tightly coupled zero-wait code area") - 128K is the hardware maximum
 *    for ITCM-only code, not a convention we chose. RM §1.2.1 does document
 *    one way to get more: "both the 128KB ITCM and 256KB DTCM can be
 *    configured as the RISC-V5F code segment, totaling 384KB" - i.e. DTCM
 *    (currently RAM below, holding V5F's .data/.bss) can be repurposed as
 *    additional zero-wait code space too, at the cost of giving up that
 *    384KB - 128KB = 256KB of data RAM entirely, and "introduces an
 *    additional clock wait during jumps" per the same RM passage. That's a
 *    real tradeoff for the application to opt into deliberately, not
 *    something to default to, so it isn't done here.
 *
 *    IMPORTANT: if you ever change FLASH's ORIGIN here, Core_V5F_StartAddr
 *    (overridden via build_flags in platformio.ini, since the framework's
 *    default in debug.h is 0x00010000) must be updated to match, and must
 *    stay a multiple of 1024 (RM PFIC_WAKEIP1 register: "addr%1024 == 0")
 *    - V3F's NVIC_WakeUp_V5F(Core_V5F_StartAddr) call uses that exact value
 *    as V5F's post-wake PC, so a mismatch here means V5F wakes up executing
 *    garbage.
 *
 * 2. A fixed-address MAILBOX region is mapped at 0x2017FF00, the last 256
 *    bytes of the 512KB cross-core shared SRAM (0x20100000-0x2017FFFF).
 *    V5F's own RAM_CODE/RAM/RAM_LOAD regions live entirely inside
 *    ITCM/DTCM (0x200A0000-0x200FFFFF) and never touch this address range,
 *    so this is a pure addition with no risk of overlapping V5F's own
 *    memory.
 *
 * 3. RETAIN at 0x2017FD00 (496 B, shared SRAM, NOLOAD .noinit): board/Retain (fault log, boot table), kept over
 *    every reset but power-on. Same address as the region the V3F script reserves, so V3F data never overlaps it.
 *    V5F is the main core since 2026-12-14 and owns it.
 *
 * See ldscripts/CH32H417_v3f_shared.ld for the matching region on the V3F
 * core's linker script - both place MAILBOX at the exact same physical
 * address so a struct placed in the ".mailbox" section resolves to the same
 * memory on both cores.
 */
ENTRY( _start )

__stack_size = 2304;

PROVIDE( _stack_size = __stack_size );


MEMORY
{
	/*FLASH, RAM, and RAM-CODE can be freely configured according to project
	requirements;Please refer to the datasheet manual for specific allocation*/
	FLASH (rx) : ORIGIN = 0x00020000, LENGTH = 360K                    /* to BOOT_APP_END, include/boot_map.h. zero_wait flah ,and loaded into RAM_CODE for running */
	RAM_CODE (xrw) : ORIGIN = 0x200A0000, LENGTH = 128K                /*ITCM RAM for running code - fixed at ITCM's hardware max, see header comment*/
	RAM (xrw) : ORIGIN = (0x200C0000+512+256), LENGTH = (256K-512-256) /*DTCM RAM for .data .bss section and other*/
	RAM_LOAD (xrw) : ORIGIN = (0x200C0000+512), LENGTH = 256           /* RAM for .load section*/
	V5FMSG (xrw) : ORIGIN = 0x2010E000, LENGTH = 8K                    /* web messages, update lists, logic lines, CPU only, NOLOAD: the end of the V3F code RAM, reserved in its script */
	V5FNET (xrw) : ORIGIN = 0x20175D00, LENGTH = 40K                   /* web server TCP rings in shared SRAM, CPU only, NOLOAD (DATA/MEMORY_MAP.md) */
	RETAIN (xrw) : ORIGIN = 0x2017FD00, LENGTH = 496                   /* board/Retain: kept over every reset but power-on, never zeroed */
	MAILBOX (xrw) : ORIGIN = 0x2017FF00, LENGTH = 256                  /* fixed-address cross-core mailbox, shared with the V3F image */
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

	/* ==== opt5 (V5F memory pass): cold code and its const data run and stay in flash (MEMORY_MAP rule 2) ====
	   Must come before .highcode: ld gives an input section to the first statement that matches it.
	   include/pa_cold.h: PA_COLD -> .text.cold (its strings and switch tables -> .rodata.cold.*),
	   PA_COLD_DATA -> .rodata.cold.data. GCC's own cold functions -> .text.unlikely.*.
	   All string literals too: they are only printed or compared by console code, so the 16-cycle flash read costs
	   nothing that is timed (at most about 40 ns a byte at 400 MHz, I-cache does not cover data reads).
	   Run through the V5F I-cache, turned on in Arduino_h417.cpp icacheOn() (CSR 0xBC2, RM 4.2.3.9).
	   Never: interrupt handlers, task() bodies, per-frame code (those stay in .highcode = ITCM). */
	.flashcode :
	{
		. = ALIGN(4);
		PROVIDE(_flashcode_start = .);
		*(.text.cold .text.cold.*)
		*(.text.DMA_DeInit .text.DMA_MuxChannelConfig)   /* SDK, called by Dma::setup at the start only */
		*(.text.unlikely .text.unlikely.*)
		*(.rodata.cold .rodata.cold.*)
		*(.rodata.str1.* .rodata.*.str1.*)   /* every string literal: only printed, never timed */
		/* Library code only console and boot code calls (checked on the disassembly, opt5 report):
		   64-bit unsigned divide/modulo (cmdAcq stats), strtol/strtoul/atoi and their ctype table (argument
		   parsing), the clock readers (main() once, Clock::verify). __divdi3 stays in ITCM: Acq::takeCurrent. */
		*libgcc.a:_udivdi3.o(.text .text.*)
		*libgcc.a:_umoddi3.o(.text .text.*)
		*libg_nano.a:lib_a-strcmp.o(.text .text.*)   /* the console's words only */
		*libg_nano.a:lib_a-strtol.o(.text .text.*)
		*libg_nano.a:lib_a-strtoul.o(.text .text.*)
		*libg_nano.a:lib_a-atoi.o(.text .text.*)
		*libg_nano.a:lib_a-ctype_.o(.rodata .rodata.*)
		*(.text.SystemAndCoreClockUpdate .text.RCC_GetClocksFreq)
		/* SDK setup calls: only begin() of a module calls them */
		*(.text.SPI_Init .text.SPI_StructInit .text.SPI_NSSInternalSoftwareConfig .text.SPI_I2S_DMACmd)
		*(.text.DAC_Init .text.DAC_StructInit .text.DAC_Cmd .text.DAC_GetDataOutputValue)
		*(.text.GPIO_EXTILineConfig .text.DMA_DeInit .text.DMA_MuxChannelConfig .text.RCC_PIPECmd .text.RCC_UTMIcmd .text.RCC_USBSSPLLReferConfig)
		*(.text.RCC_HBPeriphClockCmd .text.RCC_HB1PeriphClockCmd .text.RCC_HB2PeriphClockCmd .text.RCC_HB1PeriphResetCmd)
		*(.text.USART_Cmd .text.USART_DMACmd .text.DBGMCU_GetCHIPID .text.FLASH_BOOT_GetMode .text.FLASH_GetUserOptionByte)
		*libg_nano.a:lib_a-init.o(.text .text.*)      /* __libc_init_array: once, before setup() */
		*libg_nano.a:lib_a-strcpy.o(.text .text.*)    /* copies of names in cold code */
		*libg_nano.a:lib_a-strncpy.o(.text .text.*)
		*libg_nano.a:*strrchr.o(.text .text.*)
		*libg_nano.a:*strstr.o(.text .text.*)
		*(.text._ZN7SoftDiv5parse* .text._ZZN7SoftDiv5parse*)   /* strtoul, strtol: console arguments */
		. = ALIGN(4);
		PROVIDE(_flashcode_end = .);
	} >FLASH AT>FLASH
	/* ==== end opt5 ==== */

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
		*(.glue_7)
		*(.glue_7t)
		*(.gnu.linkonce.t.*)
		*(.itcm.const)		/* const data that is read a lot and does not fit in DTCM */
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

	/* Data that found no room in DTCM: the packed logic lines (board/Logic.cpp). CPU only, 32-bit writes.
	   Not zeroed: a word is read only after it was written. */
	.itcmdata (NOLOAD) :
	{
		. = ALIGN(4);
		*(.itcmdata .itcmdata.*)
		. = ALIGN(4);
	} >RAM_CODE

	/* At the very start of DTCM, so its address stays: kept over a reset, never zeroed (board/Retain). What V5F writes every
	   model step lives here and not in RETAIN: it keeps a 1 ms write off the shared bus. */
	.dtcmkeep (NOLOAD) :
	{
		. = ALIGN(4);
		*(.dtcmkeep .dtcmkeep.*)
		. = ALIGN(4);
	} >RAM

	/* Next in DTCM: keeps the small data, and with it the window of the global pointer, 16 KB away from the end of .highcode.
	   Next to it, the linker makes addresses there gp-relative while the code is still large and moves them out of reach as it
	   shrinks ("truncated to fit", 12-22). Not zeroed: only receive rings, which hold nothing until their connection writes. */
	.dtcmfirst (NOLOAD) :
	{
		. = ALIGN(4);
		*(.dtcmfirst .dtcmfirst.*)
		. = ALIGN(4);
	} >RAM

	.dalign :
	{
		. = ALIGN(8);
		PROVIDE(_data_vma = .);
	} >RAM AT>FLASH

	.dlalign :
	{
		. = ALIGN(8);
		PROVIDE(_data_lma = .);
	} >FLASH AT>FLASH

	/* Const data of the RAM code: zero wait in DTCM as in ITCM (RM 1.2.1, the core's data area), and ITCM is the short one.
	   The startup copies it with .data: it must stay between .dalign and .data. */
	.dconst :
	{
		. = ALIGN(8);
		*(.rodata)
		*(.rodata*)
		. = ALIGN(8);
	} >RAM AT>FLASH

	.data :
	{
		. = ALIGN(8);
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
	   variable in another section than gp the linker takes the largest alignment of all (64 B) off its reach, which is why
	   gp stays that far below 0x800. The list only places them: tools/near_data.py writes it. Zeroed with .bss. */
	.near (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE( _sbss = .);
		PROVIDE( __global_pointer$ = . + (ABSOLUTE(_small) - ABSOLUTE(.) + 0x7B8) );
		INCLUDE ldscripts/near_v5f.ld
		. = ALIGN(4);
	} >RAM

	.bss :
	{
		. = ALIGN(4);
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

	/* Port 80 rings (net/Services.cpp PA_V5FNET): DTCM has no 40 KB left. Not zeroed: a ring holds nothing
	   until its connection writes it. */
	.v5fnet (NOLOAD) :
	{
		. = ALIGN(4);
		*(.v5fnet .v5fnet.*)
		. = ALIGN(4);
	} >V5FNET

	.v5fmsg (NOLOAD) :
	{
		. = ALIGN(4);
		*(.v5fmsg .v5fmsg.*)
		. = ALIGN(4);
	} >V5FMSG

	.noinit (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE(_snoinit = .);
		*(.noinit .noinit.*)
		. = ALIGN(4);
		PROVIDE(_enoinit = .);
	} >RETAIN

	/* Cross-core shared mailbox: NOLOAD, same physical address as in the
	   V3F linker script. V3F initializes it before waking V5F. */
	.mailbox (NOLOAD) :
	{
		. = ALIGN(4);
		PROVIDE(_mailbox_start = .);
		*(.mailbox)
		. = ALIGN(4);
		PROVIDE(_mailbox_end = .);
	} >MAILBOX

}
