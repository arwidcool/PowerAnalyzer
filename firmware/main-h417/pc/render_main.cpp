// lcdsim: runs the real src/display/ code (Ili9488, Gfx, TestScreens) through the PC bus into the
// software ILI9488 and writes PNGs. The task loop is driven as the board does: one pass per ms.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/display/FontPack.h"
#include "../src/display/Frame.h"
#include "../src/display/Gfx.h"
#include "../src/display/Home.h"
#include "../src/display/Ili9488.h"
#include "../src/display/Shot.h"
#include "../src/display/TestScreens.h"
#include "FontMetrics.h"
#include "GfxLog.h"
#include "Ili9488Model.h"
#include "LcdBus.h"
#include "LcdBusPc.h"
#include "board_config.h"
#include "png_write.h"

namespace {

uint32_t g_now = 0;                       // simulated ms
std::vector<uint16_t> g_fb;             // whole-screen render: text log, shot, the reference for the band path
std::vector<uint16_t> g_band;           // Frame's two band buffers, as on the board
Gfx g_gfx;
uint32_t g_mismatch = 0;
int g_scan = 0, g_rot = 0;
bool g_physical = false;
std::string g_textlog;                    // JSON of every text drawn
std::vector<std::string> g_screens_json;
std::vector<uint32_t> g_pack;             // FONTS.BIN, 4-byte aligned; the fonts point into it

// The same font pack the board reads from its SD card. Default: sdcard/FONTS.BIN next to pc/ (build.bat sets /FC,
// so __FILE__ is the full path of this file).
std::string default_fonts() {
  std::string f = __FILE__;
  size_t k = f.find_last_of("/\\");
  k = k == std::string::npos ? 0 : f.find_last_of("/\\", k - 1);
  return (k == std::string::npos ? std::string(".") : f.substr(0, k)) + "/sdcard/FONTS.BIN";
}

bool load_fonts(const std::string &path) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) { fprintf(stderr, "lcdsim: cannot open font pack %s\n", path.c_str()); return false; }
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (n <= 0) { fclose(f); fprintf(stderr, "lcdsim: empty font pack %s\n", path.c_str()); return false; }
  g_pack.assign(((size_t)n + 3) / 4, 0);
  size_t got = fread(g_pack.data(), 1, (size_t)n, f);
  fclose(f);
  FontPack::Status st = FontPack::load(reinterpret_cast<const uint8_t *>(g_pack.data()), (uint32_t)got);
  if (st != FontPack::Status::Ok) {
    fprintf(stderr, "lcdsim: font pack %s: %s\n", path.c_str(), FontPack::statusName(st));
    return false;
  }
  return true;
}

const char kUsage[] =
    "lcdsim: render the display code to PNG\n"
    "  lcdsim --list\n"
    "  lcdsim --screen NAME --out x.png\n"
    "  lcdsim --all --outdir DIR\n"
    "options:\n"
    "  --view logical|physical   logical (default) = the frame as drawn; physical = the 320x480 glass\n"
    "  --rot N                   rotation 0..3 (default: board config)\n"
    "  --scan 0|1                bands in panel scan order (default: board config)\n"
    "  --band PX                 pixels per band buffer (default: board config)\n"
    "  --bench N                 N frames of each animated screen through the band path, host frame times\n"
    "  --glass rgb|bgr           colour-filter order of the glass (default: board config BGR)\n"
    "  --log FILE                byte-stream log: every command, data lengths\n"
    "  --shot FILE --fmt RGB565|RGB666   also write a board-style SHOT stream of the frame buffer\n"
    "  --textlog FILE            JSON of every text run drawn (font, box, colours) and the font metrics\n"
    "  --te N                    TE edge every N polls (default 1)\n"
    "  --fonts FILE              font pack (default: sdcard/FONTS.BIN, the SD card file)\n";

