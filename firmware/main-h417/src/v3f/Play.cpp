// v3f/Play.cpp - see Play.h. PORTABLE.
#include "v3f/Play.h"

#include <string.h>

#include "LcdBus.h"
#include "display/Ili9488.h"
#include "v3f/Fat32.h"
#include "v3f/SdCard.h"
#include "v3f/SdIo.h"

#include "board_config.h"
#include "pa_cold.h"

namespace {

using Play::State;

constexpr uint32_t kFrameBytes = (uint32_t)CFG_LCD_W * CFG_LCD_H * 2u;
constexpr uint32_t kFrameBlk   = kFrameBytes / 512u;                       // 600
constexpr uint32_t kRingBlk    = CFG_PLAY_PIECES * CFG_PLAY_PIECE_BLOCKS;
constexpr uint32_t kPieces     = kFrameBlk / CFG_PLAY_PIECE_BLOCKS;        // per frame
static_assert(kFrameBytes % 512u == 0u && kFrameBlk % CFG_PLAY_PIECE_BLOCKS == 0u, "whole blocks, whole pieces");
static_assert(CFG_PLAY_START_BLOCKS <= kRingBlk && CFG_PLAY_START_BLOCKS <= kFrameBlk, "the start level fits");
static_assert(CFG_PLAY_READ_BLOCKS <= CFG_SD_MAX_BLOCKS && kRingBlk % CFG_PLAY_READ_BLOCKS == 0u, "reads fit");

alignas(16) uint8_t s_playRing[kRingBlk * 512u];   // SDMMC DMA in, LCD DMA out
alignas(16) uint8_t s_sec[512];

enum class Open : uint8_t { Card, Find, Head, End };
enum class Out : uint8_t { Wait, Window, Stream };

State         s_state = State::Off;
Open          s_open;
Out           s_out;
bool          s_loop;
char          s_name[12];
uint32_t (*s_us)();
Fat32::Extent s_ext[CFG_PLAY_EXTENTS];

uint32_t s_frames, s_periodUs;        // of the file
uint32_t s_extI, s_extOff;            // next block to read: extent and offset in it
uint32_t s_leftBlk;                   // blocks of this pass through the file not read yet
bool     s_reading;
bool     s_asked;                     // this start had the card set up again
uint16_t s_readN;
uint8_t  s_retry;
uint32_t s_wr, s_rd, s_fill;          // ring positions and level, blocks

uint32_t s_frame;                     // frame going out next, in the file
uint32_t s_piece;                     // pieces of it sent
bool     s_sending, s_torn, s_first, s_teOk;   // s_teOk: s_teUs is the time of an edge seen as it came
uint32_t s_frameUs, s_lagUs, s_teUs, s_scanUs;   // frame start, how long after TE, last TE edge, panel refresh time
uint32_t s_teSeen, s_due, s_winUs, s_winN;

Play::Stats s_stats;
bool        s_hold;   // the ring is not all ours yet

uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | ((uint32_t)u16(p + 2) << 16); }

void rewind()
{
    s_extI = 0u;                      // block 0 is the header
    s_extOff = 1u;
    if (s_ext[0].n == 1u) {
        s_extI   = 1u;
        s_extOff = 0u;
    }
    s_leftBlk = s_frames * kFrameBlk;
}

bool header()
{
    const uint32_t frames = u32(s_sec + 8), fps100 = u16(s_sec + 12);
    if (memcmp(s_sec, "PAV1", 4) != 0 || u16(s_sec + 4) != CFG_LCD_W || u16(s_sec + 6) != CFG_LCD_H ||
        s_sec[14] != CFG_LCD_ROTATION || fps100 < CFG_PLAY_FPS100_MIN || fps100 > CFG_PLAY_FPS100_MAX || frames == 0u ||
        frames > (0xFFFFFFFFu / 512u - 1u) / kFrameBlk || Fat32::size() != (1u + frames * kFrameBlk) * 512u) {
        return false;
    }
    s_frames   = frames;
    s_periodUs = 100000000u / fps100;
    return true;
}

void begin()
{
    rewind();
    s_wr = s_rd = s_fill = 0u;
    s_frame = s_piece = 0u;
    s_retry           = 0u;
    s_sending = s_torn = false;
    s_teOk             = false;
    s_scanUs           = 0u;
    s_first               = true;
    s_teSeen              = LcdBus::frames_te();
    s_winUs               = s_us();
    s_winN                = 0u;
    s_out                 = Out::Wait;
    s_state               = State::Playing;
}

