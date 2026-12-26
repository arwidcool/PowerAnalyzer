/*
 * net/WebStore.h - the SD card as the web server sees it: one file operation at a time, started and then polled.
 * PORTABLE. On the unit the card belongs to V3F and the operations go through the mailbox (src/v5f/WebCard.cpp,
 * v3f/SdIo.cpp, DATA/DUAL_CORE.md section 0); the host test runs v3f/FatW on an image file.
 *
 * One data buffer (Port::buf) carries a read's bytes and an append's bytes. Whoever fills it or reads it holds the
 * store (take/give) from the fill to the end of the operation, so two users never share the buffer.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace WebStore {

enum class Op : uint8_t { None, Stat, Read, Create, Append, Remove, Move, Mkdir, Rmdir, List };
enum class Res : uint8_t { Busy, Ok, NotFound, NoVolume, Full, IoError, Bad, NoCard, Cancelled };
/* who has the card while a request waits its turn (same numbers as Mbox::SdIoWait) */
enum Wait : uint8_t { kWaitNone = 0, kWaitClip, kWaitFonts, kWaitPanelFile, kWaitTest, kWaitCard };
enum Dir : uint8_t { kRoot = 0, kUpd = 1 };   /* kUpd: the staging folder UPD of the web app update */

struct Req {
    Op       op;
    uint8_t  dir, dir2;   /* dir2: Move's target */
    char     name[11];    /* 8.3, space padded, upper case; a folder name for Mkdir and Rmdir */
    uint32_t off, len;    /* Read: offset (multiple of 512) and most bytes. Append: len = bytes in buf, off = how many more
                             of this file come after them. With off != 0 the answer may come before they are on the card:
                             an error is then the next append's answer. With off 0 all of the file is on the card.
                             List: off = first file, len = most bytes */
};

struct Port {
    bool (*start)(const Req &r);                   /* false = the card side is not up or still busy */
    Res (*poll)(uint32_t &size, uint32_t &got);    /* Busy until done; size: the file's, got: bytes read into buf */
    uint8_t *buf;                                  /* 16-byte aligned, a multiple of 512 */
    uint32_t bufBytes;
    /* optional (nullptr): the started request waits for another card user (Wait), ms waited so far */
    uint8_t (*queued)(uint32_t &ms);
    /* optional: take back a request that has not started; poll() then answers Cancelled, or its result if it ran */
    void (*cancel)();
    /* optional: counts card arrivals (a card put in later gets the update boot check) */
    uint32_t (*cards)();
};

constexpr uint8_t kNobody = 0u;
constexpr uint8_t kUpdWho = 0xFEu;   /* the web update holds the store by this id */
constexpr uint8_t kFwWho = 0xFCu;    /* net/FwUpdate */
constexpr uint8_t kScpiWho = 0xFDu;  /* net/CardOps: MMEM:CAT?, MMEM:DEL */

void        attach(const Port *p);     /* nullptr = no card side (network test without files) */
const Port *port();
/* The store is taken in turn: take() queues who, first come first served (CFG_WEB_STORE_QUEUE places).
   true: who holds it (again). give() lets it go and also leaves the queue. */
bool        take(uint8_t who);
void        give(uint8_t who);
uint8_t     position(uint8_t who);     /* 0 = holds it, 1 = next, ... ; 0xFF = not queued */
const char *waitText(uint8_t w);       /* "clip", "font load", ... */
uint8_t     holder();

/* "app.js" (n characters) to "APP     JS ". false = not an 8.3 name */
bool name83(const char *s, size_t n, char out[11]);
/* the content type of an app file by its 8.3 extension, nullptr = not an app file (FONTS.BIN, PANEL.BIN, clips) */
const char *type83(const char name[11]);
/* "APP     JS " to "APP.JS", NUL-terminated, 13 B */
void text83(const char name[11], char *out);

}  // namespace WebStore
