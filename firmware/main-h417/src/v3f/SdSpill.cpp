/*
 * v3f/SdSpill.cpp - see SdSpill.h.
 */
#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/SdSpill.h"

#include "board_config.h"
#include "shared_mailbox.hpp"
#include "v3f/Fat32.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdFile.h"
#include "v3f/SdFonts.h"
#include "v3f/SdIo.h"

namespace {

static_assert(CFG_SPILL_BUFS * CFG_SPILL_CHUNK + CFG_NET_LOAN <= CFG_PLAY_PIECES * CFG_PLAY_PIECE_BLOCKS * 512u, "both loans fit the clip ring");
static_assert(CFG_SPILL_OP * CFG_SPILL_CHUNK / 512u <= CFG_SD_MAX_WRITE && 2u * CFG_SPILL_CHUNK / 512u <= CFG_SD_MAX_BLOCKS, "that many chunks are one transfer");

SharedSpill s_x;
Fat32::Tail s_t;
bool        s_xfer, s_fat;      /* a transfer runs; it is the FAT */
bool        s_known;            /* this card has been looked at */

bool cardFree() { return SdCard::state() == SdCard::State::Ready && !SdIo::xfer() && !SdFile::reading() && (!Play::active() || Play::waits()) && SdFonts::finished(); }

void answer(bool ok)
{
    s_x.ok = ok ? 1u : 0u;
    mboxFence();
    s_x.ack = s_x.seq;
}

}  // namespace

namespace SdSpill {

void begin()
{
    s_x = {};
    mboxFence();
    reinterpret_cast<SharedSdIo *>((uintptr_t)g_mailbox.disp.sd_io)->spill = (uint32_t)(uintptr_t)&s_x;   /* after SdIo::begin() */
}

void lend(bool free)
{
    s_x.ram = free && !wants() ? (uint32_t)(uintptr_t)Play::ring() : 0u;
    mboxFence();
}

bool xfer() { return s_xfer; }
bool wants() { return s_fat || (!s_known && SdCard::state() == SdCard::State::Ready); }
bool used() { return s_x.used != 0u; }
uint32_t lba() { return s_x.slots != 0u ? s_t.lba : 0u; }
bool ringMine() { return s_x.ram == 0u && s_x.used == 0u; }

void task()
{
    const SdCard::State st = SdCard::state();
    if (s_xfer) {
        bool ok;
        if (!SdCard::readDone(ok)) {
            if (!s_fat && s_x.write != 0u) {
                s_x.got = SdCard::written() / (CFG_SPILL_CHUNK / 512u);
            }
            return;
        }
        s_xfer = false;
        if (!s_fat) {
            answer(ok);
            return;
        }
        s_fat = false;
        const uint32_t *const e = reinterpret_cast<const uint32_t *>(Play::ring());
        uint32_t n = 0u;
        for (uint32_t i = 0u; ok && i < s_t.clusters; i++) {
            n += (e[s_t.at + i] & 0x0FFFFFFFu) != 0u ? 1u : 0u;
        }
        s_known = true;
        s_x.slots = ok && n == 0u ? CFG_SPILL_SECTORS / (CFG_SPILL_CHUNK / 512u) : 0u;
        return;
    }
    if (st != SdCard::State::Ready && st != SdCard::State::Reading) {   /* card out or failed: looked at again when one comes */
        s_known   = false;
        s_x.slots = 0u;
    }
    if (s_x.seq != s_x.ack) {
        if (s_x.slots == 0u) {
            answer(false);
        } else if (cardFree()) {
            bool ok;
            (void)SdCard::readDone(ok);   /* left from another card user */
            const uint32_t lba = s_t.lba + s_x.slot * (CFG_SPILL_CHUNK / 512u);
            uint8_t *const b   = reinterpret_cast<uint8_t *>((uintptr_t)s_x.buf);
            const uint16_t blocks = (uint16_t)(s_x.n * (CFG_SPILL_CHUNK / 512u));
            s_xfer = s_x.write != 0u ? SdCard::write(lba, blocks, b, true) : SdCard::read(lba, blocks, b);
            if (!s_xfer) {
                answer(false);
            }
        }
        return;
    }
    if (!s_known && cardFree() && !SdIo::busy() && ringMine()) {
        bool ok;
        (void)SdCard::readDone(ok);
        const uint32_t n = Fat32::tail(CFG_SPILL_SECTORS, s_t) ? (s_t.at + s_t.clusters + 127u) / 128u : CFG_SD_MAX_BLOCKS + 1u;
        s_xfer = s_fat = n <= CFG_SD_MAX_BLOCKS && SdCard::read(s_t.fatLba, (uint16_t)n, Play::ring());
        s_known        = !s_fat;   /* no FAT32 volume, or a small one: the line has the RAM only */
    }
}

}  // namespace SdSpill

#endif
