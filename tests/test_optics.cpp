#include "core/optics.hpp"
#include "core/spectrum.hpp"
#include "core/rng.hpp"
#include "test.hpp"

using namespace ophan;

TEST(ice_index_table) {
    CHECK_NEAR(iceRefractiveIndex(550), 1.3110, 1e-9);
    CHECK_NEAR(iceRefractiveIndex(555), 1.3108, 1e-9);
    CHECK_NEAR(iceRefractiveIndex(400), 1.3194, 1e-9);
    for (double l = 390; l < 750; l += 1) CHECK(iceRefractiveIndex(l + 1) <= iceRefractiveIndex(l));
}

TEST(fresnel_normal_incidence) {
    double n = 1.31;
    double expected = std::pow((n - 1) / (n + 1), 2);
    CHECK_NEAR(fresnelReflectance(1, n, 1.0), expected, 1e-12);
    CHECK_NEAR(fresnelReflectance(n, 1, 1.0), expected, 1e-12);
}

TEST(fresnel_brewster_angle) {
    double n = 1.31;
    double thB = std::atan(n);
    double ci = std::cos(thB), ct = std::cos(kPi / 2 - thB);
    double rs = (ci - n * ct) / (ci + n * ct);
    CHECK_NEAR(fresnelReflectance(1, n, ci), 0.5 * rs * rs, 1e-12);  // R_p vanishes
}

TEST(fresnel_energy_conservation) {
    for (double n : {1.3065, 1.311, 1.3194})
        for (double deg = 0; deg < 90; deg += 0.5) {
            double c = std::cos(deg2rad(deg));
            CHECK_NEAR(fresnelReflectance(1, n, c) + fresnelTransmittance(1, n, c), 1.0, 1e-12);
            CHECK_NEAR(fresnelReflectance(n, 1, c) + fresnelTransmittance(n, 1, c), 1.0, 1e-12);
        }
    // Grazing incidence reflects everything; beyond the critical angle TIR.
    CHECK_NEAR(fresnelReflectance(1, 1.31, 0.0), 1.0, 1e-12);
    double crit = std::asin(1 / 1.31);
    CHECK_NEAR(fresnelReflectance(1.31, 1, std::cos(crit + 0.01)), 1.0, 0);
    CHECK(fresnelReflectance(1.31, 1, std::cos(crit - 0.01)) < 1.0);
}

TEST(snell_vector_form) {
    double n = 1.31;
    Vec3 normal{0, 0, 1};
    for (double deg = 0; deg < 89; deg += 7) {
        double th = deg2rad(deg);
        Vec3 d{std::sin(th), 0, -std::cos(th)};
        auto t = refract(d, normal, 1 / n);
        CHECK(t.has_value());
        double sinT = std::sqrt(t->x * t->x + t->y * t->y);
        CHECK_NEAR(sinT, std::sin(th) / n, 1e-12);
        CHECK_NEAR(t->y, 0, 1e-15);  // stays in the plane of incidence
        CHECK(t->z < 0);
        CHECK_NEAR(length(*t), 1, 1e-12);
    }
    // TIR going out of ice past the critical angle.
    double th = std::asin(1 / n) + 0.01;
    CHECK(!refract({std::sin(th), 0, -std::cos(th)}, normal, n).has_value());
}

TEST(spectrum_cmf_and_white_point) {
    CHECK_NEAR(cieXyz1931(555).y, 1.0, 0.01);
    CHECK_NEAR(cieXyz1931(600).x, 1.06, 0.03);
    CHECK_NEAR(cieXyz1931(445).z, 1.78, 0.05);
    SpectralSampler s;
    CHECK_NEAR(s.sunRgb().x, 1, 1e-9);
    CHECK_NEAR(s.sunRgb().y, 1, 1e-9);
    CHECK_NEAR(s.sunRgb().z, 1, 1e-9);
    // Monte Carlo average of sampled ray colors approaches the sun's white.
    Rng rng(3);
    Vec3 sum{};
    const int N = 400000;
    for (int i = 0; i < N; ++i) sum += s.rgbWeight(s.sample(rng.uniform()));
    CHECK_NEAR(sum.x / N, 1, 0.01);
    CHECK_NEAR(sum.y / N, 1, 0.01);
    CHECK_NEAR(sum.z / N, 1, 0.01);
    for (int i = 0; i < 1000; ++i) {
        double l = s.sample(rng.uniform());
        CHECK(l >= 380 && l <= 720);
    }
}
