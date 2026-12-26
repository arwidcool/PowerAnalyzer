/* The loader: start code in flash at 0, everything else copied to shared SRAM. RAM is the V3F code region, which the
 * V3F image's own startup overwrites later. */
ENTRY(loader_start)
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 8K       /* BOOT_LOADER_BYTES */
    RAM   (xrw) : ORIGIN = 0x20100000, LENGTH = 16K
}
SECTIONS
{
    .start : { KEEP(*(.start)) *(.start.pick) . = ALIGN(4); _ram_lma = .; } >FLASH
    .ram   : AT(_ram_lma)
    {
        _ram_start = .;
        *(.text .text.* .rodata .rodata.* .data .data.* .srodata .srodata.* .sdata .sdata.*)
        . = ALIGN(4);
        _ram_end = .;
    } >RAM
    _load_end = _ram_lma + SIZEOF(.ram);
    .bss (NOLOAD) : { *(.sbss .sbss.*) *(.bss .bss.* COMMON) . = ALIGN(4); _bss_end = .; } >RAM
    __global_pointer$ = _ram_end + 0x200;   /* the small variables and most constants within 2 KB: one instruction each */
    _stack_top = ORIGIN(RAM) + LENGTH(RAM) - 16;   /* the crumb above it: Loader.cpp */
    /DISCARD/ : { *(.comment .note.* .eh_frame* .riscv.attributes) }
    ASSERT(_load_end <= ORIGIN(FLASH) + LENGTH(FLASH), "the loader outgrew its flash page")
}
