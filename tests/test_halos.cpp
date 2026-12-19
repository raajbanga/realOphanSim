// End-to-end physics checks of the tracer, including the M1 acceptance criteria.
#include <algorithm>
#include <functional>
#include <limits>

#include "core/optics.hpp"
#include "core/path_class.hpp"
#include "core/sky_map.hpp"
#include "core/tracer.hpp"
#include "test.hpp"

using namespace ophan;

namespace {

using Filter = std::function<bool(const RaySample&)>;

// Histogram of ray weight vs angular distance from the sun center.
std::vector<double> angleHistogram(const PreparedJob& pj, uint64_t n, double binDeg, double maxDeg,
                                   const Filter& keep = nullptr) {
    const auto nb = static_cast<size_t>(maxDeg / binDeg);
    const Vec3 sun = pj.sunDir();
    using H = std::vector<double>;
    return runParallel<H>(
        pj, n, 42, 0, [&] { return H(nb, 0.0); },
        [&](H& h, const RaySample& s) {
            if (!s.valid || (keep && !keep(s))) return;
            auto b = static_cast<size_t>(rad2deg(angleBetween(s.skyDir, sun)) / binDeg);
            if (b < nb) h[b] += s.weight;
        },
        [](H& a, H& b) {
            for (size_t i = 0; i < a.size(); ++i) a[i] += b[i];
        });
}

// Location of the sharpest rise in [lo, hi] degrees: the halo's inner edge.
double risingEdge(const std::vector<double>& h, double binDeg, double lo, double hi) {
    auto i0 = static_cast<size_t>(lo / binDeg) + 1, i1 = static_cast<size_t>(hi / binDeg);
    double best = -std::numeric_limits<double>::infinity();
    size_t bi = i0;
    for (size_t i = i0; i <= i1 && i < h.size(); ++i) {
        double jump = h[i] - h[i - 1];
        if (jump > best) {
            best = jump;
            bi = i;
        }
    }
    return (static_cast<double>(bi) + 0.5) * binDeg;
}

double minDeviation(double n, double prismDeg) {
    double A = deg2rad(prismDeg);
    return rad2deg(2 * std::asin(n * std::sin(A / 2)) - A);
}

// Bravais: azimuthal offset of the sun dog's inner edge for horizontal plates.
double sundogAzimuth(double n, double elevDeg) {
    double h = deg2rad(elevDeg);
    double nEff = std::sqrt(n * n - std::sin(h) * std::sin(h)) / std::cos(h);
    return rad2deg(2 * std::asin(nEff / 2)) - 60.0;
}

SimJob randomJob(double mono, bool pointSun) {
    SimJob job;
    job.populations.push_back({makeHexPrism(1.0), {OrientationMode::Random}, 1.0});
    job.sun.elevationDeg = 20;
    job.sun.pointSource = pointSun;
    job.monoWavelengthNm = mono;
    return job;
}

}  // namespace

// ---------------------------------------------------------------- fast tests

TEST(trace_energy_and_normalization) {
    SimJob job = randomJob(550, true);
    job.maxInteractions = 1000;
    PreparedJob pj(job);
    struct Acc {
        SkyMap map{512, 256};
        double dropped = 0;
    };
    Acc a = runParallel<Acc>(
        pj, 2'000'000, 9, 0, [] { return Acc{}; },
        [](Acc& a, const RaySample& s) {
            a.map.addLaunchedWeight(s.weight);
            if (!s.valid) { a.dropped += s.weight; return; }
            CHECK_NEAR(length(s.skyDir), 1, 1e-9);
            a.map.deposit(s.skyDir, s.rgb);
        },
        [](Acc& a, Acc& b) { a.map.merge(b.map); a.dropped += b.dropped; });
    CHECK(a.dropped / a.map.launchedWeight() < 1e-4);
    // Mean cross-section weight is 1.
    CHECK_NEAR(a.map.launchedWeight() / 2e6, 1.0, 0.005);
    // The normalized map integrates to 1 over the sphere (energy is conserved).
    std::vector<float> img = a.map.normalized();
    double integral = 0;
    for (int y = 0; y < 256; ++y) {
        double eTop = kPi / 2 - kPi * y / 256, eBot = kPi / 2 - kPi * (y + 1) / 256;
        double dOmega = kTwoPi / 512 * (std::sin(eTop) - std::sin(eBot));
        for (int x = 0; x < 512; ++x) integral += img[(static_cast<size_t>(y) * 512 + x) * 3 + 1] * dOmega;
    }
    CHECK_NEAR(integral, 1.0, 1e-3);

    // With the default limit of 8 interactions only a small fraction is dropped.
    PreparedJob pj8(randomJob(550, true));
    double drop8 = runParallel<double>(
        pj8, 1'000'000, 3, 0, [] { return 0.0; },
        [](double& d, const RaySample& s) { if (!s.valid) d += s.weight; },
        [](double& a, double& b) { a += b; });
    std::printf("    dropped at 8 interactions: %.3f%%\n", 100 * drop8 / 1e6);
    CHECK(drop8 / 1e6 < 0.02);
}

