#if defined(CH32H417) && defined(Core_V3F)

#include "v3f/Panel.h"

#include <stddef.h>
#include <string.h>

#include "LcdBus.h"
#include "display/FontPack.h"
#include "display/Frame.h"
#include "display/Gfx.h"
#include "display/Ili9488.h"
#include "display/PanelScreen.h"
#include "display/TestScreens.h"
#include "display/UpdateScreen.h"
#include "display/Ui.h"
#include "shared_mailbox.hpp"
#include "shared_ui.hpp"
#include "system/Arduino_h417.h"
#include "v3f/Play.h"
#include "v3f/SdCard.h"
#include "v3f/SdFonts.h"
#include "v3f/SdFile.h"
#include "v3f/SdIo.h"
#include "v3f/SdTest.h"

#include "board_config.h"
#include "pa_cold.h"
#include "board_info.h"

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

enum class Show : uint8_t { Boot, Fault, Live, Static, Play, Update };

Show        s_show = Show::Boot;
bool        s_intro;          /* the intro is due, or running */
bool        s_held;
uint32_t    s_reqSeq;
const char *s_screen = "boot";
uint16_t    s_shotY;          /* first row of the next shot band; 0 = no shot sequence running */
uint32_t    s_shotAt;
char        s_names[128];     /* screen names for 'lcd list' */

/* ---- scenes: the whole screen, drawn again for every band ---- */

void sceneGround(Gfx &g, const void *) { g.clear(Ui::kGround); }
void sceneFault(Gfx &g, const void *) { g.clear(CFG_LCD_FAULT_RGB565); }   /* no font in flash: a plain colour */
void sceneTest(Gfx &g, const void *s) { static_cast<const TestScreens::Screen *>(s)->draw(g); }

/* ---- the front panel screens (display/PanelScreen): V5F's snapshot in, its commands out (include/shared_ui.hpp) ---- */

SharedUi s_ui;            /* V3F .bss = shared SRAM: V5F reads and writes it at disp.ui */
uint8_t  s_keyRd;         /* key events taken */
uint32_t s_uiSeq, s_uiAt; /* the snapshot taken last; the last tick */
bool     s_settings;      /* the saved settings came with it */
bool     s_introOff;
uint32_t s_vinMv;         /* the input, as V5F says */
UpdateScreen::Now s_upd, s_updNew;   /* a firmware update: drawn, and what V5F says now */
uint32_t s_fontsAt;       /* the fonts are in: the intro may wait CFG_UI_SETTINGS_MS for the settings */

void fence() { mboxFence(); }

/* V5F writes flash. This core must not fetch from it then: a fetch in the middle of a page waits for the page, the page waits for its
 * next word, and that word waits behind the fetch. Both cores stood still, three updates in a row [V] 12-28. So nothing but
 * updatePass() runs, all of it in RAM: tools/v3f_ram.py stops the build if not. */
bool flashQuiet() { return s_updNew.upd == UiShare::kUpdCopy || s_updNew.upd == UiShare::kUpdRestart || s_updNew.upd == UiShare::kUpdTrial; }

/* Seqlock read: one copy; a torn or in-progress copy is dropped and the next pass reads again. No retry. */
bool take(UiShare::State &st)
{
    const uint32_t s1 = s_ui.seq;
    if ((s1 & 1u) != 0u || s1 == s_uiSeq) {
        return false;
    }
    mboxFence();
    uint32_t                *d = reinterpret_cast<uint32_t *>(&st);
    const volatile uint32_t *s = reinterpret_cast<const volatile uint32_t *>(&s_ui.st);
    for (uint32_t i = 0; i < sizeof(st) / 4u; i++) {
        d[i] = s[i];
    }
    mboxFence();
    if (s_ui.seq != s1) {
        return false;
    }
    s_uiSeq    = s1;
    s_settings = (st.flags & UiShare::kSettings) != 0u;
    s_introOff = st.set.introOff != 0u;
    s_vinMv    = st.vinMv;
    s_updNew   = {st.upd, st.updPct};
    return true;
}
UiShare::State s_now;

/* The keys since the last pass. On the live screens they work it; during the intro any key or a turn of the knob ends it. True: one came. */
bool keys()
{
    const SharedKeys &k    = g_mailbox.keys;
    const uint8_t     wr   = k.wr;
    bool              down = false;
    if (wr == s_keyRd) {
        return false;
    }
    mboxFence();
    if ((uint8_t)(wr - s_keyRd) > 8u) {
        s_keyRd = (uint8_t)(wr - 8u);   /* more than the ring holds came at once: the oldest are gone */
    }
    for (; s_keyRd != wr; s_keyRd++) {
        const uint16_t e = k.ev[s_keyRd & 7u];
        down |= Mbox::keyKind(e) == Mbox::kKeyDown || Mbox::keyKind(e) == Mbox::kEnc;
        if (s_show == Show::Live) {
            PanelScreen::key(Mbox::keyKind(e), Mbox::keyId(e), Mbox::keyVal(e));
        }
    }
    return down;
}

