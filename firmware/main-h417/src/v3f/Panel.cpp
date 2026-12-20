#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/Panel.h"

#include <stddef.h>
#include <string.h>

#include "LcdBus.h"
#include "display/FontPack.h"
#include "display/Frame.h"
#include "display/Gfx.h"
#include "display/Home.h"
#include "display/Ili9488.h"
#include "display/TestScreens.h"
#include "display/Ui.h"
#include "shared_mailbox.hpp"
#include "system/Arduino_h417.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdFonts.h"
#include "v3f/SdFile.h"
#include "v3f/SdTest.h"

#include "board_config.h"

static_assert(CFG_LCD_ROTATION < 4u, "rotation 0..3");

namespace {

constexpr uint16_t kW = (CFG_LCD_ROTATION & 1u) ? CFG_LCD_H : CFG_LCD_W;   /* logical, after rotation */
constexpr uint16_t kH = (CFG_LCD_ROTATION & 1u) ? CFG_LCD_W : CFG_LCD_H;

/* No frame buffer (OPT-V3F 12-15): display/Frame draws each frame in bands into these two buffers and the DMA sends
 * one while the next is drawn. V3F .bss = the 512 KB shared SRAM: the LCD DMA and the V5F console DMA ('shot') reach
 * it. A shot draws its rows here too (Frame::shot). */
uint16_t s_band[2u * CFG_LCD_BAND_PX] __attribute__((aligned(4)));
static_assert(CFG_LCD_BAND_PX >= 2u * (kW > kH ? kW : kH), "a band holds at least two panel rows");

const Ili9488::Config kCfg = {CFG_LCD_W, CFG_LCD_H, CFG_LCD_ROTATION, CFG_LCD_SCAN_ORDER, CFG_LCD_BGR, CFG_LCD_INVERT,
                              CFG_LCD_FRMCTR1, CFG_LCD_RTNA, CFG_LCD_RESET_LOW_MS, CFG_LCD_RESET_WAIT_MS,
                              CFG_LCD_SLPOUT_WAIT_MS};

enum class Show : uint8_t { Boot, Fault, Live, Static, Play };

Show        s_show = Show::Boot;
bool        s_held;
uint32_t    s_reqSeq;
uint32_t    s_drawnAt;
Home::View  s_view, s_shown;
const char *s_screen = "boot";
uint16_t    s_shotY;          /* first row of the next shot band; 0 = no shot sequence running */
uint32_t    s_shotAt;
char        s_names[128];     /* screen names for 'lcd list' */

/* ---- scenes: the whole screen, drawn again for every band ---- */

void sceneGround(Gfx &g, const void *) { g.clear(Ui::kGround); }
void sceneFault(Gfx &g, const void *) { g.clear(CFG_LCD_FAULT_RGB565); }   /* no font in flash: a plain colour */
void sceneHome(Gfx &g, const void *v) { Home::draw(g, *static_cast<const Home::View *>(v)); }
void sceneTest(Gfx &g, const void *s) { static_cast<const TestScreens::Screen *>(s)->draw(g); }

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

/* Four digits: "0.123", "12.34", "456.7" uA, "4.567" mA, "45.67" mA, "456.7" mA, "1.234" A */
void measured(char *v, char *u, size_t un, uint32_t ua, uint32_t nano)
{
    if (ua >= 1000000u) {
        fixed(v, ua / 1000u, 3);
        copy(u, un, "A");
    } else if (ua >= 1000u) {
        const uint8_t dec = ua >= 100000u ? 1u : ua >= 10000u ? 2u : 3u;
        fixed(v, dec == 1u ? ua / 100u : dec == 2u ? ua / 10u : ua, dec);
        copy(u, un, "mA");
    } else {
        const uint32_t na  = ua * 1000u + nano;
        const uint8_t  dec = ua >= 100u ? 1u : ua >= 10u ? 2u : 3u;
        fixed(v, dec == 1u ? na / 100u : dec == 2u ? na / 10u : na, dec);
        copy(u, un, "\xC2\xB5" "A");
    }
}

struct Live {
    uint32_t flags, out_mv, out_ua, out_frac, set_mv, lim_ma, faults;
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
    l.out_ua     = s.out_ua;
    l.out_frac   = s.out_frac;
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
                        l.out_ua / 1000u + CFG_ILIM_TRIP_MARGIN_MA >= l.lim_ma;
        copy(v.mode, sizeof(v.mode), (l.flags & Mbox::kPwrLim) != 0u ? "CP" : (cc ? "CC" : "CV"));
    }
    v.pills[0] = l.faults != 0u ? "FAULT" : nullptr;
    if (l.flags & Mbox::kOutValid) {
        fixed(v.v, l.out_mv, 3);
    } else {
        copy(v.v, sizeof(v.v), "-.---");
    }
    fixed(v.vset, l.set_mv, 3);
    if (l.flags & Mbox::kCurValid) {
        measured(v.i, v.iUnit, sizeof(v.iUnit), l.out_ua, l.out_frac);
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
        const uint32_t uw = l.out_mv * (l.out_ua / 1000u) + l.out_mv * (l.out_ua % 1000u) / 1000u;   /* uW, 32 bits */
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

void showLive()
{
    s_show    = Show::Live;
    s_drawnAt = millis() - CFG_LCD_FRAME_MS;
    Live l;
    if (!readLive(l)) {
        memset(&l, 0, sizeof(l));
    }
    viewFrom(l, s_view);
    s_shown = s_view;
    Frame::animate(false);
    Frame::show(sceneHome, &s_shown);
}

/* After a clip: the home screen, or the fault colour when there are no fonts. */
void showHome()
{
    if (SdFonts::status() == FontPack::Status::Ok) {
        showLive();
        publishScreen("home");
        return;
    }
    Frame::show(sceneFault, nullptr);
    s_show = Show::Fault;
    publishScreen("fault");
}

/* Shot band: V5F sends what fb_addr / fb_bytes / fb_w / fb_h say when it gets the ack (v5f/DisplayLink). */
void publishShot(const uint8_t *p, uint16_t rows, uint32_t bytes)
{
    SharedDisp &d = g_mailbox.disp;
    d.fb_addr  = (uint32_t)(uintptr_t)p;
    d.fb_bytes = bytes;
    d.fb_w     = kW;
    d.fb_h     = rows;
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
        } else if (s_held || s_shotY != 0u) {
            ack = Mbox::kAckBusy;
        } else if (strcmp(s->name, "home") == 0) {
            Play::stop();
            showLive();
            publishScreen(s->name);
        } else {
            Play::stop();
            Frame::show(sceneTest, s);
            Frame::animate(s->animated);
            if (s->animated) {
                Frame::clearStats();
            }
            s_show = Show::Static;
            publishScreen(s->name);
        }
        break;
    }
    case Mbox::kReqPlay:
        if (s_held || s_shotY != 0u || !SdFonts::finished() || SdFile::held()) {
            ack = Mbox::kAckBusy;
        } else {
            Frame::animate(false);
            Play::start(name, arg != 0u, micros);
            s_show = Show::Play;
            publishScreen("clip");
        }
        break;
#if PA_TEST_SCREENS
    case Mbox::kReqSdTest:
        ack = SdFonts::finished() && !SdFile::held() && SdTest::start() ? Mbox::kAckOk : Mbox::kAckBusy;
        break;
#endif
    case Mbox::kReqFile:
        if (arg == 0u) {
            SdFile::release();
        } else if (!SdFile::start(name, CFG_PANEL_IMG_MAX)) {
            ack = Mbox::kAckBusy;
        }
        break;
    case Mbox::kReqInit:
        if (s_show == Show::Play || Frame::busy() || LcdBus::busy() || s_held) {
            ack = Mbox::kAckBusy;
        } else {
            Ili9488::begin(kCfg, millis());
            Frame::dirtyAll();
        }
        break;
    case Mbox::kReqBl:
        ack = (!Frame::busy() && !Play::busy() && Ili9488::brightness(arg)) ? Mbox::kAckOk : Mbox::kAckNoPanel;
        break;
    case Mbox::kReqHold:
        /* 'shot': one band of rows per request, the next band at the next request; the screen stays frozen until
         * the last band or CFG_SHOT_SEQ_MS without a request (tools/shot_rx.py asks for every band). */
        if (arg != 0u) {
            uint16_t       rows  = 0;
            uint32_t       bytes = 0;
            const uint8_t *p     = Frame::busy() || s_show == Show::Play ? nullptr : Frame::shot(s_shotY, rows, bytes);
            if (p == nullptr) {
                ack = Mbox::kAckBusy;   /* V5F asks again: a frame is going out */
            } else {
                publishShot(p, rows, bytes);
                s_held = true;
            }
        } else if (s_held) {
            s_held   = false;
            s_shotY  = (uint16_t)(s_shotY + g_mailbox.disp.fb_h);
            s_shotY  = s_shotY >= kH ? 0u : s_shotY;
            s_shotAt = millis();
        }
        g_mailbox.disp.held = s_held ? 1u : 0u;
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
    showHome();   /* no fonts: V5F logs why */
}

