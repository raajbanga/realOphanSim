#include "core/orientation.hpp"
#include "test.hpp"

using namespace ophan;

namespace {
constexpr int N = 200000;
const Vec3 kC{0, 0, 1};                                                  // crystal c-axis
const Vec3 kPrism0{1, 0, 0};                                             // prism face 0 normal
const Vec3 kAAxis{std::cos(deg2rad(30.0)), std::sin(deg2rad(30.0)), 0};  // vertex direction
}  // namespace

TEST(orientation_random_is_uniform) {
    Rng rng(1);
    OrientationParams p{OrientationMode::Random};
    std::vector<int> bins(10, 0);
    std::vector<int> az(12, 0);
    for (int i = 0; i < N; ++i) {
        Mat3 R = sampleOrientation(p, rng);
        CHECK_NEAR(dot(R.c0, R.c1), 0, 1e-12);
        CHECK_NEAR(dot(cross(R.c0, R.c1), R.c2), 1, 1e-12);  // proper rotation
        Vec3 c = R * kC;
        bins[std::min(9, static_cast<int>((c.z + 1) * 5))]++;
        az[std::min(11, static_cast<int>(azimuthOf(c) / kTwoPi * 12))]++;
    }
    for (int b : bins) CHECK_NEAR(b / double(N), 0.1, 0.005);  // cos(theta) uniform
    for (int b : az) CHECK_NEAR(b / double(N), 1 / 12.0, 0.004);
}

TEST(orientation_plate_tilt) {
    Rng rng(2);
    OrientationParams exact{OrientationMode::Plate, 0.0};
    for (int i = 0; i < 1000; ++i) CHECK_NEAR((sampleOrientation(exact, rng) * kC).z, 1, 1e-12);
    double sigma = 5.0;
    OrientationParams p{OrientationMode::Plate, sigma};
    double sumTilt = 0;
    for (int i = 0; i < N; ++i) sumTilt += rad2deg(std::acos(std::min(1.0, (sampleOrientation(p, rng) * kC).z)));
    CHECK_NEAR(sumTilt / N, sigma * std::sqrt(2 / kPi), 0.02 * sigma);  // half-normal mean
}

TEST(orientation_column_and_parry) {
    Rng rng(3);
    OrientationParams col{OrientationMode::Column, 0.0};
    std::vector<int> rollBins(6, 0);
    for (int i = 0; i < N; ++i) {
        Mat3 R = sampleOrientation(col, rng);
        CHECK_NEAR((R * kC).z, 0, 1e-12);
        // Roll is uniform: prism face 0 normal elevation angle spreads over the circle.
        Vec3 c = R * kC, f = R * kPrism0;
        Vec3 h = normalize(cross(Vec3{0, 0, 1}, c));
        double roll = std::atan2(dot(f, h), -f.z) + kPi;
        rollBins[std::min(5, static_cast<int>(roll / kTwoPi * 6))]++;
    }
    for (int b : rollBins) CHECK_NEAR(b / double(N), 1 / 6.0, 0.005);

    OrientationParams parry{OrientationMode::Parry, 0.0, 0.0};
    for (int i = 0; i < 1000; ++i) {
        Mat3 R = sampleOrientation(parry, rng);
        CHECK_NEAR((R * kC).z, 0, 1e-12);
        CHECK_NEAR(std::fabs((R * kPrism0).z), 1, 1e-12);  // prism faces 0/3 horizontal
    }
}

TEST(orientation_lowitz) {
    Rng rng(4);
    OrientationParams p{OrientationMode::Lowitz, 0, 0, 30.0};
    double sumSpin2 = 0;
    for (int i = 0; i < N; ++i) {
        Mat3 R = sampleOrientation(p, rng);
        Vec3 a = R * kAAxis;
        CHECK_NEAR(a.z, 0, 1e-12);  // a-axis stays horizontal
        double spin = rad2deg(std::asin(std::clamp(length(cross(R * kC, Vec3{0, 0, 1})), 0.0, 1.0)));
        sumSpin2 += spin * spin;
    }
    CHECK_NEAR(std::sqrt(sumSpin2 / N), 30.0, 1.0);
}
