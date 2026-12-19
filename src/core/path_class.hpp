#pragma once
// Named ray-path classes for Ophan mode (PRD §6.4).
#include <cstdint>

#include "core/crystal.hpp"
#include "core/tracer.hpp"

namespace ophan {

enum class PathClass : uint8_t {
    ExternalReflection,  // reflected off the outside of one face (parhelic circle, subsun, ...)
    Prism60,             // prism face -> prism face two apart: 22 deg halo, sun dogs, tangent arcs
    Prism90,             // prism <-> basal: 46 deg halo, circumzenithal/circumhorizontal arcs
    Through,             // in and out through parallel faces: no deviation
    Pyramidal,           // direct (no internal reflection) path involving a pyramidal face
    ReflectBasalBasal,   // basal in, internal reflections, basal out: parhelic circle, 120 deg parhelia
    ReflectPrismPrism,   // prism in, internal reflections, prism out: subparhelia, Liljequist-type arcs
    ReflectOther,        // any other path with internal reflections
    OtherDirect,         // any other two-face path (e.g. custom crystals)
    Count
};

PathClass classifyPath(const Crystal& c, const RayPath& p);
const char* pathClassName(PathClass k);

// Distinct display color per class for Ophan mode (linear RGB, unit luminance-ish).
Vec3 pathClassColor(PathClass k);

}  // namespace ophan
