// Logging front of Gfx::text() and Gfx::num() (PC build only). Draws through the real code.
#include <map>

#include "GfxLog.h"

namespace {
std::vector<TextRun> g_runs;
bool g_on = true;

uint16_t modal_bg(const Gfx &g, int x, int y, int w, int h) {
  std::map<uint16_t, int> n;
  for (int j = y < 0 ? 0 : y; j < y + h && j < g.h(); j++)
    for (int i = x < 0 ? 0 : x; i < x + w && i < g.w(); i++) n[g.at(i, j)]++;
  uint16_t best = 0;
  int bc = -1;
  for (const auto &kv : n)
    if (kv.second > bc) { bc = kv.second; best = kv.first; }
  return best;
}
}  // namespace

namespace GfxLog {
std::vector<TextRun> &runs() { return g_runs; }
void clear() { g_runs.clear(); }
void enable(bool on) { g_on = on; }
}

int Gfx::text(int x, int y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale) {
  if (!g_on) return gfx_real_text(*this, x, y, s, fg, bg, scale);
  TextRun r;
  r.s = s; r.font = Fonts::kMono.name; r.scale = scale;
  r.x = x; r.y = y; r.w = textW(s, scale); r.h = Fonts::kMono.h * scale;
  r.fg = fg;
  r.bg_explicit = bg != kNone;
  r.bg = r.bg_explicit ? bg : modal_bg(*this, x, y, r.w, r.h);
  int rx = gfx_real_text(*this, x, y, s, fg, bg, scale);
  g_runs.push_back(r);
  return rx;
}

int Gfx::num(int x, int y, const char *s, const Fonts::Font &f, uint16_t fg, uint16_t bg) {
  if (!g_on) return gfx_real_num(*this, x, y, s, f, fg, bg);
  TextRun r;
  r.s = s; r.font = f.name; r.scale = 1;
  r.x = x; r.y = y; r.w = numW(s, f); r.h = f.h;
  r.fg = fg;
  r.bg_explicit = bg != kNone;
  r.bg = r.bg_explicit ? bg : modal_bg(*this, x, y, r.w, r.h);
  int rx = gfx_real_num(*this, x, y, s, f, fg, bg);
  g_runs.push_back(r);
  return rx;
}
