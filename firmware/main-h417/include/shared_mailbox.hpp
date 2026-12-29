/*
 * shared_mailbox.hpp - the one struct both cores see (owner 2026-12-14: V5F is the main core, V3F boots and runs the
 * display).
 *
 * Both linker scripts put MAILBOX at 0x2017FF00 (shared SRAM, NOLOAD, 256 B), so g_mailbox (src/shared/mailbox.cpp)
 * is the same bytes in both images. Every field has ONE writer. No core ever waits on this struct: each side reads it
 * once per pass of a paced loop (V3F: its 1 ms tick, V5F: its task pass and the 50 ms publish), never in a spin
 * (memory h417-shared-sram-spin-starves: a tight poll here froze the other core and the debugger).
 *
 *   live    V5F -> V3F  measured values and state. Seqlock: seq odd while V5F writes, even when done. The reader
 *                       copies, then checks seq is the same even value; a torn copy is dropped and the next frame tries
 *                       again. No retry loop.
 *   req     V5F -> V3F  display requests (console 'lcd', 'shot'). req.seq counts up; V3F answers with ack = seq.
 *   disp    V3F -> V5F  display state: beat, font load result, panel state, the frame buffer for 'shot'.
 *   te      V5F -> V3F  TE edges: EXTI15_8 is one interrupt line and RDY_AD (V5F) shares it, so V5F counts line 8.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "board_config.h"

/* Seqlock and request ordering: every store before the fence is visible to the other core before any store after it. */
static inline void mboxFence() { __asm volatile("fence rw, rw" ::: "memory"); }

namespace Mbox {

enum LiveFlag : uint32_t {
    kLmrOn    = 1u << 0,   /* output buck on */
    kCosOn    = 1u << 1,   /* output LDO on */
    kK1       = 1u << 2,   /* K1 closed: OUT+ on the posts */
    kOutValid = 1u << 3,   /* out_mv is a fresh reading */
    kCurValid = 1u << 4,   /* out_ma is a fresh reading */
    kIsetArm  = 1u << 5,   /* a current limit was set */
    kVinValid = 1u << 6,
    kPwrLim   = 1u << 7,   /* F22: the LDO power limit holds the current under the set limit */
};

/* S17 panel key events, one u16 each: kind 15:13, id 12:8, value 7:0 (signed for the encoder). Ids and kinds:
 * DATA/PANEL_LINK.md. */
enum KeyKind : uint8_t {
    kKeyDown = 1, kKeyUp = 2, kKeyLong = 3, kKeyRepeat = 4,
    kEnc = 5,     /* value = detents, signed */
    kPower = 6,   /* value 1 press, 2 long, 3 release */
};
static inline uint16_t keyPack(uint8_t kind, uint8_t id, int8_t val)
{
    return (uint16_t)(((uint16_t)kind << 13) | ((uint16_t)(id & 31u) << 8) | (uint8_t)val);
}
static inline uint8_t keyKind(uint16_t e) { return (uint8_t)(e >> 13); }
static inline uint8_t keyId(uint16_t e) { return (uint8_t)((e >> 8) & 31u); }
static inline int8_t  keyVal(uint16_t e) { return (int8_t)(e & 0xFFu); }

enum Req : uint8_t {
    kReqNone   = 0,
    kReqScreen = 1,   /* arg_s = screen name: show it ("home" = the live screen) */
    kReqInit   = 2,   /* panel reset and init script again */
    kReqBl     = 3,   /* arg = brightness 0..100 (panel 51h) */
    kReqHold   = 4,   /* arg 1 = freeze the frame buffer for 'shot', 0 = drawing again */
    kReqSdTest = 6,   /* v3f/SdTest */
    kReqPlay   = 5,   /* arg_s = 8.3 name, 11 characters: play it. arg 1 = again and again */
    kReqFile   = 7,   /* arg 1: arg_s = 8.3 name, read it whole into RAM (disp.file_*). arg 0: give the RAM back */
};

/* disp.file_state */
enum File : uint8_t { kFileNone = 0, kFileLoading = 1, kFileReady = 2, kFileNoCard = 3, kFileNoFile = 4, kFileTooBig = 5, kFileReadError = 6 };

/* keys.link */
enum Link : uint8_t { kLinkDown = 0, kLinkHello = 1, kLinkUp = 2, kLinkUpdating = 3 };

/* panel.flags: the panel's STATUS flags in bits 0-2 */
enum PanelFlag : uint8_t {
    kPanelInGood = 1u << 0, kPanelFanStall = 1u << 1, kPanelNtcOpen = 1u << 2,
    kPanelFresh = 1u << 7,   /* a STATUS frame came since the link came up (one a second) */
};

enum Ack : uint8_t {
    kAckOk      = 0,
    kAckUnknown = 1,  /* no such screen in this image */
    kAckBusy    = 2,  /* flush running: asked again later */
    kAckNoPanel = 3,
};

}  // namespace Mbox