/* BATT.TXT for the battery page, when the page asks: read into the ring, copied out in the same pass it is there. */
bool s_battRead;
PA_COLD void battGot()
{
    const uint8_t *d = nullptr;
    uint32_t       n = 0u;
    const uint8_t  st = SdFile::loaded(d, n);
    if (st == Mbox::kFileLoading) {
        return;
    }
    s_battRead = false;
    static_assert((int)Mbox::kFileReady == BattFile::kOk && (int)Mbox::kFileNoCard == BattFile::kNoCard && (int)Mbox::kFileNoFile == BattFile::kNoFile &&
                  (int)Mbox::kFileTooBig == BattFile::kBad && (int)Mbox::kFileReadError == BattFile::kReadError, "same order");
    PanelScreen::battFile(d, n, (BattFile::Why)st);
}

void battCard()
{
    if (s_battRead) {
        battGot();
    } else if (PanelScreen::battWant()) {
        s_battRead = SdFile::load("BATT    TXT", BattFile::kBytes);
    }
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
    s_show = Show::Live;
    (void)PanelScreen::refresh(true);
    Frame::animate(false);
    Frame::show(PanelScreen::scene, nullptr);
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

bool s_fileWait;   /* a panel file request waits for the web card operation running now */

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

    if (kind == Mbox::kReqFile && arg != 0u && SdIo::busy()) {
        s_fileWait = true;   /* a web card operation runs: the panel file is next (SdIo starts no other), no busy answer */
        return;
    }
    s_fileWait = false;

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
            s_intro = false;
            Frame::animate(false);
            Play::start(name, arg != 0u, micros);
            s_show = Show::Play;
            publishScreen("clip");
        }
        break;
    case Mbox::kReqSdTest:
        ack = SdFonts::finished() && !SdFile::held() && SdTest::start() ? Mbox::kAckOk : Mbox::kAckBusy;
        break;
    case Mbox::kReqFile:
        if (arg == 0u) {
            SdFile::release();
        } else if (!SdFile::start(name, CFG_PANEL_IMG_MAX)) {
            ack = Mbox::kAckBusy;
        }
        break;
    case Mbox::kReqInit:
        if (s_show == Show::Play || Frame::sending() || LcdBus::busy() || s_held) {
            ack = Mbox::kAckBusy;
        } else {
            Ili9488::begin(kCfg, millis());
            Frame::dirtyAll();
        }
        break;
    case Mbox::kReqBl:
        ack = (!Frame::sending() && !Play::busy() && Ili9488::brightness(arg)) ? Mbox::kAckOk : Mbox::kAckNoPanel;
        break;
    case Mbox::kReqHold:
        /* 'shot': one band of rows per request, the next band at the next request; the screen stays frozen until
         * the last band or CFG_SHOT_SEQ_MS without a request (tools/shot_rx.py asks for every band). */
        if (arg != 0u) {
            uint16_t       rows  = 0;
            uint32_t       bytes = 0;
            const uint8_t *p     = Frame::sending() || s_show == Show::Play ? nullptr : Frame::shot(s_shotY, rows, bytes);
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
    if (s_intro) {
        const uint32_t now = millis();
        s_fontsAt          = s_fontsAt != 0u ? s_fontsAt : now | 1u;
        if (!s_settings && now - s_fontsAt < CFG_UI_SETTINGS_MS) {
            return;   /* the settings say whether it plays */
        }
        if (s_introOff) {
            s_intro = false;
        } else if (s_vinMv < CFG_SUPPLY_LOW_MV && now - s_fontsAt < CFG_UI_POWER_MS) {
            return;   /* once, when it is here to stay */
        }
    }
    if (s_intro) {
        Play::start(CFG_INTRO_CLIP, false, micros);
        s_show = Show::Play;
        publishScreen("intro");
        return;
    }
    showHome();   /* no fonts: V5F logs why */
}

/* The intro ends at a key or when the output goes on. A clip owns the panel once the frame before it is out. It ends by itself when a clip played once is over, or on an error. */
void play(bool key)
{
    Play::task();
    const bool outOn = (g_mailbox.live.flags & Mbox::kCosOn) != 0u;
    if (s_intro && (outOn || key)) {
        Play::stop();   /* the output is on: its values matter more than the intro. Or somebody wants to start */
    }
    if (!Play::active()) {
        s_intro = false;
        showHome();
    }
}

/* The live screens: looked at once per panel refresh, only what changed goes out. */
void live()
{
    if (s_show != Show::Live || s_held || s_shotY != 0u || Frame::busy()) {
        return;   /* the list is the scene's data: never changed while a frame or a shot draws it */
    }
    if (Frame::next()) {
        (void)PanelScreen::refresh(false);
    }
}