uint32_t host_us() {
  static const auto t0 = std::chrono::steady_clock::now();
  return (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
}

bool pump(bool (*done)(), uint32_t max_ms) {
  for (uint32_t i = 0; i < max_ms; i++) {
    if (done()) return true;
    g_now++;
    Ili9488::task(g_now);
    Frame::task();
  }
  return done();
}
bool is_ready() { return Ili9488::ready(); }
bool is_flushed() { return !Frame::pending() && !Frame::busy() && Ili9488::ready(); }

void scene_test(Gfx &g, const void *s) { static_cast<const TestScreens::Screen *>(s)->draw(g); }

// The logical screen as the glass shows it, RGB888, whatever MADCTL the driver used: with scan order the rotation is
// in Frame, so it is undone here with the rotation's own MADCTL bits (same rule as Ili9488Model::map_logical).
void logical_rgb(std::vector<uint8_t> &out, int &w, int &h) {
  Ili9488Model &m = LcdBusPc::model();
  if (!g_scan) { m.render_logical(out, w, h); return; }
  std::vector<uint8_t> phys;
  m.render_physical(phys);
  const uint8_t b = Ili9488::rotationMadctl((uint8_t)g_rot);
  w = g_gfx.w(); h = g_gfx.h();
  out.assign((size_t)w * h * 3, 0);
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      int c = (b & 0x20) ? y : x, r = (b & 0x20) ? x : y;
      if (b & 0x40) c = Ili9488Model::kW - 1 - c;
      if (b & 0x80) r = Ili9488Model::kH - 1 - r;
      memcpy(&out[((size_t)y * w + x) * 3], &phys[((size_t)r * Ili9488Model::kW + c) * 3], 3);
    }
}

// The panel (model) must show exactly the whole-screen render: every pixel, RGB565 -> 6 bit as the glass gets it.
uint32_t compare_model() {
  std::vector<uint8_t> rgb;
  int w, h;
  logical_rgb(rgb, w, h);
  if (w != g_gfx.w() || h != g_gfx.h()) return 0xFFFFFFFFu;
  uint32_t bad = 0;
  for (int i = 0; i < w * h; i++) {
    const uint16_t c = g_fb[(size_t)i];
    const uint8_t r5 = (uint8_t)(c >> 11), g6 = (uint8_t)((c >> 5) & 63), b5 = (uint8_t)(c & 31);
    const uint8_t e[3] = {Ili9488Model::expand6((uint8_t)((r5 << 1) | (r5 >> 4))), Ili9488Model::expand6(g6),
                          Ili9488Model::expand6((uint8_t)((b5 << 1) | (b5 >> 4)))};
    if (memcmp(e, &rgb[(size_t)i * 3], 3) != 0) bad++;
  }
  return bad;
}

void snapshot(const char *path) {
  std::vector<uint8_t> rgb;
  int w, h;
  Ili9488Model &m = LcdBusPc::model();
  if (g_physical) {
    m.render_physical(rgb);
    w = Ili9488Model::kW;
    h = Ili9488Model::kH;
  } else {
    logical_rgb(rgb, w, h);
  }
  if (!png_write_rgb(path, w, h, rgb.data())) {
    fprintf(stderr, "lcdsim: cannot write %s\n", path);
    exit(1);
  }
}


// Board-style SHOT stream (src/display/Shot.h): RGB565 = the frame buffer bytes, little-endian.
bool write_shot(const char *path, const char *fmt) {
  std::vector<uint8_t> raw;
  const uint16_t w = g_gfx.w(), h = g_gfx.h();
  const uint16_t *fb = g_gfx.fb();
  if (!strcmp(fmt, "RGB565")) {
    for (uint32_t i = 0; i < (uint32_t)w * h; i++) {
      raw.push_back((uint8_t)(fb[i] & 0xFF));
      raw.push_back((uint8_t)(fb[i] >> 8));
    }
  } else if (!strcmp(fmt, "RGB666")) {
    for (uint32_t i = 0; i < (uint32_t)w * h; i++) {
      uint8_t r = (uint8_t)(fb[i] >> 11), g = (uint8_t)((fb[i] >> 5) & 63), b = (uint8_t)(fb[i] & 31);
      raw.push_back((uint8_t)(((r << 3) | (r >> 2)) & 0xFC));
      raw.push_back((uint8_t)(((g << 2) | (g >> 4)) & 0xFC));
      raw.push_back((uint8_t)(((b << 3) | (b >> 2)) & 0xFC));
    }
  } else {
    return false;
  }
  char head[96];
  // framing from the board's own code (Shot.cpp), so a header change shows up here
  int n = Shot::header(head, w, h, fmt, (uint32_t)raw.size(), Shot::crc32(0, raw.data(), (uint32_t)raw.size()));
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  fwrite(head, 1, (size_t)n, f);
  fwrite(raw.data(), 1, raw.size(), f);
  fwrite("\r\nSHOT END\r\n", 1, 12, f);
  fclose(f);
  return true;
}

