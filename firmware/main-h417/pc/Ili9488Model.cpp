#include "Ili9488Model.h"

#include <cstring>

namespace {
const uint8_t kMY = 0x80, kMX = 0x40, kMV = 0x20, kBGR = 0x08;
}

Ili9488Model::Ili9488Model() : log_(nullptr), log_data_(0), in_reset_(false), glass_bgr_(false) {
  gram_.assign((size_t)kW * kH * 3, 0);  // power-up GRAM is undefined on silicon; black here [I]
  px_count_ = unmodeled_ = warns_ = 0;
  reset_regs();
}

void Ili9488Model::reset_regs() {
  cmd_ = 0;
  nparams_ = 0;
  writing_ = false;
  pix_n_ = 0;
  sc_ = 0;
  ec_ = kW - 1;
  sp_ = 0;
  ep_ = kH - 1;
  x_ = y_ = 0;
  madctl_ = 0;
  colmod_ = 0x66;  // reset value 0x66 [I]
  disp_on_ = false;
  sleep_ = true;
  inv_ = false;
  te_on_ = false;
}

void Ili9488Model::hw_reset() {
  if (log_) fprintf(log_, "HWRESET\n");
  reset_regs();
}

void Ili9488Model::warn(const char *msg, unsigned v) {
  warns_++;
  if (log_) fprintf(log_, "  WARN %s (0x%X)\n", msg, v);
}

void Ili9488Model::flush_log_data() {
  if (log_ && log_data_) fprintf(log_, "  data %u bytes\n", (unsigned)log_data_);
  log_data_ = 0;
}

void Ili9488Model::logical_dims(int &w, int &h) const {
  if (madctl_ & kMV) { w = kH; h = kW; } else { w = kW; h = kH; }
}

// Logical (x,y) -> GRAM column/row. MV transposes, then MX/MY mirror the GRAM address [I].
void Ili9488Model::map_logical(int x, int y, int &c, int &r) const {
  if (madctl_ & kMV) { c = y; r = x; } else { c = x; r = y; }
  if (madctl_ & kMX) c = kW - 1 - c;
  if (madctl_ & kMY) r = kH - 1 - r;
}

void Ili9488Model::begin_write(bool cont) {
  writing_ = true;
  pix_n_ = 0;
  if (!cont) {
    x_ = sc_;
    y_ = sp_;
  }
}

void Ili9488Model::put_pixel(uint8_t r6, uint8_t g6, uint8_t b6) {
  int w, h;
  logical_dims(w, h);
  if (x_ < w && y_ < h) {
    int c, r;
    map_logical(x_, y_, c, r);
    uint8_t *g = &gram_[(r * kW + c) * 3];
    if (((madctl_ & kBGR) != 0) != glass_bgr_) { g[0] = b6; g[1] = g6; g[2] = r6; }
    else { g[0] = r6; g[1] = g6; g[2] = b6; }
  }
  px_count_++;
  if (x_ >= ec_) {
    x_ = sc_;
    y_ = (y_ >= ep_) ? sp_ : (uint16_t)(y_ + 1);
  } else {
    x_++;
  }
}

void Ili9488Model::command(uint8_t c) {
  if (in_reset_) return;
  flush_log_data();
  if (log_) fprintf(log_, "CMD 0x%02X\n", c);
  if (writing_ && pix_n_) warn("partial pixel dropped", (unsigned)pix_n_);
  writing_ = false;
  pix_n_ = 0;
  cmd_ = c;
  nparams_ = 0;
  switch (c) {
    case 0x00: break;  // NOP
    case 0x01: reset_regs(); break;  // SWRESET: registers; GRAM kept [I]
    case 0x10: sleep_ = true; break;
    case 0x11: sleep_ = false; break;
    case 0x13: break;  // NORON
    case 0x20: inv_ = false; break;
    case 0x21: inv_ = true; break;
    case 0x28: disp_on_ = false; break;
    case 0x29: disp_on_ = true; break;
    case 0x2C: begin_write(false); break;
    case 0x3C: begin_write(true); break;
    case 0x34: te_on_ = false; break;
    case 0x2A: case 0x2B: case 0x36: case 0x3A: case 0x35:
      break;  // parameters follow
    default:
      unmodeled_++;
      if (log_) fprintf(log_, "  unmodeled command, ignored\n");
      break;
  }
}