struct SharedLive {
    volatile uint32_t seq;
    volatile uint32_t flags;      /* Mbox::LiveFlag */
    volatile uint32_t out_mv;     /* OUT+ (LDO_VOLT) */
    volatile uint32_t out_ua;     /* output current, the range in force */
    volatile uint32_t set_mv;     /* VSET target as OUT+ */
    volatile uint32_t lim_ma;     /* current limit from ISET */
    volatile uint32_t vin_mv;     /* 24 V input */
    volatile uint32_t faults_lo;  /* Fault::live() */
    volatile uint32_t faults_hi;
    volatile uint8_t  range;      /* ChargePump::Range now */
    volatile uint8_t  range_auto; /* 1 = auto */
    volatile uint16_t out_frac;   /* out_ua's fraction, nA 0 to 999 */
    volatile uint32_t ring_used;  /* 1 = the stream has disp.net_ring in use (net/Services) */
};

struct SharedReq {
    volatile uint32_t seq;        /* V5F: counts up, one per request */
    volatile uint8_t  kind;       /* Mbox::Req */
    volatile uint8_t  arg;
    volatile uint8_t  pad[2];
    volatile char     arg_s[12];  /* screen name, NUL-terminated */
};

struct SharedDisp {
    volatile uint32_t magic;      /* CFG_MBOX_MAGIC once V3F's display loop runs */
    volatile uint32_t beat;       /* counts up every V3F tick */
    volatile uint32_t ack_seq;    /* = req.seq when that request is done */
    volatile uint8_t  ack;        /* Mbox::Ack of that request */
    volatile uint8_t  fonts;      /* FontPack::Status */
    volatile uint8_t  panel;      /* Ili9488::State */
    volatile uint8_t  held;       /* 1 = frame buffer frozen for 'shot' */
    volatile uint8_t  sd;         /* SdCard::State */
    volatile uint8_t  live;       /* 1 = the live home screen is shown */
    volatile uint16_t sd_errors;
    volatile uint32_t fonts_bytes;/* FONTS.BIN size read */
    volatile uint32_t sd_blocks;  /* FAT32 volume size, 512 B blocks (0 = none found) */
    volatile uint32_t fb_addr;    /* frame buffer: RGB565, shared SRAM, DMA reaches it */
    volatile uint32_t fb_bytes;
    volatile uint16_t fb_w, fb_h;
    volatile uint32_t flushes;
    volatile uint32_t v3f_hz;     /* V3F core clock */
    volatile char     screen[12]; /* the screen shown */
    volatile uint32_t screens;    /* address of the screen names, space separated, in V3F's RAM; 0 = not up */
    volatile uint8_t  play;       /* Play::State */
    volatile uint8_t  sd_mhz;     /* SD clock */
    volatile uint16_t play_fps100;/* measured */
    volatile uint32_t play_frames;
    volatile uint16_t play_late, play_torn;
    volatile uint32_t sd_rsp[4];  /* card start: the first four commands (CMD0, 8, 55, ACMD41), their answers */
    volatile uint16_t sd_fg[4];   /* and flags (SDMMC INT_FG); 0 = no flag, timed out */
    volatile uint16_t sd_lines;   /* line levels before CMD0: bit 0-3 D0-D3, 4 CLK, 5 CMD */
    volatile uint8_t  file_state; /* Mbox::File: the file asked for with kReqFile */
    volatile uint8_t  ram;        /* not 0 = this core runs nothing from flash until the firmware update is over: V5F may write it. 1 + the percent drawn */
    volatile uint32_t sd_test;    /* address of the SdTestRes in V3F's RAM; 0 = never run */
    volatile uint32_t file_addr;  /* the file in V3F's RAM once file_state is kFileReady, padded to 4 B with 0xFF */
    volatile uint32_t file_bytes; /* with the padding */
    volatile uint32_t sd_io;      /* address of the SharedSdIo in V3F's RAM; 0 = not up yet */
    volatile uint32_t ui;         /* address of the SharedUi (shared_ui.hpp) in V3F's RAM; 0 = not up yet */
    /* CFG_NET_LOAN bytes of the clip ring, lent to the sample stream. 0 = not free, or wanted back for a clip, which waits
     * until live.ring_used is 0. V5F sets ring_used, fences, then looks here again before it writes the first byte. */
    volatile uint32_t net_ring;
};

