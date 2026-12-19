#pragma once
// Geometric optics at a single interface (PRD §6.2).
#include <optional>

#include "core/math.hpp"

namespace ophan {

// Real refractive index of ice, linearly interpolated from Warren & Brandt (2008),
// https://atmos.uw.edu/ice_optical_constants/ (IOP_2008_ASCIItable.dat).
// Valid 350-750 nm; clamped outside that range.
double iceRefractiveIndex(double wavelengthNm);

// Mirror reflection of direction d about a surface with unit normal n.
inline Vec3 reflect(const Vec3& d, const Vec3& n) { return d - n * (2.0 * dot(d, n)); }

// Snell's law in vector form. d: unit incident direction. n: unit surface normal
// pointing back toward the incident side (dot(d, n) < 0). eta = n1 / n2.
// Returns nullopt on total internal reflection.
std::optional<Vec3> refract(const Vec3& d, const Vec3& n, double eta);

// Unpolarized Fresnel reflectance, average of s and p.
// cosI: cosine of the incidence angle (>= 0). Returns 1 for total internal reflection.
double fresnelReflectance(double n1, double n2, double cosI);

// Unpolarized transmittance from the transmission amplitude coefficients,
// computed independently of fresnelReflectance (used to test R + T = 1).
double fresnelTransmittance(double n1, double n2, double cosI);

}  // namespace ophan
