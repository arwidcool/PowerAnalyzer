#include "png_write.h"

#include <cstdio>

uint32_t png_crc32(const uint8_t *p, size_t n, uint32_t crc) {
  static uint32_t tab[256];
  static bool init = false;
  if (!init) {
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i;
      for (int k = 0; k < 8; k++) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
      tab[i] = c;
    }
    init = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < n; i++) crc = tab[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

uint32_t png_adler32(const uint8_t *p, size_t n, uint32_t a) {
  uint32_t s1 = a & 0xFFFF, s2 = a >> 16;
  for (size_t i = 0; i < n; i++) {
    s1 = (s1 + p[i]) % 65521u;
    s2 = (s2 + s1) % 65521u;
  }
  return (s2 << 16) | s1;
}

static void put32(std::vector<uint8_t> &o, uint32_t v) {
  o.push_back((uint8_t)(v >> 24)); o.push_back((uint8_t)(v >> 16));
  o.push_back((uint8_t)(v >> 8));  o.push_back((uint8_t)v);
}

static void chunk(std::vector<uint8_t> &o, const char *type, const std::vector<uint8_t> &d) {
  put32(o, (uint32_t)d.size());
  size_t start = o.size();
  for (int i = 0; i < 4; i++) o.push_back((uint8_t)type[i]);
  o.insert(o.end(), d.begin(), d.end());
  put32(o, png_crc32(&o[start], o.size() - start));
}

std::vector<uint8_t> png_encode_rgb(int w, int h, const uint8_t *rgb) {
  std::vector<uint8_t> o = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  std::vector<uint8_t> ihdr;
  put32(ihdr, (uint32_t)w); put32(ihdr, (uint32_t)h);
  ihdr.push_back(8); ihdr.push_back(2); ihdr.push_back(0); ihdr.push_back(0); ihdr.push_back(0);
  chunk(o, "IHDR", ihdr);

  std::vector<uint8_t> raw;  // filter byte 0 + row
  raw.reserve((size_t)h * (1 + (size_t)w * 3));
  for (int y = 0; y < h; y++) {
    raw.push_back(0);
    raw.insert(raw.end(), rgb + (size_t)y * w * 3, rgb + (size_t)(y + 1) * w * 3);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  size_t pos = 0;
  do {
    size_t n = raw.size() - pos;
    if (n > 65535) n = 65535;
    bool last = (pos + n == raw.size());
    z.push_back(last ? 1 : 0);
    z.push_back((uint8_t)(n & 0xFF)); z.push_back((uint8_t)(n >> 8));
    z.push_back((uint8_t)(~n & 0xFF)); z.push_back((uint8_t)((~n >> 8) & 0xFF));
    z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + n);
    pos += n;
  } while (pos < raw.size());
  put32(z, png_adler32(raw.data(), raw.size()));
  chunk(o, "IDAT", z);
  chunk(o, "IEND", {});
  return o;
}

bool png_write_rgb(const char *path, int w, int h, const uint8_t *rgb) {
  std::vector<uint8_t> o = png_encode_rgb(w, h, rgb);
  FILE *f = fopen(path, "wb");
  if (!f) return false;
  bool ok = fwrite(o.data(), 1, o.size(), f) == o.size();
  return fclose(f) == 0 && ok;
}