std::string jesc(const std::string &s) {
  std::string o;
  for (char c : s) { if (c == '"' || c == '\\') o += '\\'; o += c; }
  return o;
}

void log_screen(const char *name) {
  std::string j = "{\"screen\":\"" + std::string(name) + "\",\"w\":" + std::to_string(g_gfx.w()) +
                  ",\"h\":" + std::to_string(g_gfx.h()) + ",\"runs\":[";
  bool first = true;
  for (const TextRun &r : GfxLog::runs()) {
    char b[400];
    snprintf(b, sizeof b, "%s{\"font\":\"%s\",\"scale\":%d,\"x\":%d,\"y\":%d,\"w\":%d,\"h\":%d,\"fg\":%u,\"bg\":%u,\"bgExplicit\":%d,\"s\":\"",
             first ? "" : ",", r.font.c_str(), r.scale, r.x, r.y, r.w, r.h, r.fg, r.bg, r.bg_explicit ? 1 : 0);
    j += b + jesc(r.s) + "\"}";
    first = false;
  }
  g_screens_json.push_back(j + "]}");
}

// Band shot as the board does it (Frame::shot, one band per 'shot'), stitched: must equal the whole-screen render.
bool check_shot_bands() {
  std::vector<uint16_t> img;
  for (uint16_t y = 0; y < g_gfx.h();) {
    uint16_t rows = 0;
    uint32_t bytes = 0;
    const uint8_t *p = Frame::shot(y, rows, bytes);
    if (!p || rows == 0 || bytes != (uint32_t)rows * g_gfx.w() * 2u) return false;
    for (uint32_t i = 0; i < bytes / 2u; i++) img.push_back((uint16_t)(p[2 * i] | (p[2 * i + 1] << 8)));
    y = (uint16_t)(y + rows);
  }
  return img == g_fb;
}

bool render(const TestScreens::Screen &s, const char *out, const char *shot, const char *fmt) {
  g_gfx.begin(g_fb.data(), g_gfx.w(), g_gfx.h());
  g_gfx.clear(0);
  GfxLog::clear();
  GfxLog::enable(true);
  s.draw(g_gfx);
  GfxLog::enable(false);
  Frame::show(scene_test, &s);
  if (!pump(is_flushed, 20000)) {
    fprintf(stderr, "lcdsim: %s: frame not sent (state %s, busy %d)\n", s.name, Ili9488::stateName(), Frame::busy());
    return false;
  }
  const uint32_t bad = s.animated ? 0u : compare_model();   // animated: drawn at another time, nothing to compare
  if (bad) {
    fprintf(stderr, "lcdsim: %s: %u pixels on the panel differ from the whole-screen render\n", s.name, bad);
    g_mismatch += bad;
  }
  if (!s.animated && !check_shot_bands()) {
    fprintf(stderr, "lcdsim: %s: band shot differs from the whole-screen render\n", s.name);
    g_mismatch++;
  }
  snapshot(out);
  log_screen(s.name);
  if (shot && !write_shot(shot, fmt)) return false;
  return true;
}

