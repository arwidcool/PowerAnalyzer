#include "board/Adc51701.h"
#include "board/Cal.h"
#include "system/Fmt.h"

#include <stdlib.h>
#include <string.h>

#include "board/Acq.h"
#include "board/Spi2.h"
#include "system/Arduino_h417.h"
#include "system/Debug.h"

#include "fixmath.h"
#include "board_config.h"
#include "pa_age.h"
#include "board_pins.h"
#include "pa_cold.h"

namespace {

/* SPI mode 0: DIN taken on the rising edge, SDO moves on the falling edge (TPC51701 ds p9, p15).
 * CNV is the frame select: Spi2 drives it low for the frame and high at the end (that edge starts a conversion). */
const Spi2::Device kTpc = {PIN_ADC_CONVERSION, 0u, 0u, CFG_TPC51701_MAX_HZ};

constexpr uint8_t kNone = 0xFFu;
static_assert(CFG_ADC_FRAME_BYTES == 4u, "frame = 16 data + 14 CFG read-back + 2");

PA_COLD_DATA const char *const kNet[CFG_ADC_CHANNELS] = {"INA_IN_HIGH", "INA_IN_MID", "INA_IN_LOW", "LDO_VOLT",
                                            "PSU_VMON",    "GND",        "GND",        "GND"};

bool              s_up;
bool              s_bootDone;
bool              s_bootOk;
uint16_t          s_bootCode;

bool              s_active;
uint8_t           s_ch;
uint8_t           s_frames;
Adc51701::DoneFn  s_done;
void             *s_ctx;
volatile bool     s_inFlight;
volatile bool     s_frameDone;
uint8_t           s_rx[CFG_ADC_FRAME_BYTES];
volatile uint32_t s_cnvUs;          /* micros() at the last CNV rise */
uint16_t          s_lastRb;         /* CFG read back with the last frame */
uint32_t          s_reads;
uint32_t          s_rbErrors;

uint8_t           s_cmdCh = kNone;  /* console read waiting for the converter */

uint16_t cfgFor(uint8_t ch) { return (uint16_t)(CFG_ADC_CFG_BASE | ((uint16_t)ch << CFG_ADC_CH_SHIFT)); }

void frameDone(const uint8_t *rx, uint8_t n, void *)
{
    memcpy(s_rx, rx, n < CFG_ADC_FRAME_BYTES ? n : CFG_ADC_FRAME_BYTES);
    s_cnvUs     = micros();
    s_frameDone = true;
    s_inFlight  = false;
}

void finish(bool ok, uint16_t code)
{
    s_active = false;
    s_reads++;
    Adc51701::DoneFn fn = s_done;
    s_done              = nullptr;
    if (fn) {
        fn(ok, s_ch, code, s_ctx);
    }
}

void bootDone(bool ok, uint8_t, uint16_t code, void *)
{
    s_bootOk   = ok;
    s_bootCode = code;
    s_bootDone = true;
}

/* volts with 6 decimals into b, and what the pin stands for */
PA_COLD void printReading(uint8_t ch, uint16_t code)
{
    char           b[16], c[16];
    const uint32_t uv = Adc51701::uvOf(code);
    Debug::printf("  IN%u %-11s code %5u  %s V", ch, kNet[ch], code, Debug::fixed(b, sizeof(b), (int32_t)uv, 6));
    if (ch == CFG_ADC_CH_LDO_VOLT) {
        const int32_t pin = Cal::ldoUv((int32_t)uv);   /* under 0 at no voltage */
        Debug::printf("  OUT+ %s V", Debug::fixed(c, sizeof(c), (int32_t)Fix::mulDiv<1000u, CFG_DIV_LDO_VOLT_PPM, CFG_VREF_UV>(pin < 0 ? 0u : (uint32_t)pin), 3));
    } else if (ch == CFG_ADC_CH_PSU) {
        Debug::printf("  24 V in %s V", Debug::fixed(c, sizeof(c), (int32_t)Fix::mulDiv<1000u, CFG_DIV_PSU_PPM, CFG_VREF_UV>(uv), 3));
    }
    Debug::printf("\r\n");
}

void cmdDone(bool ok, uint8_t ch, uint16_t code, void *)
{
    if (!ok) {
        Debug::printf("  IN%u no reading: CFG read back 0x%04X, want 0x%04X\r\n", ch, s_lastRb,
                      (unsigned)(cfgFor(ch) & CFG_ADC_RB_MASK));
        return;
    }
    printReading(ch, code);
}

PA_COLD void cmdAdc(uint8_t argc, char **argv)
{
    char         *end = nullptr;
    const unsigned long ch = argc >= 2 ? strtoul(argv[1], &end, 0) : CFG_ADC_CHANNELS;
    if (argc < 2 || end == argv[1] || *end != '\0' || ch >= CFG_ADC_CHANNELS) {
        Debug::printf("  usage: adc <0..7>   (3 LDO_VOLT, 4 PSU_VMON)\r\n");
        return;
    }
    if (!Adc51701::up()) {
        Debug::printf("  TPC51701 down: 'check' for why\r\n");
        return;
    }
    if (s_cmdCh != kNone) {
        Debug::printf("  busy, try again\r\n");
        return;
    }
    s_cmdCh = (uint8_t)ch;   /* task() starts it before the next OVP sample */
}

}  // namespace