/* V5F -> V3F: one web file operation on the card (net/WebStore, v3f/SdIo, v5f/WebCard). Lives in V3F's RAM, its
 * address in disp.sd_io. Turns: while ack == seq the request fields and buf are V5F's: it writes them, fences, then
 * seq++. From then on they are V3F's until it writes the result, fences, then ack = seq. Nobody spins on it: V5F looks
 * at most every CFG_WEB_IO_POLL_US, V3F once per loop pass. */
namespace Mbox {
enum SdIoState : uint8_t { kSdIoIdle = 0, kSdIoQueued = 1, kSdIoRunning = 2 };
enum SdIoWait : uint8_t { kSdWaitNone = 0, kSdWaitClip, kSdWaitFonts, kSdWaitPanelFile, kSdWaitTest, kSdWaitCard };
}  // namespace Mbox

struct SharedSdIo {
    volatile uint32_t seq;        /* V5F */
    volatile uint8_t  op, dir, dir2, pad;   /* WebStore::Op, Dir */
    volatile char     name[12];   /* 8.3, 11 B space padded */
    volatile uint32_t off, len;
    volatile uint32_t ack;        /* V3F */
    volatile uint8_t  res;        /* WebStore::Res */
    volatile uint8_t  pad2[3];
    volatile uint32_t size, got;
    volatile uint32_t ops, ioErrors;   /* V3F: done, and SD transfers that failed */
    volatile uint32_t cancel;     /* V5F: = seq to take back a request V3F has not started (it answers Cancelled) */
    volatile uint8_t  state;      /* V3F: Mbox::SdIoState of the request seq */
    volatile uint8_t  why;        /* V3F: Mbox::SdIoWait, the card user it waits for while kSdIoQueued */
    volatile uint8_t  pad3[2];
    volatile uint32_t cards;      /* V3F: +1 each time a card becomes ready (V5F runs the update boot check again) */
    /* V3F: the last operation that failed though it should not (a NotFound of a look-up is no failure), for 'fonts' */
    volatile uint32_t fails, refused;   /* how many; transfers SdCard would not start (counted in ioErrors too) */
    volatile uint32_t failLba;    /* its last block transfer */
    volatile uint8_t  failOp, failRes, failCard, failMiss;   /* WebStore::Op, Res, SdCard::State, FatW::dirMiss() or 3 = read back differs */
    volatile char     failName[12];
    uint8_t           buf[CFG_WEB_IO_BYTES] __attribute__((aligned(16)));   /* read data in, append data out */
    volatile uint32_t spill;      /* address of the SharedSpill in V3F's RAM; 0 = not up yet. Here: the mailbox is full */
};

