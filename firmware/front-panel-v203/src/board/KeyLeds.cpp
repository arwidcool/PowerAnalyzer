#include "board/KeyLeds.h"

#include <stdlib.h>
#include <string.h>

#include "board_config.h"
#include "pa_cold.h"
#include "system/Debug.h"
#include "system/Arduino_v203.h"
#include "system/Fmt.h"
#include "system/Hal.h"

#include "board/Clock.h"

namespace {

constexpr uint8_t  kBits     = 24u;                               /* GRB, MSB first (SK6812) */
constexpr uint16_t kKeyBytes = KeyLeds::kCount * kBits + 2u;      /* + two 0 periods: line low at the end */
/* POWER LED: one 0 slot first, then the 24 bits, then two 0 periods. DMA ch6 finishes long before the key frame, and
 * the CC3 compares that follow leave one TIM1_CH3 request pending into the next frame; the moment ch6 is enabled it
 * takes one value. Without the lead slot that value was bit 0 (G7), so the LED got 23 bits: colours shifted one bit
 * and blue never latched (12-21, pin read back by `ledprobe`). A 0 slot is no pulse: the line stays low. */
constexpr uint16_t kPwrBytes = 1u + kBits + 2u;

struct Led {
    uint32_t       rgb;
    KeyLeds::Mode  mode;
};

uint8_t           s_keyBits[kKeyBytes];
uint8_t           s_pwrBits[kPwrBytes];
Led               s_led[KeyLeds::kCount];
Led               s_pwr;
volatile bool     s_dirty, s_ready, s_dark;
volatile uint8_t  s_bright = CFG_LED_BRIGHT_DEFAULT;
volatile uint8_t  s_rest   = CFG_LED_GLOW;
volatile uint8_t  s_pwrBright = CFG_PWR_LED_BRIGHT;   /* POWER LED level after the colour curve; `led plevel` */
volatile int16_t  s_walk   = -1;   /* LED index lit by `led walk`, -1 = off */
uint32_t          s_lastMs, s_walkMs;
volatile KeyLeds::Show s_show;                /* Pressed after every reset */
volatile uint32_t s_down;                     /* bit i: the key of light i is down */
volatile uint32_t s_touchLit;                 /* bit i: light i is on for a contact */
uint32_t          s_touchAt[KeyLeds::kCount]; /* the last contact */
uint8_t           s_t0, s_t1;      /* compare counts for a 0 and a 1 */
uint32_t          s_hz;            /* the clock they are for */
uint32_t          s_lastSum;       /* channel sum of the last frame, after the cap */

/* `led log`: the last frames that something asked for, with what asked and which LEDs they light (FP.54: rows of keys
 * dark, cause open). A LED dark on the panel but lit in the newest entry lost its colour after the frame. */
enum Why : uint8_t { WhyBoot = 1, WhySet = 2, WhyAll = 4, WhyBright = 8, WhyTheme = 16, WhyDark = 32, WhyClock = 64, WhyWalk = 128 };
struct FrameRec {
    uint32_t ms, lit;   /* bit i: LED i not black */
    uint8_t  why, bright;
};
constexpr uint8_t kRecs = 8u;
FrameRec          s_rec[kRecs];
uint32_t          s_recN, s_animN;   /* frames asked for, frames of an animation (not in the log) */
volatile uint8_t  s_why;
uint32_t          s_lit;

void ask(uint8_t why)   /* a frame, and what for; the scan interrupt takes both */
{
    const uint32_t m = Hal::irqDisable();
    s_why            = (uint8_t)(s_why | why);
    s_dirty          = true;
    Hal::irqRestore(m);
}

/* ---- Themes and effects. A theme is a colour pair, an effect and a period; it shows on every key LED whose own
 * mode is Off, so per-LED states from the H417 still win. Rendered once per frame in the scan interrupt.
 * Since 12-28 a key shows only the theme's colour while it is down; the effects run with `keylight 2`. ---- */
enum Fx : uint8_t { FxNone = 0, FxSolid, FxBreathe, FxWave, FxRainbow, FxComet, FxTwinkle, FxDrift, FxCount };
PA_COLD_DATA const char *const kFxNames[FxCount] = {"none", "solid", "breathe", "wave", "rainbow", "comet", "twinkle",
                                                    "drift"};
struct Theme {
    const char *name;
    Fx          fx;
    uint32_t    a, b;       /* 0xRRGGBB: main colour, second colour */
    uint16_t    periodMs;   /* one cycle */
};
PA_COLD_DATA const Theme kThemes[] = {
    {"brand", FxSolid, CFG_LED_BRAND_RGB, 0x000000u, 1000u},   /* the default (owner 12-20) */
    {"glow", FxBreathe, CFG_LED_BRAND_RGB, 0x000000u, 4000u},
    {"off", FxNone, 0x000000u, 0x000000u, 1000u},      {"lab", FxSolid, 0xFFFFFFu, 0x000000u, 1000u},
    {"pulse", FxBreathe, 0x00A0FFu, 0x000000u, 3000u}, {"ocean", FxWave, 0x0030FFu, 0x00FFB0u, 4000u},
    {"rainbow", FxRainbow, 0, 0, 6000u},               {"scanner", FxComet, 0xFF0000u, 0x200000u, 1600u},
    {"ember", FxTwinkle, 0xFF7000u, 0x801000u, 1200u}, {"aurora", FxDrift, 0x00FF60u, 0x7000FFu, 7000u},
    {"sunset", FxWave, 0xFF2000u, 0xC000FFu, 5000u},   {"ice", FxTwinkle, 0xFFFFFFu, 0x0040A0u, 900u},
};
constexpr uint8_t kThemeCount = sizeof(kThemes) / sizeof(kThemes[0]);

Theme    s_theme;                /* the active one, a copy: custom `fx` values live here too */
uint8_t  s_spark[KeyLeds::kCount];
uint32_t s_rng = 0x2545F491u;
uint32_t s_buildUs;               /* last frame's render time */

/* 0..255 sine over one turn (0..255), from a quarter table. */
uint8_t sin8(uint8_t x)
{
    static const uint8_t q[65] = {128, 131, 134, 137, 140, 143, 146, 149, 152, 155, 158, 162, 165, 167, 170, 173, 176,
                                  179, 182, 185, 188, 190, 193, 196, 198, 201, 203, 206, 208, 211, 213, 215, 218, 220,
                                  222, 224, 226, 228, 230, 232, 234, 235, 237, 238, 240, 241, 243, 244, 245, 246, 248,
                                  249, 250, 250, 251, 252, 253, 253, 254, 254, 254, 255, 255, 255, 255};
    const uint8_t i = x & 63u;
    switch (x >> 6) {
        case 0: return q[i];
        case 1: return q[64u - i];
        case 2: return (uint8_t)(255u - q[i]);
        default: return (uint8_t)(255u - q[64u - i]);
    }
}

uint32_t mix(uint32_t a, uint32_t b, uint32_t f)   /* f 0..256: a to b */
{
    uint32_t out = 0u;
    for (uint8_t s = 0u; s < 24u; s += 8u) {
        const uint32_t ca = (a >> s) & 0xFFu, cb = (b >> s) & 0xFFu;
        out |= ((ca * (256u - f) + cb * f) >> 8) << s;
    }
    return out;
}

uint32_t scale(uint32_t rgb, uint32_t k)   /* k 0..256 */
{
    return mix(0u, rgb, k);
}

uint32_t hue(uint8_t h)   /* full saturation and value, 0xRRGGBB */
{
    const uint32_t r = h % 43u * 6u, up = r > 255u ? 255u : r, dn = 255u - up;
    switch (h / 43u) {
        case 0: return 0xFF0000u | up << 8;
        case 1: return dn << 16 | 0x00FF00u;
        case 2: return 0x00FF00u | up;
        case 3: return dn << 8 | 0x0000FFu;
        case 4: return up << 16 | 0x0000FFu;
        default: return 0xFF0000u | dn;
    }
}

/* Phase 0..255 of the active theme at time ms. */
uint8_t phase(uint32_t ms) { return (uint8_t)((ms % s_theme.periodMs) * 256u / s_theme.periodMs); }

/* Twinkle: called once per frame. Each lit spark fades; on average one new spark per period/24. */
void twinkleStep()
{
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        s_spark[i] = (uint8_t)(s_spark[i] * CFG_LED_FX_TWINKLE_DECAY >> 8);
    }
    s_rng = s_rng * 1664525u + 1013904223u;
    const uint32_t chance = (uint32_t)CFG_LED_ANIM_MS * KeyLeds::kCount * 65536u / s_theme.periodMs;
    if ((s_rng >> 16) < chance) {
        s_spark[(s_rng >> 8) % KeyLeds::kCount] = 255u;
    }
}

