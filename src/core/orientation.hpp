#pragma once
// Crystal orientation distributions (PRD §6.3). Vertical = world +z (gravity).
#include "core/math.hpp"
#include "core/rng.hpp"

namespace ophan {

enum class OrientationMode {
    Random,  // uniform over SO(3)
    Plate,   // c-axis vertical +- tilt; random rotation about c
    Column,  // c-axis horizontal +- tilt; random azimuth and roll
    Parry,   // column with two prism faces (0 and 3) horizontal +- rollSigma
    Lowitz,  // plate spinning about a horizontal a-axis (vertex-to-vertex diagonal)
};

struct OrientationParams {
    OrientationMode mode = OrientationMode::Random;
    // Plate: tilt angle of the c-axis from vertical is |N(0, sigma)|, tilt direction uniform.
    // Column/Parry: elevation of the c-axis is N(0, sigma).
    double tiltSigmaDeg = 0.0;
    // Parry: roll about the c-axis away from "faces 0/3 horizontal" is N(0, sigma).
    double rollSigmaDeg = 0.0;
    // Lowitz: spin about the a-axis is N(0, sigma); sigma >= 180 means uniform.
    double spinSigmaDeg = 20.0;
};

// Returns R mapping crystal-frame vectors to world-frame vectors.
Mat3 sampleOrientation(const OrientationParams& p, Rng& rng);

const char* orientationModeName(OrientationMode m);
bool parseOrientationMode(const char* s, OrientationMode& out);

}  // namespace ophan
