/* The panel update loader: start code in flash at 0 (inside BOOT_LOADER_BYTES, include/boot_map.h), everything else
 * copied to RAM by start.S and run there. Bench 12-20: run from flash, the loop's own flash reads between the 64 word
 * writes of a fast page left the page program BUSY for good and then stalled the core (debugger locked out).
 * The firmware's startup takes the RAM back. */
ENTRY(loader_start)
MEMORY
{
    FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 0x1F00
    RAM   (xrw) : ORIGIN = 0x20000000, LENGTH = 20K
}
SECTIONS
{
    .start : { KEEP(*(.start)) . = ALIGN(4); _ram_lma = .; } >FLASH
    .ram   : AT(_ram_lma)
    {
        _ram_start = .;
        *(.text .text.* .rodata .rodata.* .srodata .srodata.* .data .data.* .sdata .sdata.*)
        . = ALIGN(4);
        _ram_end = .;
    } >RAM
    _load_end = _ram_lma + SIZEOF(.ram);
    .bss (NOLOAD) : { _bss_start = .; *(.bss .bss.* .sbss .sbss.* COMMON) . = ALIGN(4); _bss_end = .; } >RAM
    _stack_top = ORIGIN(RAM) + LENGTH(RAM);
    /DISCARD/ : { *(.comment .note.* .eh_frame* .riscv.attributes) }
    ASSERT(_load_end <= ORIGIN(FLASH) + LENGTH(FLASH), "the loader outgrew its flash")
}
