#include "Place.h"
#include "Frame.h"

#include "Ili9488.h"
#include "LcdBus.h"

#include "board_config.h"
#include "pa_cold.h"

namespace {

constexpr uint8_t kMaxRects = 6;
constexpr uint8_t kFree = 0, kReady = 1, kSending = 2;

enum class St : uint8_t { Idle, Window, Stream };

// Logical (x, y) to bus address (c, r): c = cA + cx x + cy y, r = rA + rx x + ry y (each coefficient 0 or +-1).
struct Map {
    int32_t cA, cx, cy, rA, rx, ry;
};

uint16_t *s_buf;
uint32_t  s_half;                 // pixels per band buffer
uint16_t  s_w, s_h;               // logical screen
uint16_t  s_aw, s_ah;             // bus address space: columns, rows
Map       s_m;
uint32_t (*s_us)();

Frame::Scene s_scene;
const void  *s_ctx;
bool         s_anim;
Frame::Rect  s_q[kMaxRects];      // waiting for the next frame
uint8_t      s_qn;
Frame::Rect  s_cur[kMaxRects];    // this frame
uint8_t      s_curN, s_curI;

St       s_st = St::Idle;
uint32_t s_t0, s_draw;

/* The panel's row scan, from its TE edges. An edge is seen up to a pass late: it came between s_teLo and s_teUp. */
uint32_t s_te, s_seenUs, s_teLo, s_teUp;
uint32_t s_scan;                  // refresh time, us; 0 = not known yet
uint32_t s_perN, s_perUs;         // its measurement: refreshes since the edge it started at
uint8_t  s_odd;                   // edges at the wrong time in a row
bool     s_perOn, s_new;          // s_new: an edge no frame was asked for at yet
uint32_t s_askUs, s_frameTe;      // the frame asked for last: when, at which edge
bool     s_go;                    // next() said yes: the frame may start

// The rectangle being sent, in bus addresses, and the band cursor.
int      s_c0, s_c1, s_r1, s_next;
uint16_t s_rows;                  // rows per band
uint8_t  s_bufSt[2];
uint32_t s_bufBytes[2];
int      s_bufRow[2];
uint16_t s_bufRows[2];
bool     s_scanRows;              // bands are the panel's own rows
uint32_t s_rectDraw;              // us, drawing its first band
uint32_t s_refLo, s_refUp;        // TE of the scan the rectangle goes out behind
int      s_r0;                    // its first row
bool     s_refOn, s_tornNow;
uint8_t  s_fill, s_send;          // next buffer to draw into, next to send

Frame::Stats s_stats;
Gfx          s_g;

LCD_CODE Frame::Rect clipRect(Frame::Rect r)
{
    int x0 = r.x, y0 = r.y, x1 = r.x + r.w - 1, y1 = r.y + r.h - 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= (int)s_w) x1 = (int)s_w - 1;
    if (y1 >= (int)s_h) y1 = (int)s_h - 1;
    if (x1 < x0 || y1 < y0) {
        return Frame::Rect{0, 0, 0, 0};
    }
    return Frame::Rect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0 + 1), (int16_t)(y1 - y0 + 1)};
}

LCD_CODE bool touch(const Frame::Rect &a, const Frame::Rect &b)
{
    return a.x <= b.x + b.w && b.x <= a.x + a.w && a.y <= b.y + b.h && b.y <= a.y + a.h;
}

