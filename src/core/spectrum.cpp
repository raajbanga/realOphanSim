#include "core/spectrum.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ophan {

namespace {
double lobe(double x, double mu, double s1, double s2) {
    double t = (x - mu) / (x < mu ? s1 : s2);
    return std::exp(-0.5 * t * t);
}
}  // namespace

Vec3 cieXyz1931(double l) {
    double x = 1.056 * lobe(l, 599.8, 37.9, 31.0) + 0.362 * lobe(l, 442.0, 16.0, 26.7) -
               0.065 * lobe(l, 501.1, 20.4, 26.2);
    double y = 0.821 * lobe(l, 568.8, 46.9, 40.5) + 0.286 * lobe(l, 530.9, 16.3, 31.1);
    double z = 1.217 * lobe(l, 437.0, 11.8, 36.0) + 0.681 * lobe(l, 459.0, 26.0, 13.8);
    return {x, y, z};
}

double solarSpectrum(double l) {
    constexpr double h = 6.62607015e-34, c = 2.99792458e8, k = 1.380649e-23, T = 5778.0;
    double lm = l * 1e-9;
    double b = (2 * h * c * c) / (lm * lm * lm * lm * lm) / (std::exp(h * c / (lm * k * T)) - 1.0);
    return b * 1e-13;  // arbitrary scale
}

Vec3 xyzToLinearSrgb(const Vec3& v) {
    return {3.2404542 * v.x - 1.5371385 * v.y - 0.4985314 * v.z,
            -0.9692660 * v.x + 1.8760108 * v.y + 0.0415560 * v.z,
            0.0556434 * v.x - 0.2040259 * v.y + 1.0572252 * v.z};
}

SpectralSampler::SpectralSampler(double minNm, double maxNm) : minNm_(minNm), maxNm_(maxNm) {
    if (!(maxNm > minNm)) throw std::runtime_error("bad wavelength range");
    int n = std::max(1, static_cast<int>(std::ceil(maxNm - minNm)));
    double step = (maxNm - minNm) / n;
    cdf_.resize(static_cast<size_t>(n) + 1);
    cdf_[0] = 0;
    double sumS = 0, sumSY = 0;
    Vec3 sumSXyz{};
    for (int i = 0; i < n; ++i) {
        double l = minNm + (i + 0.5) * step;
        double s = solarSpectrum(l);
        cdf_[static_cast<size_t>(i) + 1] = cdf_[static_cast<size_t>(i)] + s;
        Vec3 xyz = cieXyz1931(l);
        sumS += s;
        sumSY += s * xyz.y;
        sumSXyz += xyz * s;
    }
    for (double& c : cdf_) c /= cdf_.back();
    // Normalize so the sun's luminance is 1, then white-balance it to sRGB white.
    invMeanY_ = sumS / sumSY;
    Vec3 sunRgb = xyzToLinearSrgb(sumSXyz / sumSY);
    whiteGain_ = {1.0 / sunRgb.x, 1.0 / sunRgb.y, 1.0 / sunRgb.z};
    sunRgbCheck_ = {sunRgb.x * whiteGain_.x, sunRgb.y * whiteGain_.y, sunRgb.z * whiteGain_.z};
}

double SpectralSampler::sample(double u) const {
    auto it = std::upper_bound(cdf_.begin(), cdf_.end(), u);
    size_t i = static_cast<size_t>(std::clamp<std::ptrdiff_t>(it - cdf_.begin(), 1, static_cast<std::ptrdiff_t>(cdf_.size()) - 1));
    double c0 = cdf_[i - 1], c1 = cdf_[i];
    double t = c1 > c0 ? (u - c0) / (c1 - c0) : 0.5;
    double step = (maxNm_ - minNm_) / static_cast<double>(cdf_.size() - 1);
    return minNm_ + (static_cast<double>(i - 1) + t) * step;
}

Vec3 SpectralSampler::rgbWeight(double l) const {
    Vec3 rgb = xyzToLinearSrgb(cieXyz1931(l) * invMeanY_);
    return {rgb.x * whiteGain_.x, rgb.y * whiteGain_.y, rgb.z * whiteGain_.z};
}

}  // namespace ophan