TEST(plate_elevation_preserved_by_vertical_faces) {
    // Light through two vertical prism faces keeps its elevation exactly.
    SimJob job;
    job.populations.push_back({makeHexPrism(0.2), {OrientationMode::Plate, 0.0}, 1.0});
    job.sun.elevationDeg = 25;
    job.sun.pointSource = true;
    job.monoWavelengthNm = 550;
    PreparedJob pj(job);
    const Crystal& c = pj.job().populations[0].crystal;
    double maxErr = runParallel<double>(
        pj, 300'000, 5, 0, [] { return 0.0; },
        [&](double& m, const RaySample& s) {
            if (s.valid && classifyPath(c, s.path) == PathClass::Prism60)
                m = std::max(m, std::fabs(rad2deg(elevationOf(s.skyDir)) - 25.0));
        },
        [](double& a, double& b) { a = std::max(a, b); });
    CHECK(maxErr < 1e-9);
}

// ---------------------------------------------------------- M1 acceptance

ACCEPTANCE(m1_22_degree_halo_edge_550nm) {
    const double n = iceRefractiveIndex(550), expect = minDeviation(n, 60);
    PreparedJob pj(randomJob(550, true));
    auto h = angleHistogram(pj, 40'000'000, 0.02, 60);
    double edge = risingEdge(h, 0.02, 19, 25);
    std::printf("    22 deg halo inner edge: %.3f deg (analytic min deviation %.3f, n=%.4f)\n", edge, expect, n);
    CHECK_NEAR(edge, expect, 0.05);
    CHECK_NEAR(edge, 21.8, 0.2);  // PRD tolerance
}

ACCEPTANCE(m1_46_degree_halo_edge_550nm) {
    const double n = iceRefractiveIndex(550), expect = minDeviation(n, 90);
    PreparedJob pj(randomJob(550, true));
    auto h = angleHistogram(pj, 40'000'000, 0.05, 60);
    double edge = risingEdge(h, 0.05, 43, 49);
    std::printf("    46 deg halo inner edge: %.3f deg (analytic min deviation %.3f)\n", edge, expect);
    CHECK_NEAR(edge, expect, 0.1);
    CHECK_NEAR(edge, 45.7, 0.3);  // PRD tolerance
}

ACCEPTANCE(m1_red_inner_edge_blue_outer_fringe) {
    PreparedJob pj(randomJob(0, true));  // full spectrum, point sun isolates dispersion
    const Vec3 sun = pj.sunDir();
    constexpr double bin = 0.05;
    constexpr size_t nb = 1200;
    struct Acc {
        std::vector<double> w = std::vector<double>(nb, 0.0), wl = std::vector<double>(nb, 0.0);
        std::vector<Vec3> rgb = std::vector<Vec3>(nb);
    };
    Acc a = runParallel<Acc>(
        pj, 30'000'000, 7, 0, [] { return Acc{}; },
        [&](Acc& a, const RaySample& s) {
            if (!s.valid) return;
            auto b = static_cast<size_t>(rad2deg(angleBetween(s.skyDir, sun)) / bin);
            if (b >= nb) return;
            a.w[b] += s.weight;
            a.wl[b] += s.weight * s.wavelengthNm;
            a.rgb[b] += s.rgb;
        },
        [](Acc& a, Acc& b) {
            for (size_t i = 0; i < nb; ++i) { a.w[i] += b.w[i]; a.wl[i] += b.wl[i]; a.rgb[i] += b.rgb[i]; }
        });
    auto band = [&](double lo, double hi, double& meanWl, Vec3& rgb) {
        double w = 0, wl = 0;
        rgb = {};
        for (auto i = static_cast<size_t>(lo / bin); i < static_cast<size_t>(hi / bin); ++i) {
            w += a.w[i]; wl += a.wl[i]; rgb += a.rgb[i];
        }
        meanWl = wl / w;
    };
    double wlInner, wlOuter, wlFar;
    Vec3 cInner, cOuter, cFar;
    band(21.60, 21.85, wlInner, cInner);  // only long wavelengths can reach inside 21.85
    band(22.55, 23.10, wlOuter, cOuter);  // blue's minimum deviation sits here
    band(25.00, 28.00, wlFar, cFar);
    std::printf("    mean wavelength: inner edge %.1f nm, outer fringe %.1f nm, far tail %.1f nm\n", wlInner, wlOuter, wlFar);
    std::printf("    B/R ratio:       inner edge %.3f, outer fringe %.3f, far tail %.3f\n", cInner.z / cInner.x,
                cOuter.z / cOuter.x, cFar.z / cFar.x);
    CHECK(wlInner > 600);
    CHECK(cInner.x > cInner.z * 1.5);            // red inner edge
    CHECK(wlOuter < wlFar);                      // outer fringe bluer than the halo tail
    CHECK(cOuter.z / cOuter.x > cFar.z / cFar.x);
}

