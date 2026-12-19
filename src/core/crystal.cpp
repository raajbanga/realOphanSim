#include "core/crystal.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace ophan {

namespace {

// Sutherland-Hodgman: keep the part of a convex polygon with dot(n, p) <= d.
std::vector<Vec3> clipPolygon(const std::vector<Vec3>& poly, const Vec3& n, double d) {
    std::vector<Vec3> out;
    if (poly.empty()) return out;
    out.reserve(poly.size() + 1);
    for (size_t i = 0; i < poly.size(); ++i) {
        const Vec3& a = poly[i];
        const Vec3& b = poly[(i + 1) % poly.size()];
        double da = dot(n, a) - d;
        double db = dot(n, b) - d;
        bool ina = da <= 0, inb = db <= 0;
        if (ina) out.push_back(a);
        if (ina != inb) {
            double t = da / (da - db);
            out.push_back(a + (b - a) * t);
        }
    }
    return out;
}

double polygonArea(const std::vector<Vec3>& poly, const Vec3& n) {
    Vec3 acc{};
    for (size_t i = 0; i < poly.size(); ++i) acc += cross(poly[i], poly[(i + 1) % poly.size()]);
    return 0.5 * std::fabs(dot(acc, n));
}

}  // namespace

const char* faceKindName(FaceKind k) {
    switch (k) {
        case FaceKind::Prism: return "prism";
        case FaceKind::Basal: return "basal";
        case FaceKind::Pyramidal: return "pyramidal";
        case FaceKind::Custom: return "custom";
    }
    return "?";
}

Crystal Crystal::fromPlanes(std::vector<Plane> planes, std::string name) {
    Crystal c;
    c.name_ = std::move(name);
    double maxOffset = 0;
    for (auto& p : planes) {
        p.normal = normalize(p.normal);
        maxOffset = std::max(maxOffset, std::fabs(p.offset));
    }
    if (maxOffset <= 0) throw std::runtime_error("crystal planes must have positive offsets");
    const double big = 100.0 * maxOffset;
    const double areaEps = 1e-10 * maxOffset * maxOffset;

    for (size_t i = 0; i < planes.size(); ++i) {
        const Plane& pl = planes[i];
        Vec3 u = anyPerpendicular(pl.normal);
        Vec3 v = cross(pl.normal, u);  // (u, v, n) right-handed -> CCW seen from outside
        Vec3 o = pl.normal * pl.offset;
        std::vector<Vec3> poly = {o + (-u - v) * big, o + (u - v) * big, o + (u + v) * big, o + (-u + v) * big};
        for (size_t j = 0; j < planes.size() && !poly.empty(); ++j) {
            if (j == i) continue;
            poly = clipPolygon(poly, planes[j].normal, planes[j].offset);
        }
        if (poly.size() < 3) continue;
        // Reject faces still touching the initial huge square: solid is unbounded.
        for (const Vec3& p : poly)
            if (length(p - o) > 0.5 * big) throw std::runtime_error("crystal planes do not bound a finite solid");
        double area = polygonArea(poly, pl.normal);
        if (area <= areaEps) continue;

        Face f;
        f.plane = pl;
        f.polygon = std::move(poly);
        f.area = area;
        double acc = 0;
        for (size_t k = 1; k + 1 < f.polygon.size(); ++k) {
            acc += 0.5 * length(cross(f.polygon[k] - f.polygon[0], f.polygon[k + 1] - f.polygon[0]));
            f.triangleCdf.push_back(acc);
        }
        for (double& x : f.triangleCdf) x /= acc;
        c.faces_.push_back(std::move(f));
    }
    if (c.faces_.size() < 4) throw std::runtime_error("crystal has fewer than 4 faces");
    if (c.faces_.size() > 250) throw std::runtime_error("crystal has too many faces (max 250)");

    for (const Face& f : c.faces_) {
        c.surfaceArea_ += f.area;
        c.volume_ += f.area * f.plane.offset / 3.0;  // pyramids from origin (origin must be inside)
    }
    if (c.volume_ <= 0) throw std::runtime_error("crystal has non-positive volume");
    return c;
}

double Crystal::projectedArea(const Vec3& d) const {
    double a = 0;
    for (const Face& f : faces_) {
        double c = -dot(f.plane.normal, d);
        if (c > 0) a += f.area * c;
    }
    return a;
}