/* The update screen: a new stage draws all of it, a new percent its own part. s_upd is the scene's data: not while it is drawn */
__attribute__((noinline)) void updDraw()
{
    const bool all = s_upd.upd != s_updNew.upd;
    if (Frame::busy() || s_held || s_shotY != 0u || (!all && s_upd.pct == s_updNew.pct)) {
        return;
    }
    s_upd = s_updNew;
    if (all) {
        Frame::show(UpdateScreen::scene, &s_upd);
    } else {
        Frame::dirty({60, 150, 360, 56});
    }
}

/* A firmware update has the screen from its first flash page to its end. No key, no clip. */
void updating()
{
    if (s_show != Show::Update && (s_updNew.upd == UiShare::kUpdNone || s_show == Show::Boot)) {
        return;
    }
    if (s_updNew.upd == UiShare::kUpdNone) {
        showHome();
    } else if (s_show == Show::Update) {
        updDraw();
    } else if (!Frame::busy() && !s_held && s_shotY == 0u) {
        if (s_show == Show::Play) {
            Play::stop();
        }
        s_intro = false;
        s_show  = Show::Update;
        Frame::animate(false);
        s_upd.upd = UiShare::kUpdNone;   /* all of it */
        updDraw();
        publishScreen("update");
    }
}

PA_COLD void publishStatic()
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

bool fileWaiting() { return s_fileWait; }


PA_COLD void pinsBeforeWake()
{
    Frame::begin(s_band, sizeof(s_band) / 2u, kW, kH, CFG_LCD_ROTATION, CFG_LCD_SCAN_ORDER != 0u, micros);
    Frame::show(sceneGround, nullptr);   /* the boot frame goes out once the panel is up */
    LcdBus::begin();   /* FSMC, DMA2 ch1 interrupt, TE line, OE_BUF: shared RCC/GPIO/AFIO/EXTI writes */
}

PA_COLD void start(bool intro)
{
    s_intro = intro;
    static char serial[17];   /* as *IDN?: the chip's second and first word */
    const volatile uint32_t *esig = reinterpret_cast<const volatile uint32_t *>(0x1FFFF7E8u);
    for (uint8_t i = 0; i < 16u; i++) {
        const uint32_t d = (esig[i < 8u ? 1 : 0] >> (28u - 4u * (i & 7u))) & 15u;
        serial[i]        = (char)(d < 10u ? '0' + d : 'A' + d - 10u);
    }
    PanelScreen::begin(&s_ui, fence, FW_VERSION_STR, serial);
    g_mailbox.disp.ui = (uint32_t)(uintptr_t)&s_ui;   /* before disp.magic: V5F looks at it after that */
    publishStatic();
    publishScreen(s_screen);
    Ili9488::begin(kCfg, millis());
}

/* The display while V5F writes flash: the update screen and its percent. RAM only, see flashQuiet(). */
__attribute__((noinline)) void updatePass()
{
    updDraw();
    if (!s_held) {
        Frame::task();
    }
    /* V5F prints it. Not while the fonts come in after a start, or a card request runs: that code lies in flash. The loader's trial and the
     * mark of a good start write a page so soon after it that 4 in 54 stood still in the middle of one [V] 12-28 */
    g_mailbox.disp.ram = SdFonts::finished() && !SdIo::busy() ? (uint8_t)(1u + s_upd.pct) : 0u;
}

void task()
{
    const uint32_t now = millis();
    Ili9488::task(now);
    const bool fresh = take(s_now);
    if (s_show == Show::Update && flashQuiet()) {
        updatePass();
        return;
    }
    g_mailbox.disp.ram = 0u;
    battCard();   /* before request(): a panel update would take the ring */
    request();
    if (s_shotY != 0u && !s_held && now - s_shotAt > CFG_SHOT_SEQ_MS) {
        s_shotY = 0u;   /* shot sequence abandoned: the screen runs again */
    }
    static bool keyDown;
    keyDown |= keys();   /* kept until play() has seen it: a frame may be on its way */
    if (fresh) {
        PanelScreen::update(s_now);
    }
    PanelScreen::tick(now - s_uiAt);
    s_uiAt = now;
    fonts();
    updating();
    live();
    if (s_show == Show::Play) {
        if (!Frame::sending()) {
            play(keyDown);
            keyDown = false;
        } else {
            Frame::task();
        }
    } else if (keyDown = false; !s_held) {
        Frame::task();   /* the band memory is the shot's while V5F sends it */
    }
    SharedDisp &d = g_mailbox.disp;
    d.panel       = (uint8_t)Ili9488::state();
    const auto &f = Frame::stats();
    d.flushes     = f.frames;
    d.live        = s_show == Show::Live ? 1u : 0u;
    s_ui.disp.scanUs  = f.scanUs;
    s_ui.disp.worstUs = f.worstUs;
    s_ui.disp.torn    = f.torn;
    s_ui.disp.teOdd   = f.teOdd;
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