// Live home updates: only the parts Home::changed() names go to the panel. After each step the panel must equal a
// whole-screen render of the new values.
void scene_home(Gfx &g, const void *v) { Home::draw(g, *static_cast<const Home::View *>(v)); }
bool check_dirty() {
  static Home::View shown = Home::kMockup;
  Home::View steps[6];
  for (auto &v : steps) v = Home::kMockup;
  strcpy(steps[0].v, "14.999");  strcpy(steps[0].i, "2.999"); strcpy(steps[0].iUnit, "A");
  strcpy(steps[1].out, "OUT OFF"); steps[1].outOn = false; steps[1].mode[0] = 0; steps[1].pills[0] = "FAULT";
  strcpy(steps[2].vset, "1.000"); strcpy(steps[2].lim, "20"); strcpy(steps[2].limUnit, " mA");
  strcpy(steps[3].p, "--"); strcpy(steps[3].e, "1.0"); strcpy(steps[3].range, "LOW"); steps[3].hold = true;
  strcpy(steps[4].v, "0.001");
  steps[5] = Home::kMockup;
  shown = Home::kMockup;
  Frame::animate(false);
  Frame::show(scene_home, &shown);
  if (!pump(is_flushed, 20000)) return false;
  uint32_t sent0 = LcdBusPc::model().pixels_written();
  for (const Home::View &v : steps) {
    Frame::Rect r[Home::kParts];
    const uint8_t n = Home::changed(shown, v, r);
    shown = v;
    for (uint8_t i = 0; i < n; i++) Frame::dirty(r[i]);
    if (!pump(is_flushed, 20000)) return false;
    g_gfx.begin(g_fb.data(), g_gfx.w(), g_gfx.h());
    Home::draw(g_gfx, v);
    const uint32_t bad = compare_model();
    const uint32_t px = LcdBusPc::model().pixels_written() - sent0;
    sent0 = LcdBusPc::model().pixels_written();
    printf("dirty step: %u parts, %u px sent (%.1f %% of a frame), %u differ\n", n, px,
           100.0 * px / (g_gfx.w() * g_gfx.h()), bad);
    if (bad) return false;
  }
  return true;
}

// Host frame times of the band path: relative cost only (the V3F figures come from tools/rv32cycles).
int run_bench(int n) {
  int rc = 0;
  for (uint8_t i = 0; i < TestScreens::kCount; i++) {
    const TestScreens::Screen &s = TestScreens::kScreens[i];
    if (!s.animated && strcmp(s.name, "home") != 0) continue;
    Frame::show(scene_test, &s);
    Frame::animate(true);
    Frame::clearStats();
    for (int f = 0; f < n; f++) {
      if (!pump(is_ready, 5000)) return 1;
      do { g_now++; Ili9488::task(g_now); Frame::task(); } while (Frame::busy());
    }
    Frame::animate(false);
    const Frame::Stats &st = Frame::stats();
    printf("bench %-6s frames %u bands %u draw last %u us worst %u us\n", s.name, st.frames, st.bands, st.drawUs,
           st.drawWorstUs);
  }
  return rc;
}

}  // namespace

