/*
 * Swap.h - puts the staged firmware in and the running one into the staging area, or back again. Part of Loader.cpp.
 * No progress is stored: a sector is found by its check in one of three places, and each step leaves the old and the new
 * content whole in at least one of them, so it goes on after a power cut at any moment (include/fw_state.h).
 *   1 new sector -> swap sector    2 old sector -> staging    3 swap sector -> firmware
 * The sector with the image record goes last.
 */

const FwState::Head &head() { return *(const FwState::Head *)(kFlash + BOOT_STATE_ADDR); }
FwState::Log         log() { return FwState::readLog((const volatile uint32_t *)(kFlash + BOOT_STATE_ADDR)); }
uint32_t             sectors() { return head().v3Sectors + head().v5Sectors; }
uint32_t             fwAt(uint32_t k) { return FwState::sectorAddr(head().v3Sectors, k); }
uint32_t             stAt(uint32_t k) { return BOOT_STAGE_ADDR + k * BOOT_SECTOR; }
uint32_t             crcOf(bool old, uint32_t k)
{
    return ((const uint32_t *)(kFlash + BOOT_STATE_ADDR + BOOT_PAGE_BYTES))[k + (old ? BOOT_STAGE_SECTORS : 0u)];
}
uint32_t crcSector(uint32_t a)   /* fw_state.h: CRC32 plus the sum of the words */
{
    uint32_t sum = 0;
    for (const uint32_t *p = (const uint32_t *)(kFlash + a), *const end = p + BOOT_SECTOR / 4u; p != end; p++) {
        sum += *p;
    }
    return crc(a, BOOT_SECTOR) + sum;
}

/* 0: the state counts, and the firmware in flash is one of its two, or half way. Else why not. */
enum Why : uint32_t { kNoFlash = 1u, kNoHead, kNoTable, kDropped, kOther };
uint32_t stateWhy()
{
    const FwState::Head &h = head();
    if (!dualFlash()) {
        return kNoFlash;
    }
    if (h.magic != FwState::kMagic || h.crc != crc(BOOT_STATE_ADDR, BOOT_PAGE_BYTES - 4u) || h.v3Sectors == 0u ||
        h.v3Sectors > (BOOT_V5F_ADDR - BOOT_REC_ADDR) / BOOT_SECTOR || h.v5Sectors > (BOOT_APP_END - BOOT_V5F_ADDR) / BOOT_SECTOR ||
        sectors() > BOOT_STAGE_SECTORS) {
        return kNoHead;
    }
    if (h.tableCrc != crc(BOOT_STATE_ADDR + BOOT_PAGE_BYTES, 4u * FwState::kTableWords)) {
        return kNoTable;
    }
    if (log().has(FwState::kDrop)) {
        return kDropped;
    }
    const uint32_t c = ((const uint32_t *)(kFlash + BOOT_REC_ADDR))[BOOT_REC_WORDS - 1u];
    return recordOk() && c != h.newRec && c != h.oldRec ? (uint32_t)kOther : 0u;
}

bool whole(bool old)   /* every sector is somewhere */
{
    const uint32_t s = crcSector(BOOT_SWAP_ADDR);
    for (uint32_t k = 0; k < sectors(); k++) {
        const uint32_t want = crcOf(old, k);
        if (s != want && crcSector(fwAt(k)) != want && crcSector(stAt(k)) != want) {
            return false;
        }
    }
    return true;
}

Pt       s_swPt, s_cpPt, s_lgPt;
bool     s_ok, s_toOld;   /* s_toOld: going back. s_ok: what the last step says */
uint32_t s_i, s_off, s_dst, s_src, s_want;
uint8_t  s_n;
int      s_res;