void Ili9488Model::exec_params(uint8_t c) {
  switch (c) {
    case 0x2A:
      if (nparams_ == 4) {
        uint16_t s = (uint16_t)((params_[0] << 8) | params_[1]);
        uint16_t e = (uint16_t)((params_[2] << 8) | params_[3]);
        if (s > e || e >= 480) { warn("CASET out of range or SC>EC", e); return; }
        sc_ = s; ec_ = e;
      }
      break;
    case 0x2B:
      if (nparams_ == 4) {
        uint16_t s = (uint16_t)((params_[0] << 8) | params_[1]);
        uint16_t e = (uint16_t)((params_[2] << 8) | params_[3]);
        if (s > e || e >= 480) { warn("PASET out of range or SP>EP", e); return; }
        sp_ = s; ep_ = e;
      }
      break;
    case 0x36:
      madctl_ = params_[0];
      break;
    case 0x3A:
      colmod_ = params_[0];
      {
        unsigned dbi = colmod_ & 7;
        if (dbi != 5 && dbi != 6 && dbi != 7) warn("COLMOD not 16/18/24 bit", colmod_);
      }
      break;
    case 0x35:
      te_on_ = true;
      break;
    default: break;
  }
}

void Ili9488Model::data(const uint8_t *p, size_t n) {
  if (in_reset_) return;
  log_data_ += (uint32_t)n;
  if (!writing_) {
    // Parameter bytes for the current command; extra bytes of unmodeled commands are ignored.
    for (size_t i = 0; i < n; i++) {
      if (nparams_ < (int)sizeof params_) params_[nparams_++] = p[i];
      if (cmd_ == 0x2A || cmd_ == 0x2B) {
        if (nparams_ == 4) { exec_params(cmd_); }
      } else if (cmd_ == 0x36 || cmd_ == 0x3A || cmd_ == 0x35) {
        if (nparams_ == 1) exec_params(cmd_);
      }
    }
    return;
  }
  const unsigned dbi = colmod_ & 7;
  const int bpp = (dbi == 5) ? 2 : 3;
  if (dbi != 5 && dbi != 6 && dbi != 7) return;  // unsupported format: data ignored
  for (size_t i = 0; i < n; i++) {
    pix_[pix_n_++] = p[i];
    if (pix_n_ < bpp) continue;
    pix_n_ = 0;
    if (bpp == 2) {
      unsigned v = (unsigned)((pix_[0] << 8) | pix_[1]);
      unsigned r5 = (v >> 11) & 31, g6 = (v >> 5) & 63, b5 = v & 31;
      // 565 -> 666: low bit takes the MSB of the 5-bit value [I]
      put_pixel((uint8_t)((r5 << 1) | (r5 >> 4)), (uint8_t)g6, (uint8_t)((b5 << 1) | (b5 >> 4)));
    } else {
      put_pixel(pix_[0] >> 2, pix_[1] >> 2, pix_[2] >> 2);  // top 6 bits used
    }
  }
}

void Ili9488Model::gram_px(int c, int r, uint8_t rgb6[3]) const {
  const uint8_t *g = &gram_[(r * kW + c) * 3];
  rgb6[0] = g[0]; rgb6[1] = g[1]; rgb6[2] = g[2];
}

void Ili9488Model::render_physical(std::vector<uint8_t> &rgb) const {
  rgb.assign((size_t)kW * kH * 3, 0);
  if (!disp_on_ || sleep_) return;
  for (size_t i = 0; i < gram_.size(); i++) {
    uint8_t v = gram_[i];
    if (inv_) v ^= 63;
    rgb[i] = expand6(v);
  }
}

void Ili9488Model::render_logical(std::vector<uint8_t> &rgb, int &w, int &h) const {
  std::vector<uint8_t> phys;
  render_physical(phys);
  logical_dims(w, h);
  rgb.assign((size_t)w * h * 3, 0);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      int c, r;
      map_logical(x, y, c, r);
      memcpy(&rgb[((size_t)y * w + x) * 3], &phys[((size_t)r * kW + c) * 3], 3);
    }
}
