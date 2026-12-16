# USB 2.0 update loader (12-16)

Firmware updates over an ordinary USB cable, no programmer. Written, tested on a chip model, not flashed.

## Use

| Step | Do |
|---|---|
| First time | Flash with the programmer as before. The loader goes in with the firmware. Then fit R80 and R81 (HW-27) |
| Update | `python -u tools/usb_update.py`, then type `update` on the console, or power up with the USB-B cable in |
| Look | `python -u tools/usb_update.py info` |
| Update broke off | Run the tool again |
| Programmer | Unplug USB-B first |

## How it works

- The loader is the first 8 KB of flash (3,584 B used). It refuses to erase or write itself and the saved data from 0x60000.
- Reset: the seven control pins go low, then both images are checked by CRC. Good: the firmware starts.
  Missing or damaged: the loader stays, output off.
- Power-up with the cable in: waits 2 s for the PC tool. Cable out: starts at once, USB stays off.
- The image record is erased first and written last, so a half-written update never starts.
- Every page is read back after writing.
- USB: WCH's USBHS block at 480 Mbit/s, endpoint 0 only, WinUSB without a driver install, no interrupts.

## Sources

RM V1.7 chapters 3, 5, 11, 25 and 46; WCH EVT USBHS/DEVICE/CH372Device, IAP/USB_UART, FLASH/FLASH_Program; SDK flash driver.
RM Table 9-36 prints AFIO_PCFR1 at 0x40010004, the address of GPIOA_AFLR. WCH's SDK and EVT use 0x40010000, so the loader does too. [I]

## Tests: `bash tools/loader_test.sh`, all PASS [M]

The real loader binary runs on a model of the chip's flash, clocks, USB, CRC and pins (`tools/loader_sim`).

| # | Case | Result |
|---|---|---|
| 1-4 | Normal start, reset, power-up with the cable in, dead crystal | firmware starts; 2 s wait only with the cable in; 5.6 s with a dead crystal |
| 5, 6 | Whole update, 8 KB and 4 KB erase pages | flash equals the file, loader and saved data untouched |
| 7 | Empty chip, every data packet sent twice | PASS |
| 8 | 12 bad requests | refused, no flash touched |
| 9 | A page that reads back wrong | reported, retry works |
| 10 | 40 single wrong bits in the firmware | never started, controls low |
| 11, 12 | Cable pulled with the tool open; no PC for 60 s | back to the firmware |
| 13, 14 | 160 cable pulls and 160 power cuts at random moments | no half-written image started, every second update worked |
| 15, 16 | V5F park and start, V3F image from 0x2100 to `main()` | PASS |
| - | The real PC tool against the model | update done, flash equals the file |

The tests found two faults in the loader, both fixed: a repeated last packet hung the transfer, and a request right
after a refused one could be refused too.

Both cores build at every clock and in debug; host tests PASS.

## Not verified [HW]

1. First flash with the new files and `BOOT  PASS`.
2. USB on the real chip and Windows: needs R80 and R81.
3. Windows finding the loader inside the 2 s window. `update` on the console does not depend on it.
4. Real flash erase and program at 70 MHz, erase page size, and read protection being off (RM 46.2.2).