/* The theme colour of key LED i at time ms (brightness and the current cap come after). */
uint32_t themeColour(uint8_t i, uint32_t ms)
{
    const uint8_t  ph   = phase(ms);
    const uint32_t step = 256u / CFG_LED_FX_WAVE_LEDS;
    switch (s_theme.fx) {
        case FxSolid: return s_theme.a;
        case FxBreathe:
            return scale(s_theme.a, CFG_LED_FX_FLOOR + (256u - CFG_LED_FX_FLOOR) * sin8(ph) / 255u);
        case FxWave: return mix(s_theme.a, s_theme.b, sin8((uint8_t)(ph + i * step)) + 1u);
        case FxRainbow: return hue((uint8_t)(ph + i * (256u / KeyLeds::kCount)));
        case FxComet: {
            const uint32_t head = (uint32_t)ph * KeyLeds::kCount / 256u;
            const uint32_t back = (head + KeyLeds::kCount - i) % KeyLeds::kCount;   /* LEDs behind the head */
            if (back < CFG_LED_FX_TAIL) {
                return scale(s_theme.a, 256u - back * 256u / CFG_LED_FX_TAIL);
            }
            return scale(s_theme.b, 256u >> CFG_LED_FX_BG_SHIFT);
        }
        case FxTwinkle: return mix(scale(s_theme.b, 256u >> CFG_LED_FX_BG_SHIFT), s_theme.a, s_spark[i] + 1u);
        case FxDrift: {
            const uint8_t slow = (uint8_t)(ph + i * 11u), fast = (uint8_t)(2u * ph - i * 17u);
            return scale(mix(s_theme.a, s_theme.b, sin8(slow) + 1u),
                         CFG_LED_FX_FLOOR * 4u + (256u - CFG_LED_FX_FLOOR * 4u) * sin8(fast) / 255u);
        }
        default: return 0u;
    }
}

