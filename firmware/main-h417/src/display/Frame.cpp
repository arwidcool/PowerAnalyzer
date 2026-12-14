#include "Place.h"
#include "Frame.h"

#include "Ili9488.h"
#include "LcdBus.h"

#include "board_config.h"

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
uint32_t s_lastTe, s_t0, s_lastStart, s_draw;
bool     s_started;

// The rectangle being sent, in bus addresses, and the band cursor.
int      s_c0, s_c1, s_r1, s_next;
uint16_t s_rows;                  // rows per band
uint8_t  s_bufSt[2];
uint32_t s_bufBytes[2];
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

LCD_CODE int ca(int x, int y) { return s_m.cA + s_m.cx * x + s_m.cy * y; }
LCD_CODE int ra(int x, int y) { return s_m.rA + s_m.rx * x + s_m.ry * y; }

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
        const uint32_t rows = s_half / (uint32_t)(s_c1 - s_c0 + 1);
        s_rows = (uint16_t)(rows > 0xFFFFu ? 0xFFFFu : rows);
        s_st   = St::Window;
        return true;
    }
    return false;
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

LCD_CODE void begin(uint16_t *buf, uint32_t bufPx, uint16_t w, uint16_t h, uint8_t rotation, bool scan,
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
    s_started = false;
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
    for (uint8_t i = 0; i < s_qn;) {               // merge with anything it touches, then look again
        if (touch(s_q[i], r)) {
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
LCD_CODE bool busy() { return s_st != St::Idle; }
LCD_CODE bool pending() { return s_anim || s_qn != 0u; }
LCD_CODE uint32_t frameUs() { return s_t0; }
LCD_CODE const Stats &stats() { return s_stats; }

LCD_CODE void clearStats()
{
    s_stats = Stats{};
}

LCD_CODE void task()
{
    if (!s_buf) {
        return;
    }
    if (s_st == St::Idle) {
        if (!pending() || !Ili9488::ready()) {
            return;
        }
        const uint32_t te  = LcdBus::frames_te();
        const uint32_t now = s_us();
        if (te != 0u) {
            if (te == s_lastTe) {                  // one frame per TE edge, started in V-blank
                return;
            }
            if (s_anim && s_started && te - s_lastTe > 1u) {
                s_stats.skipped += te - s_lastTe - 1u;
            }
        } else if (s_started && now - s_lastStart < CFG_LCD_TE_FALLBACK_US) {
            return;                                // TE not seen: paced by the clock
        }
        s_lastTe    = te;
        s_lastStart = now;
        s_started   = true;
        s_t0        = now;
        s_draw      = 0u;
        if (s_anim) {
            s_cur[0] = Rect{0, 0, (int16_t)s_w, (int16_t)s_h};
            s_curN   = 1;
            s_qn     = 0;
        } else {
            for (uint8_t i = 0; i < s_qn; i++) {
                s_cur[i] = s_q[i];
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
        if (s_bufSt[s_send] == kReady && Ili9488::ready()) {
            LcdBus::data(reinterpret_cast<const uint8_t *>(s_buf + (uint32_t)s_send * s_half), s_bufBytes[s_send]);
            s_bufSt[s_send] = kSending;
            moved = true;
        } else if (s_bufSt[s_fill] == kFree && s_next <= s_r1) {
            const int      n = s_r1 - s_next + 1 < (int)s_rows ? s_r1 - s_next + 1 : (int)s_rows;
            const uint32_t t = s_us();
            band(s_fill, s_next, n);
            s_draw += s_us() - t;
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
    if (y0 >= s_h || busy()) {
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
