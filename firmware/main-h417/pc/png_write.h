#pragma once
#include <cstdint>
#include <vector>

// Dependency-free PNG writer: 8-bit RGB, stored (uncompressed) deflate blocks.
bool png_write_rgb(const char *path, int w, int h, const uint8_t *rgb);
std::vector<uint8_t> png_encode_rgb(int w, int h, const uint8_t *rgb);
uint32_t png_crc32(const uint8_t *p, size_t n, uint32_t crc = 0);
uint32_t png_adler32(const uint8_t *p, size_t n, uint32_t a = 1);
