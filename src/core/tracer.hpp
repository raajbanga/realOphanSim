#pragma once
// Monte Carlo ray tracing of sunlight through ice crystals (PRD §6.2-6.5).
#include <cstdint>
#include <functional>
#include <thread>
#include <vector>

#include "core/crystal.hpp"
#include "core/math.hpp"
#include "core/orientation.hpp"
#include "core/rng.hpp"
#include "core/spectrum.hpp"

namespace ophan {

inline constexpr int kMaxPathLength = 16;

// Face sequence of one ray (PRD §6.4). faces[0] is the entry face (or the
// externally reflecting face); the last entry is the exit face.
struct RayPath {
    uint8_t faces[kMaxPathLength] = {};
    uint8_t count = 0;
    bool externalReflection = false;
    void push(int f) {
        if (count < kMaxPathLength) faces[count] = static_cast<uint8_t>(f);
        ++count;  // count may exceed kMaxPathLength; faces beyond it are not stored
    }
};

struct TraceResult {
    bool exited = false;  // false: ray hit maxInteractions and was dropped
    Vec3 dir;             // outgoing propagation direction (crystal frame)
    RayPath path;
};

// Traces one ray traveling along unit direction d (crystal frame) into the
// crystal. Entry face is chosen by projected area, entry point uniformly on it.
// Reflection vs transmission is chosen by Fresnel probability at each face.
// maxInteractions limits internal face hits (reflections plus the exit).
// points, if given, receives the entry point and every later face hit (for drawing the path).
TraceResult traceRay(const Crystal& c, const Vec3& d, double n, int maxInteractions, Rng& rng,
                     std::vector<Vec3>* points = nullptr);

struct Population {
    Crystal crystal;
    OrientationParams orientation;
    double weight = 1.0;  // share of the total scattered light
};

struct SunParams {
    double elevationDeg = 20.0;
    double azimuthDeg = 180.0;
    double angularDiameterDeg = 0.53;
    bool pointSource = false;
};

struct SimJob {
    std::vector<Population> populations;
    SunParams sun;
    double minWavelengthNm = 380.0;
    double maxWavelengthNm = 720.0;
    double monoWavelengthNm = 0.0;  // > 0: trace only this wavelength
    int maxInteractions = 8;
};

struct RaySample {
    bool valid = false;  // false: ray dropped (still counts toward normalization)
    Vec3 skyDir;         // direction in the sky the light appears to come from (world)
    double weight = 0;   // cross-section weight (mean 1 over all launched rays)
    double wavelengthNm = 0;
    Vec3 rgb;            // linear sRGB color of this ray, weight already applied
    int population = 0;
    RayPath path;
};

// Precomputed state for a job; immutable and shared across threads.
class PreparedJob {
public:
    explicit PreparedJob(SimJob job, uint64_t seed = 1);
    RaySample sample(Rng& rng) const;

    const SimJob& job() const { return job_; }
    Vec3 sunDir() const { return sunDir_; }
    const SpectralSampler& spectrum() const { return spectrum_; }
    double meanProjectedArea(size_t population) const { return meanProjArea_[population]; }
    double cosSunRadius() const { return cosSunRadius_; }
    Vec3 sunTangent1() const { return sunT1_; }
    Vec3 sunTangent2() const { return sunT2_; }

private:
    SimJob job_;
    Vec3 sunDir_, sunT1_, sunT2_;
    double cosSunRadius_ = 1;
    SpectralSampler spectrum_;
    std::vector<double> popCdf_;
    std::vector<double> meanProjArea_;  // per population, for cross-section weighting
};

// Runs nRays samples across threads. Each thread gets its own accumulator from
// make(), samples are fed to add(), and accumulators are merged into the first.
template <class Acc>
Acc runParallel(const PreparedJob& job, uint64_t nRays, uint64_t seed, unsigned threads,
                const std::function<Acc()>& make, const std::function<void(Acc&, const RaySample&)>& add,
                const std::function<void(Acc&, Acc&)>& merge) {
    if (threads == 0) threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<Acc> accs;
    accs.reserve(threads);
    for (unsigned t = 0; t < threads; ++t) accs.push_back(make());
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t) {
        uint64_t begin = nRays * t / threads, end = nRays * (t + 1) / threads;
        pool.emplace_back([&, t, begin, end] {
            Rng rng(seed, 0x9e3779b97f4a7c15ULL + t);
            for (uint64_t i = begin; i < end; ++i) add(accs[t], job.sample(rng));
        });
    }
    for (auto& th : pool) th.join();
    for (unsigned t = 1; t < threads; ++t) merge(accs[0], accs[t]);
    return std::move(accs[0]);
}

}  // namespace ophan