ACCEPTANCE(m1_sundogs_outside_halo_and_moving_out) {
    const double n = iceRefractiveIndex(550), halo = minDeviation(n, 60);
    double prevAz = 0;
    for (double elev : {5.0, 20.0, 40.0, 55.0, 60.0}) {
        SimJob job;
        // Thick plate-oriented crystals: thin plates send most high-sun rays into a basal face first.
        job.populations.push_back({makeHexPrism(2.0), {OrientationMode::Plate, 0.0}, 1.0});
        job.sun.elevationDeg = elev;
        job.sun.pointSource = true;
        job.monoWavelengthNm = 550;
        PreparedJob pj(job);
        const Crystal& c = pj.job().populations[0].crystal;
        const double sunAz = rad2deg(azimuthOf(pj.sunDir()));
        struct Acc {
            double minAz = 1e9, minDist = 1e9;
            uint64_t count = 0;
        };
        Acc a = runParallel<Acc>(
            pj, 4'000'000, 11, 0, [] { return Acc{}; },
            [&](Acc& a, const RaySample& s) {
                if (!s.valid || classifyPath(c, s.path) != PathClass::Prism60) return;
                double d = std::fabs(rad2deg(azimuthOf(s.skyDir)) - sunAz);
                if (d > 180) d = 360 - d;
                a.minAz = std::min(a.minAz, d);
                a.minDist = std::min(a.minDist, rad2deg(angleBetween(s.skyDir, pj.sunDir())));
                ++a.count;
            },
            [](Acc& a, Acc& b) {
                a.minAz = std::min(a.minAz, b.minAz);
                a.minDist = std::min(a.minDist, b.minDist);
                a.count += b.count;
            });
        double expect = sundogAzimuth(n, elev);
        std::printf("    sun %4.1f deg: sun dog azimuth offset %.3f deg (Bravais %.3f), distance %.2f deg, %llu rays\n",
                    elev, a.minAz, expect, a.minDist, static_cast<unsigned long long>(a.count));
        CHECK(a.count > 100);
        CHECK_NEAR(a.minAz, expect, 0.1);
        CHECK(a.minDist > halo - 0.01);  // outside (or, at the horizon, on) the 22 deg halo
        CHECK(a.minAz > prevAz);
        prevAz = a.minAz;
    }
}

ACCEPTANCE(m1_sundogs_vanish_near_61_degrees) {
    const double n = iceRefractiveIndex(550);
    const double cutoff = rad2deg(std::asin(std::sqrt((4 - n * n) / 3)));
    std::printf("    analytic cutoff at 550 nm: %.2f deg\n", cutoff);
    CHECK_NEAR(cutoff, 61.0, 0.5);
    for (double elev : {cutoff - 0.5, cutoff + 0.3, 62.0, 70.0}) {
        SimJob job;
        // Thick plate-oriented crystals: thin plates send most high-sun rays into a basal face first.
        job.populations.push_back({makeHexPrism(2.0), {OrientationMode::Plate, 0.0}, 1.0});
        job.sun.elevationDeg = elev;
        job.sun.pointSource = true;
        job.monoWavelengthNm = 550;
        PreparedJob pj(job);
        const Crystal& c = pj.job().populations[0].crystal;
        uint64_t count = runParallel<uint64_t>(
            pj, 4'000'000, 13, 0, [] { return uint64_t{0}; },
            [&](uint64_t& k, const RaySample& s) {
                if (s.valid && classifyPath(c, s.path) == PathClass::Prism60) ++k;
            },
            [](uint64_t& a, uint64_t& b) { a += b; });
        std::printf("    sun %.2f deg: %llu sun dog rays\n", elev, static_cast<unsigned long long>(count));
        if (elev < cutoff) CHECK(count > 0);
        else CHECK(count == 0);
    }
}

// Informational: the edges as they appear in a real (full spectrum, 0.53 deg sun) image.
ACCEPTANCE(m1_report_full_spectrum_edges) {
    PreparedJob pj(randomJob(0, false));
    auto h = angleHistogram(pj, 40'000'000, 0.05, 60);
    std::printf("    full spectrum + sun disc: 22 deg edge %.2f deg, 46 deg edge %.2f deg (informational)\n",
                risingEdge(h, 0.05, 19, 25), risingEdge(h, 0.05, 43, 49));
}
