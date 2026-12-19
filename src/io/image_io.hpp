#pragma once
// Dependency-light image writers: uncompressed OpenEXR (float RGB) and 16-bit PNG.
#include <string>
#include <vector>

namespace ophan {

// rgb: row-major, 3 floats per pixel, linear. Returns false on I/O error.
bool writeExrRgb(const std::string& path, int width, int height, const std::vector<float>& rgb);

// rgb: row-major, 3 floats per pixel, already display-encoded in [0, 1].
bool writePng16Rgb(const std::string& path, int width, int height, const std::vector<float>& rgb);

// Linear -> sRGB transfer function.
float srgbEncode(float linear);

}  // namespace ophan
