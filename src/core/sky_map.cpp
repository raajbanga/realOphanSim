#include "core/sky_map.hpp"

#include <algorithm>
#include <cmath>

namespace ophan {

SkyMap::SkyMap(int width, int height) : w_(width), h_(height), acc_(static_cast<size_t>(width) * height * 3, 0.0) {}

void SkyMap::deposit(const Vec3& d, const Vec3& rgb) {
    double u = azimuthOf(d) / kTwoPi;
    double v = (kPi / 2 - elevationOf(d)) / kPi;
    int x = std::min(w_ - 1, static_cast<int>(u * w_));
    int y = std::min(h_ - 1, static_cast<int>(v * h_));
    size_t i = (static_cast<size_t>(y) * w_ + x) * 3;
    acc_[i] += rgb.x;
    acc_[i + 1] += rgb.y;
    acc_[i + 2] += rgb.z;
}

void SkyMap::merge(const SkyMap& o) {
    for (size_t i = 0; i < acc_.size(); ++i) acc_[i] += o.acc_[i];
    launchedWeight_ += o.launchedWeight_;
}

std::vector<float> SkyMap::normalized() const {
    std::vector<float> out(acc_.size());
    double dPhi = kTwoPi / w_;
    for (int y = 0; y < h_; ++y) {
        double eTop = kPi / 2 - kPi * y / h_;
        double eBot = kPi / 2 - kPi * (y + 1) / h_;
        double solidAngle = dPhi * (std::sin(eTop) - std::sin(eBot));
        double scale = 1.0 / (launchedWeight_ * solidAngle);
        for (int x = 0; x < w_; ++x)
            for (int c = 0; c < 3; ++c) {
                size_t i = (static_cast<size_t>(y) * w_ + x) * 3 + c;
                out[i] = static_cast<float>(acc_[i] * scale);
            }
    }
    return out;
}

Vec3 SkyMap::sample(const std::vector<float>& img, int w, int h, const Vec3& d) {
    double fx = azimuthOf(d) / kTwoPi * w - 0.5;
    double fy = (kPi / 2 - elevationOf(d)) / kPi * h - 0.5;
    int x0 = static_cast<int>(std::floor(fx)), y0 = static_cast<int>(std::floor(fy));
    double tx = fx - x0, ty = fy - y0;
    auto px = [&](int x, int y) {
        x = ((x % w) + w) % w;
        y = std::clamp(y, 0, h - 1);
        size_t i = (static_cast<size_t>(y) * w + x) * 3;
        return Vec3{img[i], img[i + 1], img[i + 2]};
    };
    return px(x0, y0) * ((1 - tx) * (1 - ty)) + px(x0 + 1, y0) * (tx * (1 - ty)) + px(x0, y0 + 1) * ((1 - tx) * ty) +
           px(x0 + 1, y0 + 1) * (tx * ty);
}

}  // namespace ophan