int main(int argc, char **argv) {
  const char *screen = nullptr, *out = nullptr, *outdir = nullptr, *logf = nullptr, *shot = nullptr;
  const char *fmt = "RGB565";
  bool all = false, list = false;
  std::string fonts = default_fonts();
  int rot = CFG_LCD_ROTATION;
  int scan = CFG_LCD_SCAN_ORDER;
  uint32_t band_px = CFG_LCD_BAND_PX;
  int bench = 0;
  bool glass_bgr = CFG_LCD_BGR != 0;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> const char * {
      if (i + 1 >= argc) { fputs(kUsage, stderr); exit(2); }
      return argv[++i];
    };
    if (a == "--list") list = true;
    else if (a == "--all") all = true;
    else if (a == "--screen") screen = next();
    else if (a == "--out") out = next();
    else if (a == "--outdir") outdir = next();
    else if (a == "--log") logf = next();
    else if (a == "--shot") shot = next();
    else if (a == "--fmt") fmt = next();
    else if (a == "--rot") rot = atoi(next());
    else if (a == "--scan") scan = atoi(next());
    else if (a == "--band") band_px = (uint32_t)atoi(next());
    else if (a == "--bench") bench = atoi(next());
    else if (a == "--textlog") g_textlog = next();
    else if (a == "--te") LcdBusPc::set_te_every((uint32_t)atoi(next()));
    else if (a == "--fonts") fonts = next();
    else if (a == "--glass") glass_bgr = !strcmp(next(), "bgr");
    else if (a == "--view") g_physical = !strcmp(next(), "physical");
    else { fputs(kUsage, stderr); return 2; }
  }
  if (list) {
    for (uint8_t i = 0; i < TestScreens::kCount; i++)
      printf("%-8s %s\n", TestScreens::kScreens[i].name, TestScreens::kScreens[i].what);
    return 0;
  }
  if (!all && !(screen && out)) { fputs(kUsage, stderr); return 2; }
  if (!load_fonts(fonts)) return 1;
  if (all && !outdir) { fputs(kUsage, stderr); return 2; }
  if (screen && !TestScreens::find(screen)) { fprintf(stderr, "lcdsim: unknown screen %s\n", screen); return 2; }

  if (logf) {
    FILE *f = fopen(logf, "w");
    if (!f) { fprintf(stderr, "lcdsim: cannot open %s\n", logf); return 1; }
    LcdBusPc::set_log(f);
  }
  LcdBusPc::model().set_glass_bgr(glass_bgr);

  // Board start: bus, then the driver init script, driven by task() until ready.
  LcdBus::begin();
  Ili9488::Config c = {};
  c.w = CFG_LCD_W; c.h = CFG_LCD_H; c.rotation = (uint8_t)rot; c.scan = (uint8_t)scan; c.bgr = CFG_LCD_BGR; c.invert = CFG_LCD_INVERT;
  c.frmctr1 = CFG_LCD_FRMCTR1; c.rtna = CFG_LCD_RTNA;
  c.reset_low_ms = CFG_LCD_RESET_LOW_MS; c.reset_wait_ms = CFG_LCD_RESET_WAIT_MS;
  c.slpout_wait_ms = CFG_LCD_SLPOUT_WAIT_MS;
  Ili9488::begin(c, g_now);
  if (!pump(is_ready, 5000)) { fprintf(stderr, "lcdsim: init did not finish (state %s)\n", Ili9488::stateName()); return 1; }

  const uint16_t lw = (rot & 1) ? CFG_LCD_H : CFG_LCD_W, lh = (rot & 1) ? CFG_LCD_W : CFG_LCD_H;
  g_fb.assign((size_t)lw * lh, 0);
  g_gfx.begin(g_fb.data(), lw, lh);
  g_band.assign(2u * (size_t)band_px, 0);
  Frame::begin(g_band.data(), (uint32_t)g_band.size(), lw, lh, (uint8_t)rot, scan != 0, host_us);
  g_scan = scan; g_rot = rot;
  GfxLog::enable(false);
  if (bench) return run_bench(bench);

  int rc = 0;
  if (all && !check_dirty()) { fprintf(stderr, "lcdsim: live home partial update differs\n"); g_mismatch++; }
  if (all) {
    for (uint8_t i = 0; i < TestScreens::kCount; i++) {
      std::string p = std::string(outdir) + "/" + TestScreens::kScreens[i].name + ".png";
      std::string sp = shot ? std::string(shot) + "." + TestScreens::kScreens[i].name + ".bin" : "";
      if (render(TestScreens::kScreens[i], p.c_str(), shot ? sp.c_str() : nullptr, fmt))
        printf("%s %ux%u -> %s\n", TestScreens::kScreens[i].name, g_gfx.w(), g_gfx.h(), p.c_str());
      else rc = 1;
    }
  } else if (render(*TestScreens::find(screen), out, shot, fmt)) {
    printf("%s %ux%u -> %s\n", screen, g_gfx.w(), g_gfx.h(), out);
  } else rc = 1;
  if (!g_textlog.empty()) {
    FILE *f = fopen(g_textlog.c_str(), "w");
    if (!f) { fprintf(stderr, "lcdsim: cannot open %s\n", g_textlog.c_str()); return 1; }
    FontMetric fm[16];
    int n = font_metrics(fm, 16);
    fprintf(f, "{\"fonts\":{");
    for (int i = 0; i < n; i++)
      fprintf(f, "%s\"%s\":{\"cell_h\":%d,\"cap_h\":%d,\"digit_h\":%d,\"x_h\":%d,\"stem\":%d,\"bar\":%d,\"stroke\":%d}",
              i ? "," : "", fm[i].name, fm[i].cell_h, fm[i].cap_h, fm[i].digit_h, fm[i].x_h, fm[i].stem, fm[i].bar, fm[i].stroke);
    fprintf(f, "},\"screens\":[");
    for (size_t i = 0; i < g_screens_json.size(); i++) fprintf(f, "%s\n%s", i ? "," : "", g_screens_json[i].c_str());
    fprintf(f, "\n]}\n");
    fclose(f);
  }
  const Ili9488Model &m = LcdBusPc::model();
  fprintf(stderr, "lcdsim: %.1f s sim, %u px, %u unmodeled cmds, %u warnings, %u pixels differ\n", g_now / 1000.0,
          m.pixels_written(), m.unmodeled_count(), m.warn_count(), g_mismatch);
  return rc || g_mismatch ? 1 : 0;
}
