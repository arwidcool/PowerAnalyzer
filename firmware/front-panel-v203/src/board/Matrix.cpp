#include "board/Matrix.h"

#include "board_config.h"
#include "board_pins.h"
#include "pa_cold.h"
#include "system/Arduino_v203.h"
#include "system/Debug.h"
#include "system/Fmt.h"

static_assert(CFG_KEY_ROWS == 5u && CFG_KEY_COLS == 5u, "kIds and kRows below are 5 x 5");
static_assert(PIN_PWR_KEY == PA0, "POWER key read from GPIOA");
static_assert(PIN_KEY_COL1 == PB10 && PIN_KEY_COL5 == PB14, "columns are one GPIOB read from CFG_KEY_COL_SHIFT");
static_assert((CFG_KEY_EVENTS & (CFG_KEY_EVENTS - 1u)) == 0u, "event ring must be a power of 2");

namespace {

constexpr uint8_t  kKeys    = CFG_KEY_ROWS * CFG_KEY_COLS;
constexpr uint32_t kColMask = (1u << CFG_KEY_COLS) - 1u;

/* Netlist 11-26b (research/B-netlist.md 2.1), ids from PANEL_LINK.md. Row r, column c. */
PA_COLD_DATA const uint8_t kIds[CFG_KEY_ROWS][CFG_KEY_COLS] = {
    {0u, 1u, 2u, 3u, 4u},                     /* ROW1: SOFT1..SOFT5 */
    {16u + 7u, 16u + 8u, 16u + 9u, 5u, 6u},   /* ROW2: 7 8 9 SIDE1 SIDE2 */
    {16u + 4u, 16u + 5u, 16u + 6u, 7u, 8u},   /* ROW3: 4 5 6 SIDE3 ENC push */
    {16u + 1u, 16u + 2u, 16u + 3u, 9u, CFG_KEY_NONE},    /* ROW4: 1 2 3 OUTPUT spare */
    {10u, 16u + 0u, 11u, 12u, CFG_KEY_NONE},             /* ROW5: . 0 DEL ENTER spare */
};

struct Row {
    GPIO_TypeDef *port;
    uint16_t      mask;
};
Row s_rows[CFG_KEY_ROWS];   /* filled in begin() from board_pins.h */

uint8_t           s_row;                    /* the row driven low now */
uint8_t           s_raw[CFG_KEY_ROWS];      /* this scan: bit c = column c down */
uint8_t           s_stable[CFG_KEY_ROWS];   /* debounced */
uint8_t           s_same[kKeys];            /* scans the raw bit has differed from stable */
uint32_t          s_downAt[kKeys];          /* ms of the accepted press */
uint32_t          s_nextRep[kKeys];         /* ms of the next repeat */
bool              s_longSent[kKeys];
uint16_t          s_ev[CFG_KEY_EVENTS];     /* kind << 8 | id */
volatile uint32_t s_wr, s_rd;
volatile uint32_t s_dropped, s_ghost, s_scans;
bool              s_on;
bool              s_pwrRaw, s_pwrStable, s_pwrLong;   /* POWER key, PA0, own pin, high = pressed */
uint8_t           s_pwrSame;
uint32_t          s_pwrAt;

void push(uint8_t id, uint8_t kind)
{
    if (s_wr - s_rd >= CFG_KEY_EVENTS) {
        s_dropped++;
        return;
    }
    s_ev[s_wr & (CFG_KEY_EVENTS - 1u)] = (uint16_t)((kind << 8) | id);
    s_wr++;
}

uint8_t popcount(uint8_t v)
{
    uint8_t n = 0u;
    for (; v; v &= (uint8_t)(v - 1u)) {
        n++;
    }
    return n;
}

/* A whole scan is in s_raw: debounce, phantom rule, long press, repeat. Interrupts are off (tick hook). */
void scanDone(uint32_t ms)
{
    s_scans++;
    uint8_t rawDown = 0u;
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        rawDown = (uint8_t)(rawDown + popcount(s_raw[r]));
    }
    const bool ghost = rawDown > CFG_KEY_GHOST_MAX;   /* no diodes: a phantom may be in this scan */
    if (ghost) {
        s_ghost++;
    }
    if (s_pwrRaw == s_pwrStable) {   /* POWER key: same debounce, long press, no repeat */
        s_pwrSame = 0u;
    } else if (++s_pwrSame >= CFG_KEY_DEBOUNCE_SCANS) {
        s_pwrSame   = 0u;
        s_pwrStable = s_pwrRaw;
        push(CFG_KEY_POWER_ID, s_pwrStable ? Matrix::Down : Matrix::Up);
        s_pwrAt   = ms;
        s_pwrLong = false;
    }
    if (s_pwrStable && !s_pwrLong && ms - s_pwrAt >= CFG_KEY_LONG_MS) {
        s_pwrLong = true;
        push(CFG_KEY_POWER_ID, Matrix::Long);
    }
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
            const uint8_t k   = (uint8_t)(r * CFG_KEY_COLS + c);
            const uint8_t id  = kIds[r][c];
            const uint8_t bit = (uint8_t)(1u << c);
            const bool    raw = (s_raw[r] & bit) != 0u;
            const bool    was = (s_stable[r] & bit) != 0u;
            if (raw == was) {
                s_same[k] = 0u;
            } else if (++s_same[k] >= CFG_KEY_DEBOUNCE_SCANS && !(raw && ghost)) {   /* releases always pass */
                s_same[k] = 0u;
                s_stable[r] ^= bit;
                if (id != CFG_KEY_NONE) {
                    push(id, raw ? Matrix::Down : Matrix::Up);
                }
                if (raw) {
                    s_downAt[k]   = ms;
                    s_nextRep[k]  = ms + CFG_KEY_REPEAT_START_MS;
                    s_longSent[k] = false;
                }
            }
            if (id == CFG_KEY_NONE || (s_stable[r] & bit) == 0u) {
                continue;
            }
            if (!s_longSent[k] && ms - s_downAt[k] >= CFG_KEY_LONG_MS) {
                s_longSent[k] = true;
                push(id, Matrix::Long);
            }
            if ((int32_t)(ms - s_nextRep[k]) >= 0) {
                s_nextRep[k] += CFG_KEY_REPEAT_MS;
                push(id, Matrix::Repeat);
            }
        }
    }
}