namespace Adc51701 {

PA_COLD Ladder::Status begin()
{
    digitalWrite(PIN_ADC_CONVERSION, HIGH);   /* CNV idle high (100 k pull-up on the board too) */
    pinMode(PIN_ADC_CONVERSION, OUTPUT);
    s_cnvUs = micros();
    s_up    = true;
    read(CFG_ADC_CH_PSU, bootDone, nullptr);
    return Ladder::WAIT;
}

PA_COLD Ladder::Status verify(char *detail, size_t n)
{
    task();
    if (Acq::owns()) {
        Fmt::format(detail, n, "acquisition owns it, %lu reads %lu errors", (unsigned long)s_reads,
                    (unsigned long)s_rbErrors);
        return s_rbErrors ? Ladder::WARN : Ladder::OK;
    }
    if (pinModeRead(PIN_ADC_CONVERSION) != OUTPUT) {
        Fmt::format(detail, n, "ADC_CONVERSION not driven");
        return Ladder::FAIL;
    }
    if (!s_bootDone) {
        Fmt::format(detail, n, "reading IN4");
        return Ladder::WAIT;
    }
    if (!s_bootOk) {
        Fmt::format(detail, n, "CFG read back 0x%04X, want 0x%04X", s_lastRb,
                 (unsigned)(cfgFor(CFG_ADC_CH_PSU) & CFG_ADC_RB_MASK));
        return Ladder::FAIL;
    }
    char b[16];
    Fmt::format(detail, n, "PSU_VMON %s V in, CFG read back, %lu reads %lu errors",
             Debug::fixed(b, sizeof(b), (int32_t)Fix::mulDiv<10u, CFG_DIV_PSU_PPM, CFG_VREF_UV>(uvOf(s_bootCode)), 1),
             (unsigned long)s_reads, (unsigned long)s_rbErrors);
    return s_rbErrors ? Ladder::WARN : Ladder::OK;
}

void task()
{
    if (!s_up || s_inFlight) {
        return;
    }
    if (Acq::owns() && !s_active && !s_frameDone) {
        if (s_cmdCh != kNone && Acq::read(s_cmdCh, cmdDone, nullptr)) {
            s_cmdCh = kNone;   /* S12: the console read is served from the stream */
        }
        return;
    }
    if (s_frameDone) {
        s_frameDone = false;
        const uint32_t w = ((uint32_t)s_rx[0] << 24) | ((uint32_t)s_rx[1] << 16) | ((uint32_t)s_rx[2] << 8) | s_rx[3];
        const uint16_t code = (uint16_t)(w >> 16);
        s_lastRb            = (uint16_t)((w >> 2) & 0x3FFFu);
        if (s_active && ((s_lastRb ^ cfgFor(s_ch)) & CFG_ADC_RB_MASK) == 0u) {
            finish(true, code);
        } else if (s_active && s_frames >= CFG_ADC_MAX_FRAMES) {
            s_rbErrors++;
            finish(false, code);
        }
    }
    if (!s_active) {
        if (s_cmdCh == kNone || !read(s_cmdCh, cmdDone, nullptr)) {
            return;
        }
        s_cmdCh = kNone;
    }
    if (usSince(s_cnvUs) < CFG_ADC_TCYC_US) {
        return;   /* conversion still running: next pass */
    }
    const uint16_t f                      = (uint16_t)(cfgFor(s_ch) << 2);   /* 14 bits, MSB first */
    const uint8_t  tx[CFG_ADC_FRAME_BYTES] = {(uint8_t)(f >> 8), (uint8_t)f, 0u, 0u};
    s_inFlight                            = true;
    if (Spi2::start(kTpc, tx, CFG_ADC_FRAME_BYTES, frameDone, nullptr)) {
        s_frames++;
    } else {
        s_inFlight = false;   /* bus busy with the DAC: next pass */
    }
}

bool read(uint8_t ch, DoneFn done, void *ctx)
{
    if (Acq::owns()) {
        return s_up && Acq::read(ch, done, ctx);
    }
    if (!s_up || s_active || ch >= CFG_ADC_CHANNELS) {
        return false;
    }
    s_ch     = ch;
    s_done   = done;
    s_ctx    = ctx;
    s_frames = 0u;
    s_active = true;
    return true;
}

bool busy() { return Acq::owns() ? Acq::readBusy() : s_active; }
bool up() { return s_up && s_bootOk; }
bool idle() { return !s_active && !s_inFlight && !s_frameDone; }
void rearm() { s_cnvUs = micros(); }

uint32_t uvOf(uint16_t code) { return (uint32_t)(((uint64_t)code * CFG_VREF_UV) >> CFG_ADC_BITS); }

PA_COLD_DATA const Console::Cmd cmds[] = {
    {"adc", "adc <ch>: one reading", cmdAdc},
};
const uint8_t kCmdCount = (uint8_t)(sizeof(cmds) / sizeof(cmds[0]));

}  // namespace Adc51701
