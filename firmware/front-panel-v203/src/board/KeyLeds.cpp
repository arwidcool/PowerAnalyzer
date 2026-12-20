#include "board/KeyLeds.h"

#include <stdlib.h>
#include <string.h>

#include "board_config.h"
#include "pa_cold.h"
#include "system/Debug.h"
#include "system/Fmt.h"

#include "board/Clock.h"

namespace {

constexpr uint8_t  kBits     = 24u;                               /* GRB, MSB first (SK6812) */
constexpr uint16_t kKeyBytes = KeyLeds::kCount * kBits + 2u;      /* + two 0 periods: line low at the end */
constexpr uint16_t kPwrBytes = kBits + 2u;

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
volatile int16_t  s_walk   = -1;   /* LED index lit by `led walk`, -1 = off */
uint32_t          s_lastMs, s_walkMs;
uint8_t           s_t0, s_t1;      /* compare counts for a 0 and a 1 */
uint32_t          s_lastSum;       /* channel sum of the last frame, after the cap */

/* Share of full (0-256) for a mode at time ms. */
uint32_t modeLevel(KeyLeds::Mode m, uint32_t ms)
{
    switch (m) {
        case KeyLeds::Steady: return 256u;
        case KeyLeds::Blink1: return (ms % 1000u) < 500u ? 256u : 0u;
        case KeyLeds::Blink4: return (ms % 250u) < 125u ? 256u : 0u;
        case KeyLeds::Pulse: {
            const uint32_t p = ms % CFG_LED_PULSE_MS, h = CFG_LED_PULSE_MS / 2u;
            const uint32_t t = p < h ? p : CFG_LED_PULSE_MS - p;   /* 0..h */
            return 16u + 240u * t * t / (h * h);                    /* never quite dark, eased */
        }
        default: return 0u;
    }
}

bool animated()
{
    if (s_pwr.mode >= KeyLeds::Blink1 || s_walk >= 0) {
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
void channels(const Led &l, uint32_t ms, uint32_t out[3])
{
    const uint32_t k = modeLevel(l.mode, ms) * s_bright;   /* 0..65536 */
    out[0]           = ((l.rgb >> 8) & 0xFFu) * k >> 16;
    out[1]           = ((l.rgb >> 16) & 0xFFu) * k >> 16;
    out[2]           = (l.rgb & 0xFFu) * k >> 16;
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
    uint32_t ch[KeyLeds::kCount][3];
    uint32_t sum = 0u;
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        Led l = s_led[i];
        if (s_walk >= 0) {
            l = Led{i == (uint8_t)s_walk ? 0xFFFFFFu : 0u, KeyLeds::Steady};
        } else if (s_dark) {
            l.mode = KeyLeds::Off;
        }
        channels(l, ms, ch[i]);
        sum += ch[i][0] + ch[i][1] + ch[i][2];
    }
    /* Chain current cap: every channel step costs CFG_LED_MA_PER_CH / 255 mA [I: SK6812 datasheet class value]. */
    const uint32_t maxSum = CFG_LED_CHAIN_MA * 255u / CFG_LED_MA_PER_CH;
    const uint32_t scale  = sum > maxSum ? maxSum * 256u / sum : 256u;
    s_lastSum             = sum * scale >> 8;
    for (uint8_t i = 0u; i < KeyLeds::kCount; i++) {
        encode(&s_keyBits[i * kBits], ch[i], scale);
    }
    uint32_t pc[3];
    channels(s_pwr, ms, pc);
    encode(s_pwrBits, pc, 256u);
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
    return KeyLeds::Steady;
}

}  // namespace

PA_COLD Ladder::Status KeyLeds::begin()
{
    const uint32_t hz = Clock::hclkHz();   /* TIM1 counts at HCLK (APB2 /1) */
    s_t0              = (uint8_t)((hz / 1000000u) * CFG_LED_T0H_NS / 1000u);
    s_t1              = (uint8_t)((hz / 1000000u) * CFG_LED_T1H_NS / 1000u);
    memset(s_led, 0, sizeof(s_led));
    s_pwr   = Led{0u, Off};
    s_dirty = true;   /* first frame: every LED dark, whatever they held */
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
    s_dirty = true;
}

void KeyLeds::setAll(uint32_t rgb, Mode mode)
{
    for (uint8_t i = 0u; i < kCount; i++) {
        s_led[i] = Led{rgb, rgb ? mode : Off};
    }
    s_dirty = true;
}

void KeyLeds::brightness(uint8_t level)
{
    s_bright = level;
    s_dirty  = true;
}

void KeyLeds::dark(bool on)
{
    s_dark  = on;
    s_dirty = true;
}

bool KeyLeds::frameDue(uint32_t ms, const uint8_t *&keys, uint16_t &nKeys, const uint8_t *&pwr, uint16_t &nPwr)
{
    if (!s_ready) {
        return false;
    }
    if (s_walk >= 0 && ms - s_walkMs >= CFG_LED_WALK_MS) {
        s_walkMs = ms;
        s_walk   = (int16_t)((s_walk + 1) % kCount);
        s_dirty  = true;
    }
    if (!s_dirty && !(animated() && ms - s_lastMs >= CFG_LED_ANIM_MS)) {
        return false;
    }
    s_dirty  = false;
    s_lastMs = ms;
    build(ms);
    keys  = s_keyBits;
    nKeys = kKeyBytes;
    pwr   = s_pwrBits;
    nPwr  = kPwrBytes;
    return true;
}

/* led                         state
 * led <i|all|pwr> <colour> [blink|fast|pulse]     colour: a name or RRGGBB hex
 * led bright <0-255>   led walk   led stop */
PA_COLD static void cmdLed(uint8_t argc, char **argv)
{
    if (argc >= 2u && strcmp(argv[1], "walk") == 0) {
        s_walkMs = 0u;
        s_walk   = (int16_t)(KeyLeds::kCount - 1u);   /* the next step shows index 0 */
        s_dirty  = true;
        Debug::printf("  walking: index 0..23 lit white in turn, %u ms each; 'led stop' ends it\r\n",
                      (unsigned)CFG_LED_WALK_MS);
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
    Debug::printf("  pwr %06lx m%u\r\n", (unsigned long)s_pwr.rgb, (unsigned)s_pwr.mode);
}

PA_COLD_DATA const Console::Cmd KeyLeds::cmds[] = {
    {"led", "LEDs: led <i|all|pwr> <colour> [blink|fast|pulse], led bright <n>, led dark 0|1, led walk|stop", cmdLed},
};
const uint8_t KeyLeds::kCmdCount = sizeof(KeyLeds::cmds) / sizeof(KeyLeds::cmds[0]);
