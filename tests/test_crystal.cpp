#include "core/crystal.hpp"
#include "core/orientation.hpp"
#include "core/rng.hpp"
#include "test.hpp"

using namespace ophan;

TEST(hex_prism_geometry) {
    Crystal c = makeHexPrism(1.0);
    CHECK(c.faces().size() == 8);
    CHECK(c.isConsistent());
    double side = 2 * 0.5 * std::tan(deg2rad(30));
    double hexArea = 1.5 * std::sqrt(3.0) * side * side;
    for (const Face& f : c.faces()) {
        if (f.plane.kind == FaceKind::Prism) CHECK_NEAR(f.area, side * 1.0, 1e-12);
        if (f.plane.kind == FaceKind::Basal) CHECK_NEAR(f.area, hexArea, 1e-12);
    }
    CHECK_NEAR(c.volume(), hexArea * 1.0, 1e-12);
    // Closed surface: sum of area-weighted normals vanishes.
    Vec3 s{};
    for (const Face& f : c.faces()) s += f.plane.normal * f.area;
    CHECK_NEAR(length(s), 0, 1e-12);
}

TEST(pyramidal_crystal) {
    Crystal c = makePyramidal(1.0, 0.5, 0.3);
    CHECK(c.faces().size() == 20);
    CHECK(c.isConsistent());
    Vec3 s{};
    for (const Face& f : c.faces()) s += f.plane.normal * f.area;
    CHECK_NEAR(length(s), 0, 1e-12);
    // Pyramidal face normal makes 62 deg with the c-axis (face at 28 deg to it).
    for (const Face& f : c.faces())
        if (f.plane.kind == FaceKind::Pyramidal) CHECK_NEAR(rad2deg(std::acos(std::fabs(f.plane.normal.z))), 62.0, 1e-9);
}

TEST(unbounded_planes_rejected) {
    std::vector<Plane> planes;
    for (int k = 0; k < 6; ++k) {
        double phi = deg2rad(60.0 * k);
        planes.push_back({{std::cos(phi), std::sin(phi), 0}, 0.5});
    }
    bool threw = false;
    try {
        Crystal::fromPlanes(planes, "open tube");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(cauchy_mean_projected_area) {
    // For a convex body in uniformly random orientation, mean shadow area = S/4.
    for (double ca : {0.2, 1.0, 4.0}) {
        Crystal c = makeHexPrism(ca);
        Rng rng(11);
        OrientationParams o{OrientationMode::Random};
        double sum = 0;
        const int N = 400000;
        for (int i = 0; i < N; ++i) sum += c.projectedArea(sampleOrientation(o, rng).mulT({0, 0, -1}));
        CHECK_NEAR(sum / N / (c.surfaceArea() / 4), 1.0, 0.005);
    }
}

TEST(entry_face_sampling) {
    Crystal c = makeHexPrism(1.0);
    Vec3 d = normalize(Vec3{0.3, -0.2, -1});
    std::vector<double> hits(c.faces().size(), 0.0);
    Rng rng(5);
    const int N = 400000;
    for (int i = 0; i < N; ++i) hits[static_cast<size_t>(c.sampleEntryFace(d, rng.uniform()))] += 1;
    double total = c.projectedArea(d);
    for (size_t i = 0; i < hits.size(); ++i) {
        double expect = std::max(0.0, -dot(c.faces()[i].plane.normal, d)) * c.faces()[i].area / total;
        CHECK_NEAR(hits[i] / N, expect, 0.005);
    }
    // Sampled points lie on their face.
    for (int i = 0; i < 1000; ++i) {
        int f = static_cast<int>(i % c.faces().size());
        Vec3 p = c.samplePointOnFace(f, rng.uniform(), rng.uniform(), rng.uniform());
        CHECK_NEAR(dot(p, c.faces()[static_cast<size_t>(f)].plane.normal), c.faces()[static_cast<size_t>(f)].plane.offset, 1e-12);
        for (const Face& g : c.faces()) CHECK(dot(p, g.plane.normal) <= g.plane.offset + 1e-12);
    }
}
