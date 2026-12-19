#include "core/path_class.hpp"

namespace ophan {

PathClass classifyPath(const Crystal& c, const RayPath& p) {
    if (p.externalReflection) return PathClass::ExternalReflection;
    if (p.count < 2) return PathClass::OtherDirect;
    if (p.count > 2) {
        if (p.count > kMaxPathLength) return PathClass::ReflectOther;
        FaceKind in = c.faces()[p.faces[0]].plane.kind, out = c.faces()[p.faces[p.count - 1]].plane.kind;
        if (in == FaceKind::Basal && out == FaceKind::Basal) return PathClass::ReflectBasalBasal;
        if (in == FaceKind::Prism && out == FaceKind::Prism) return PathClass::ReflectPrismPrism;
        return PathClass::ReflectOther;
    }
    const Plane& a = c.faces()[p.faces[0]].plane;
    const Plane& b = c.faces()[p.faces[1]].plane;
    if (dot(a.normal, b.normal) < -1.0 + 1e-9) return PathClass::Through;
    if (a.kind == FaceKind::Pyramidal || b.kind == FaceKind::Pyramidal) return PathClass::Pyramidal;
    if (a.kind == FaceKind::Prism && b.kind == FaceKind::Prism) {
        int diff = ((b.kindIndex - a.kindIndex) % 6 + 6) % 6;
        if (diff == 2 || diff == 4) return PathClass::Prism60;
    }
    if ((a.kind == FaceKind::Prism && b.kind == FaceKind::Basal) ||
        (a.kind == FaceKind::Basal && b.kind == FaceKind::Prism))
        return PathClass::Prism90;
    return PathClass::OtherDirect;
}

const char* pathClassName(PathClass k) {
    switch (k) {
        case PathClass::ExternalReflection: return "external reflection";
        case PathClass::Prism60: return "60 deg prism";
        case PathClass::Prism90: return "90 deg prism";
        case PathClass::Through: return "parallel faces";
        case PathClass::Pyramidal: return "pyramidal";
        case PathClass::ReflectBasalBasal: return "basal-reflect-basal";
        case PathClass::ReflectPrismPrism: return "prism-reflect-prism";
        case PathClass::ReflectOther: return "other reflections";
        case PathClass::OtherDirect: return "other direct";
        case PathClass::Count: break;
    }
    return "?";
}

}  // namespace ophan

namespace ophan {
Vec3 pathClassColor(PathClass k) {
    switch (k) {
        case PathClass::ExternalReflection: return {0.85, 0.85, 0.85};  // white
        case PathClass::Prism60: return {1.00, 0.45, 0.05};             // orange
        case PathClass::Prism90: return {0.15, 0.55, 1.00};             // blue
        case PathClass::Through: return {0.25, 0.25, 0.25};             // dim gray
        case PathClass::Pyramidal: return {0.20, 1.00, 0.30};           // green
        case PathClass::ReflectBasalBasal: return {1.00, 0.15, 0.60};   // magenta
        case PathClass::ReflectPrismPrism: return {0.10, 0.95, 0.95};   // cyan
        case PathClass::ReflectOther: return {0.95, 0.90, 0.20};        // yellow
        case PathClass::OtherDirect: return {0.60, 0.40, 1.00};         // violet
        case PathClass::Count: break;
    }
    return {1, 1, 1};
}
}  // namespace ophan