/* The stream's waiting line (net/Spill, v3f/SdSpill), in V3F's RAM. ram and used: the turn rule of net_ring and live.ring_used. A card
 * transfer: V5F fills write, slot, buf, fences, seq++; V3F writes ok, fences, ack = seq. */
struct SharedSpill {
    volatile uint32_t ram;        /* V3F: CFG_SPILL_BUFS chunks of the clip ring; 0 = not free, or wanted back */
    volatile uint32_t used;       /* V5F */
    volatile uint32_t slots;      /* V3F: chunks the card holds */
    volatile uint32_t seq, write, slot, buf, n;   /* V5F. n: chunks, up to CFG_SPILL_OP */
    volatile uint32_t ack, ok;    /* V3F */
    volatile uint32_t got;        /* V3F: chunks of the running write the card has. V5F clears it before seq++ */
};

/* 'fonts test' (v3f/SdTest). Times in ms. Small: V3F's RAM is full */
struct SdTestRes {
    static constexpr uint32_t kWays = 8u;
    volatile uint16_t state;      /* 0 not run, 1 running, 2 done, 3 no card part for the line, 4 stopped: transfer failed */
    volatile uint16_t mhz, errors;
    struct {
        volatile uint16_t cmds, paused, worst, all, after;   /* after: from the last block out to the card's ready */
    } r[kWays];
};

/* V5F -> V3F: panel link state and key events (S17). Ring of 8: V5F writes ev[wr & 7] then fences then wr++. V3F keeps
 * its own read count and takes (uint8_t)(wr - rd) events once per tick; more than 8 means events were lost. */
struct SharedKeys {
    volatile uint8_t  wr;
    volatile uint8_t  link;       /* Mbox::Link */
    volatile uint16_t ev[8];
};

/* V5F -> V3F: what the panel measures (its STATUS frame) and its settings, for the settings page. Plain values, one
 * writer; a reader may see one field newer than another, never a torn field. */
struct SharedPanel {
    volatile uint16_t in_mv;      /* panel input voltage */
    volatile uint16_t out_mv;     /* panel switched output */
    volatile uint16_t fan_rpm;
    volatile int16_t  ntc_dc;     /* 0.1 C; CFG_PANEL_NTC_NONE = no sensor */
    volatile uint8_t  fan_pct;
    volatile uint8_t  flags;      /* Mbox::PanelFlag */
    volatile uint8_t  theme;      /* 0 to 11, CFG_PANEL_THEME_CUSTOM = own colours */
    volatile uint8_t  bright;     /* key LEDs, 0 to 255 */
    volatile uint8_t  volume;     /* buzzer, 0 to 255 */
    volatile uint8_t  fan_mode;   /* 0 to 100 %, CFG_PANEL_FAN_AUTO */
    volatile uint8_t  upd_pct;    /* panel update: 0 to 100 while keys.link is kLinkUpdating */
    volatile uint8_t  pad;
};

struct SharedMailbox {
    /* written by V3F before the wake */
    volatile uint32_t magic;        /* CFG_MBOX_MAGIC: V5F refuses a mailbox it does not know */
    volatile uint32_t v3f_wake_ms;

    /* written by V5F */
    volatile uint32_t v5f_ready;    /* = magic once V5F runs */
    volatile uint32_t v5f_hclk_hz;  /* its SystemCoreClock */
    volatile uint32_t te;           /* TE edges, counted by V5F's EXTI15_8 handler */

    SharedLive live;
    SharedReq  req;
    SharedDisp disp;

    SharedKeys keys;                /* S17, written by V5F */
    SharedPanel panel;              /* link v2, written by V5F */
};

static_assert(offsetof(SharedLive, range) % 4u == 0u && offsetof(SharedLive, range_auto) == offsetof(SharedLive, range) + 1u &&
              offsetof(SharedLive, out_frac) == offsetof(SharedLive, range) + 2u, "v5f/DisplayLink writes these three as one word");
static_assert(sizeof(SharedMailbox) <= 248u, "MAILBOX in both linker scripts is 256 bytes, the last 8 are board/Disturb's");

extern SharedMailbox g_mailbox;