/* Tick hook, every 1 ms: the row driven since the last tick has settled (about 50 k x 30 pF = 1.5 us). */
void tick(uint32_t ms)
{
    const uint32_t cols = ~(uint32_t)GPIOB->INDR >> CFG_KEY_COL_SHIFT;   /* low = down */
    s_raw[s_row]        = (uint8_t)(cols & kColMask);
    s_pwrRaw            = (GPIOA->INDR & pinMask(PIN_PWR_KEY)) != 0u;   /* sampled every 1 ms, debounced per scan */
    s_rows[s_row].port->BSHR = s_rows[s_row].mask;   /* release: open-drain high = off */
    if (++s_row >= CFG_KEY_ROWS) {
        s_row = 0u;
        scanDone(ms);
    }
    s_rows[s_row].port->BCR = s_rows[s_row].mask;    /* drive the next row low */
}

PA_COLD_DATA const char *const kNames[] = {
    "SOFT1", "SOFT2", "SOFT3", "SOFT4", "SOFT5", "SIDE1", "SIDE2", "SIDE3", "ENC", "OUTPUT", ".", "DEL", "ENTER",
};
constexpr uint8_t kNamed = sizeof(kNames) / sizeof(kNames[0]);
PA_COLD_DATA const char *const kDigits[] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
PA_COLD_DATA const char *const kKinds[]  = {"", "down", "up", "long", "repeat"};

}  // namespace

const char *Matrix::name(uint8_t id)
{
    if (id < kNamed) {
        return kNames[id];
    }
    if (id == CFG_KEY_POWER_ID) {
        return "POWER";
    }
    if (id >= 16u && id <= 16u + 9u) {
        return kDigits[id - 16u];
    }
    return "?";
}

/* Pins (rung 1) has set rows open-drain released and columns pull-up. Nothing is driven until the hook runs. */
PA_COLD Ladder::Status Matrix::begin()
{
    const uint8_t pins[CFG_KEY_ROWS] = {PIN_KEY_ROW1, PIN_KEY_ROW2, PIN_KEY_ROW3, PIN_KEY_ROW4, PIN_KEY_ROW5};
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        s_rows[r] = {pinPort(pins[r]), pinMask(pins[r])};
    }
    return Ladder::OK;
}

/* All rows released, so no column may read low: a low one is a short or a key held at power-on. Then scanning starts. */
PA_COLD Ladder::Status Matrix::verify(char *detail, size_t n)
{
    if (!s_on) {
        const uint32_t low = ~(uint32_t)GPIOB->INDR >> CFG_KEY_COL_SHIFT & kColMask;
        if (low != 0u) {
            Fmt::format(detail, n, "column bits 0x%02lx low with no row driven", (unsigned long)low);
            return Ladder::FAIL;
        }
        s_row = 0u;
        s_rows[0].port->BCR = s_rows[0].mask;
        tickHook(tick);
        s_on = true;
    }
    Fmt::format(detail, n, "5 x 5, row per 1 ms, debounce %u ms", (unsigned)(CFG_KEY_DEBOUNCE_SCANS * CFG_KEY_ROWS));
    return Ladder::OK;
}

bool Matrix::take(uint8_t &id, uint8_t &kind)
{
    if (s_rd == s_wr) {
        return false;
    }
    const uint16_t e = s_ev[s_rd & (CFG_KEY_EVENTS - 1u)];
    s_rd++;
    id   = (uint8_t)(e & 0xFFu);
    kind = (uint8_t)(e >> 8);
    return true;
}

/* Until the link (item 15) carries them, every event goes to the console. */
void Matrix::task()
{
    uint8_t id, kind;
    while (take(id, kind)) {
        Debug::line("KEY  ", "%-6s id %2u  %s", name(id), (unsigned)id, kKinds[kind]);
    }
}

PA_COLD static void cmdKeys(uint8_t, char **)
{
    Debug::printf("  scans %lu  ghost scans %lu  dropped %lu  events %lu\r\n", (unsigned long)s_scans,
                  (unsigned long)s_ghost, (unsigned long)s_dropped, (unsigned long)s_wr);
    Debug::printf("  POWER %s\r\n", s_pwrStable ? "down" : "up");
    for (uint8_t r = 0u; r < CFG_KEY_ROWS; r++) {
        Debug::printf("  ROW%u ", (unsigned)(r + 1u));
        for (uint8_t c = 0u; c < CFG_KEY_COLS; c++) {
            const uint8_t id = kIds[r][c];
            Debug::printf(" %-6s%c", id == CFG_KEY_NONE ? "-" : Matrix::name(id), (s_stable[r] >> c) & 1u ? '*' : ' ');
        }
        Debug::printf("  raw 0x%02x\r\n", (unsigned)s_raw[r]);
    }
}

PA_COLD_DATA const Console::Cmd Matrix::cmds[] = {
    {"keys", "keys: counts, keys down (*), POWER", cmdKeys},
};
const uint8_t Matrix::kCmdCount = sizeof(Matrix::cmds) / sizeof(Matrix::cmds[0]);