LCD_CODE Frame::Rect join(const Frame::Rect &a, const Frame::Rect &b)
{
    const int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
    const int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    const int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return Frame::Rect{(int16_t)x0, (int16_t)y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}

LCD_CODE uint32_t area(const Frame::Rect &r) { return (uint32_t)r.w * (uint32_t)r.h; }

LCD_CODE int ca(int x, int y) { return s_m.cA + s_m.cx * x + s_m.cy * y; }
LCD_CODE int ra(int x, int y) { return s_m.rA + s_m.rx * x + s_m.ry * y; }

LCD_CODE int top(const Frame::Rect &r)   // the first panel row
{
    const int a = ra(r.x, r.y), b = ra(r.x + r.w - 1, r.y + r.h - 1);
    return a < b ? a : b;
}

// Bus address (c, r) back to logical (x, y). The map is a swap and/or a flip, so the inverse is exact.
LCD_CODE void inv(int c, int r, int &x, int &y)
{
    if (s_m.cx != 0) {
        x = (c - s_m.cA) * s_m.cx;
        y = (r - s_m.rA) * s_m.ry;
    } else {
        x = (r - s_m.rA) * s_m.rx;
        y = (c - s_m.cA) * s_m.cy;
    }
}

// Draws bus rows r0 .. r0 + n - 1, columns s_c0 .. s_c1, into buffer k.
LCD_CODE void band(uint8_t k, int r0, int n)
{
    const int32_t aw = s_c1 - s_c0 + 1;
    int x0, y0, x1, y1;
    inv(s_c0, r0, x0, y0);
    inv(s_c1, r0 + n - 1, x1, y1);
    if (x0 > x1) { const int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { const int t = y0; y0 = y1; y1 = t; }
    const int32_t o0 = (s_m.rA - r0) * aw + s_m.cA - s_c0;
    s_g.target(s_buf + (uint32_t)k * s_half, s_w, s_h, o0, s_m.rx * aw + s_m.cx, s_m.ry * aw + s_m.cy, x0, y0, x1, y1,
               true);
    if (s_scene) {
        s_scene(s_g, s_ctx);
    } else {
        s_g.clear(0);
    }
    s_bufBytes[k] = (uint32_t)aw * (uint32_t)n * 2u;
    s_bufRow[k]   = r0;
    s_bufRows[k]  = (uint16_t)n;
    s_bufSt[k]    = kReady;
}

// Opens the next rectangle of this frame on the panel. false: none left.
LCD_CODE bool openRect()
{
    while (s_curI < s_curN) {
        const Frame::Rect r = s_cur[s_curI++];
        if (r.w <= 0 || r.h <= 0) {
            continue;
        }
        const int c0 = ca(r.x, r.y), c1 = ca(r.x + r.w - 1, r.y + r.h - 1);
        const int r0 = ra(r.x, r.y), r1 = ra(r.x + r.w - 1, r.y + r.h - 1);
        s_c0   = c0 < c1 ? c0 : c1;
        s_c1   = c0 < c1 ? c1 : c0;
        s_next = r0 < r1 ? r0 : r1;
        s_r1   = r0 < r1 ? r1 : r0;
        s_r0   = s_next;
        s_refOn = s_tornNow = false;
        const uint32_t rows = s_half / (uint32_t)(s_c1 - s_c0 + 1);
        s_rows = (uint16_t)(rows > 0xFFFFu ? 0xFFFFu : rows);
        s_st   = St::Window;
        return true;
    }
    return false;
}

/* Every pass: has a TE edge come, and when at the earliest and the latest. One that comes at the wrong time is not the
 * panel's: counted, not used. */
LCD_CODE void see(uint32_t now)
{
    const uint32_t te = LcdBus::frames_te(), from = s_seenUs;
    s_seenUs          = now;
    if (te == s_te) {
        return;
    }
    uint32_t       lo = from, up = now;
    const uint32_t n  = s_scan == 0u ? te - s_te : (now - s_teLo + CFG_LCD_SCAN_DRIFT_US) / s_scan;   // refreshes since the last one
    s_te              = te;
    if (s_scan != 0u && n < 8u) {   // the edge before says it too: the tighter of both
        const uint32_t pl = s_teLo + n * (s_scan - CFG_LCD_SCAN_DRIFT_US), pu = s_teUp + n * (s_scan + CFG_LCD_SCAN_DRIFT_US);
        lo = (int32_t)(pl - lo) > 0 ? pl : lo;
        up = (int32_t)(up - pu) > 0 ? pu : up;
        if (n == 0u || (int32_t)(up - lo) < 0) {
            s_stats.teOdd++;
            if (++s_odd < 4u) {
                return;
            }
            lo      = from;   // four in a row: it is the last good one that was wrong
            up      = now;
            s_perOn = false;
        }
    }
    s_odd  = 0u;
    s_teLo = lo;
    s_teUp = up;
    s_new  = true;
    s_perN += n;
    if (now - from < CFG_LCD_SCAN_LOOK_US && (!s_perOn || s_perN >= CFG_LCD_SCAN_EDGES)) {
        if (s_perOn) {
            const uint32_t t = (now - s_perUs) / s_perN;
            s_scan           = t >= CFG_LCD_SCAN_MIN_US && t <= CFG_LCD_SCAN_MAX_US ? t : 0u;
            s_stats.scanUs   = s_scan;
        }
        s_perOn = true;
        s_perN  = 0u;
        s_perUs = now;
    }
}

LCD_CODE bool teAlive(uint32_t now) { return s_te != 0u && now - s_teUp < CFG_LCD_TE_LOST_US; }

/* Ahead of the pass after the one that began at TE lo: at the rectangle's first row now, at its last at end. */
LCD_CODE bool ahead(uint32_t lo, uint32_t line, uint32_t now, uint32_t end)
{
    const uint32_t pass = lo + s_scan;
    return (int32_t)(pass + (uint32_t)s_r0 * line / 64u - now) > 0 && (int32_t)(pass + (uint32_t)s_r1 * line / 64u - end) > 0;
}

/* May band k go out now? Behind the row the panel is reading, at both ends of the band, and ahead of its next pass: then
 * no refresh shows a part of the old and a part of the new. */
LCD_CODE bool clear(uint8_t k, uint32_t now)
{
    if (!s_scanRows || s_scan == 0u || !teAlive(now)) {
        return true;
    }
    const uint32_t line  = s_scan * 64u / (s_ah + CFG_LCD_BLANK_LINES);          // 1/64 us a row
    const uint32_t row   = (uint32_t)(s_c1 - s_c0 + 1) * 2u * (CFG_LCD_WRITE_PS / 100u);   // 0.1 ns a row on the bus
    const uint32_t rows  = s_bufRows[k], a = (uint32_t)s_bufRow[k], b = a + rows;
    const uint32_t took  = rows * row / 10000u, blank = CFG_LCD_BLANK_LINES * line / 64u;
    if (!s_refOn) {   // the first band: ahead of the pass that comes now, else behind it, else behind the one after
        const uint32_t left = (uint32_t)(s_r1 - s_r0 + 1), end = now + left * row / 10000u + (left - rows) * s_rectDraw / rows;
        s_refOn = true;
        s_refLo = s_teLo - s_scan;
        s_refUp = s_teUp - s_scan;
        for (uint8_t i = 0; i < 2u && !ahead(s_refLo, line, now + row / 10000u, end); i++) {
            if (i != 0u && (int32_t)(now - s_refUp - a * line / 64u) < (int32_t)(s_scan / 2u)) {
                break;   // it takes longer than a pass leaves: right behind this one is the best there is
            }
            s_refLo += s_scan;
            s_refUp += s_scan;
        }
    }
    const uint32_t up = s_refUp + blank, lo = s_refLo + s_scan;
    if ((int32_t)(now - up - (a + 1u) * line / 64u) < 0 || (int32_t)(now + took - row / 10000u - up - b * line / 64u) < 2) {
        return false;
    }
    if (!s_tornNow && ((int32_t)(lo + a * line / 64u - now - row / 10000u) < 0 || (int32_t)(lo + (b - 1u) * line / 64u - now - took) < 0)) {
        s_tornNow = true;   // sent all the same: waiting makes it no better
        s_stats.torn++;
    }
    return true;
}

LCD_CODE void endFrame()
{
    const uint32_t t = s_us();
    s_stats.lastUs = t - s_t0;
    if (s_stats.lastUs > s_stats.worstUs) {
        s_stats.worstUs = s_stats.lastUs;
    }
    s_stats.drawUs = s_draw;
    if (s_draw > s_stats.drawWorstUs) {
        s_stats.drawWorstUs = s_draw;
    }
    if (s_stats.lastUs > CFG_LCD_FRAME_BUDGET_US) {
        s_stats.over++;
    }
    s_stats.frames++;
    s_st = St::Idle;
}

}  // namespace

namespace Frame {

PA_COLD void begin(uint16_t *buf, uint32_t bufPx, uint16_t w, uint16_t h, uint8_t rotation, bool scan,
                    uint32_t (*us)())
{
    s_buf  = buf;
    s_half = (bufPx / 2u) & ~1u;   // even: each band buffer starts 4-byte aligned
    s_w    = w;
    s_h    = h;
    s_us   = us;
    if (!scan) {
        s_m  = Map{0, 1, 0, 0, 0, 1};
        s_aw = w;
        s_ah = h;
    } else {
        // The panel's own addresses (MADCTL row/column exchange and mirrors off): what the rotation's MADCTL bits
        // would have done, done here (ILI9488 5.2.30; pc/Ili9488Model map_logical).
        const uint8_t m  = Ili9488::rotationMadctl(rotation);
        const bool    mv = (m & 0x20u) != 0u, mx = (m & 0x40u) != 0u, my = (m & 0x80u) != 0u;
        s_aw = mv ? h : w;          // panel columns (320)
        s_ah = mv ? w : h;          // panel rows (480)
        Map k = mv ? Map{0, 0, 1, 0, 1, 0} : Map{0, 1, 0, 0, 0, 1};
        if (mx) { k.cA = s_aw - 1; k.cx = -k.cx; k.cy = -k.cy; }
        if (my) { k.rA = s_ah - 1; k.rx = -k.rx; k.ry = -k.ry; }
        s_m = k;
    }
    s_st = St::Idle;
    s_qn = 0;
    s_anim = false;
    s_scanRows = scan;
    s_te = s_scan = 0u;
    s_perOn = s_new = s_go = false;
    s_seenUs = s_askUs = us();
    s_bufSt[0] = s_bufSt[1] = kFree;
    clearStats();
}

LCD_CODE void show(Scene s, const void *ctx)
{
    s_scene = s;
    s_ctx   = ctx;
    dirtyAll();
}

LCD_CODE void dirtyAll()
{
    s_q[0] = Rect{0, 0, (int16_t)s_w, (int16_t)s_h};
    s_qn   = 1;
}

LCD_CODE void dirty(const Rect &in)
{
    Rect r = clipRect(in);
    if (r.w == 0) {
        return;
    }
    for (uint8_t i = 0; i < s_qn;) {               // merge with anything it touches or is close to, then look again
        if (touch(s_q[i], r) || area(join(s_q[i], r)) * 4u <= (area(s_q[i]) + area(r)) * 5u) {
            r      = join(s_q[i], r);
            s_q[i] = s_q[--s_qn];
            i      = 0;
        } else {
            i++;
        }
    }
    if (s_qn == kMaxRects) {                       // full: fold into the last one
        s_q[kMaxRects - 1] = join(s_q[kMaxRects - 1], r);
        return;
    }
    s_q[s_qn++] = r;
}

LCD_CODE void animate(bool on) { s_anim = on; }
LCD_CODE bool busy() { return s_st != St::Idle && !(s_st == St::Stream && s_curI >= s_curN && s_next > s_r1); }
LCD_CODE bool sending() { return s_st != St::Idle; }
LCD_CODE bool pending() { return s_anim || s_qn != 0u; }
LCD_CODE uint32_t frameUs() { return s_t0; }
LCD_CODE const Stats &stats() { return s_stats; }

LCD_CODE void clearStats()
{
    s_stats = Stats{};
    s_stats.scanUs = s_scan;
}

/* One frame per TE edge; without TE paced by the clock. */
LCD_CODE bool next()
{
    if (!s_buf || busy()) {
        return false;
    }
    const uint32_t now = s_us();
    see(now);
    if (teAlive(now) ? !s_new : now - s_askUs < CFG_LCD_TE_FALLBACK_US) {
        return false;
    }
    if (s_anim && s_stats.frames != 0u && s_te - s_frameTe > 1u && s_te != 0u) {
        s_stats.skipped += s_te - s_frameTe - 1u;
    }
    s_frameTe = s_te;
    s_new     = false;
    s_askUs   = now;
    s_go      = true;
    return true;
}

LCD_CODE void task()
{
    if (!s_buf) {
        return;
    }
    see(s_us());
    if (s_st == St::Idle) {
        if (!pending() || !Ili9488::ready() || !(s_go || next())) {
            return;
        }
        const uint32_t now = s_us();
        s_go        = false;
        s_t0        = now;
        s_draw      = 0u;
        if (s_anim) {
            s_cur[0] = Rect{0, 0, (int16_t)s_w, (int16_t)s_h};
            s_curN   = 1;
            s_qn     = 0;
        } else {
            for (uint8_t i = 0; i < s_qn; i++) {   // as the panel scans: the first rows first
                uint8_t k = i;
                for (; k > 0u && top(s_q[i]) < top(s_cur[k - 1u]); k--) {
                    s_cur[k] = s_cur[k - 1u];
                }
                s_cur[k] = s_q[i];
            }
            s_curN = s_qn;
            s_qn   = 0;
        }
        s_curI = 0;
        if (!openRect()) {
            s_st = St::Idle;
            return;
        }
    }
    if (s_st == St::Window) {
        if (!Ili9488::window((uint16_t)s_c0, (uint16_t)s_next, (uint16_t)s_c1, (uint16_t)s_r1)) {
            return;                                // bus still busy: next pass
        }
        s_bufSt[0] = s_bufSt[1] = kFree;
        s_fill = s_send = 0;
        s_st   = St::Stream;
    }
    // Stream: as much as this pass allows. The window commands (CASET, PASET, RAMWR) go out first; a band is drawn
    // whenever a buffer is free, so the drawing runs while the DMA sends the other buffer.
    for (;;) {
        bool moved = false;
        if (s_bufSt[s_send] == kSending && !LcdBus::busy()) {
            s_bufSt[s_send] = kFree;
            s_stats.bands++;
            s_send ^= 1u;
            moved = true;
        }
        if (Ili9488::scripting() && !LcdBus::busy()) {
            Ili9488::task(s_us() / 1000u);         // next window command, no need to wait for the next pass
            moved = true;
        }
        if (s_bufSt[s_send] == kReady && Ili9488::ready() && clear(s_send, s_us())) {
            LcdBus::data(reinterpret_cast<const uint8_t *>(s_buf + (uint32_t)s_send * s_half), s_bufBytes[s_send]);
            s_bufSt[s_send] = kSending;
            moved = true;
        } else if (s_bufSt[s_fill] == kFree && s_next <= s_r1) {
            const int      n = s_r1 - s_next + 1 < (int)s_rows ? s_r1 - s_next + 1 : (int)s_rows;
            const uint32_t t = s_us();
            band(s_fill, s_next, n);
            const uint32_t took = s_us() - t;
            s_draw += took;
            s_rectDraw = s_next == s_r0 ? took : s_rectDraw;
            s_next += n;
            s_fill ^= 1u;
            moved = true;
        }
        if (!moved) {
            break;
        }
    }
    if (s_next > s_r1 && s_bufSt[0] == kFree && s_bufSt[1] == kFree && Ili9488::ready()) {
        if (!openRect()) {
            endFrame();
        }
    }
}

LCD_CODE uint16_t shotRows()
{
    const uint32_t r = (2u * s_half) / s_w;
    return (uint16_t)(r > s_h ? s_h : r);
}

LCD_CODE const uint8_t *shot(uint16_t y0, uint16_t &rows, uint32_t &bytes)
{
    rows = shotRows();
    if (y0 >= s_h || sending()) {
        rows  = 0;
        bytes = 0;
        return nullptr;
    }
    if (y0 + rows > s_h) {
        rows = (uint16_t)(s_h - y0);
    }
    s_g.target(s_buf, s_w, s_h, -(int32_t)y0 * s_w, 1, (int32_t)s_w, 0, y0, s_w - 1, y0 + rows - 1, false);
    if (s_scene) {
        s_scene(s_g, s_ctx);
    } else {
        s_g.clear(0);
    }
    bytes = (uint32_t)rows * s_w * 2u;
    return reinterpret_cast<const uint8_t *>(s_buf);
}

}  // namespace Frame
