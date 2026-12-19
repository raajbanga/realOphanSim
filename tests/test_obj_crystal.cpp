#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

#include "core/crystal.hpp"
#include "core/obj_crystal.hpp"
#include "test.hpp"

using namespace ophan;

namespace {

// Hexagonal prism mesh: two hexagons (vertices at 30 + 60k deg, apothem 0.5) and six quads.
void hexMesh(double h, std::vector<Vec3>& v, std::vector<std::vector<int>>& f) {
    double r = 0.5 / std::cos(deg2rad(30));
    for (int z = 0; z < 2; ++z)
        for (int k = 0; k < 6; ++k) {
            double a = deg2rad(30 + 60 * k);
            v.push_back({r * std::cos(a), r * std::sin(a), z ? h / 2 : -h / 2});
        }
    f.push_back({5, 4, 3, 2, 1, 0});
    f.push_back({6, 7, 8, 9, 10, 11});
    for (int k = 0; k < 6; ++k) f.push_back({k, (k + 1) % 6, 6 + (k + 1) % 6, 6 + k});
}

}  // namespace

TEST(obj_hex_prism_matches_builtin) {
    std::vector<Vec3> v;
    std::vector<std::vector<int>> f;
    hexMesh(2.0, v, f);
    Crystal c = crystalFromMesh(v, f, "mesh column");
    Crystal ref = makeHexPrism(2.0);
    CHECK(c.faces().size() == 8);
    CHECK(c.isConsistent());
    // Scale is normalized, so compare a scale-free shape measure: volume / area^1.5.
    CHECK_NEAR(c.volume() / std::pow(c.surfaceArea(), 1.5), ref.volume() / std::pow(ref.surfaceArea(), 1.5), 1e-9);
    // Faces are labeled as ice faces, so path classes work.
    int prism = 0, basal = 0;
    for (const Face& face : c.faces()) {
        prism += face.plane.kind == FaceKind::Prism;
        basal += face.plane.kind == FaceKind::Basal;
    }
    CHECK(prism == 6 && basal == 2);
}

TEST(obj_rejects_non_convex) {
    // An L-shaped prism (concave notch).
    std::vector<Vec3> v = {{0, 0, 0}, {2, 0, 0}, {2, 1, 0}, {1, 1, 0}, {1, 2, 0}, {0, 2, 0},
                           {0, 0, 1}, {2, 0, 1}, {2, 1, 1}, {1, 1, 1}, {1, 2, 1}, {0, 2, 1}};
    std::vector<std::vector<int>> f = {{5, 4, 3, 2, 1, 0}, {6, 7, 8, 9, 10, 11}};
    for (int k = 0; k < 6; ++k) f.push_back({k, (k + 1) % 6, 6 + (k + 1) % 6, 6 + k});
    bool threw = false;
    try {
        crystalFromMesh(v, f, "L");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

TEST(obj_file_parsing) {
    const char* path = "test_cube.obj";
    {
        std::ofstream o(path);
        o << "# cube\nv -1 -1 -1\nv 1 -1 -1\nv 1 1 -1\nv -1 1 -1\nv -1 -1 1\nv 1 -1 1\nv 1 1 1\nv -1 1 1\n"
             "vn 0 0 1\nf 4//1 3//1 2//1 1//1\nf 5 6 7 8\nf 1/1 2/1 6/1 5/1\nf 2 3 7 6\nf 3 4 8 7\nf -4 -8 -5 -1\n";
    }
    Crystal c = loadObjCrystal(path);
    std::remove(path);
    CHECK(c.faces().size() == 6);
    CHECK(c.name() == "test_cube");
    CHECK(c.isConsistent());
}

TEST(obj_example_crystals_load) {
    for (const char* name : {"triangular_plate", "scalene_column"}) {
        Crystal c = loadObjCrystal(std::string(OPHAN_SOURCE_DIR) + "/assets/crystals/" + name + ".obj");
        int prism = 0, basal = 0;
        for (const Face& face : c.faces()) {
            prism += face.plane.kind == FaceKind::Prism;
            basal += face.plane.kind == FaceKind::Basal;
        }
        CHECK(c.faces().size() == 8 && prism == 6 && basal == 2);
        CHECK(c.isConsistent());
    }
}