/* Only while a clip is being opened. */
PA_COLD void open()
{
    bool ok;
    if (s_hold || SdCard::state() == SdCard::State::Reading || SdIo::busy()) {   /* a web file operation holds the card */
        return;
    }
    switch (s_open) {
    case Open::Card:
        (void)SdCard::readDone(ok);   // a read left over from before
        if (SdCard::state() == SdCard::State::Ready) {
            Fat32::locate(s_name, s_ext, CFG_PLAY_EXTENTS, s_sec);
            s_open = Open::Find;
        } else if (SdCard::state() != SdCard::State::Init) {
            if (!s_asked && SdCard::again()) {   // put back meanwhile?
                s_asked = true;
                return;
            }
            s_state = State::NoCard;
        }
        return;
    case Open::Find: {
        if (SdCard::readDone(ok)) {
            Fat32::done(ok);
        }
        Fat32::Read r;
        switch (Fat32::status()) {
        case Fat32::Status::Busy:
            if (Fat32::want(r) && !SdCard::read(r.lba, r.n, r.dst)) {
                Fat32::done(false);
            }
            return;
        case Fat32::Status::Done:
            s_open = Open::Head;
            if (Fat32::size() < 512u || !SdCard::read(s_ext[0].lba, 1u, s_sec)) {
                s_state = State::BadFile;
            }
            return;
        case Fat32::Status::NoFile: s_state = State::NoFile; return;
        case Fat32::Status::TooBig: s_state = State::Fragmented; return;
        case Fat32::Status::NoVolume: s_state = State::Broken; return;   /* its cluster chain ends early, or no volume */
        default:                    s_state = State::ReadError; return;
        }
    }
    case Open::Head:
        if (SdCard::readDone(ok)) {
            if (!ok) {
                s_state = State::ReadError;
            } else if (!header()) {
                s_state = State::BadFile;
            } else {
                begin();
            }
        }
        return;
    default:
        return;
    }
}

uint32_t least(uint32_t a, uint32_t b) { return a < b ? a : b; }

/* Card side: keeps the ring full, the longest reads that fit. */
void readTask()
{
    bool ok;
    if (s_reading) {
        if (!SdCard::readDone(ok)) {
            return;
        }
        s_reading = false;
        if (ok) {
            s_retry = 0u;
            s_wr    = (s_wr + s_readN) % kRingBlk;
            s_fill += s_readN;
            s_leftBlk -= s_readN;
            s_extOff += s_readN;
            if (s_extOff == s_ext[s_extI].n) {
                s_extI++;
                s_extOff = 0u;
            }
            if (s_leftBlk == 0u && s_loop) {
                rewind();
            }
        } else if (++s_retry > CFG_PLAY_RETRIES) {
            s_state = State::ReadError;
            return;
        }
    }
    if (s_leftBlk == 0u || SdCard::state() == SdCard::State::Reading) {
        return;
    }
    if (SdCard::state() != SdCard::State::Ready) {   // out, or set up again: maybe another card, the blocks are not ours
        s_state = State::ReadError;
        return;
    }
    /* Up to the next read boundary of the ring: one short read after a break in the file, then full ones again. */
    const uint32_t n = least(least(s_ext[s_extI].n - s_extOff, s_leftBlk), CFG_PLAY_READ_BLOCKS - s_wr % CFG_PLAY_READ_BLOCKS);
    if (n > kRingBlk - s_fill) {
        return;   // no room yet
    }
    s_readN   = (uint16_t)n;
    s_reading = SdCard::read(s_ext[s_extI].lba + s_extOff, s_readN, s_playRing + s_wr * 512u);
}

/* A whole frame takes longer on the bus than the panel's scan over it. */
bool behind() { return s_scanUs != 0u && s_scanUs < CFG_PLAY_FRAME_US; }

void frameDone(uint32_t now)
{
    s_out = Out::Wait;
    if (LcdBus::frames_te() != s_teSeen) {   // edges went by during the frame: wait for a fresh one
        s_teSeen = LcdBus::frames_te();
        s_teOk   = false;
    }
    s_stats.frames++;
    s_winN++;
    const uint32_t dt = (now - s_winUs) / 1000u;
    if (dt >= 1000u) {
        s_stats.fps100 = (uint16_t)(s_winN * 100000u / dt);
        s_winUs        = now;
        s_winN         = 0u;
    }
    if (++s_frame == s_frames) {
        s_frame = 0u;
        if (!s_loop) {
            s_state = s_frames > 1u ? State::Done : State::Held;   // a clip goes home, a picture stays
        }
    }
}

