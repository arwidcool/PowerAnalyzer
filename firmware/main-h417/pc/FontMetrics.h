#pragma once
// Glyph metrics measured from the real bitmap fonts (src/display/Fonts.cpp), in pixels at scale 1.
// A pixel counts as ink when its 4-bit alpha is 8 or more.
struct FontMetric {
  const char *name;
  int cell_h;     // line box height (asc + desc)
  int cap_h;      // 'H' (fonts with capitals) or '0' (digit fonts)
  int digit_h;    // '0'
  int x_h;        // 'x' (fonts with lower case, else 0)
  int stem;       // vertical stem width of 'l' or '1'
  int bar;        // horizontal bar thickness ('-')
  int stroke;     // min(stem, bar)
};
int font_metrics(FontMetric *out, int max);   // one entry per Fonts::kAll
