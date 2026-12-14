# attic: not built, not checked

Arduino-style libraries that busy-wait on status flags (HardwareSerial, SPI, Wire, Stream timed reads).
They break the MAIN RULE in AGENTS.md (zero blocking, peripherals + DMA). Kept for reference only.
The debug console is `src/system/DbgUart_h417.*` (USART7 + DMA); SPI2 is `src/board/Spi2.*` (DMA).
