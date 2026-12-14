# CH32H417 dual core: what WCH does, and what the field found

How WCH starts, flashes and resets the two cores, and what other projects found on the CH32H417. Research for the PowerAnalyzer bring-up, 13 December 2026.

Marks: [V] seen in a source (path or URL), [I] inferred. Downloaded sources are kept on D: under `agents/wch-research/`.

Sources used:

- WCH EVT: https://github.com/openwch/ch32h417 (head 90c57ab, 2026-11-02), `EVT/EXAM/CPU/{HSEM,IPC,INT,PFIC,SYSTICK,CoreMark}`
- Local SDK: `C:/Users/CIA/.platformio/packages/framework-wch-noneos-sdk/` (2.30000)
- Local RM: `DATA/CH32H417RM.md` (V1.7)
- Local OpenOCD: `C:/Users/CIA/.platformio/packages/tool-openocd-riscv-wch/` (2.1100.260118, source is not public, README: ask support@mounriver.com)
- PIO platform ch32v 1.1.0 (`platform.py`, `builder/main.py`, example `blinky-none-os-h41x-dual`)
- Field notes: https://github.com/ch32-riscv-ug/ArduinoCore-CH32RV `docs/h417-multicore.ja.md` (real measurements, 2026-10-22), https://github.com/cnlohr/ch32fun `ch32fun/ch32fun.c`, https://github.com/no010/ch32h417-bare-metal-guide, https://github.com/ch32-rs/qingke `src/pfic.rs`, https://github.com/ch32-rs/ch32-hal `examples/ch32h417/v3f/src/bin/dualcore.rs`, Zephyr board doc https://docs.zephyrproject.org/latest/boards/wch/ch32h417evt/doc/index.html, openwch/ch32h417 issues #15 #16

## 1. Official startup sequence

### Reset
- [V] Only V3F (hart 0) runs after power-on. V5F waits in deep sleep (locked) until V3F wakes it. RM 4.7.5.52, `CSTAR1` (0xE000E784) reads 0xC000 (deep sleep, locked), WAKEIP1 write gives 0x4000, SETEVENT gives 0 (running) (ArduinoCore `h417-multicore.ja.md`, measured).
- [V] No startup file checks `mhartid`. SDK `Startup/startup_ch32h417_v3f.S` and `_v5f.S` have none. Grep of the whole EVT CPU tree: `mhartid` only in the FreeRTOS port.

### V3F (SDK `Startup/startup_ch32h417_v3f.S` V1.0.3 2025/11/20)
```
_start: j handle_reset
_vector_base:  .word _start / 0 / NMI / HardFault / 0 / Ecall_M ...  (absolute addresses, .option norvc)
handle_reset:  gp, sp=_eusrstack
   copy .load (256 B at 0x20110000) from flash, call _load_base
_load_base:    PLL 70 MHz on HSI (RCC 0x40021000 CTLR/CFGR0/CFGR2), wait lock, switch,
               copy .highcode (vector table + all .text/.rodata) flash -> RAM_CODE 0x20100000,
               copy .data, clear .bss, ret
   csrw 0xBC0, 0x123703E1     # prefetch on, FP clk div for <=160 MHz, nmi_ie, int_fence, non_usta
   csrw 0xBC1, 0x01           # nest_max = 2 levels
   csrw 0x804, 0x07           # HPE: hw_stk_en, nest_en, preempt width 1
   csrw mstatus, 0x6088
   mtvec = _vector_base | 3
   mepc = main ; mret
```
- [V] Same constants as ours. Vector table is the first thing in `.highcode`, so `_vector_base` = 0x20100000 (RM 4.2.1.7: base is 1 KB aligned, bits [9:2] reserved). Our `_highcode_vma_start` matches.
- [V] The EVT git head `CoreMark/Common/Startup/startup_ch32h417_v3f.S` (also V1.0.3, same date) is an older single-stage file: PLL code inside `handle_reset` with `fence` after each RCC write, no `.load` section. The SDK 2.30000 file split it into `_load_base` and dropped the `fence`s. [I] Harmless but not identical.
- [V] RM 4.2.2.1: V3F `fadd/fmul/fmac/fdiv` max 80/53/40/20 MHz, so 0x123703E1 (div 1/2/3/7) is right only for V3F <= 160 MHz. Fine at 100 MHz.