/* A clip owns the panel once the frame before it is out. It ends by itself only on an error. */
void play()
{
    if (Frame::busy()) {
        Frame::task();
        return;
    }
    Play::task();
    if (!Play::active()) {
        showHome();
    }
}

/* The live home screen: every CFG_LCD_FRAME_MS, only the parts whose text changed go out. */
void live()
{
    if (s_show != Show::Live || s_held || s_shotY != 0u || Frame::busy()) {
        return;   /* s_shown is the scene's data: never changed while a frame or a shot draws it */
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
    Frame::Rect r[Home::kParts];
    const uint8_t n = Home::changed(s_shown, s_view, r);
    if (n == 0u) {
        return;
    }
    s_shown = s_view;
    for (uint8_t i = 0; i < n; i++) {
        Frame::dirty(r[i]);
    }
}

void publishStatic()
{
    SharedDisp &d = g_mailbox.disp;
    publishShot(reinterpret_cast<const uint8_t *>(s_band), Frame::shotRows(), (uint32_t)kW * Frame::shotRows() * 2u);
    d.v3f_hz  = SystemCoreClock;
    uint8_t o = 0;
    for (uint8_t i = 0; i < TestScreens::kCount; i++) {
        const char *n = TestScreens::kScreens[i].name;
        const size_t len = strlen(n);
        if (o + len + 2u > sizeof(s_names)) {
            break;
        }
        if (o != 0u) {
            s_names[o++] = ' ';
        }
        for (size_t k = 0; k < len; k++) {
            s_names[o++] = n[k];
        }
    }
    s_names[o] = '\0';
    mboxFence();
    d.screens = (uint32_t)(uintptr_t)s_names;
}

}  // namespace

