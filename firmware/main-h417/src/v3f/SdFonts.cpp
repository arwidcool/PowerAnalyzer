#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/SdFonts.h"

#include "v3f/Fat32.h"
#include "v3f/SdCard.h"

#include "board_config.h"

static_assert(CFG_FONT_PACK_MAX % 512u == 0u, "the pack buffer takes whole blocks");
static_assert(sizeof(CFG_FONT_FILE_NAME) == 12u, "8.3 name: 11 characters");

namespace {

enum class Phase : uint8_t { Card, Fat, End };

/* The pack stays here for good: the fonts point into it (FontPack, zero copy). V3F RAM, shared SRAM: SDMMC DMA
 * reaches it (RM 33.2.3). */
uint8_t s_pack[CFG_FONT_PACK_MAX] __attribute__((aligned(16)));
uint8_t s_sector[512] __attribute__((aligned(16)));

Phase            s_phase = Phase::End;
FontPack::Status s_status = FontPack::Status::None;
uint32_t         s_bytes;

void end(FontPack::Status st)
{
    s_status = st;
    s_phase  = Phase::End;
}

FontPack::Status fromFat(Fat32::Status s)
{
    switch (s) {
    case Fat32::Status::NoVolume: return FontPack::Status::NoVolume;
    case Fat32::Status::NoFile:   return FontPack::Status::NoFile;
    case Fat32::Status::TooBig:   return FontPack::Status::TooBig;
    default:                      return FontPack::Status::ReadError;
    }
}

}  // namespace

namespace SdFonts {

void begin()
{
    s_status = FontPack::Status::None;
    s_bytes  = 0u;
    SdCard::begin();
    s_phase = Phase::Card;
}

void task()
{
    SdCard::task();
    switch (s_phase) {
    case Phase::Card:
        switch (SdCard::state()) {
        case SdCard::State::Ready:
            Fat32::begin(CFG_FONT_FILE_NAME, s_pack, sizeof(s_pack), s_sector, CFG_SD_MAX_BLOCKS);
            s_phase = Phase::Fat;
            return;
        case SdCard::State::NoCard: end(FontPack::Status::NoCard); return;
        case SdCard::State::Failed: end(FontPack::Status::ReadError); return;
        default:                    return;
        }
    case Phase::Fat: {
        bool ok;
        if (SdCard::state() == SdCard::State::Reading) {
            return;
        }
        if (SdCard::readDone(ok)) {
            Fat32::done(ok);
        }
        const Fat32::Status st = Fat32::status();
        if (st == Fat32::Status::Done) {
            s_bytes = Fat32::size();
            end(FontPack::load(s_pack, s_bytes));
            return;
        }
        if (st != Fat32::Status::Busy) {
            end(fromFat(st));
            return;
        }
        Fat32::Read r;
        if (Fat32::want(r) && !SdCard::read(r.lba, r.n, r.dst)) {
            Fat32::done(false);
        }
        return;
    }
    default:
        return;
    }
}

bool             finished() { return s_phase == Phase::End && s_status != FontPack::Status::None; }
FontPack::Status status() { return s_status; }
uint32_t         bytes() { return s_bytes; }
uint32_t         volumeBlocks() { return Fat32::volumeSectors(); }

}  // namespace SdFonts

#endif  /* CH32H417 && Core_V3F */