/* The colour of a pressed key: the theme's main one, steady. */
uint32_t pressColour(uint8_t i)
{
    return s_theme.fx == FxRainbow ? hue((uint8_t)(i * (256u / KeyLeds::kCount))) : s_theme.fx == FxNone ? 0u : s_theme.a;
}

/* Share of full (0-256) for a mode at time ms. */
uint32_t modeLevel(KeyLeds::Mode m, uint32_t ms)
{
    switch (m) {
        case KeyLeds::Steady: return 256u;
        case KeyLeds::Blink1: return (ms % 1000u) < 500u ? 256u : 0u;
        case KeyLeds::Blink4: return (ms % 250u) < 125u ? 256u : 0u;
        case KeyLeds::Pulse:
        case KeyLeds::SlowPulse: {
            const uint32_t per = m == KeyLeds::Pulse ? CFG_LED_PULSE_MS : CFG_LED_SLOW_PULSE_MS;
            const uint32_t p = ms % per, h = per / 2u;
            const uint32_t t = p < h ? p : per - p;   /* 0..h */
            return 16u + 240u * t * t / (h * h);       /* never quite dark, eased */
        }
        default: return 0u;
    }
}

bool animated()
{
    if (s_pwr.mode >= KeyLeds::Blink1 || s_walk >= 0 || (s_show == KeyLeds::All && s_theme.fx > FxSolid)) {
        return true;
    }
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        if (s_led[i].mode >= KeyLeds::Blink1) {
            return true;
        }
    }
    return false;
}