### V5F (SDK `Startup/startup_ch32h417_v5f.S` V1.0.3)
```
handle_reset: gp, sp
   0x40022000 |= 3 (flash ACTLR, zero-wait) during the .load copy, restored after
   call _load_base (copy highcode, .data, clear .bss)
   csrw 0xBC0, 0x1237B3E0 ; 0xBC1 = 0x07 (8 levels) ; 0x804 = 0x0F ; mstatus = 0x6088
   mtvec = _vector_base | 3 ; mepc = main ; mret
```
- [V] V5F main does NOT call `SystemInit()`. V3F's `SystemInit()` sets the PLL for both cores. V5F calls only `SystemAndCoreClockUpdate()` (EVT HSEM_CoreNotification V5F main, `hurra.md` section on clocks).

### V3F wakes V5F (EVT `CPU/HSEM/HSEM_CoreNotification/V3F/User/main.c`, also `SYSTICK_Interrupt`, `Interrupt_Permission`)
```c
SystemInit(); SystemAndCoreClockUpdate(); Delay_Init(); USART_Printf_Init(115200);
NVIC_WakeUp_V5F(Core_V5F_StartAddr);      // 0x00010000, debug.h line 58
HSEM_ITConfig(HSEM_ID0, ENABLE);
NVIC->SCTLR |= 1<<4;                      // SEVONPEND
RCC_HB1PeriphClockCmd(RCC_HB1Periph_PWR, ENABLE);
PWR_EnterSTOPMode(PWR_Regulator_ON, PWR_STOPEntry_WFE);   // V3F sleeps until V5F says hello
HSEM_ClearFlag(HSEM_ID0);
```
V5F main: `HSEM_FastTake(HSEM_ID0); HSEM_ReleaseOneSem(HSEM_ID0, 0);` = handshake that wakes V3F.
- [V] `core_riscv.h` 515-545: `NVIC_WakeUp_V5F(addr)`: `addr &= ~0x3FF; NVIC->WAKEIP[1] = addr; NVIC->SCTLR |= (1<<5);`. Address must be a multiple of 1024. Writing the register with bit 0 = 0 also clears SHUTDOWN1 (RM 4.7.5.52, bit 0 = 1 locked).
- [V] A debugger write to PFIC_SCTLR does not raise the wake event, the CPU must do it (ch32-hal `dualcore.rs` comment).
- [V] Core ID at run time: `NVIC_GetCurrentCoreID()` = `SCTLR` bit 16 (HART_ID); `mhartid` also works (ch32fun, `__get_MHARTID()` in `core_riscv.c`).
- [V] V5F start address: EVT uses the low window 0x00010000, Zephyr/bare-metal guide use the alias 0x08010000; ArduinoCore tested both (0x08000400 entry worked too). 0x20000 is fine if 1 KB aligned [I].
- [V] Official layout: V3F flash 0x00000000 (64K) runs from RAM_CODE 0x20100000, RAM_LOAD 0x20110000, RAM_SHARED 0x20178000; V5F flash 0x00010000 (128K) runs from ITCM 0x200A0000, RAM_LOAD DTCM 0x200C0200, RAM 0x200C0300 (`HSEM_DataSharing/Common/Ld/V3F|V5F`). Same as ours.

## 2. Does official startup stop V5F running the V3F image after a non-power-on reset?

**No.** [V] Nothing in the SDK or the EVT does. The EVT never parks a hart at 0.

