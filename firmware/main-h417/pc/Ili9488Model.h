#pragma once
// Software ILI9488 (8080 8-bit write-only bus) for the PC. Interprets the real command
// stream. [I] marks behaviour inferred from the Ilitek datasheet, not measured on a panel.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

class Ili9488Model {
 public:
  static const int kW = 320;  // GRAM columns
  static const int kH = 480;  // GRAM rows

  Ili9488Model();
  void hw_reset();                           // RESET pin low->high
  void command(uint8_t c);                   // D/CX low byte
  void data(const uint8_t *p, size_t n);     // D/CX high bytes

  // State (read-only views for tests and lcdsim).
  uint8_t madctl() const { return madctl_; }
  uint8_t colmod() const { return colmod_; }
  bool display_on() const { return disp_on_; }
  bool sleeping() const { return sleep_; }
  bool inverted() const { return inv_; }
  bool te_on() const { return te_on_; }
  uint16_t sc() const { return sc_; }
  uint16_t ec() const { return ec_; }
  uint16_t sp() const { return sp_; }
  uint16_t ep() const { return ep_; }
  uint32_t pixels_written() const { return px_count_; }
  uint32_t unmodeled_count() const { return unmodeled_; }
  uint32_t warn_count() const { return warns_; }

  // GRAM pixel as 6-bit R,G,B (0..63), physical column c (0..319), row r (0..479).
  void gram_px(int c, int r, uint8_t rgb6[3]) const;

  // Physical image the glass shows: 320x480 RGB888. Blank (black) when sleeping or display off.
  void render_physical(std::vector<uint8_t> &rgb) const;
  // Logical frame as the driver addressed it (undo MADCTL MV/MX/MY): 320x480 or 480x320.
  void render_logical(std::vector<uint8_t> &rgb, int &w, int &h) const;

  // Byte-stream log: every command and data length. nullptr = off.
  void set_log(FILE *f) { log_ = f; }
  // Glass colour-filter order. MADCTL BGR swaps R/B in the chip; the picture is right only when the
  // BGR bit matches the glass. Default false = RGB glass [I]. lcdsim sets it from the board config.
  void set_glass_bgr(bool b) { glass_bgr_ = b; }

  static uint8_t expand6(uint8_t v6) { return (uint8_t)((v6 << 2) | (v6 >> 4)); }

 private:
  void reset_regs();
  void exec_params(uint8_t c);
  void begin_write(bool cont);
  void put_pixel(uint8_t r6, uint8_t g6, uint8_t b6);
  void logical_dims(int &w, int &h) const;
  void map_logical(int x, int y, int &c, int &r) const;
  void flush_log_data();
  void warn(const char *msg, unsigned v);

  std::vector<uint8_t> gram_;
  uint8_t cmd_;
  uint8_t params_[16];
  int nparams_;
  bool writing_;       // RAMWR/RAMWRC active
  uint8_t pix_[3];     // partial pixel bytes
  int pix_n_;
  uint16_t sc_, ec_, sp_, ep_;
  uint16_t x_, y_;     // logical pointer
  uint8_t madctl_, colmod_;
  bool disp_on_, sleep_, inv_, te_on_;
  uint32_t px_count_, unmodeled_, warns_;
  FILE *log_;
  uint32_t log_data_;  // data bytes since last command (for the log)
  bool in_reset_;
  bool glass_bgr_;
};