/* Channel values after mode and brightness, in g, r, b order. */
/* Gamma table: colour value (screen space) to LED drive, (i/255)^2.6, non-zero stays non-zero. Generated for
 * CFG_LED_GAMMA_X10 = 26. Without it FF6B00 shows yellow: green at 107/255 drives 42 % instead of about 11 %
 * (owner 12-20: "that's yellow, not orange"). */
static_assert(CFG_LED_GAMMA_X10 == 26u, "regenerate kGamma for the new curve");
const uint8_t kGamma[256] = {
      0,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
      1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,
      1,   1,   1,   1,   2,   2,   2,   2,   2,   2,   2,   2,   3,   3,   3,   3,
      3,   3,   4,   4,   4,   4,   5,   5,   5,   5,   5,   6,   6,   6,   6,   7,
      7,   7,   8,   8,   8,   9,   9,   9,  10,  10,  10,  11,  11,  11,  12,  12,
     13,  13,  13,  14,  14,  15,  15,  16,  16,  17,  17,  18,  18,  19,  19,  20,
     20,  21,  21,  22,  22,  23,  24,  24,  25,  25,  26,  27,  27,  28,  29,  29,
     30,  31,  31,  32,  33,  34,  34,  35,  36,  37,  38,  38,  39,  40,  41,  42,
     42,  43,  44,  45,  46,  47,  48,  49,  50,  51,  52,  53,  54,  55,  56,  57,
     58,  59,  60,  61,  62,  63,  64,  65,  66,  68,  69,  70,  71,  72,  73,  75,
     76,  77,  78,  80,  81,  82,  84,  85,  86,  88,  89,  90,  92,  93,  94,  96,
     97,  99, 100, 102, 103, 105, 106, 108, 109, 111, 112, 114, 115, 117, 119, 120,
    122, 124, 125, 127, 129, 130, 132, 134, 136, 137, 139, 141, 143, 145, 146, 148,
    150, 152, 154, 156, 158, 160, 162, 164, 166, 168, 170, 172, 174, 176, 178, 180,
    182, 184, 186, 188, 191, 193, 195, 197, 199, 202, 204, 206, 209, 211, 213, 215,
    218, 220, 223, 225, 227, 230, 232, 235, 237, 240, 242, 245, 247, 250, 252, 255,
};

void channels(const Led &l, uint32_t ms, uint32_t out[3], uint32_t bright)
{
    const uint32_t k = modeLevel(l.mode, ms) * bright;   /* 0..65536 */
    out[0]           = kGamma[(l.rgb >> 8) & 0xFFu] * k >> 16;
    out[1]           = kGamma[(l.rgb >> 16) & 0xFFu] * k >> 16;
    out[2]           = kGamma[l.rgb & 0xFFu] * k >> 16;
}

void encode(uint8_t *dst, const uint32_t ch[3], uint32_t scale)   /* scale 0-256 */
{
    for (uint8_t c = 0u; c < 3u; c++) {
        const uint32_t v = ch[c] * scale >> 8;
        for (int8_t b = 7; b >= 0; b--) {
            *dst++ = (v >> b) & 1u ? s_t1 : s_t0;
        }
    }
}