bool addLog()   /* s_n: the entry. A page that does not take it is left, the next one tried */
{
    PT_BEGIN(s_lgPt);
    for (s_off = 0; s_off < 3u; s_off++) {
        s_dst = log().free;
        if (s_dst == 0u) {
            PT_EXIT(s_lgPt);
        }
        for (uint32_t i = 0; i < BOOT_PAGE_BYTES / 4u; i++) {
            ((uint32_t *)s_page)[i] = FwState::kLog | s_n;
        }
        startWrite(BOOT_STATE_ADDR + s_dst * BOOT_PAGE_BYTES);
        PT_WAIT(s_lgPt, (s_res = flashPoll()) != 0);
        if (s_res > 0) {
            PT_EXIT(s_lgPt);
        }
    }
    PT_END(s_lgPt);
}

bool copySector()   /* s_src to s_dst until its CRC is s_want: s_ok */
{
    PT_BEGIN(s_cpPt);
    for (s_n = 0; s_n < 3u; s_n++) {
        startErase(s_dst);
        PT_WAIT(s_cpPt, (s_res = flashPoll()) != 0);
        for (s_off = 0; s_off < BOOT_SECTOR && s_res > 0; s_off += BOOT_PAGE_BYTES) {
            copy(s_page, (const uint8_t *)(kFlash + s_src + s_off), BOOT_PAGE_BYTES);
            Lcd::poll();   /* only here: beside a flash step every swap stood still, without the screen none did (unit, 12-28) */
            startWrite(s_dst + s_off);
            PT_WAIT(s_cpPt, (s_res = flashPoll()) != 0);
        }
        s_ok = crcSector(s_dst) == s_want;
        if (s_ok) {
            PT_EXIT(s_cpPt);
        }
        say('F', s_dst + s_off, (uint32_t)s_n << 8 | (uint8_t)s_res, s_stat, s_is);
    }
    PT_END(s_cpPt);
}

uint32_t s_fw, s_st, s_to, s_from;   /* the sector at work: its two places, the CRC wanted in the firmware and the other one */
void place(uint32_t k)
{
    s_fw   = fwAt(k);
    s_st   = stAt(k);
    s_to   = crcOf(s_toOld, k);
    s_from = crcOf(!s_toOld, k);
}

// clang-format off
#define LOG(e)          do { s_n = (e); PT_CALL(s_swPt, s_lgPt, addLog()); } while (0)
#define COPY(d, s, w)   do { s_dst = (d); s_src = (s); s_want = (w); PT_CALL(s_swPt, s_cpPt, copySector()); } while (0)
// clang-format on

/* s_toOld set by the caller. True when over: s_ok, and the log says what is in. */
bool swapFirmware()
{
    PT_BEGIN(s_swPt);
    for (;;) {
        s_ok = whole(s_toOld);
        say('G', s_toOld, s_ok, sectors(), crcSector(BOOT_SWAP_ADDR));
        if (!s_ok) {
            s_n = FwState::kBackDamaged;
        }
        for (s_i = 0; s_i < sectors() && s_ok; s_i++) {
            Lcd::s_pct = (uint8_t)(s_i * 100u / sectors());
            place(s_i + 1u < sectors() ? s_i + 1u : 0u);
            if (crcSector(s_fw) == s_to) {
                continue;
            }
            if (crcSector(BOOT_SWAP_ADDR) != s_to) {
                COPY(BOOT_SWAP_ADDR, s_st, s_to);
            }
            if (s_ok && crcSector(s_st) != s_from && crcSector(s_fw) == s_from) {
                COPY(s_st, s_fw, s_from);
            }
            if (s_ok) {
                COPY(s_fw, BOOT_SWAP_ADDR, s_to);
            }
            s_n = FwState::kBackFlash;
        }
        if (s_ok) {
            Lcd::s_pct = 100;
            LOG(s_toOld ? FwState::kBackDone : FwState::kDone);
            s_ok = true;
            PT_EXIT(s_swPt);
        }
        if (s_toOld) {
            PT_EXIT(s_swPt);   /* both ways failed: the image check decides what starts */
        }
        PT_CALL(s_swPt, s_lgPt, addLog());
        s_toOld = true;
        Lcd::show(Lcd::kRestoring, Lcd::kKeepOn, true);
    }
    PT_END(s_swPt);
}
#undef LOG
#undef COPY
