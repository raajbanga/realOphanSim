#pragma once
// Tileable fields precomputed once at startup (pure C++, no GPU).
#include <vector>

namespace ophan {

// Cirrostratus optical-thickness variation, n x n, tiling: zero mean, unit standard deviation,
// fibrous (stretched along +x, gently curving), with broad patches.
std::vector<float> makeCirrusField(int n);

// Wind-packed snow surface (sastrugi, drifts, fine grain), n x n, tiling: interleaved slopes
// (dh/dx, dh/dy) in meters per meter for a tile of tileMeters with relief std dev ampMeters.
std::vector<float> makeSnowSlopeField(int n, float tileMeters, float ampMeters);

}  // namespace ophan