void build(uint32_t ms)
{
    const uint32_t t0 = micros();
    uint32_t ch[KeyLeds::kCount][3];
    uint32_t sum = 0u;
    if (s_theme.fx == FxTwinkle) {
        twinkleStep();
    }
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        Led      l     = s_led[i];
        uint32_t level = s_bright;
        if (s_walk >= 0) {
            l = Led{i == (uint8_t)s_walk ? 0xFFFFFFu : 0u, KeyLeds::Steady};
        } else if (s_show == KeyLeds::Contact) {
            l = Led{(s_touchLit >> i) & 1u ? CFG_LED_BRAND_RGB : 0u, KeyLeds::Steady};
        } else if (s_show == KeyLeds::Pressed && ((s_down >> i) & 1u) != 0u) {
            l = Led{pressColour(i), KeyLeds::Steady};
        } else if (s_dark) {
            l.mode = KeyLeds::Off;
        } else if (s_show == KeyLeds::Pressed && l.mode == KeyLeds::Off) {
            l     = Led{pressColour(i), KeyLeds::Steady};
            level = s_rest;
        } else if (s_show == KeyLeds::All && l.mode == KeyLeds::Off && s_theme.fx != FxNone) {
            l = Led{themeColour(i, ms), KeyLeds::Steady};
        }
        channels(l, ms, ch[i], level);
        sum += ch[i][0] + ch[i][1] + ch[i][2];
    }
    /* Chain current cap: every channel step costs CFG_LED_MA_PER_CH / 255 mA [I: SK6812 datasheet class value]. */
    const uint32_t maxSum = CFG_LED_CHAIN_MA * 255u / CFG_LED_MA_PER_CH;
    const uint32_t scale  = sum > maxSum ? maxSum * 256u / sum : 256u;
    s_lastSum             = sum * scale >> 8;
    s_lit                 = 0u;
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        encode(&s_keyBits[i * kBits], ch[i], scale);
        if (((ch[i][0] * scale | ch[i][1] * scale | ch[i][2] * scale) >> 8) != 0u) {
            s_lit |= 1u << i;
        }
    }
    uint32_t pc[3];
    channels(s_pwr, ms, pc, s_pwrBright);   /* its own level, once: not the key brightness */
    encode(&s_pwrBits[1], pc, 256u);   /* [0] stays 0: the lead slot */
    s_buildUs = micros() - t0;
}

uint32_t parseColour(const char *s, bool &ok)
{
    struct Named { const char *n; uint32_t rgb; };
    static const Named kNamed[] = {
        {"off", 0x000000u}, {"red", 0xFF0000u},  {"green", 0x00FF00u},   {"blue", 0x0000FFu},  {"yellow", 0xFFB000u},
        {"cyan", 0x00FFFFu}, {"magenta", 0xFF00FFu}, {"white", 0xFFFFFFu}, {"orange", 0xFF6B00u},
    };
    ok = true;
    for (const Named &c : kNamed) {
        if (strcmp(s, c.n) == 0) {
            return c.rgb;
        }
    }
    char *end;
    const unsigned long v = strtoul(s, &end, 16);
    ok = *end == '\0' && end != s && v <= 0xFFFFFFu;
    return (uint32_t)v;
}

KeyLeds::Mode parseMode(const char *s)
{
    if (strcmp(s, "blink") == 0) return KeyLeds::Blink1;
    if (strcmp(s, "fast") == 0) return KeyLeds::Blink4;
    if (strcmp(s, "pulse") == 0) return KeyLeds::Pulse;
    if (strcmp(s, "slow") == 0) return KeyLeds::SlowPulse;
    return KeyLeds::Steady;
}

}  // namespace

PA_COLD void KeyLeds::retune()
{
    const uint32_t m  = Hal::irqDisable();
    const uint32_t hz = Clock::hclkHz();   /* TIM1 counts at HCLK (APB2 /1) */
    s_t0              = (uint8_t)((hz / 1000000u) * CFG_LED_T0H_NS / 1000u);
    s_t1              = (uint8_t)((hz / 1000000u) * CFG_LED_T1H_NS / 1000u);
    s_hz              = hz;
    ask(WhyClock);
    Hal::irqRestore(m);
}

PA_COLD Ladder::Status KeyLeds::begin()
{
    retune();
    memset(s_led, 0, sizeof(s_led));
    s_pwr   = Led{0u, Off};
    s_theme = kThemes[0];   /* brand orange */
    ask(WhyBoot);   /* first frame: every LED dark, whatever they held */
    s_ready = true;
    return Ladder::OK;
}

