#pragma once
// Ice crystals as convex polyhedra defined by face planes (PRD §6.1).
//
// Crystal frame: c-axis = +z. Prism face k has its outward normal at azimuth
// k*60 deg in the xy plane, so prism faces 0 and 3 are normal to +x / -x and the
// hexagon's vertices (the a-axes) lie at 30 + k*60 deg.
//
// Size convention: the face-to-face width of the hexagon is 1 (apothem 0.5).
// Aspect ratio c/a = prism length / face-to-face width, so plates have c/a < 1
// and columns c/a > 1. Geometric optics is scale-free, so absolute size is irrelevant.
#include <cstdint>
#include <string>
#include <vector>

#include "core/math.hpp"

namespace ophan {

enum class FaceKind : uint8_t { Prism, Basal, Pyramidal, Custom };

struct Plane {
    Vec3 normal;    // outward, unit length
    double offset;  // plane: dot(normal, p) == offset; interior: dot(normal, p) <= offset
    FaceKind kind = FaceKind::Custom;
    int8_t kindIndex = 0;  // prism 0..5, basal 0 (top, +z) / 1 (bottom), pyramidal 0..11
};

struct Face {
    Plane plane;
    std::vector<Vec3> polygon;  // convex, counter-clockwise seen from outside
    double area = 0;
    std::vector<double> triangleCdf;  // fan triangles from polygon[0], for uniform sampling
};

class Crystal {
public:
    // Builds face polygons by clipping each plane against all others.
    // Planes that end up with (near) zero area are dropped. Throws if the
    // planes do not bound a finite, non-empty solid.
    static Crystal fromPlanes(std::vector<Plane> planes, std::string name);

    const std::vector<Face>& faces() const { return faces_; }
    const std::string& name() const { return name_; }
    double surfaceArea() const { return surfaceArea_; }
    double volume() const { return volume_; }

    // Geometric cross-section seen by light traveling along unit direction d.
    double projectedArea(const Vec3& d) const;

    // Pick a face lit by light traveling along d, with probability
    // proportional to its projected area. u in [0, 1). Returns -1 if none.
    int sampleEntryFace(const Vec3& d, double u) const;

    // Uniform random point on face f.
    Vec3 samplePointOnFace(int f, double u1, double u2, double u3) const;

    // True if every vertex of every face satisfies every plane (convexity check).
    bool isConsistent(double eps = 1e-9) const;

private:
    std::vector<Face> faces_;
    std::string name_;
    double surfaceArea_ = 0;
    double volume_ = 0;
};

// Hexagonal prism; plate if cOverA < 1, column if > 1.
Crystal makeHexPrism(double cOverA);

// Hexagonal prism with pyramidal caps (PRD §6.1).
//  prismCOverA:   length of the prism section / face-to-face width
//  topFraction, bottomFraction: how much of each full pyramid is kept, 0 = none
//      (flat basal face), 1 = complete point. Values in [0, 1).
//  pyramidAngleDeg: angle between pyramidal face and the c-axis
//      (28 deg for the common {10-11} faces of ice).
Crystal makePyramidal(double prismCOverA, double topFraction, double bottomFraction,
                      double pyramidAngleDeg = 28.0);

const char* faceKindName(FaceKind k);

}  // namespace ophan
