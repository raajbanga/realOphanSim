#include "core/tracer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

#include "core/optics.hpp"

namespace ophan {

TraceResult traceRay(const Crystal& c, const Vec3& d0, double n, int maxInteractions, Rng& rng,
                     std::vector<Vec3>* points) {
    TraceResult r;
    const auto& faces = c.faces();
    int f = c.sampleEntryFace(d0, rng.uniform());
    if (f < 0) return r;

    const Vec3 nEntry = faces[static_cast<size_t>(f)].plane.normal;
    double cosI = -dot(d0, nEntry);
    r.path.push(f);

    // External interface: air -> ice.
    if (rng.uniform() < fresnelReflectance(1.0, n, cosI)) {
        if (points) points->push_back(c.samplePointOnFace(f, rng.uniform(), rng.uniform(), rng.uniform()));
        r.exited = true;
        r.path.externalReflection = true;
        r.dir = reflect(d0, nEntry);
        return r;
    }
    Vec3 p = c.samplePointOnFace(f, rng.uniform(), rng.uniform(), rng.uniform());
    Vec3 d = *refract(d0, nEntry, 1.0 / n);  // never TIR going into a denser medium
    if (points) points->push_back(p);

    for (int k = 0; k < maxInteractions; ++k) {
        // Find the face the ray hits next: smallest positive distance among faces it moves toward.
        double tMin = std::numeric_limits<double>::infinity();
        int g = -1;
        for (size_t i = 0; i < faces.size(); ++i) {
            double dn = dot(faces[i].plane.normal, d);
            if (dn <= 1e-12) continue;
            double t = (faces[i].plane.offset - dot(faces[i].plane.normal, p)) / dn;
            if (t < tMin) {
                tMin = t;
                g = static_cast<int>(i);
            }
        }
        if (g < 0) return r;  // numerically impossible for a closed convex solid
        p = p + d * std::max(tMin, 0.0);
        if (points) points->push_back(p);
        const Vec3 ng = faces[static_cast<size_t>(g)].plane.normal;
        r.path.push(g);
        double cosInside = dot(d, ng);
        if (rng.uniform() < fresnelReflectance(n, 1.0, cosInside)) {
            d = normalize(reflect(d, ng));  // internal reflection (includes TIR, where R = 1)
            continue;
        }
        r.exited = true;
        r.dir = *refract(d, -ng, n);  // R < 1 guarantees no TIR here
        return r;
    }
    return r;  // dropped: too many internal interactions
}

PreparedJob::PreparedJob(SimJob job, uint64_t seed)
    : job_(std::move(job)), spectrum_(job_.minWavelengthNm, job_.maxWavelengthNm) {
    if (job_.populations.empty()) throw std::runtime_error("job needs at least one crystal population");
    sunDir_ = dirFromAltAz(deg2rad(job_.sun.elevationDeg), deg2rad(job_.sun.azimuthDeg));
    sunT1_ = anyPerpendicular(sunDir_);
    sunT2_ = cross(sunDir_, sunT1_);
    cosSunRadius_ = job_.sun.pointSource ? 1.0 : std::cos(deg2rad(0.5 * job_.sun.angularDiameterDeg));

    double total = 0;
    for (const auto& p : job_.populations) total += std::max(0.0, p.weight);
    if (total <= 0) throw std::runtime_error("population weights must sum to > 0");
    double acc = 0;
    for (const auto& p : job_.populations) {
        acc += std::max(0.0, p.weight) / total;
        popCdf_.push_back(acc);
    }
    popCdf_.back() = 1.0;

    // Mean projected area per population, so each ray is weighted by how much
    // light its crystal orientation actually intercepts.
    Rng rng(seed ^ 0xa5a5a5a5ULL, 7);
    const Vec3 dWorld = -sunDir_;
    for (const auto& p : job_.populations) {
        constexpr int N = 200000;
        double sum = 0;
        for (int i = 0; i < N; ++i) {
            Mat3 R = sampleOrientation(p.orientation, rng);
            sum += p.crystal.projectedArea(R.mulT(dWorld));
        }
        meanProjArea_.push_back(sum / N);
    }
}

RaySample PreparedJob::sample(Rng& rng) const {
    RaySample s;
    // Population.
    double u = rng.uniform();
    size_t pi = 0;
    while (pi + 1 < popCdf_.size() && u >= popCdf_[pi]) ++pi;
    const Population& pop = job_.populations[pi];
    s.population = static_cast<int>(pi);

    // Wavelength.
    double lambda = job_.monoWavelengthNm > 0 ? job_.monoWavelengthNm : spectrum_.sample(rng.uniform());
    s.wavelengthNm = lambda;
    double n = iceRefractiveIndex(lambda);

    // Point on the sun's disc (uniform in solid angle).
    Vec3 toSun = sunDir_;
    if (cosSunRadius_ < 1.0) {
        double cosT = 1.0 - rng.uniform() * (1.0 - cosSunRadius_);
        double sinT = std::sqrt(std::max(0.0, 1.0 - cosT * cosT));
        double phi = kTwoPi * rng.uniform();
        toSun = normalize(sunDir_ * cosT + (sunT1_ * std::cos(phi) + sunT2_ * std::sin(phi)) * sinT);
    }

    // Crystal orientation and trace in the crystal frame.
    Mat3 R = sampleOrientation(pop.orientation, rng);
    Vec3 dCrystal = R.mulT(-toSun);
    double proj = pop.crystal.projectedArea(dCrystal);
    if (proj <= 0) return s;
    s.weight = proj / meanProjArea_[pi];

    TraceResult tr = traceRay(pop.crystal, dCrystal, n, job_.maxInteractions, rng);
    s.path = tr.path;
    if (!tr.exited) return s;

    s.valid = true;
    s.skyDir = -(R * tr.dir);  // light traveling along dir appears to come from -dir
    Vec3 color = job_.monoWavelengthNm > 0 ? Vec3{1, 1, 1} : spectrum_.rgbWeight(lambda);
    s.rgb = color * s.weight;
    return s;
}

}  // namespace ophan
