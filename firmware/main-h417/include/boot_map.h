/*
 * boot_map.h - where the update loader and the two firmware images live in flash. Shared by the loader (src/loader),
 * the firmware (board/Update) and tools/image_pack.py, which reads these #defines. Plain numbers only.
 *
 *   0x00000  first loader, 8 KB: one erase page with DBMODE = 1, two with 0 (RM 46.4.6). Nothing but the programmer writes it.
 *   0x02000  image record, one 256 B program page: written last, so half an update never starts
 *   0x02100  V3F image
 *   0x20000  V5F image
 *   0x7A000  end of the images (BOOT_APP_END). Above it, with DBMODE = 1 only (notes/fw-update-2026-12-26/DESIGN.md):
 *   0x7A000  update state (include/fw_state.h), 0x7C000 swap sector, 0x7E000 staging, 0xEE000 second loader
 * BOOT_APP_END is the one place for that end: the loader, the PC tools and the size check read it. The V5F linker
 * script, platformio.ini and MEMORY_MAP.md cannot, so tools/size_budget.py fails the build when one differs.
 */
#pragma once

#define BOOT_LOADER_BYTES      0x2000u
#define BOOT_REC_ADDR          0x2000u
#define BOOT_V3F_ADDR          0x2100u
#define BOOT_V5F_ADDR         0x20000u
#define BOOT_APP_END          0x7A000u
#define BOOT_SINGLE_END       0x78000u     /* the end with DBMODE = 0: that flash is 480 KB (RM Table 46-2) */
#define BOOT_PAGE_BYTES          256u      /* fast program page (RM 46.5.6) */

#define BOOT_SECTOR           0x2000u      /* erase sector with DBMODE = 1 */
#define BOOT_STATE_ADDR      0x7A000u
#define BOOT_SWAP_ADDR       0x7C000u
#define BOOT_STAGE_ADDR      0x7E000u
#define BOOT_STAGE_SECTORS        56u      /* both images together, sectors of 8 KB */
#define BOOT_LDR2_ADDR       0xEE000u      /* second loader. Head of 64 words: CRC of all after it, magic, bytes, .bss end, entry, version.
                                              Then its RAM image. The last page says confirmed: 64 x the CRC */
#define BOOT_LDR2_CODE        0x1E00u      /* its RAM image at most */
#define BOOT_LDR2_OK_ADDR    0xEFF00u
#define BOOT_LDR_VERSION           7u      /* counts up with every change of src/loader. 1 = 12-16, 2, 3 = 12-26, stop in a swap */
#define BOOT_LDR_MAGIC    0x32444C50u      /* "PLD2": at 0x4 of the first loader and of the second one's head */

/* Record: 16 words, the last is the CRC of the 15 before it. CRC = the chip's CRC unit (RM chapter 5). */
#define BOOT_REC_MAGIC     0x31494150u     /* "PAI1" */
#define BOOT_REC_WORDS            16u
#define BOOT_REC_VER_WORD          5u      /* 0 magic, 1-2 V3F bytes + CRC, 3-4 V5F bytes + CRC, 5-14 version text */

/* Request from the firmware, kept over a system reset: two words after RETAIN in shared SRAM, value and ~value. */
#define BOOT_REQ_ADDR      0x2017FEF0u
#define BOOT_REQ_UPDATE    0x50555044u     /* stay in the loader */
#define BOOT_REQ_START     0x54525453u     /* start the firmware now, no wait for the PC */
#define BOOT_REQ_LDR2      0x3252444Cu     /* start once through the second loader, though it is not confirmed */
#define BOOT_REQ_LDR2_STAY 0x5352444Cu     /* the same, and stay in it: the PC tool looks at it */
#define BOOT_NOTE_ADDR     0x2017FEF8u     /* from the loader to the firmware: value and ~value */
#define BOOT_NOTE_MAGIC    0x4C440000u     /* | version << 4 | bit 1 a trial of the second loader | bit 0 the second loader */

/* USB: vendor control requests on endpoint 0 only. wValue = flash address / 256. */
#define BOOT_USB_PID           0x0002u     /* pid.codes test range, like the firmware's 0x0001 */
#define BOOT_USB_PROTO             2u      /* 2: INFO has the loader's version, the second loader can be written */
#define BOOT_USB_INFO           0x01u      /* IN: 64 B, struct Info in src/loader/Loader.cpp */
#define BOOT_USB_ERASE          0x02u      /* OUT, no data: erase the page at wValue */
#define BOOT_USB_WRITE          0x03u      /* OUT, 256 B: program and read back the page at wValue */
#define BOOT_USB_START          0x04u      /* OUT, no data: reset into the firmware */
#define BOOT_USB_TRY            0x05u      /* OUT, no data: reset once into the second loader and stay in it */
#define BOOT_USB_SHOW           0x06u      /* OUT, no data: wValue = percent for the display */
#define BOOT_USB_MS_VENDOR      0x20u      /* MS OS 2.0 descriptor set (WinUSB) */

#define BOOT_WAIT_MS            2000u      /* power-up with the USB-B cable in: wait this long for the PC tool */
#define BOOT_IDLE_MS           60000u      /* good firmware, no request from the PC for this long: start it */
#define BOOT_ALONE_MS          11000u      /* the same with no PC on the cable at all: one try at each speed (BOOT_LINK_MS) */
#define BOOT_LINK_MS     5000u   /* no address from the PC for this long: reconnect at the other speed */
#define BOOT_FREE_MS    4000u    /* no firmware: the programmer's pins stay free this long after every start */
#define BOOT_AGAIN_MS  60000u    /* no firmware, no USB: start over */
#define BOOT_DETACH_MS   200u    /* off the bus in between, so the PC sees a new device */
