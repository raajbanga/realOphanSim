#include "core/orientation.hpp"

#include <cmath>
#include <cstring>
#include <initializer_list>

namespace ophan {

namespace {
Mat3 uniformRotation(Rng& rng) {
    // Shoemake (1992), "Uniform random rotations".
    double u1 = rng.uniform(), u2 = rng.uniform(), u3 = rng.uniform();
    double a = std::sqrt(1 - u1), b = std::sqrt(u1);
    return quatToMat(a * std::sin(kTwoPi * u2), a * std::cos(kTwoPi * u2), b * std::sin(kTwoPi * u3),
                     b * std::cos(kTwoPi * u3));
}
}  // namespace

Mat3 sampleOrientation(const OrientationParams& p, Rng& rng) {
    const double tiltSigma = deg2rad(p.tiltSigmaDeg);
    switch (p.mode) {
        case OrientationMode::Random:
            return uniformRotation(rng);

        case OrientationMode::Plate: {
            double tilt = std::fabs(rng.normal() * tiltSigma);
            double tiltDir = kTwoPi * rng.uniform();
            double spin = kTwoPi * rng.uniform();
            return rotZ(tiltDir) * rotX(tilt) * rotZ(spin);
        }

        case OrientationMode::Column:
        case OrientationMode::Parry: {
            double azimuth = kTwoPi * rng.uniform();
            double elev = rng.normal() * tiltSigma;
            double roll = p.mode == OrientationMode::Column ? kTwoPi * rng.uniform()
                                                            : rng.normal() * deg2rad(p.rollSigmaDeg);
            // rotY(90 - elev) takes crystal +z to (cos elev, 0, sin elev).
            // With roll = 0 the prism face 0 normal (+x) maps to -z: faces 0/3 horizontal.
            return rotZ(azimuth) * rotY(kPi / 2 - elev) * rotZ(roll);
        }

        case OrientationMode::Lowitz: {
            double azimuth = kTwoPi * rng.uniform();
            double spin = p.spinSigmaDeg >= 180.0 ? kTwoPi * rng.uniform() : rng.normal() * deg2rad(p.spinSigmaDeg);
            // rotZ(-30) puts the a-axis (vertex at 30 deg) on world +x, then spin about it.
            return rotZ(azimuth) * rotX(spin) * rotZ(deg2rad(-30.0));
        }
    }
    return {};
}

const char* orientationModeName(OrientationMode m) {
    switch (m) {
        case OrientationMode::Random: return "random";
        case OrientationMode::Plate: return "plate";
        case OrientationMode::Column: return "column";
        case OrientationMode::Parry: return "parry";
        case OrientationMode::Lowitz: return "lowitz";
    }
    return "?";
}

bool parseOrientationMode(const char* s, OrientationMode& out) {
    for (auto m : {OrientationMode::Random, OrientationMode::Plate, OrientationMode::Column, OrientationMode::Parry,
                   OrientationMode::Lowitz}) {
        if (std::strcmp(s, orientationModeName(m)) == 0) {
            out = m;
            return true;
        }
    }
    return false;
}

}  // namespace ophan
