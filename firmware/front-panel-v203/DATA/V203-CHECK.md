# V203 firmware checked against the documents (2026-12-19)

Documents in this folder, all current on wch-ic.com on 2026-12-19:

| File | Version |
|---|---|
| `CH32V203DS0.md` | datasheet V3.0 |
| `CH32FV2x_V3xRM.md` | reference manual V2.5 (2026-03-23) |
| `QingKeV4_Processor_Manual.md` | core manual V1.5, downloaded and converted 12-19 |

Every row is checked against the document [V by doc]. Nothing is run on the board yet.

| Item | Firmware | Document | Result |
|---|---|---|---|
| Core | V4B, RV32IMAC | DS overview, QingKe table 1-1 | OK |
| Interrupt entry | `WCH-Interrupt-fast` on every handler | QingKe 3.4: required for HPE. V4B has HPE 2 levels, nesting 2 levels | OK |
| INTSYSCR 0x804 = 3 | startup: HPE + nesting on | QingKe INTSYSCR bits 0, 1 | OK |
| corecfgr 0xBC0 = 0x1F | startup value, not touched | QingKe: "generally does not need to be operated" | OK |
| Global IRQ save | CSR 0x800 read, `__disable_irq`, restore | QingKe CSR table: gintenr 0x800 | OK |
| SysTick | CTLR STE, STIE, STCLK = HCLK, STRE; CMP = HCLK/1000 - 1; SR CNTIF write 0 | QingKe SysTick chapter: STK_CTLR, STK_SR | OK |
| HSE | 25 MHz crystal, no bypass | DS: 3-25 MHz, start-up 2.5 ms typ; budget 50 ms | OK |
| PLL | HSE undivided x4 = 100 MHz, PLLMUL 0010 (12-20, was x5 = 125) | DS PLL in 3-25, out 18-144 MHz; RM PLLMUL table for V20x_D6 | OK |
| Bus clocks | HCLK 100, PCLK1 50, PCLK2 100 MHz | DS: HB, PB1, PB2 144 MHz max | OK |
| Flash wait states | none set | RM: no latency register on V20x; SDK sets none at 144 MHz | OK |
| Clock security | **was off: a stopped crystal froze the chip** | RM RCC: CSSON falls back to HSI and raises NMI | **FIXED**: CSSON after the switch; NMI moves every clock to HSI, retunes tick and console, fault 32 |
| Debug UART | UART4 remap x1: TX PA5, RX PB5 | RM AFIO_PCFR2 [17:16]; remap only on V203C8 | OK |
| UART4 DMA | TX ch1, RX ch8 | RM table 11-5 (CH32V20x_D6) | OK |
| UART4 clock | APB1, PCLK1; BRR 12.4 | RM RCC APB1PCENR bit 19; USART: PCLK2 for USART1 only | OK |
| DMA registers | CFGR EN 0, TCIE 1, DIR 4, CIRC 5, MINC 7, PL 12-13; INTFR 4 bits per channel | RM DMA register tables | OK |
| GPIO | CNF:MODE per pin; pull direction from OUTDR | RM GPIO CFGLR/CFGHR | OK |
| PB3, PB4, PA15 | plain GPIO (key rows, INT_CH) | DS pin table: default GPIO; no JTAG, SWD only on PA13/PA14 | OK |
| PC13 | input pull-down | DS note 2: 2 MHz output only, never a current source | OK |
| PD0, PD1 | crystal | DS note 4: OSC_IN/OUT by default on C8T6 | OK |
| Reset cause | RSTSCKR flags, cleared by RMVF | RM bits 24, 26-31 | OK |
| Unique ID | 0x1FFFF7E8, 3 words | RM ESIG_UNIID1-3 | OK |
| PWR_HOLD kept | BKP DATAR1, PWR DBP, PWREN + BKPEN | RM BKP and PWR chapters | OK |
| Memory | flash 64 KB at 0, RAM 20 KB | DS C8T6; SDK link script | OK |

Later items, from the documents:

- Flash writes (saved settings): the flash access clock must stay at 60 MHz or less. HCLK is halved during the write (RM flash chapter). Erase code must run from the zero-wait area.
- The CSS clock failure also goes to the TIM1 break input (RM): the key-LED timer stops on a crystal fault.
- Nesting: 2 levels on V4B. With nesting on, priority bit 7 is the preemption bit.

Also fixed in this pass: `tools/size_budget.py` measured the first object file instead of the ELF inside the build (SCons passes the ELF as target). It now reads the ELF: flash 13268 B, RAM 4944 B, the same as PlatformIO's own count.
