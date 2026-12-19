#pragma once
// Wavelength sampling and color conversion (PRD §6.5).
#include <vector>

#include "core/math.hpp"

namespace ophan {

// CIE 1931 2-degree color-matching functions, multi-lobe Gaussian fit of
// Wyman, Sloan & Shirley (2013), "Simple Analytic Approximations to the CIE XYZ
// Color Matching Functions", JCGT 2(2). Max error is well under 1% of peak.
Vec3 cieXyz1931(double wavelengthNm);

// Solar spectral irradiance shape, approximated by a 5778 K blackbody
// (relative units). Swap for a tabulated spectrum later if needed.
double solarSpectrum(double wavelengthNm);

// Linear sRGB (D65 primaries) from CIE XYZ.
Vec3 xyzToLinearSrgb(const Vec3& xyz);

// Samples wavelengths in [minNm, maxNm] proportional to the solar spectrum,
// and converts a sampled wavelength into a color weight such that the
// average weight over many samples equals the sun's own color, which is
// normalized to linear sRGB (1, 1, 1) (camera white-balanced to sunlight).
class SpectralSampler {
public:
    SpectralSampler(double minNm = 380.0, double maxNm = 720.0);
    double sample(double u) const;
    // Linear-sRGB weight of one ray of this wavelength (full-spectrum mode).
    Vec3 rgbWeight(double wavelengthNm) const;
    // Mean of rgbWeight over the spectrum, approx (1, 1, 1); exposed for tests.
    Vec3 sunRgb() const { return sunRgbCheck_; }

private:
    double minNm_, maxNm_;
    std::vector<double> cdf_;  // 1 nm steps
    Vec3 whiteGain_{1, 1, 1};
    double invMeanY_ = 1;
    Vec3 sunRgbCheck_{};
};

}  // namespace ophan