What the sources say about why it still "works" for WCH:
- [V] MRS debug config (`CoreMark_V5F.wvproj`): reset type `init` then `halt`, break at `handle_reset`. A debugger-held core never free-runs at 0. [I] The official path simply never releases hart 1 at pc 0.
- [V] ArduinoCore (the best source on this): "Once the LinkE has connected, core 1 stays in debug mode (CSTAR1 bit 12). It stays so after a reset and WAKEIP does not wake it. After deactivating the DM (dmcontrol = 0) and then resetting, core 1 went back to deep sleep (0xC000) and WAKEIP woke it." Their tool `--release-dm`: deactivate DM, then NRST.
- [V] Same page: "an intermediate version released core 1 right after reset (pc 0), so V5F ran the V3F image. Both cores ran the same sketch with the same stack and V3F stopped inside an interrupt." That is your symptoms 1 and 2 exactly. [I] Cause: the debug tool resumes all harts after reset, including hart 1 parked at pc 0.
- [V] Same page: a V5F started with `mstatus = 0x6088` and no `mtvec` jumped to address 0 on a pending interrupt (mcause 0x8000005D, TIM12), then ran the V3F startup and destroyed V3F. So a second route into the V3F image: the V5F image must set `mtvec` before MIE, and interrupts for IRQ > 31 may default to C1.
- [V] ch32fun (`ch32fun.c` 102-117, 1334-1460) handles it in software: one shared `handle_reset` reads `mhartid` (`csrr a7, mhartid; bnez a7,5f`), V5F gets its own stack, and V5F enters `start_v5f()`. If no start function was set it writes SHUTDOWN and then `PFIC_SCTLR = 0x80000000` (SYSRST). The first store there uses `a0` which looks unset, so treat that snippet as unproven [I]. The idea (a V5F that was released by mistake goes back to sleep) is the same as your park loop.
- [I] Your park loop (hart != 0: interrupts off, poll WAKEIP1, jump) is sound. It touches no RAM, which is the key point. It cannot put V5F back into deep sleep, only hold it.
- [I] The clean fix is on the debugger side: reset with the DM deactivated so hart 1 returns to deep sleep, or never resume hart 1 after reset. Both are what MRS/ch32rv do.

## 3. Official flash and reset procedure

