/* rv32cycles bench: everything in the simulated shared SRAM, as the V3F runs its code and data. */
ENTRY(_start)
MEMORY { RAM (rwx) : ORIGIN = 0x20100000, LENGTH = 896K }
SECTIONS {
  .text : { *(.text.start) *(.text*) *(.rodata*) *(.srodata*) } > RAM
  .init_array : { __init_start = .; KEEP(*(.init_array*)) __init_end = .; } > RAM
  .data : { *(.data*) *(.sdata*) } > RAM
  .bss (NOLOAD) : { __bss_start = .; *(.bss*) *(.sbss*) *(COMMON) __bss_end = .; } > RAM
}
