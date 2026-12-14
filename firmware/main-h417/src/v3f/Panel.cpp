#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/Panel.h"

#include <stddef.h>
#include <string.h>

#include "LcdBus.h"
#include "display/FontPack.h"
#include "display/Gfx.h"
#include "display/Home.h"
#include "display/Ili9488.h"
#include "display/TestScreens.h"
#include "display/Ui.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "v3f/SdFonts.h"

#include "board_config.h"

static_assert(CFG_LCD_ROTATION < 4u, "rotation 0..3");

namespace {

constexpr uint16_t kW = (CFG_LCD_ROTATION & 1u) ? CFG_LCD_H : CFG_LCD_W;   /* logical, after rotation */
constexpr uint16_t kH = (CFG_LCD_ROTATION & 1u) ? CFG_LCD_W : CFG_LCD_H;

/* Framebuffer: RGB565, 307200 B in V3F .bss = the 512 KB shared SRAM (DATA/DUAL_CORE.md 2): the LCD DMA and the
 * V5F console DMA ('shot') both reach it. */
uint16_t s_fb[(uint32_t)CFG_LCD_W * CFG_LCD_H] __attribute__((aligned(4)));
uint8_t  s_line[2u * 3u * CFG_LCD_FLUSH_PX] __attribute__((aligned(4)));
Gfx      s_gfx;

const Ili9488::Config kCfg = {CFG_LCD_W, CFG_LCD_H, CFG_LCD_ROTATION, CFG_LCD_BGR, CFG_LCD_INVERT, CFG_LCD_FRMCTR1,
                              CFG_LCD_RTNA, CFG_LCD_RESET_LOW_MS, CFG_LCD_RESET_WAIT_MS, CFG_LCD_SLPOUT_WAIT_MS};

enum class Show : uint8_t { Boot, Fault, Live, Static };

Show        s_show = Show::Boot;
bool        s_held;
uint32_t    s_reqSeq;
uint32_t    s_drawnAt;
Home::View  s_view, s_shown;
const char *s_screen = "boot";

/* ---- small formatter: no printf on this core ---- */

/* v / 10^dec with dec decimals, e.g. fixed(3300, 3) = "3.300". 32-bit division only. */
char *fixed(char *o, uint32_t v, uint8_t dec)
{
    char     d[12];
    uint8_t  n = 0;
    uint32_t x = v;
    do {
        d[n++] = (char)('0' + x % 10u);
        x /= 10u;
    } while (x != 0u || n <= dec);
    while (n > 0u) {
        *o++ = d[--n];
        if (n == dec && dec != 0u) {
            *o++ = '.';
        }
    }
    *o = '\0';
    return o;
}

void copy(char *dst, size_t n, const char *s)
{
    strncpy(dst, s, n - 1u);
    dst[n - 1u] = '\0';
}

/* mA as "12" mA or "1.234" A */
void current(char *v, char *u, size_t un, uint32_t ma, bool spaced)
{
    if (ma >= 1000u) {
        fixed(v, ma, 3);
        copy(u, un, spaced ? " A" : "A");
    } else {
        fixed(v, ma, 0);
        copy(u, un, spaced ? " mA" : "mA");
    }
}

struct Live {
    uint32_t flags, out_mv, out_ma, set_mv, lim_ma, faults;
    uint8_t  range, range_auto;
};

/* Seqlock read: one copy; a torn or in-progress copy is dropped (false) and the next frame reads again. No retry. */
bool readLive(Live &l)
{
    const SharedLive &s  = g_mailbox.live;
    const uint32_t    s1 = s.seq;
    if ((s1 & 1u) != 0u) {
        return false;
    }
    mboxFence();
    l.flags      = s.flags;
    l.out_mv     = s.out_mv;
    l.out_ma     = s.out_ma;
    l.set_mv     = s.set_mv;
    l.lim_ma     = s.lim_ma;
    l.faults     = s.faults_lo | s.faults_hi;
    l.range      = s.range;
    l.range_auto = s.range_auto;
    mboxFence();
    return s.seq == s1;
}

void viewFrom(const Live &l, Home::View &v)
{
    memset(&v, 0, sizeof(v));
    const bool on = (l.flags & Mbox::kCosOn) != 0u && (l.flags & Mbox::kK1) != 0u;
    copy(v.out, sizeof(v.out), on ? "OUT ON" : "OUT OFF");
    v.outOn = on;
    if (on) {
        const bool cc = (l.flags & Mbox::kIsetArm) != 0u && (l.flags & Mbox::kCurValid) != 0u &&
                        l.out_ma + CFG_ILIM_TRIP_MARGIN_MA >= l.lim_ma;
        copy(v.mode, sizeof(v.mode), cc ? "CC" : "CV");
    }
    v.pills[0] = l.faults != 0u ? "FAULT" : nullptr;
    if (l.flags & Mbox::kOutValid) {
        fixed(v.v, l.out_mv, 3);
    } else {
        copy(v.v, sizeof(v.v), "-.---");
    }
    fixed(v.vset, l.set_mv, 3);
    if (l.flags & Mbox::kCurValid) {
        current(v.i, v.iUnit, sizeof(v.iUnit), l.out_ma, false);
    } else {
        copy(v.i, sizeof(v.i), "--");
        copy(v.iUnit, sizeof(v.iUnit), "mA");
    }
    if (l.flags & Mbox::kIsetArm) {
        current(v.lim, v.limUnit, sizeof(v.limUnit), l.lim_ma, true);
    } else {
        copy(v.lim, sizeof(v.lim), "--");
    }
    if ((l.flags & Mbox::kOutValid) && (l.flags & Mbox::kCurValid)) {
        const uint32_t uw = l.out_mv * l.out_ma;   /* mV x mA = uW; 15000 x 3300 fits 32 bits */
        if (uw >= 1000000u) {
            fixed(v.p, uw / 1000u, 3);
            copy(v.pUnit, sizeof(v.pUnit), " W");
        } else {
            fixed(v.p, uw / 10u, 2);
            copy(v.pUnit, sizeof(v.pUnit), " mW");
        }
    } else {
        copy(v.p, sizeof(v.p), "--");
    }
    copy(v.pNote, sizeof(v.pNote), "NOW");
    copy(v.e, sizeof(v.e), "--");
    copy(v.rangeMode, sizeof(v.rangeMode), l.range_auto ? "AUTO" : "FIXED");
    static const char *const kRange[] = {"--", "HIGH", "MID", "LOW"};   /* ChargePump::Range: Auto, High, Mid, Low */
    copy(v.range, sizeof(v.range), kRange[l.range < 4u ? l.range : 0u]);
}

bool sameView(const Home::View &a, const Home::View &b) { return memcmp(&a, &b, sizeof(Home::View)) == 0; }

void publishScreen(const char *name)
{
    s_screen = name;
    for (uint8_t i = 0; i < sizeof(g_mailbox.disp.screen); i++) {
        g_mailbox.disp.screen[i] = name[i];
        if (name[i] == '\0') {
            break;
        }
    }
    g_mailbox.disp.screen[sizeof(g_mailbox.disp.screen) - 1u] = '\0';
}

/* One request from V5F, if a new one is posted: read once, answered once. */
void request()
{
    const uint32_t seq = g_mailbox.req.seq;
    if (seq == s_reqSeq) {
        return;
    }
    mboxFence();
    const uint8_t kind = g_mailbox.req.kind, arg = g_mailbox.req.arg;
    char          name[sizeof(g_mailbox.req.arg_s)];
    for (uint8_t i = 0; i < sizeof(name); i++) {
        name[i] = g_mailbox.req.arg_s[i];
    }
    name[sizeof(name) - 1u] = '\0';

    uint8_t ack = Mbox::kAckOk;
    switch (kind) {
    case Mbox::kReqScreen: {
        const TestScreens::Screen *s = TestScreens::find(name);
        if (s == nullptr) {
            ack = Mbox::kAckUnknown;
        } else if (s_held) {
            ack = Mbox::kAckBusy;
        } else if (strcmp(s->name, "home") == 0) {
            s_show    = Show::Live;
            s_drawnAt = millis() - CFG_LCD_FRAME_MS;
            memset(&s_shown, 0xFF, sizeof(s_shown));   /* forces a redraw */
            publishScreen(s->name);
        } else {
            s->draw(s_gfx);
            s_show = Show::Static;
            publishScreen(s->name);
        }
        break;
    }
    case Mbox::kReqInit:
        if (s_gfx.flushing() || LcdBus::busy()) {
            ack = Mbox::kAckBusy;
        } else {
            Ili9488::begin(kCfg, millis());
            s_gfx.markAll();
        }
        break;
    case Mbox::kReqBl:
        ack = Ili9488::brightness(arg) ? Mbox::kAckOk : Mbox::kAckNoPanel;
        break;
    case Mbox::kReqHold:
        if (arg != 0u && s_gfx.flushing()) {
            ack = Mbox::kAckBusy;   /* V5F asks again: the frame is frozen only between flushes */
        } else {
            s_held = arg != 0u;
            g_mailbox.disp.held = s_held ? 1u : 0u;
        }
        break;
    default:
        ack = Mbox::kAckUnknown;
        break;
    }
    g_mailbox.disp.ack = ack;
    mboxFence();
    g_mailbox.disp.ack_seq = seq;
    s_reqSeq               = seq;
}

void fonts()
{
    if (s_show != Show::Boot || !SdFonts::finished()) {
        return;
    }
    SharedDisp &d = g_mailbox.disp;
    d.fonts       = (uint8_t)SdFonts::status();
    d.fonts_bytes = SdFonts::bytes();
    d.sd_blocks   = SdFonts::volumeBlocks();
    if (SdFonts::status() != FontPack::Status::Ok) {
        s_gfx.clear(CFG_LCD_FAULT_RGB565);   /* no font in flash: a plain colour says "fault", V5F logs why */
        s_show = Show::Fault;
        publishScreen("fault");
        return;
    }
    s_show    = Show::Live;
    s_drawnAt = millis() - CFG_LCD_FRAME_MS;
    memset(&s_shown, 0xFF, sizeof(s_shown));
    publishScreen("home");
}

void live()
{
    if (s_show != Show::Live || s_held || s_gfx.flushing()) {
        return;
    }
    const uint32_t now = millis();
    if (now - s_drawnAt < CFG_LCD_FRAME_MS) {
        return;
    }
    Live l;
    if (!readLive(l)) {
        return;
    }
    viewFrom(l, s_view);
    s_drawnAt = now;
    if (sameView(s_view, s_shown)) {
        return;
    }
    Home::draw(s_gfx, s_view);
    s_shown = s_view;
}

void publishStatic()
{
    SharedDisp &d = g_mailbox.disp;
    d.fb_addr  = (uint32_t)(uintptr_t)s_fb;
    d.fb_bytes = s_gfx.bytes();
    d.fb_w     = kW;
    d.fb_h     = kH;
    d.v3f_hz   = SystemCoreClock;
    uint8_t o  = 0;
    for (uint8_t i = 0; i < TestScreens::kCount; i++) {
        const char *n = TestScreens::kScreens[i].name;
        const size_t len = strlen(n);
        if (o + len + 2u > sizeof(d.screens)) {
            break;
        }
        if (o != 0u) {
            d.screens[o++] = ' ';
        }
        for (size_t k = 0; k < len; k++) {
            d.screens[o++] = n[k];
        }
    }
    d.screens[o] = '\0';
}

}  // namespace

namespace Panel {

void pinsBeforeWake()
{
    s_gfx.begin(s_fb, kW, kH, s_line, sizeof(s_line), CFG_LCD_BYTE_ORDER);
    s_gfx.clear(Ui::kGround);
    LcdBus::begin();   /* FSMC, DMA2 ch1 interrupt, TE line, OE_BUF: shared RCC/GPIO/AFIO/EXTI writes */
}

void start()
{
    publishStatic();
    publishScreen(s_screen);
    Ili9488::begin(kCfg, millis());
    s_gfx.markAll();   /* the boot frame goes out once the panel is up */
}

void task()
{
    const uint32_t now = millis();
    Ili9488::task(now);
    s_gfx.task();
    request();
    fonts();
    live();
    SharedDisp &d = g_mailbox.disp;
    d.panel       = (uint8_t)Ili9488::state();
    d.flushes     = s_gfx.frames();
    d.live        = s_show == Show::Live ? 1u : 0u;
}

}  // namespace Panel

#endif  /* CH32H417 && Core_V3F */
