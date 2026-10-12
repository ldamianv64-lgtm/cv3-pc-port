#pragma once
#include <cstdint>
#include <string>

// Writes an RGB image (0xRRGGBB pixels) as an uncompressed PNG.
bool write_png(const std::string& path, const uint32_t* pixels, int width, int height);
