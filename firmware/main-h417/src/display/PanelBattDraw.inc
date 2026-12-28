/*
 * PanelBattDraw.inc - the battery page's screens (part of PanelScreen.cpp): the app's chart, its list of types with the
 * little curves, its figures of the running battery, in the unit's cards and rows.
 */

/* "NMC (NCM)" is "NMC" in a heading (battmath.ts shortName) */
PA_COLD_SEC Str<16> battName(const Pick &p)
{
    uint32_t  n = 1u;
    const int t = battType(p.mv, n);
    if (t < 0) {
        /* no list: the app's word for a battery it cannot name */
        return Str<16>(p.mv[20] == 0u ? "--" : s_btN == 0u ? "Battery" : "Imported curve");
    }
    Str<16> s(s_bt[t].name);
    for (uint8_t i = 1; i + 1u < s.n; i++) {
        if (s.s[i] == ' ' && s.s[i + 1] == '(') {
            s.s[i] = '\0';
            s.n    = i;
            break;
        }
    }
    return s;
}

PA_COLD_SEC Text volts3(uint32_t mv)
{
    Text t;
    t.num(mv, 3u).add(" V");
    return t;
}

/* Voltage against charge left (BattChart.tsx): full on the left, the marker at the charge. Its volts stand in a line of their
 * own above the plot, over the marker: they never touch the curve. volts: with the volt lines, else 100 % and 0 alone. */
PA_COLD_SEC void battChart(const uint16_t (&mv)[21], uint32_t soc, int x0, int x1, int y0, int y1, bool volts)
{
    const int pad  = (mv[20] - mv[0]) * 3 / 20;
    const int lo   = mv[0] - (pad > 50 ? pad : 50), span = mv[20] + (pad > 50 ? pad : 50) - lo, h = y1 - y0, w = x1 - x0;
    const auto yv  = [&](int v) { return y1 - (v - lo) * h / span; };
    if (volts) {   /* two lines are enough: the curve's ends */
        for (uint8_t k = 0; k < 2u; k++) {
            const uint32_t v = mv[k * 20u];
            fill(x0, yv((int)v), w, 1, kRule);
            Text t;
            t.num((v + 50u) / 100u, 1u).add(" V");
            putR(x0 - 5, yv((int)v) - 9, t.s, z17, kMuted);
        }
    }
    (void)put(x0 - 6, y1 + 3, "100 %", z17, kMuted);
    (void)put(x1 - 4, y1 + 3, "0", z17, kMuted);
    curveBegin(x0 - 2, x1 + 2, y0 - 2, y1 + 2);
    for (int i = 20; i > 0; i--) {
        seg(x1 * 16 - i * w * 16 / 20, yv(mv[i]) * 16, x1 * 16 - (i - 1) * w * 16 / 20, yv(mv[i - 1]) * 16, 20);
    }
    take(0);
    curve(0, y0, y1, qc(PanelData::kV));
    const uint32_t ocv = BattFile::ocvMv(mv, soc);
    const int      mx = x1 - (int)(soc * (uint32_t)w / 10000u), my = yv((int)ocv);
    (void)item(iDash, mx, y0, 1, h, kText);
    disc(mx - 6, my - 6, 13, kGround);
    disc(mx - 4, my - 4, 9, kText);
    const Text t    = volts3(ocv);
    const int  half = width(t.s, z19) / 2, at = mx - half;
    (void)put(clampI(at, x0 - 8, x1 + 8 - 2 * half), y0 - 25, t.s, z19);
}

/* The app's list of types: the little curve, the name, the range. Turn: move, push: choose. */
PA_COLD_SEC void battList()
{
    const int sel = s_ed.val < 0 ? 0 : (int)s_ed.val, top = sel > 9 ? sel - 9 : 0;
    card(4, 28, 380, 258);
    for (int i = 0; i < 10 && top + i < s_btN; i++) {
        const BattFile::Type &t = s_bt[top + i];
        const int             y = 30 + i * 25;
        const bool            s = top + i == sel;
        if (s) {
            fill(5, y, 374, 25, kRaised);
            fill(5, y, 3, 25, kAccent);
        }
        if (Item *m = item(iMini, 14, y + 3, 40, 19, s ? qc(PanelData::kV) : kMuted)) {
            m->txt = (uint16_t)(top + i);
        }
        (void)put(66, y + 1, t.name, z23, s ? kText : kMuted);
        Text r;
        r.num((t.mv[0] + 50u) / 100u, 1u).add(" to ").num((t.mv[20] + 50u) / 100u, 1u).add(" V");
        putR(376, y + 1, r.s, z23, kMuted);
    }
}

/* Off, or picking another one: the curve with the app's three figures, the settings under it. */
PA_COLD_SEC void battChoice()
{
    if (s_ed.k == Ed::Opt && s_ed.f == fBchem) {
        battList();
        return;
    }
    card(4, 28, 380, 125);
    if (!battHave()) {
        putMid(4, 380, 78, battMsg() != nullptr ? battMsg() : "");
        return;
    }
    const uint32_t soc = s_ed.k != Ed::None && s_ed.f == fSoc && s_ed.k != Ed::Type ? (uint32_t)(s_ed.val + 5) / 10u : s_bd.soc;
    battChart(s_bd.mv, soc < 10000u ? soc : 10000u, 58, 232, 56, 130, true);
    const uint32_t ocv = BattFile::ocvMv(s_bd.mv, soc), ua = s_set.ua;
    const uint32_t dip = (uint32_t)divSmall(divSmall((uint64_t)ua * s_bd.resUohm, 50000u), 20000u);   /* uA x uOhm: mV */
    Text           at("At ");
    const bool big = ua >= 1000000u;   /* four figures and the decimal do not fit */
    at.num(big ? (ua + 500u) / 1000u : (ua + 50u) / 100u, big ? 0u : 1u).add(" mA");
    (void)put(254, 30, "Starts at", z23, kMuted);
    (void)put(254, 50, volts3(ocv).s);
    (void)put(254, 70, at.s, z23, kMuted);
    (void)put(254, 90, volts3(ocv > dip ? ocv - dip : 0u).s);
    (void)put(254, 109, "Empty at", z23, kMuted);
    (void)put(254, 128, volts3(s_bd.cutMv).s);
}