PA_COLD Ladder::Status KeyLeds::verify(char *detail, size_t n)
{
    const uint32_t bitNs = 1000000000u / CFG_LED_BIT_HZ;
    if (s_t0 == 0u || s_t1 <= s_t0) {
        Fmt::format(detail, n, "bit counts T0 %u T1 %u", (unsigned)s_t0, (unsigned)s_t1);
        return Ladder::FAIL;
    }
    Fmt::format(detail, n, "24 + 1 SK6812 on TIM1, %lu ns bits, T0 %u T1 %u", (unsigned long)bitNs, (unsigned)s_t0,
                (unsigned)s_t1);
    return Ladder::OK;
}

void KeyLeds::set(uint8_t index, uint32_t rgb, Mode mode)
{
    if (index == kPower) {
        s_pwr = Led{rgb, rgb ? mode : Off};
    } else if (index < kCount) {
        s_led[index] = Led{rgb, rgb ? mode : Off};
    }
    ask(WhySet);
}

void KeyLeds::setAll(uint32_t rgb, Mode mode)
{
    for (uint8_t i = 0u; i < kCount; i++) {
        s_led[i] = Led{rgb, rgb ? mode : Off};
    }
    ask(WhyAll);
}

void KeyLeds::brightness(uint8_t level)
{
    s_bright = level;
    ask(WhyBright);
}

void KeyLeds::rest(uint8_t level)
{
    s_rest = level;
    ask(WhyBright);
}

bool KeyLeds::theme(uint8_t id)
{
    if (id >= kThemeCount) {
        return false;
    }
    const uint32_t m = Hal::irqDisable();   /* the scan interrupt renders from s_theme */
    s_theme          = kThemes[id];
    ask(WhyTheme);
    Hal::irqRestore(m);
    return true;
}

bool KeyLeds::custom(uint8_t fx, uint32_t a, uint32_t b, uint16_t periodMs)
{
    if (fx >= FxCount || periodMs < CFG_LED_FX_MIN_MS || periodMs > CFG_LED_FX_MAX_MS) {
        return false;
    }
    const uint32_t m = Hal::irqDisable();
    s_theme          = Theme{"custom", (Fx)fx, a & 0xFFFFFFu, b & 0xFFFFFFu, periodMs};
    ask(WhyTheme);
    Hal::irqRestore(m);
    return true;
}

void KeyLeds::dark(bool on)
{
    s_dark = on;
    ask(WhyDark);
}

void KeyLeds::show(Show what)
{
    s_show = what;
    ask(WhyTheme);
}

KeyLeds::Show KeyLeds::shows() { return s_show; }

void KeyLeds::pressed(uint32_t lights)
{
    if (lights != s_down) {
        s_down  = lights;
        s_dirty = s_dirty || s_show == Pressed;   /* this tick sends it */
    }
}

bool KeyLeds::touch(uint8_t index, uint32_t ms)
{
    if (s_show != Contact || index >= kCount) {
        return false;
    }
    s_touchAt[index] = ms;
    if ((s_touchLit >> index) & 1u) {
        return false;
    }
    s_touchLit |= 1u << index;
    s_dirty = true;   /* the next tick sends it */
    return true;
}

bool KeyLeds::frameDue(uint32_t ms, const uint8_t *&keys, uint16_t &nKeys, const uint8_t *&pwr, uint16_t &nPwr)
{
    if (!s_ready || s_hz != Clock::hclkHz()) {   /* clock changed: no frame with the old bit times */
        return false;
    }
    if (s_walk >= 0 && ms - s_walkMs >= CFG_LED_WALK_MS) {
        s_walkMs = ms;
        s_walk   = (int16_t)((s_walk + 1) % kCount);
        ask(WhyWalk);
    }
    if (s_touchLit != 0u) {
        for (uint8_t i = 0u; i < kCount; i++) {
            if (((s_touchLit >> i) & 1u) != 0u && ms - s_touchAt[i] >= CFG_LED_TOUCH_MS) {
                s_touchLit &= ~(1u << i);
                s_dirty = true;
            }
        }
    }
    if (!s_dirty && ms - s_lastMs < (animated() ? CFG_LED_ANIM_MS : CFG_LED_REFRESH_MS)) {
        return false;
    }
    const uint8_t why = s_why;
    s_why    = 0u;
    s_dirty  = false;
    s_lastMs = ms;
    build(ms);
    if (why != 0u) {
        s_rec[s_recN % kRecs] = FrameRec{ms, s_lit, why, s_bright};
        s_recN++;
    } else {
        s_animN++;
    }
    keys  = s_keyBits;
    nKeys = kKeyBytes;
    pwr   = s_pwrBits;
    nPwr  = kPwrBytes;
    return true;
}