namespace Panel {

void pinsBeforeWake()
{
    Frame::begin(s_band, sizeof(s_band) / 2u, kW, kH, CFG_LCD_ROTATION, CFG_LCD_SCAN_ORDER != 0u, micros);
    Frame::show(sceneGround, nullptr);   /* the boot frame goes out once the panel is up */
    LcdBus::begin();   /* FSMC, DMA2 ch1 interrupt, TE line, OE_BUF: shared RCC/GPIO/AFIO/EXTI writes */
}

void start()
{
    publishStatic();
    publishScreen(s_screen);
    Ili9488::begin(kCfg, millis());
}

void task()
{
    const uint32_t now = millis();
    Ili9488::task(now);
    request();
    if (s_shotY != 0u && !s_held && now - s_shotAt > CFG_SHOT_SEQ_MS) {
        s_shotY = 0u;   /* shot sequence abandoned: the screen runs again */
    }
    fonts();
    live();
    if (s_show == Show::Play) {
        play();
    } else if (!s_held) {
        Frame::task();   /* the band memory is the shot's while V5F sends it */
    }
    SharedDisp &d = g_mailbox.disp;
    d.panel       = (uint8_t)Ili9488::state();
    d.flushes     = Frame::stats().frames;
    d.live        = s_show == Show::Live ? 1u : 0u;
    const Play::Stats &p = Play::stats();
    d.play        = (uint8_t)Play::state();
    d.sd_mhz      = SdCard::mhz();
    d.play_fps100 = p.fps100;
    d.play_frames = p.frames;
    d.play_late   = (uint16_t)p.late;
    d.play_torn   = (uint16_t)p.torn;
}

}  // namespace Panel

#endif  /* CH32H417 && Core_V3F */
