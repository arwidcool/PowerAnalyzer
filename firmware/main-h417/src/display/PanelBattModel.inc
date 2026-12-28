/*
 * PanelBattModel.inc - the battery page's model (part of PanelScreen.cpp, in its anonymous namespace): the app's battery
 * window on the unit. The list and the curves come from BATT.TXT on the card (BattFile.h), never from flash.
 *
 * A battery is what the unit holds, the whole pack (UiShare::Pick). Which of the card's it is, and how many cells, is
 * read off its curve, so a battery set by the app shows by its name here. While it is off, every choice goes to V5F at
 * once (the app reads it from there). "Other battery" keeps the choice here until START.
 */

BattFile::Type s_bt[BattFile::kMax];
uint8_t        s_btN, s_btWhy;           /* BattFile::Why */
bool           s_btWant;                 /* the card is to be read */
Pick           s_bd;                     /* the battery while off, or the other one being picked; mv[20] 0 = none */
uint8_t        s_bSend;                  /* 1: s_bd goes to V5F, 2: and starts; once V5F has taken every command */
void           battView();

bool battHave() { return s_bd.mv[20] != 0u; }

/* Why there is no list, in the unit's words; nullptr: there is one. */
PA_COLD_SEC const char *battMsg()
{
    if (s_btN != 0u) {
        return nullptr;
    }
    switch (s_btWhy) {
    case BattFile::kNoCard: return "No SD card";
    case BattFile::kNoFile: return "No batteries on the card";
    case BattFile::kBad: return "Battery file is damaged";
    case BattFile::kReadError: return "SD card read failed";
    default: return "Reading the card";
    }
}

PA_COLD_SEC void sayNoBatt() { say(battMsg() != nullptr ? battMsg() : "Reading the card"); }

/* The card's battery with this pack curve, and its cells. -1 and 1 cell: none (an imported curve). */
PA_COLD_SEC int battType(const uint16_t (&mv)[21], uint32_t &cells)
{
    for (uint8_t t = 0; t < s_btN; t++) {
        const uint16_t *const c = s_bt[t].mv;
        const uint32_t        n = mv[20] / c[20];
        uint8_t               i = 0u;
        while (n != 0u && n <= 16u && i < 21u && mv[i] == c[i] * n) {
            i++;
        }
        if (i == 21u) {
            cells = n;
            return t;
        }
    }
    cells = 1u;
    return -1;
}

PA_COLD_SEC Pick battUnit()
{
    Pick p = {};
    memcpy(p.mv, s_st.battMv, sizeof(p.mv));
    p.cutMv   = s_st.set.battCutMv;
    p.capUah  = s_st.set.battCapUah;
    p.resUohm = s_st.set.battResUohm;
    p.soc     = s_st.battStart;
    return p;
}
/* What the page shows: the running one, else the choice. */
PA_COLD_SEC Pick battShown() { return battRun() ? battUnit() : s_bd; }

PA_COLD_SEC void battOfType(uint8_t t)
{
    memcpy(s_bd.mv, s_bt[t].mv, sizeof(s_bd.mv));
    s_bd.cutMv   = s_bt[t].cutMv;
    s_bd.capUah  = s_bt[t].capUah;
    s_bd.resUohm = s_bt[t].resUohm;
}

PA_COLD_SEC void battFlush()
{
    if (s_bSend != 0u && s_st.ack == s_ui->wr) {
        memcpy(&s_ui->pick, &s_bd, sizeof(s_bd));
        if (send(kBattPick, s_bSend == 2u ? 1u : 0u)) {
            if (s_bOther && s_bSend == 2u) {
                s_bOther = false;
                battView();
            }
            s_bSend = 0u;
        }
    }
}

/* After a snapshot, and after the card's list came: the unit's battery is the choice, unless one is on its way. */
PA_COLD_SEC void battSync()
{
    s_bOther = s_bOther && s_st.batt != kBattOff;
    if (s_bSend == 0u && !s_bOther && s_st.ack == s_ui->wr) {
        if (s_st.battSet != 0u) {
            s_bd = battUnit();
        } else if (!battHave() && s_btN != 0u) {
            battOfType(0u);   /* the app's first choice */
            s_bd.soc = 8000u;
        }
    }
    battFlush();
}

PA_COLD_SEC bool isBattNum(uint8_t f) { return f == fBcap || f == fBres || f == fBcut || f == fBcells; }

PA_COLD_SEC int32_t battGet(uint8_t f)
{
    const Pick p = battShown();
    uint32_t   n = 1u;
    const int  t = battType(p.mv, n);
    switch (f) {
    case fSoc: return (int32_t)(battRun() || (s_st.batt != kBattOff && s_page != pBatt) ? s_st.battSoc : p.soc) * 10;
    case fBcells: return (int32_t)n * 1000;
    case fBcap: return (int32_t)p.capUah;
    case fBres: return (int32_t)(p.resUohm / n);
    case fBcut: return (int32_t)(p.cutMv / n);
    default: return t;   /* fBchem */
    }
}

/* The most the field takes: the app's limits, and the pack's 15 V. */
PA_COLD_SEC int32_t numMax(uint8_t f)
{
    if (f == fBcells || f == fBres || f == fBcut) {
        uint32_t       n = 1u;
        const int      t = battType(s_bd.mv, n);
        if (f == fBcells) {
            uint32_t m = t < 0 ? 1u : 15000u / s_bt[t].mv[20];
            if (s_bd.cutMv >= n && 15000u / (s_bd.cutMv / n) < m) {
                m = 15000u / (s_bd.cutMv / n);   /* the pack's cut-off stays in 15 V too */
            }
            return (int32_t)(m < 16u ? m : 16u) * 1000;
        }
        return kNum[f].max / (int32_t)n;
    }
    return kNum[f].max;
}

PA_COLD void battPut(uint8_t f, int32_t x)
{
    if (f == fSoc && battRun()) {
        (void)send(kBattSoc, (uint32_t)x);
        return;
    }
    uint32_t  n = 1u;
    const int t = battType(s_bd.mv, n);
    switch (f) {
    case fSoc: s_bd.soc = (uint16_t)((x + 5) / 10); break;
    case fBcells: {
        if (t < 0) {
            return;
        }
        const uint32_t c = (uint32_t)x / 1000u, res = s_bd.resUohm / n, cut = s_bd.cutMv / n;
        for (uint8_t i = 0; i < 21u; i++) {
            s_bd.mv[i] = (uint16_t)(s_bt[t].mv[i] * c);
        }
        s_bd.resUohm = res * c;
        s_bd.cutMv   = (uint16_t)(cut * c);
        break;
    }
    case fBcap: s_bd.capUah = (uint32_t)x; break;
    case fBres: s_bd.resUohm = (uint32_t)x * n; break;
    case fBcut: s_bd.cutMv = (uint16_t)((uint32_t)x * n); break;
    default:   /* fBchem: its values, as the app: one cell; the start charge stays */
        if (x < 0 || x >= s_btN) {
            return;
        }
        battOfType((uint8_t)x);
        break;
    }
    if (!s_bOther) {
        s_bSend = s_bSend == 2u ? 2u : 1u;
        battFlush();
    }
}

/* The view changed between the choice and the run: its rows start at the top, an edit of the other view is over. */
PA_COLD_SEC void battView()
{
    s_sel[pBatt] = s_top[pBatt] = 0u;
    if (s_page == pBatt && s_ed.k != Ed::None) {
        s_ed.k = Ed::None;
    }
}