/* led                         state
 * led <i|all|pwr> <colour> [blink|fast|pulse]     colour: a name or RRGGBB hex
 * led bright <0-255>   led walk   led stop
 * led log                     the last frames asked for: when, why, LEDs lit */
PA_COLD static void cmdLed(uint8_t argc, char **argv)
{
    if (argc >= 2u && strcmp(argv[1], "walk") == 0) {
        s_walkMs = 0u;
        s_walk   = (int16_t)(KeyLeds::kCount - 1u);   /* the next step shows index 0 */
        ask(WhyWalk);
        Debug::printf("  walking: index 0..23 lit white in turn, %u ms each; 'led stop' ends it\r\n",
                      (unsigned)CFG_LED_WALK_MS);
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "log") == 0) {   /* reads only: sends no frame, the LEDs stay as they are */
        Debug::printf("  now %lu ms  frames asked for %lu, animation %lu\r\n"
                      "  why: 01 boot 02 one LED 04 all 08 brightness 10 theme 20 dark 40 clock 80 walk\r\n",
                      (unsigned long)millis(), (unsigned long)s_recN, (unsigned long)s_animN);
        for (uint32_t k = s_recN > kRecs ? s_recN - kRecs : 0u; k < s_recN; k++) {
            const FrameRec f = s_rec[k % kRecs];
            Debug::printf("  #%lu  %lu ms  why %02x  bright %u  lit %06lx\r\n", (unsigned long)(k + 1u), (unsigned long)f.ms,
                          (unsigned)f.why, (unsigned)f.bright, (unsigned long)f.lit);
        }
        return;
    }
    if (argc >= 2u && strcmp(argv[1], "stop") == 0) {
        s_walk = -1;
        KeyLeds::setAll(0u, KeyLeds::Off);
        return;
    }
    if (argc >= 3u && strcmp(argv[1], "dark") == 0) {
        KeyLeds::dark(argv[2][0] == '1');
        return;
    }
    if (argc >= 3u && strcmp(argv[1], "plevel") == 0) {   /* POWER LED level 1-255, RAM only (bench tuning) */
        const uint32_t v = strtoul(argv[2], nullptr, 10);
        if (v < 1u || v > 255u) {
            Debug::printf("  led plevel <1-255>\r\n");
            return;
        }
        s_pwrBright = (uint8_t)v;
        ask(WhySet);
        return;
    }
    if (argc >= 3u && strcmp(argv[1], "bright") == 0) {
        KeyLeds::brightness((uint8_t)strtoul(argv[2], nullptr, 10));
        return;
    }
    if (argc >= 3u) {
        bool           ok;
        const uint32_t rgb  = parseColour(argv[2], ok);
        const auto     mode = argc >= 4u ? parseMode(argv[3]) : KeyLeds::Steady;
        if (!ok) {
            Debug::printf("  colour: off red green blue yellow cyan magenta white orange, or RRGGBB\r\n");
            return;
        }
        if (strcmp(argv[1], "all") == 0) {
            KeyLeds::setAll(rgb, mode);
        } else if (strcmp(argv[1], "pwr") == 0) {
            KeyLeds::set(KeyLeds::kPower, rgb, mode);
        } else {
            const long i = strtol(argv[1], nullptr, 10);
            if (i < 0 || i >= (long)KeyLeds::kCount) {
                Debug::printf("  index 0-23, all or pwr\r\n");
                return;
            }
            KeyLeds::set((uint8_t)i, rgb, mode);
        }
        return;
    }
    Debug::printf("  brightness %u  dark %s  walk %d  last sum %lu of %lu  T0 %u T1 %u\r\n", (unsigned)s_bright,
                  s_dark ? "yes" : "no", (int)s_walk, (unsigned long)s_lastSum,
                  (unsigned long)(CFG_LED_CHAIN_MA * 255u / CFG_LED_MA_PER_CH), (unsigned)s_t0, (unsigned)s_t1);
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        Debug::printf("  %2u %06lx m%u%s", (unsigned)i, (unsigned long)s_led[i].rgb, (unsigned)s_led[i].mode,
                      (i % 6u) == 5u ? "\r\n" : "");
    }
    Debug::printf("  pwr %06lx m%u  level %u\r\n", (unsigned long)s_pwr.rgb, (unsigned)s_pwr.mode, (unsigned)s_pwrBright);
}

