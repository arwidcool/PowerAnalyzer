# CH32H417 V5F: random resets with next-branch prediction on

16 December 2026. One chip, CH32H417QEU6, on our own board.

## Summary

Our V5F firmware reset within seconds while it handled an ADC stream. A base register changed to a random value in the middle of a short piece of straight code, and the next store through it trapped as misaligned.

The vendor startup file turns on next-branch prediction (`nlp_en`, bit 15 of CSR 0xBC0). With that bit on, 40 of 41 runs reset. With only that bit off, in the same images, 0 of 57 did.

We can't make it happen in a small test program, only in our full firmware. We don't know why the core does it.

## Setup

| Item | Value |
|---|---|
| Chip | CH32H417QEU6 |
| V5F, V3F, HCLK | 400 MHz, 200 MHz, 200 MHz |
| Core voltage | Default, `LDO_VDDK` = 011 |
| SDK | ch32h417 noneos-sdk package 2.30000.0, `startup_ch32h417_v5f.S` |
| Compiler | GCC 12.2.0 (xPack, riscv-wch-elf), `-Os`, `-mno-div`, `ilp32`, no FPU |
| Code and data | ITCM and DTCM |
| Load | 800 kSPS SPI ADC over DMA, interrupts every few microseconds, a DAC write every 100 us |

HCLK at 200 MHz is above the datasheet's 160 MHz limit for the default core voltage. We tested that too, see "What we ruled out".

## What happens

The failing code runs inside a DMA interrupt handler:

```
200a5646:  lui   a4,0x200de
200a564a:  addi  a6,a4,-1348    # a6 = 200DDABC, a valid DTCM address
200a564e:  lw    a2,0(a6)       # works
200a5652:  lui   t5,0xf
200a5654:  addi  t5,t5,701
200a5658:  mul   a3,a2,t5
200a565c:  lw    t3,4(a6)       # works
200a5660:  lw    t4,8(a6)       # works
200a5664:  add   t2,t1,a1
200a5668:  add   t3,t3,t2
200a566a:  addi  t4,t4,1
200a566c:  sw    t3,4(a6)       # traps: mcause 6, mtval random
```

Nothing writes `a6` between the loads and the store. We recorded `a6` at the trap in 10 resets. It held a different random value each time, and `mtval` was always `a6` + 4:

| `a6` | `mtval` |
|---|---|
| FBE07D19 | FBE07D1D |
| A09D6DB5 | A09D6DB9 |
| D9D664C6 | D9D664CA |
| E0E9AA9A | E0E9AA9E |
| 7BCC09A2 | 7BCC09A6 |
| 5ACD68AE | 5ACD68B2 |
| 1B863D9B | 1B863D9F |
| 53B7164D | 53B71651 |
| 86E40E2A | 86E40E2E |
| 1E6302C7 | 1E6302CB |

So the register itself is wrong, not just the address inside the store unit. In those 10 resets, CSR 0xBC1 read 0x00000307: no bus error and no nesting overflow flagged.

Two of the 40 resets came as an NMI instead (`mcause` 80000002, `mepc` 200A568A) with a random but aligned address.

## Tests

Each run steps the output between two voltages up to 15 times, about 11 seconds, and stops at the first reset. Most resets came in the first step. Rows that share a letter use the same image, with only the 0xBC0 constant changed.

| Image | Value written to 0xBC0 | Bit 15 | Runs | Resets |
|---|---|---|---|---|
| A | 0x1237B3E0 (vendor) | 1 | 3 | 3 |
| A | 0x123783E0 (bits 13 and 12 off) | 1 | 4 | 4 |
| A | 0x1237A3E0 (bit 12 off) | 1 | 4 | 4 |
| A | 0x123793E0 (bit 13 off) | 1 | 4 | 4 |
| A | 0x123703E0 (bits 15, 13 and 12 off) | 0 | 3 | 0 |
| A | 0x123733E0 (bit 15 off) | 0 | 4 | 0 |
| B | 0x1237B3E0 (vendor) | 1 | 8 | 8 |
| B | 0x123733E0 (bit 15 off) | 0 | 8 | 0 |
| C, records `a6` | 0x1237B3E0 (vendor) | 1 | 10 | 10 |
| D, normal build | 0x123733E0 (bit 15 off) | 0 | 12 | 0 |
| E, code moved by 0x252 bytes | 0x1237B3E0 (vendor) | 1 | 8 | 7 |
| E, code moved by 0x252 bytes | 0x123733E0 (bit 15 off) | 0 | 30 | 0 |
| **Total** | | **1** | **41** | **40** |
| **Total** | | **0** | **57** | **0** |

- Image E traps at the same instruction at its new address, 200A58BE.
- With bit 15 off we also ran three stress tests of 170 seconds each. None reset.
- The manual lists bits 13 and 12 as reserved. They read back as 0 whatever we write, and they make no difference here.

## What we ruled out

| Idea | Test | Result |
|---|---|---|
| Core voltage too low for HCLK | `LDO_VDDK` = 101, bit 15 on, 8 runs | 5 reset, 1 clean, 2 invalid |
| Hardware register stack and nesting | CSR 0x804 = 0, registers saved in software | Same trap, same instruction |
| Reserved bits 13 and 12 | Table above | No effect |
| A nested interrupt | All V5F interrupts at the same priority, nesting off | Still resets |

## Small test program

We wrote a program with the unchanged vendor startup file, a timer interrupt every 2.5 to 5 us and a busy main loop. We tried four versions, three runs of 60 seconds each. One calls the function that traps from the interrupt. The closest one also adds a second interrupt, indirect calls and the hardware stack turned off.

All 12 runs were clean, about 16 million interrupts each. Something else in our firmware is needed, perhaps the DMA traffic or the code layout. We haven't found out what.

## Our fix

We write 0x123733E0 to CSR 0xBC0 in machine mode before the first interrupt. It is the vendor value with only bit 15 cleared, and it reads back as 0x123703E0.

Speed cost, measured as main loop passes per timer interrupt in two versions of the small test program, one run each:

| Program | Bit 15 on | Bit 15 off | Change |
|---|---|---|---|
| One interrupt, simple loop | 32.19 | 30.24 | -6.0 % |
| Two interrupts, indirect calls | 16.62 | 16.20 | -2.5 % |

We haven't measured the cost in our own firmware.

## A second problem, cause unknown

An older build with hardware divides didn't reset. The V5F stopped completely, with no trap, while the V3F ran on. We changed one function to find the trigger:

| Case | Runs | Stopped |
|---|---|---|
| A `divu` still running when interrupts are turned back on (`csrw 0x800`) | 40 | 39 |
| The divide finished first, or no divide | 25 | 0 |

Turning bit 15 off doesn't cure it: 5 of 6 runs still stopped. We tried to run the vendor value on that same image for comparison, but the flash failed, so we have no result for it. The small test program doesn't show this problem either. We build with `-mno-div` to avoid it.

We have nothing that links the two problems.

## What we don't know

- Why the register changes, and what in our firmware is needed to trigger it.
- Whether other chips do it. We tested one.
- Whether clearing bit 15 removes the cause or only makes it too rare for us to see.

## Also seen in the startup file

The FPU dividers in 0x1237B3E0 give 200 MHz (add), 133 MHz (multiply), 100 MHz (multiply-add) and 50 MHz (divide) at 400 MHz. The manual's limits are 128, 96, 76 and 38 MHz. We don't use the FPU, so this didn't cause our resets.