/* Panel side. Returns true when something moved: look again in the same pass. */
bool outStep()
{
    const uint32_t now = s_us();
    switch (s_out) {
    case Out::Wait: {
        const uint32_t te   = LcdBus::frames_te();
        bool           edge = te != s_teSeen || te == 0u;   // te 0: no TE line seen, paced by the clock alone
        if (te != s_teSeen) {
            s_scanUs = s_teOk && te - s_teSeen == 1u ? now - s_teUs : s_scanUs;
            s_teUs   = now;
            s_teOk   = true;
            s_teSeen = te;
        }
        if (te != 0u && s_first && s_scanUs == 0u) {
            return false;   // the refresh time says which way to go out
        }
        if (te != 0u && behind()) {   // the scan runs faster than the bus: go out behind it, done before it is back
            const uint32_t t = now - s_teUs;
            edge = s_teOk && t >= CFG_PLAY_BEHIND_US && t + CFG_PLAY_FRAME_US + CFG_PLAY_SPARE_US <= 2u * s_scanUs;
        }
        const uint32_t need = s_scanUs >= CFG_PLAY_SLOW_US ? CFG_PLAY_START_SLOW : CFG_PLAY_START_BLOCKS;
        if (!edge || s_fill < need || !Ili9488::ready() || (!s_first && (int32_t)(now - s_due) < 0)) {
            return false;
        }
        if (!Ili9488::window(0u, 0u, CFG_LCD_W - 1u, CFG_LCD_H - 1u)) {
            return false;
        }
        if (s_first || now - s_due > s_periodUs) {
            s_stats.late += s_first ? 0u : 1u;
            s_due   = now;
            s_first = false;
        }
        s_due += s_periodUs;
        s_piece   = 0u;
        s_torn    = false;
        s_frameUs = now;
        s_lagUs   = now - s_teUs;
        s_out     = Out::Window;
        return true;
    }
    case Out::Window:
        if (LcdBus::busy()) {
            return false;
        }
        if (Ili9488::scripting()) {
            Ili9488::task(now / 1000u);
            return true;
        }
        s_out = Out::Stream;
        return true;
    case Out::Stream:
        if (LcdBus::busy()) {
            return false;
        }
        if (s_sending) {
            s_sending = false;
            s_rd      = (s_rd + CFG_PLAY_PIECE_BLOCKS) % kRingBlk;
            s_fill -= CFG_PLAY_PIECE_BLOCKS;
            if (++s_piece == kPieces) {
                frameDone(now);
                return false;
            }
        }
        if (s_fill < CFG_PLAY_PIECE_BLOCKS) {
            return false;
        }
        if (!s_torn && s_piece != 0u && s_scanUs != 0u && now - s_frameUs + (behind() ? s_lagUs : 0u) >
                                                             (behind() ? s_scanUs : 0u) + s_piece * s_scanUs / kPieces) {
            s_torn = true;   /* the scan is already past these rows */
            s_stats.torn++;
        }
        LcdBus::data(s_playRing + s_rd * 512u, CFG_PLAY_PIECE_BLOCKS * 512u);
        s_sending = true;
        return false;
    }
    return false;
}

}  // namespace

namespace Play {

void start(const char *name83, bool loop, uint32_t (*us)())
{
    memcpy(s_name, name83, 11u);
    s_name[11] = '\0';
    s_loop     = loop;
    s_us       = us;
    s_stats    = Stats{};
    s_reading  = false;
    s_asked    = false;
    s_open     = Open::Card;
    s_state    = State::Opening;
}

void stop() { s_state = State::Off; }

void task()
{
    if (s_state == State::Opening) {
        open();
        return;
    }
    if (s_state != State::Playing) {
        return;
    }
    readTask();
    for (uint8_t i = 0; i < CFG_PLAY_STEPS && s_state == State::Playing && outStep(); i++) {
    }
    if (s_state == State::Playing) {
        readTask();   // room made by a piece that just left
    }
}

State        state() { return s_state; }
bool         active() { return s_state == State::Opening || s_state == State::Playing || s_state == State::Held; }
bool         busy() { return s_state == State::Playing && s_out != Out::Wait; }
const Stats &stats() { return s_stats; }
uint8_t *ring() { return s_playRing; }
void         hold(bool on) { s_hold = on; }
bool         waits() { return s_hold && s_state == State::Opening; }
bool         ringFree()
{
    s_sending = s_sending && (active() || LcdBus::busy());   /* the last piece of a stopped clip has left: what the bus sends later is not ours */
    return !active() && !s_sending;
}

}  // namespace Play
