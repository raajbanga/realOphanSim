#include <cmath>
#include <vector>

#include "render/procedural.hpp"
#include "test.hpp"

using namespace ophan;

namespace {

// Mean absolute difference across the wrap seam (last column/row against the first) relative to the
// mean difference between interior neighbors: about 1 for a seamless tiling field.
double seamRatio(const std::vector<float>& f, int n, int stride, int channel) {
    auto at = [&](int x, int y) { return f[(static_cast<size_t>(y) * n + x) * stride + channel]; };
    double seamX = 0, seamY = 0, inner = 0;
    for (int i = 0; i < n; ++i) {
        seamX += std::fabs(at(n - 1, i) - at(0, i));
        seamY += std::fabs(at(i, n - 1) - at(i, 0));
        inner += std::fabs(at(n / 2, i) - at(n / 2 + 1, i)) + std::fabs(at(i, n / 2) - at(i, n / 2 + 1));
    }
    return std::max(seamX, seamY) / (inner / 2);
}

}  // namespace

TEST(cirrus_field_tiles_and_is_standardized) {
    const int n = 256;
    std::vector<float> f = makeCirrusField(n);
    double sum = 0, sq = 0;
    for (float x : f) sum += x;
    for (float x : f) sq += (x - sum / f.size()) * (x - sum / f.size());
    CHECK_NEAR(sum / f.size(), 0.0, 1e-4);
    CHECK_NEAR(std::sqrt(sq / f.size()), 1.0, 1e-4);
    CHECK(seamRatio(f, n, 1, 0) < 1.5);
}

TEST(snow_slope_field_tiles) {
    const int n = 256;
    std::vector<float> f = makeSnowSlopeField(n, 8.0f, 0.015f);
    CHECK(seamRatio(f, n, 2, 0) < 1.5);
    CHECK(seamRatio(f, n, 2, 1) < 1.5);
    double rms = 0;
    for (float x : f) rms += x * x;
    rms = std::sqrt(rms / f.size());
    CHECK(rms > 0.005 && rms < 0.2);  // gentle surface: slopes of a few degrees
}
