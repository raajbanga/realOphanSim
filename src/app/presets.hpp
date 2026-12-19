#pragma once
// Crystal-population UI model and presets of well-known halo displays (PRD §4, M4).
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "core/obj_crystal.hpp"
#include "core/tracer.hpp"

namespace ophan {

struct PopulationUi {
    bool enabled = false;
    int shape = 0;  // 0 hexagonal prism, 1 pyramidal, 2 custom (OBJ file in obj)
    float cOverA = 1.0f;
    float pyramid = 0.5f;  // fraction of each pyramid kept
    int mode = 0;          // OrientationMode
    float tiltDeg = 0.5f;
    float rollDeg = 1.0f;
    float spinDeg = 20.0f;
    float weight = 1.0f;
    std::string obj;  // shape 2: OBJ path, relative to the repository or absolute
};

// Resolves a repository-relative path, so the viewer also finds its assets when started from build/.
inline std::string assetPath(const std::string& rel) {
#ifdef OPHAN_SOURCE_DIR
    if (!std::filesystem::exists(rel) && std::filesystem::exists(std::string(OPHAN_SOURCE_DIR) + "/" + rel))
        return std::string(OPHAN_SOURCE_DIR) + "/" + rel;
#endif
    return rel;
}

// OBJ crystals are parsed once and reused (jobs are rebuilt every time the sun moves).
inline const Crystal& customCrystal(const std::string& path) {
    static std::map<std::string, Crystal> cache;
    auto it = cache.find(path);
    if (it == cache.end()) it = cache.emplace(path, loadObjCrystal(assetPath(path))).first;
    return it->second;
}

inline Crystal populationCrystal(const PopulationUi& u) {
    if (u.shape == 2) return customCrystal(u.obj);
    return u.shape == 1 ? makePyramidal(u.cOverA, u.pyramid, u.pyramid) : makeHexPrism(u.cOverA);
}

constexpr int kMaxUiPopulations = 4;

struct Preset {
    const char* name;
    const char* description;
    PopulationUi pops[kMaxUiPopulations];
    float sunElevation;  // < -90: keep current
};

inline const std::vector<Preset>& presets() {
    static const std::vector<Preset> p = {
        {"Classic display",
         "22 deg halo, sun dogs, upper tangent arc, parhelic circle, circumzenithal arc.",
         {{true, 0, 1.0f, 0.5f, 0, 0, 0, 0, 0.4f},
          {true, 0, 0.15f, 0.5f, 1, 0.6f, 0, 0, 0.35f},
          {true, 0, 3.0f, 0.5f, 2, 0.6f, 0, 0, 0.25f},
          {}},
         20.0f},
        {"Complex display",
         "Adds Parry arcs, Lowitz arcs and 120 deg parhelia: the full 'wheels within wheels'.",
         {{true, 0, 1.0f, 0.5f, 0, 0, 0, 0, 0.25f},
          {true, 0, 0.3f, 0.5f, 1, 0.6f, 0, 0, 0.35f},
          {true, 0, 3.0f, 0.5f, 3, 0.6f, 1.0f, 0, 0.25f},
          {true, 0, 0.3f, 0.5f, 4, 0, 0, 25.0f, 0.15f}},
         25.0f},
        {"22 deg halo only", "Randomly oriented columns: the 22 and faint 46 deg halos.",
         {{true, 0, 1.0f, 0.5f, 0, 0, 0, 0, 1.0f}, {}, {}, {}}, -1000.0f},
        {"Sun dogs and parhelic circle", "Horizontal plates.",
         {{true, 0, 0.15f, 0.5f, 1, 0.5f, 0, 0, 1.0f}, {}, {}, {}}, 15.0f},
        {"Circumhorizontal arc", "Plates under a high sun (above 58 deg).",
         {{true, 0, 0.15f, 0.5f, 1, 0.4f, 0, 0, 1.0f}, {}, {}, {}}, 65.0f},
        {"Circumscribed halo", "Horizontal columns under a high-ish sun: tangent arcs merge.",
         {{true, 0, 3.0f, 0.5f, 2, 0.5f, 0, 0, 1.0f}, {}, {}, {}}, 45.0f},
        {"Parry arcs", "Columns with two prism faces held horizontal.",
         {{true, 0, 3.0f, 0.5f, 3, 0.5f, 1.0f, 0, 0.6f}, {true, 0, 3.0f, 0.5f, 2, 0.5f, 0, 0, 0.4f}, {}, {}},
         20.0f},
        {"Lowitz arcs", "Plates spinning about a horizontal a-axis.",
         {{true, 0, 0.3f, 0.5f, 4, 0, 0, 30.0f, 0.6f}, {true, 0, 0.15f, 0.5f, 1, 0.5f, 0, 0, 0.4f}, {}, {}},
         18.0f},
        {"Odd-radius halos", "Randomly oriented pyramidal crystals: 9, 18, 20, 23, 24, 35 deg rings.",
         {{true, 1, 1.0f, 0.6f, 0, 0, 0, 0, 0.7f}, {true, 0, 1.0f, 0.5f, 0, 0, 0, 0, 0.3f}, {}, {}}, 25.0f},
        {"Triangular plates", "Horizontal triangular plates (a custom OBJ crystal): sun dogs, the parhelic circle and the rare Kern arc.",
         {{true, 2, 1.0f, 0.5f, 1, 0.4f, 0, 0, 1.0f, "assets/crystals/triangular_plate.obj"}, {}, {}, {}}, 25.0f},
    };
    return p;
}

inline SimJob buildJob(const PopulationUi* pops, double sunElev, double sunAz) {
    SimJob job;
    job.sun.elevationDeg = sunElev;
    job.sun.azimuthDeg = sunAz;
    for (int i = 0; i < kMaxUiPopulations; ++i) {
        const PopulationUi& u = pops[i];
        if (!u.enabled || u.weight <= 0) continue;
        OrientationParams o;
        o.mode = static_cast<OrientationMode>(u.mode);
        o.tiltSigmaDeg = u.tiltDeg;
        o.rollSigmaDeg = u.rollDeg;
        o.spinSigmaDeg = u.spinDeg;
        job.populations.push_back({populationCrystal(u), o, u.weight});
    }
    if (job.populations.empty()) job.populations.push_back({makeHexPrism(1.0), {OrientationMode::Random}, 1.0});
    return job;
}

}  // namespace ophan