### MRS / WCH-LinkUtility (`CoreMark_V5F.wvproj`, `flashConfig`)
- [V] One merged file: `obj/Merge.Bin` = V5F bin + V3F hex, 0xFF fill, address 0x08000000, options `erase+program+verify+reset: true`. "Download using the merged file" is on in the V5F project; download from the V5F project (CSDN MRS2 article https://damodev.csdn.net/6a433ac8662f9a54cb864348.html).
- [V] Debug: `wch-dual-core.cfg -c page_erase`, gdb ports V3F 3333, V5F 3334, init `reset init`, run `reset halt`, break at `handle_reset`, "start all cores" option. Both cores start by default; V5F sits asleep until V3F runs the wake call, then stops at `handle_reset`.
- [V] Local `bin/wch-dual-core.cfg`: `adapter driver wlinke`, speed 6000, `transport select sdi`, `wlink_set_address 0`, two `wch_riscv` targets `-coreid 0/1`, flash bank 0 at 0x0 and a second bank at 0x5000 (odd, ignore), work areas 0x20100000 and 0x20102800 with backup.
- [V] PIO `platform.py` 205-212: for `wch-dual-core.cfg` it adds `-c page_erase`, and the same args are reused for upload (`builder/main.py` 151-166: `init`, `halt`, `program {$SOURCE} verify reset`, `shutdown`). So your two `program` ops do run with page erase.

### OpenOCD commands that are known to work
- [V] Zephyr doc: build one merged image, program once. "Programming one image can erase the other" on the tested WCH OpenOCD (without page erase [I]):
```
openocd -f <cfg> -c init -c halt -c "program ch32h417_dual.bin 0x00000000 verify" -c reset -c shutdown
```
  Pad V3F to the V5F offset with 0xFF. Always use `verify`: some WCH OpenOCD builds exit after a good verify.
- [V] bare-metal guide: a 65 KB merged file through wlink `fastprogram` failed with `[41,01,01,05]`; two separate `wlink flash` calls worked (`-e -a 0x08000000 waker.bin`, then `-a 0x08010000 app.bin`). `wlink reset` restarts the chip and V3F wakes V5F again.
- [V] ch32-hal xtask: write the boot image with `--no-run` first, then the V5F image; only the last write resets and runs.
- [I] Safe recipe for us: one OpenOCD session, `-c page_erase`, `program V5F verify`, `program V3F verify`, then do NOT use plain `reset`/`reset run`. Prefer a reset that drops the DM first. OpenOCD has commands for it but no help text in the binary: `wlink_quitreset`, `wlink_reset_resume`, `wlink_softreset`, `wlink_chip_reset`, `wlink_rstout` (strings in `openocd.exe`; also `_startcore1`, "resume Core (when start-core) with PC @:0x%08x"). [I] `wlink_quitreset` is the likely "release DM and reset" and `wlink_reset_resume` the "reset and resume from PC". Not verified: test once on the bench, with `shutdown` after, and read `CSTAR1` (0xE000E784) to see 0xC000 afterwards.
- [V] Debug sessions do not behave: `wlink status` leaves the chip halted (run `wlink reset` after), OpenOCD `step` on H417 can corrupt the PC (bare-metal guide step-0 README). Use halt, read, resume only.

### WCH-LinkE firmware
- [V] No minimum firmware found for H417. Blackmagic issue https://codeberg.org/blackmagic-debug/blackmagic/issues/2276: LinkE fw v2.21 (CH32V305) connects to the H417, two harts, DMI v0.13, chip id 0x4170052d. ArduinoCore `ch32rv` 0.22.x to 0.30 works with a LinkE.
- [V] wlink README (https://github.com/ch32-rs/wlink) lists CH32H417 in its supported MCUs.

### Symptom 3 (wlink "Probe is not attached to an MCU")
- [V] `C:/Users/CIA/.platformio/packages/tool-wlink/wlink.exe` is 0.23.241116 (PIO package, built Nov 2024). A string scan finds CH32V317 and CH585 but no `H417`. The chip came out later.
- [I] That binary predates the H417. Get a current wlink (the bare-metal guide used wlink for H417 on 2026-09) or use OpenOCD.

## 4. Interrupt, HPE and vector setup vs ours

| Item | WCH EVT/SDK | Ours | Same? |
|---|---|---|---|
| 0xBC0 V3F | 0x123703E1 | 0x123703E1 | yes |
| 0xBC1 V3F | 0x01 (V5F 0x07) | 0x01 | yes |
| 0x804 V3F | 0x07 (V5F 0x0F) | 0x07 | yes |
| mstatus | 0x6088 | 0x6088 | yes |
| mtvec | `_vector_base \| 3`, table in SRAM (first in `.highcode`) | same | yes |
| SysTick0 handler | `void SysTick0_Handler(void) __attribute__((interrupt("WCH-Interrupt-fast")));` | same | yes |
| Hard fault | `HardFault_Handler: NVIC_SystemReset(); while(1);` | ? | check |

[V] `SYSTICK/SYSTICK_Interrupt` (`Common/hardware.c`):
```c
SysTick0->ISR &= ~(1<<0);  SysTick0->CMP = ticks;  SysTick0->CNT = 0;  SysTick0->CTLR = 0xF;
NVIC_SetPriority(SysTick0_IRQn, 0);  NVIC_EnableIRQ(SysTick0_IRQn);
... handler: if (SysTick0->ISR == 1) { SysTick0->ISR &= ~(1<<0); counter++; }
```
Points that differ or matter:
1. [V] The EVT handler clears the flag with `SysTick0->ISR &= ~1`. A handler that does not clear it re-enters at once (not a lockup but a livelock).
2. [V] `Delay_Us/Delay_Ms` in the SDK (`debug.c`) use SysTick0 too: `SysTick0->ISR &= ~(1<<0); CNT=0; CMP=...; CTLR=(1<<2); CTLR |= 1;` then poll `ISR`. [I] If any SDK delay runs while your SysTick0 interrupt is armed, the two fight over CTLR/CMP/CNT/ISR. Check `Delay_*` is not called after the interrupt is enabled.
3. [V] `SysTick0->ISR` is shared by both cores (V3F bit 0, V5F bit 1, `&=` is a non-atomic read-modify-write). openwch/ch32h417 issue #16: a V5F `Delay_Ms` hangs when V3F does `ISR &= ~1`. Both cores must not touch `SysTick0->ISR` concurrently. [I] Worth checking your V5F code for it.
4. [V] The EVT `HardFault_Handler` resets the chip. [I] That would give `RSTSCKR` = SFT. LOCKUP (hardware) means the core faulted inside a handler or with no usable handler. If your HardFault/NMI handlers are the weak `j 1b` loops, or live where they are not copied, a fault inside the ISR locks the core. Dump `mcause/mepc/mtval` in HardFault first.
5. [V] RM 4.2.2.1/4.2.2.2: `nmi_ie` (bit 7 of 0xBC0, set in 0x123703E1) raises an NMI when nesting overflows; V3F max nesting is 2 levels. A fault inside a level-2 ISR overflows and ends in lockup (RM text on `nest_ovr`). [I] Do not take faults or nest deeper than one handler under a pending SysTick0.
6. [V] ch32fun uses other values on V3F: 0xBC0 = 0x12370303 (no nmi_ie/int_fence/non_usta bits, pipe_acc = 3 which the RM calls reserved), 0x804 = 0x0B, mstatus |= 0x7888. Different but also working. No evidence WCH values cause lockups.
7. [V] Interrupt routing: SysTick0 (IRQ 12) is a core-private IRQ. Peripheral IRQs > 31 are allocated per `PFIC_IALLOCR`; the reset value is not defined and was mostly "C1" in ArduinoCore tests; enabling an IRQ in a core reassigns it to that core (RM per ArduinoCore). [I] A peripheral interrupt that lands on the parked/wrong V5F jumps to its own `mtvec` (0 if not set, see section 2).
8. [V] Never reached in the examples: nothing in the EVT enables nested SysTick0 plus other IRQs on V3F. All EVT interrupt examples keep `main` in `while(1){}`.
9. [V] RM CSTAR/GISR (0x4C, 0x780, 0x784) give `LOCK_UP` (bit 13), `DBG_MODE` (bit 12), `EX_STATE` per core. Read `CSTAR0` after a stall: it separates "locked" from "halted by debug".

## 5. Known errata and issues

- [V] openwch/ch32h417 #15 (2026-08-08): V3F spins forever on a tight register poll (USART STATR reads stale), no debugger, V5F parked, stock startup. They saw `LOCKUPRSTF` in `RSTSCKR` and `mcause = 2` spuriously. Open, no answer. [I] Possibly related to your lockup; tight polling loops on HB2 peripherals from V3F are suspect.
- [V] #16: shared `SysTick0->ISR` race between cores (section 4, point 3). Open.
- [V] #21: FreeRTOS `portYIELD()` may not switch; fix `fence.i` after `NVIC_SetPendingIRQ`. [I] Same idea: after setting a pending IRQ, a `fence`/`fence.i` helps; the EVT head startup also adds `fence` after RCC writes, the SDK 2.30000 file does not.
- [V] ArduinoCore measurements: V5F reading V3F's SRAM bank 0 stalls V3F (300 ms for 0.3 s of V5F reads), and a V5F spin on a word in V3F's bank can freeze the whole chip (debugger cannot attach, "no target detected"; recover with power cycle and connect under reset). Keep V5F code, data and mailbox polling away from V3F's SRAM bank 0 (0x20100000..), and put pauses in V5F wait loops.
- [V] ArduinoCore: the LinkE leaves core 1 in debug mode after a connect; reset does not clear it. `ch32rv` 0.22.0 left the unselected core halted (fixed in 0.22.1). [I] Same family as your "V3F stays halted after OpenOCD reset": a halted DM leaves one hart halted when the tool exits.
- [V] ArduinoCore: a running V5F cannot be woken again by WAKEIP (rewrite ITCM + WAKEIP does nothing). Restart needs a reset that returns it to deep sleep.
- [V] bare-metal guide: OpenOCD `step` corrupts PC on H417; `wlink status` leaves the chip halted.
- [V] Zephyr: separate OpenOCD programs can erase the other image; merged image recommended. Enable `page_erase` (PIO does).
- [V] SDK variants: `system_ch32h417.c` EVT head V1.0.2 2026/09/08 has `SYSCLK_400M_CoreCLK_V5F_400M_V3F_100M_HSE` enabled by default; SDK 2.30000 has V1.0.1 2025/10/16 with it commented out. V5F startup EVT head V1.0.2 2025/10/21 vs SDK V1.0.3. Compare before trusting a hand-copied clock setup.
- [V] No source found for the WCH OpenOCD `wlink_reset_resume` or a documented fix for "core stays halted after reset". Source is not public (README).
- Not found: WCH forum, EEVblog or 21ic posts on this exact problem, any errata sheet for the H417, any WCH note on a minimum LinkE firmware.

## 6. What to try first (suggested, not done)

1. Stop using plain `reset`/`reset run`. After flashing, make the debugger drop the DM before the reset, then check `CSTAR1 == 0xC000` over a fresh connection. Try `wlink_quitreset` / `wlink_reset_resume` [I].
2. Keep the park loop in `reset_v3f.S`. Add: the V5F image sets `mtvec` first and keeps MIE off until its vectors are in place.
3. HardFault/NMI handler: print `mcause`, `mepc`, `mtval`, `CSTAR0`, then stop (do not reset) while debugging the SysTick0 lockup.
4. Check the SysTick0 ISR clear, `Delay_*` use while the interrupt is armed, and V5F touching `SysTick0->ISR`.
5. Replace `wlink.exe` (2024 build, no H417).