PA_COLD static bool parseRgb(const char *s, uint32_t &rgb)
{
    bool ok;
    rgb = parseColour(s, ok);
    return ok;
}

/* theme              list, and the active one
 * theme <name>       pick one */
PA_COLD static void cmdTheme(uint8_t argc, char **argv)
{
    if (argc >= 2u) {
        for (const Theme &t : kThemes) {
            if (strcmp(argv[1], t.name) == 0) {
                const uint32_t m = Hal::irqDisable();   /* the scan interrupt renders from s_theme */
                s_theme          = t;
                ask(WhyTheme);
                Hal::irqRestore(m);
                return;
            }
        }
        Debug::printf("  no theme '%s'\r\n", argv[1]);
    }
    Debug::printf("  active: %s  %s  %06lx %06lx  %u ms  render %lu us\r\n ", s_theme.name, kFxNames[s_theme.fx],
                  (unsigned long)s_theme.a, (unsigned long)s_theme.b, (unsigned)s_theme.periodMs,
                  (unsigned long)s_buildUs);
    for (const Theme &t : kThemes) {
        Debug::printf(" %s", t.name);
    }
    Debug::printf("\r\n");
}

/* fx <effect> [colour A] [colour B] [period ms]    a custom theme */
PA_COLD static void cmdFx(uint8_t argc, char **argv)
{
    uint8_t f = 0u;
    while (argc >= 2u && f < FxCount && strcmp(argv[1], kFxNames[f]) != 0) {
        f++;
    }
    if (argc < 2u || f >= FxCount) {
        Debug::printf("  fx <none|solid|breathe|wave|rainbow|comet|twinkle|drift> [A] [B] [ms]\r\n");
        return;
    }
    Theme t = s_theme;
    t.name  = "custom";
    t.fx    = (Fx)f;
    if ((argc >= 3u && !parseRgb(argv[2], t.a)) || (argc >= 4u && !parseRgb(argv[3], t.b))) {
        Debug::printf("  colour: a name or RRGGBB\r\n");
        return;
    }
    if (argc >= 5u) {
        const unsigned long ms = strtoul(argv[4], nullptr, 10);
        if (ms < CFG_LED_FX_MIN_MS || ms > CFG_LED_FX_MAX_MS) {
            Debug::printf("  period %u-%u ms\r\n", (unsigned)CFG_LED_FX_MIN_MS, (unsigned)CFG_LED_FX_MAX_MS);
            return;
        }
        t.periodMs = (uint16_t)ms;
    }
    const uint32_t m = Hal::irqDisable();
    s_theme          = t;
    ask(WhyTheme);
    Hal::irqRestore(m);
}

PA_COLD_DATA const Console::Cmd KeyLeds::cmds[] = {
    {"led", "LEDs: led <i|all|pwr> <colour> [blink|fast|pulse], led bright <n>, led dark 0|1, led walk|stop, led log", cmdLed},
    {"theme", "key LED theme: theme [name]", cmdTheme},
    {"fx", "custom effect: fx <effect> [A] [B] [ms]", cmdFx},
};
const uint8_t KeyLeds::kCmdCount = sizeof(KeyLeds::cmds) / sizeof(KeyLeds::cmds[0]);
