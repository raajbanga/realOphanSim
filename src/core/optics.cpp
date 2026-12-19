#include "core/optics.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace ophan {

namespace {
// Warren & Brandt (2008), real part, wavelength in micrometers.
struct IndexRow {
    double um, n;
};
constexpr IndexRow kIce[] = {
    {0.350, 1.3249}, {0.390, 1.3203}, {0.400, 1.3194}, {0.410, 1.3185}, {0.420, 1.3177}, {0.430, 1.3170},
    {0.440, 1.3163}, {0.450, 1.3157}, {0.460, 1.3151}, {0.470, 1.3145}, {0.480, 1.3140}, {0.490, 1.3135},
    {0.500, 1.3130}, {0.510, 1.3126}, {0.520, 1.3121}, {0.530, 1.3117}, {0.540, 1.3114}, {0.550, 1.3110},
    {0.560, 1.3106}, {0.570, 1.3103}, {0.580, 1.3100}, {0.590, 1.3097}, {0.600, 1.3094}, {0.610, 1.3091},
    {0.620, 1.3088}, {0.630, 1.3085}, {0.640, 1.3083}, {0.650, 1.3080}, {0.660, 1.3078}, {0.670, 1.3076},
    {0.680, 1.3073}, {0.690, 1.3071}, {0.700, 1.3069}, {0.710, 1.3067}, {0.720, 1.3065}, {0.730, 1.3062},
    {0.740, 1.3060}, {0.750, 1.3059},
};
}  // namespace

double iceRefractiveIndex(double wavelengthNm) {
    double um = wavelengthNm * 1e-3;
    constexpr size_t N = std::size(kIce);
    if (um <= kIce[0].um) return kIce[0].n;
    if (um >= kIce[N - 1].um) return kIce[N - 1].n;
    size_t i = 1;
    while (kIce[i].um < um) ++i;
    double t = (um - kIce[i - 1].um) / (kIce[i].um - kIce[i - 1].um);
    return kIce[i - 1].n + t * (kIce[i].n - kIce[i - 1].n);
}

std::optional<Vec3> refract(const Vec3& d, const Vec3& n, double eta) {
    double cosI = -dot(d, n);
    double k = 1.0 - eta * eta * (1.0 - cosI * cosI);
    if (k < 0) return std::nullopt;
    return normalize(d * eta + n * (eta * cosI - std::sqrt(k)));
}

double fresnelReflectance(double n1, double n2, double cosI) {
    cosI = std::clamp(cosI, 0.0, 1.0);
    double sinT = n1 / n2 * std::sqrt(std::max(0.0, 1.0 - cosI * cosI));
    if (sinT >= 1.0) return 1.0;
    double cosT = std::sqrt(1.0 - sinT * sinT);
    double rs = (n1 * cosI - n2 * cosT) / (n1 * cosI + n2 * cosT);
    double rp = (n1 * cosT - n2 * cosI) / (n1 * cosT + n2 * cosI);
    return 0.5 * (rs * rs + rp * rp);
}

double fresnelTransmittance(double n1, double n2, double cosI) {
    cosI = std::clamp(cosI, 0.0, 1.0);
    double sinT = n1 / n2 * std::sqrt(std::max(0.0, 1.0 - cosI * cosI));
    if (sinT >= 1.0) return 0.0;
    double cosT = std::sqrt(1.0 - sinT * sinT);
    double ts = 2 * n1 * cosI / (n1 * cosI + n2 * cosT);
    double tp = 2 * n1 * cosI / (n2 * cosI + n1 * cosT);
    double beam = (n2 * cosT) / (n1 * cosI);  // intensity and beam-area factor
    if (cosI == 0) return 0.0;
    return 0.5 * beam * (ts * ts + tp * tp);
}

}  // namespace ophan
