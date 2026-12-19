#pragma once
// Equirectangular radiance map over the whole sky sphere (PRD §6.6).
//
// Column 0 starts at azimuth 0 (north), azimuth increases eastward with x.
// Row 0 is the zenith, the last row the nadir.
//
// Normalization: after dividing by the total launched-ray weight and the pixel
// solid angle, the map is the scattering phase function divided by 4*pi
// (units sr^-1, integrates to 1 over the sphere for a lossless job). The
// renderer multiplies it by sun irradiance and the cloud's scattering factor.
#include <vector>

#include "core/math.hpp"

namespace ophan {

class SkyMap {
public:
    SkyMap(int width = 2048, int height = 1024);
    int width() const { return w_; }
    int height() const { return h_; }

    void deposit(const Vec3& skyDir, const Vec3& rgb);
    void merge(const SkyMap& o);
    void addLaunchedWeight(double w) { launchedWeight_ += w; }
    double launchedWeight() const { return launchedWeight_; }

    // Normalized radiance (see header comment), linear sRGB, row-major RGB floats.
    std::vector<float> normalized() const;

    // Bilinear lookup into a normalized image of this map's size.
    static Vec3 sample(const std::vector<float>& img, int w, int h, const Vec3& dir);

private:
    int w_, h_;
    std::vector<double> acc_;
    double launchedWeight_ = 0;
};

}  // namespace ophan
