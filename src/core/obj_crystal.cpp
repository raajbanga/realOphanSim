#include "core/obj_crystal.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace ophan {

namespace {

// Labels a plane by its normal: basal (along the c-axis), prism k (normal at azimuth k*60 deg
// in the basal plane) or pyramidal (the {10-11} faces lie 28 deg from the c-axis, so their
// normals are 62 deg from it, at a prism azimuth). Anything else stays Custom.
void labelPlane(Plane& p) {
    const double tol = std::sin(deg2rad(1.0));
    const Vec3& n = p.normal;
    if (std::fabs(n.z) > std::cos(deg2rad(1.0))) {
        p.kind = FaceKind::Basal;
        p.kindIndex = n.z > 0 ? 0 : 1;
        return;
    }
    double az = std::atan2(n.y, n.x);
    double k = std::round(az / deg2rad(60.0));
    if (std::fabs(az - k * deg2rad(60.0)) > deg2rad(1.0)) return;
    int prism = (static_cast<int>(k) % 6 + 6) % 6;
    if (std::fabs(n.z) < tol) {
        p.kind = FaceKind::Prism;
        p.kindIndex = static_cast<int8_t>(prism);
    } else if (std::fabs(std::fabs(n.z) - std::cos(deg2rad(62.0))) < tol) {
        p.kind = FaceKind::Pyramidal;
        p.kindIndex = static_cast<int8_t>(prism + (n.z > 0 ? 0 : 6));
    }
}

}  // namespace

Crystal crystalFromMesh(const std::vector<Vec3>& vertices, const std::vector<std::vector<int>>& faces,
                        std::string name) {
    if (vertices.size() < 4 || faces.size() < 4) throw std::runtime_error(name + ": not a closed solid");
    Vec3 center{};
    for (const Vec3& v : vertices) center = center + v;
    center = center * (1.0 / static_cast<double>(vertices.size()));
    double size = 0;
    for (const Vec3& v : vertices) size = std::max(size, length(v - center));
    if (size <= 0) throw std::runtime_error(name + ": degenerate mesh");

    // One plane per face (Newell normal, robust to slightly non-planar polygons), oriented outward.
    std::vector<Plane> planes;
    for (const auto& f : faces) {
        if (f.size() < 3) continue;
        Vec3 n{}, c{};
        for (size_t i = 0; i < f.size(); ++i) {
            const Vec3& a = vertices.at(static_cast<size_t>(f[i]));
            const Vec3& b = vertices.at(static_cast<size_t>(f[(i + 1) % f.size()]));
            n = n + Vec3{(a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)};
            c = c + a;
        }
        if (length(n) < 1e-12 * size * size) continue;  // zero-area face
        c = c * (1.0 / static_cast<double>(f.size()));
        n = normalize(n);
        if (dot(n, c - center) < 0) n = n * -1.0;
        Plane p{n, dot(n, c - center)};
        bool dup = false;
        for (const Plane& q : planes)
            if (dot(q.normal, p.normal) > 1 - 1e-9 && std::fabs(q.offset - p.offset) < 1e-6 * size) dup = true;
        if (!dup) planes.push_back(p);
    }
    // Convex: every vertex lies inside every face plane.
    for (const Plane& p : planes)
        for (const Vec3& v : vertices)
            if (dot(p.normal, v - center) > p.offset + 1e-4 * size)
                throw std::runtime_error(name + ": mesh is not convex");
    for (Plane& p : planes) {
        p.offset /= size;  // scale-free: normalize so the farthest vertex is at distance 1
        labelPlane(p);
    }
    Crystal c = Crystal::fromPlanes(std::move(planes), std::move(name));
    for (const Face& f : c.faces())
        if (f.polygon.size() > 12) throw std::runtime_error(c.name() + ": a face has more than 12 vertices");
    return c;
}

Crystal loadObjCrystal(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<Vec3> verts;
    std::vector<std::vector<int>> faces;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string tag;
        ls >> tag;
        if (tag == "v") {
            Vec3 v;
            ls >> v.x >> v.y >> v.z;
            verts.push_back(v);
        } else if (tag == "f") {
            std::vector<int> f;
            std::string tok;
            while (ls >> tok) {
                int i = std::stoi(tok.substr(0, tok.find('/')));
                f.push_back(i > 0 ? i - 1 : static_cast<int>(verts.size()) + i);
            }
            for (int i : f)
                if (i < 0 || i >= static_cast<int>(verts.size())) throw std::runtime_error(path + ": bad face index");
            faces.push_back(std::move(f));
        }
    }
    std::string name = path.substr(path.find_last_of("/\\") + 1);
    name = name.substr(0, name.rfind('.'));
    return crystalFromMesh(verts, faces, name);
}

}  // namespace ophan