/* BatteryRun.tsx hours(), of seconds */
PA_COLD_SEC Text battHours(uint32_t s)
{
    Text        t;
    const char *u   = " s";
    uint8_t     dec = 0u;
    if (s >= 360000u) {
        s = (s + 1800u) / 3600u;
        u = " h";
    } else if (s >= 60u) {
        u   = s >= 3600u ? " h" : " min";
        s   = s >= 3600u ? (s + 180u) / 360u : (s + 3u) / 6u;
        dec = 1u;
    }
    return t.num(s, dec).add(u);
}

/* The running battery (owner 12-28): what counts while it runs. The measured voltage and current as Home has them, the
 * curve with the charge left and the time left; Set charge and Other battery under them. The other figures are the app's. */

/* A big reading: its name small at the left, the figure at the right */
PA_COLD_SEC void battBig(int y, int h, const char *name, uint8_t q, const Val &v)
{
    card(4, y, 380, h);
    (void)put(13, y + h / 2 - 10, name, z19, kMuted);
    const int u = 370 - width(v.u, z32), base = y + (h + 38) / 2;
    (void)textAt(u, base, v.u, z32, kMuted);
    (void)textAt(u - 9 - width(v.v.s, z54), base, v.v.s, z54, qc(q));
}

PA_COLD_SEC void battRunning()
{
    const Pick     p   = battUnit();
    const uint32_t soc = s_st.battSoc;
    uint32_t       n   = 1u;
    const int      type = battType(p.mv, n);
    const bool     off = !on();
    const char    *state = s_st.batt == kBattEmpty ? "Empty" : off ? "Output off, waits" : s_st.batt == kBattPaused ? "Paused" : nullptr;
    Text t(battName(p).s);
    if (type >= 0) {
        t.add(", ").num(n).add(n == 1u ? " cell" : " cells");
    }
    if (s_set.battSpeed > 1u && state == nullptr) {   /* the state has the room then */
        t.add(", ").num(s_set.battSpeed).add('x');
    }
    (void)put(10, 29, t.s, z19, kMuted);
    if (state != nullptr) {
        putR(378, 29, state, z19, hot());
    }

    Val  v, i;
    bool ok[2];
    readings(v, i, ok);

    /* Time left at the mean current shown (battmath.ts runtimeH): charge to the cut-off x capacity / current / speed */
    const int64_t  na   = ok[1] ? s_disp.i.mean : 0;
    const uint32_t drop = na > 0 ? (uint32_t)divSmall(divSmall((uint64_t)na * p.resUohm, 50000u), 20000u) : 0u;   /* uV */
    const uint32_t end  = BattFile::endSoc(p.mv, p.cutMv * 1000u + drop);
    Text           left("-");
    if (s_st.batt != kBattEmpty && !off && na > 0) {
        uint64_t num = (uint64_t)(soc > end ? soc - end : 0u) * p.capUah * 360u, den = (uint64_t)na * (s_set.battSpeed != 0u ? s_set.battSpeed : 1u);
        while (den > 0xFFFFu) {   /* divSmall's reach: both halved, 16 bits stay */
            den >>= 1;
            num >>= 1;
        }
        const uint64_t s = divSmall(num, (uint32_t)den);
        left             = battHours(s > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)s);
    }
    Text pct;
    pct.num((soc + 5u) / 10u, 1u).add(" %");

    battBig(51, 48, "VOLTAGE", PanelData::kV, v);
    battBig(102, 48, "CURRENT", PanelData::kI, i);
    card(4, 153, 180, 89);
    if (p.mv[20] != 0u) {
        battChart(p.mv, soc, 22, 168, 180, 218, false);
    }
    card(188, 153, 196, 89);   /* a name and its figure on one line each: room round them (owner 12-28) */
    for (uint8_t k = 0; k < 2u; k++) {
        const int y = 162 + k * 46;
        (void)put(198, y + 5, k == 0u ? "CHARGE" : "TIME LEFT", z17, kMuted);
        const char *const f = k == 0u ? pct.s : left.s;
        putR(374, y, f, width(f, z23) > 86 ? z19 : z23);   /* millions of hours: smaller, clear of the name */
    }

    /* Set charge and Other battery: the rows of this view, side by side */
    const bool ed = s_ed.k != Ed::None && s_ed.f == fSoc;
    for (uint8_t k = 0; k < 2u; k++) {
        const int  x = 4 + k * 192;
        const bool sel = k == s_sel[pBatt];
        card(x, 245, 188, 41, sel && !(s_knob && s_ed.k == Ed::None) ? kAccent : kRule, sel ? kRaised : kSurface);
        if (k == 0u && ed) {   /* the figure alone: the card is its name */
            const Rich r = field(fSoc);
            rich(x + (188 - richW(r, z32, true)) / 2, 250, r, z32, kText);
        } else {
            putMid(x, 188, 254, nth(kRunRT, k), z23, sel ? kText : kMuted);
        }
    }
}