int Crystal::sampleEntryFace(const Vec3& d, double u) const {
    double total = projectedArea(d);
    if (total <= 0) return -1;
    double target = u * total, acc = 0;
    int last = -1;
    for (size_t i = 0; i < faces_.size(); ++i) {
        double c = -dot(faces_[i].plane.normal, d);
        if (c <= 0) continue;
        acc += faces_[i].area * c;
        last = static_cast<int>(i);
        if (target < acc) return last;
    }
    return last;
}

Vec3 Crystal::samplePointOnFace(int fi, double u1, double u2, double u3) const {
    const Face& f = faces_[static_cast<size_t>(fi)];
    size_t t = 0;
    while (t + 1 < f.triangleCdf.size() && u1 >= f.triangleCdf[t]) ++t;
    const Vec3& a = f.polygon[0];
    const Vec3& b = f.polygon[t + 1];
    const Vec3& c = f.polygon[t + 2];
    double su = std::sqrt(u2);
    return a * (1 - su) + b * (su * (1 - u3)) + c * (su * u3);
}

bool Crystal::isConsistent(double eps) const {
    for (const Face& f : faces_)
        for (const Vec3& p : f.polygon)
            for (const Face& g : faces_)
                if (dot(g.plane.normal, p) - g.plane.offset > eps) return false;
    return true;
}

namespace {
constexpr double kApothem = 0.5;

void addPrismFaces(std::vector<Plane>& planes) {
    for (int k = 0; k < 6; ++k) {
        double phi = deg2rad(60.0 * k);
        planes.push_back({{std::cos(phi), std::sin(phi), 0}, kApothem, FaceKind::Prism, static_cast<int8_t>(k)});
    }
}
}  // namespace

Crystal makeHexPrism(double cOverA) {
    if (!(cOverA > 0)) throw std::runtime_error("c/a must be positive");
    std::vector<Plane> planes;
    addPrismFaces(planes);
    double halfLen = 0.5 * cOverA * (2 * kApothem);
    planes.push_back({{0, 0, 1}, halfLen, FaceKind::Basal, 0});
    planes.push_back({{0, 0, -1}, halfLen, FaceKind::Basal, 1});
    return Crystal::fromPlanes(std::move(planes), cOverA < 1 ? "hex plate" : "hex column");
}

Crystal makePyramidal(double prismCOverA, double topFraction, double bottomFraction, double pyramidAngleDeg) {
    if (prismCOverA < 0) throw std::runtime_error("prism c/a must be >= 0");
    if (topFraction < 0 || topFraction >= 1 || bottomFraction < 0 || bottomFraction >= 1)
        throw std::runtime_error("pyramid fractions must be in [0, 1)");
    double alpha = deg2rad(pyramidAngleDeg);  // face-to-c-axis angle
    if (!(alpha > 0 && alpha < kPi / 2)) throw std::runtime_error("pyramid angle must be in (0, 90) deg");

    std::vector<Plane> planes;
    addPrismFaces(planes);
    double h2 = 0.5 * prismCOverA * (2 * kApothem);
    double fullPyramid = kApothem / std::tan(alpha);  // apex height above the prism end
    int8_t idx = 0;
    for (int side = 0; side < 2; ++side) {
        double frac = side == 0 ? topFraction : bottomFraction;
        if (frac <= 0) continue;
        double sz = side == 0 ? 1.0 : -1.0;
        for (int k = 0; k < 6; ++k) {
            double phi = deg2rad(60.0 * k);
            Vec3 n{std::cos(alpha) * std::cos(phi), std::cos(alpha) * std::sin(phi), sz * std::sin(alpha)};
            double off = std::cos(alpha) * kApothem + std::sin(alpha) * h2;
            planes.push_back({n, off, FaceKind::Pyramidal, idx++});
        }
    }
    double topZ = h2 + topFraction * fullPyramid;
    double botZ = h2 + bottomFraction * fullPyramid;
    planes.push_back({{0, 0, 1}, topZ, FaceKind::Basal, 0});
    planes.push_back({{0, 0, -1}, botZ, FaceKind::Basal, 1});
    return Crystal::fromPlanes(std::move(planes), "pyramidal");
}

}  // namespace ophan
