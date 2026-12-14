#include "FontMetrics.h"

#include <vector>

#include "../src/display/Fonts.h"

namespace {
struct Glyph {
  std::vector<uint8_t> v;   // w*h, 1 = ink
  int w = 0, h = 0;
  bool ok = false;
  bool px(int r, int c) const { return v[(size_t)r * w + c] != 0; }
  int height() const {
    int t = -1, b = -1;
    for (int r = 0; r < h; r++)
      for (int c = 0; c < w; c++)
        if (px(r, c)) { if (t < 0) t = r; b = r; break; }
    return t < 0 ? 0 : b - t + 1;
  }
  int run_at(int r) const {   // longest horizontal run in row r
    int best = 0, run = 0;
    for (int c = 0; c <= w; c++) {
      if (c < w && px(r, c)) run++; else { if (run > best) best = run; run = 0; }
    }
    return best;
  }
  int stem_width() const {    // narrowest run in the middle row of the ink
    int mid = -1, t = -1, b = -1;
    for (int r = 0; r < h; r++) if (run_at(r)) { if (t < 0) t = r; b = r; }
    if (t < 0) return 0;
    mid = (t + b) / 2;
    int best = 0, run = 0;
    for (int c = 0; c <= w; c++) {
      if (c < w && px(mid, c)) run++; else { if (run && (!best || run < best)) best = run; run = 0; }
    }
    return best;
  }
  int bar_thickness() const {  // vertical run in the middle column of the ink
    int cmin = w, cmax = -1;
    for (int c = 0; c < w; c++) for (int r = 0; r < h; r++) if (px(r, c)) { if (c < cmin) cmin = c; if (c > cmax) cmax = c; }
    if (cmax < 0) return 0;
    int c = (cmin + cmax) / 2, run = 0, best = 0;
    for (int r = 0; r < h; r++) if (px(r, c)) run++; else { if (run) best = run; run = 0; }
    return run ? run : best;
  }
};

Glyph decode(const Fonts::Font &f, uint16_t cp) {
  Glyph g;
  for (int i = 0; i < f.count; i++) {
    if (f.cp[i] != cp) continue;
    const Fonts::Glyph &d = f.glyph[i];
    g.w = d.w; g.h = d.h; g.ok = true;
    g.v.assign((size_t)g.w * g.h, 0);
    const uint8_t *t = &f.data[d.off];
    size_t pos = 0;
    while (pos < g.v.size()) {
      int a = *t >> 4, run = (*t & 15) + 1;
      t++;
      for (; run && pos < g.v.size(); run--, pos++) g.v[pos] = a >= 8 ? 1 : 0;
    }
    break;
  }
  return g;
}
}  // namespace

int font_metrics(FontMetric *o, int max) {
  int n = 0;
  for (int k = 0; k < Fonts::kAllCount && n < max; k++) {
    const Fonts::Font &f = *Fonts::kAll[k];
    Glyph H = decode(f, 'H'), x = decode(f, 'x'), z = decode(f, '0'), d = decode(f, '-');
    Glyph l = decode(f, 'l');
    if (!l.ok) l = decode(f, '1');
    const int digit = z.ok ? z.height() : 0;
    o[n] = {f.name, f.h, H.ok ? H.height() : digit, digit, x.ok ? x.height() : 0, l.ok ? l.stem_width() : 0,
            d.ok ? d.bar_thickness() : 0, 0};
    o[n].stroke = o[n].stem < o[n].bar ? o[n].stem : o[n].bar;
    n++;
  }
  return n;
}
