// Ophan CPU reference tracer (PRD milestone M1) with time-lapse output.
//
// Single frame writes:
//   <out>_equirect.exr   full-sky radiance map (linear sRGB, phase function / 4pi, sr^-1)
//   <out>_sun.png        sun-centered view (azimuthal equidistant), 16-bit sRGB
//   <out>_allsky.png     all-sky fisheye looking up (north up, east left), 16-bit sRGB
//   <out>_profile.csv    azimuthally averaged radiance vs angle from the sun
// Time-lapse (--sweep) writes <out>_f0000.png ... (sun view | all-sky side by side)
// and, if ffmpeg is on PATH, <out>.mp4.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/crystal.hpp"
#include "core/path_class.hpp"
#include "core/sky_map.hpp"
#include "core/tracer.hpp"
#include "io/image_io.hpp"

using namespace ophan;

namespace {

void usage() {
    std::puts(
        "usage: ophan_cpu_reference [options]\n"
        "  --preset NAME        random | plate | column | parry | lowitz | classic | complex  (default random)\n"
        "  --crystal NAME       hex | pyramidal (single-population presets only)\n"
        "  --ca X               aspect ratio c/a (prism length / face-to-face width)\n"
        "  --pyramid F          pyramidal: fraction of each pyramid kept, [0,1) (default 0.5)\n"
        "  --orient MODE        random | plate | column | parry | lowitz\n"
        "  --tilt DEG           orientation tilt sigma\n"
        "  --roll DEG           Parry roll sigma\n"
        "  --spin DEG           Lowitz spin sigma (>=180 uniform)\n"
        "  --sun-elev DEG       sun elevation (default 20)\n"
        "  --sun-az DEG         sun azimuth from north (default 180)\n"
        "  --point-sun          treat the sun as a point (no 0.53 deg disc)\n"
        "  --mono NM            trace a single wavelength\n"
        "  --ophan              color each ray-path class instead of by wavelength\n"
        "  --rays N             rays (per frame), accepts 5e7 or 50M (default 20M)\n"
        "  --max-interactions N internal face hits before a ray is dropped (default 8)\n"
        "  --res W              equirect width; height is W/2 (default 2048)\n"
        "  --view-size PX       PNG size (default 1024)\n"
        "  --view-radius DEG    sun-centered view radius (default 60)\n"
        "  --exposure X         multiply auto exposure (default 1)\n"
        "  --sweep P A B N      time-lapse: sweep P (elev | tilt | spin) from A to B over N frames\n"
        "  --fps N              time-lapse video frame rate (default 15)\n"
        "  --threads N          worker threads (default: all cores)\n"
        "  --seed N             RNG seed\n"
        "  --out PREFIX         output path prefix (default out/halo)");
}

double parseCount(const char* s) {
    char* end = nullptr;
    double v = std::strtod(s, &end);
    if (end && (*end == 'M' || *end == 'm')) v *= 1e6;
    if (end && (*end == 'k' || *end == 'K')) v *= 1e3;
    if (end && (*end == 'G' || *end == 'g')) v *= 1e9;
    return v;
}

struct Options {
    std::string preset = "random";
    std::string crystal;
    double ca = -1, pyramid = 0.5;
    std::string orient;
    double tilt = -1, roll = -1, spin = -1;
    double sunElev = 20, sunAz = 180;
    bool pointSun = false, ophan = false;
    double mono = 0;
    double rays = 20e6;
    int maxInteractions = 8;
    int res = 2048, viewSize = 1024;
    double viewRadius = 60, exposure = 1;
    std::string sweepParam;
    double sweepFrom = 0, sweepTo = 0;
    int frames = 0, fps = 15;
    unsigned threads = 0;
    uint64_t seed = 1;
    std::string out = "out/halo";
};

Population makePopulation(const std::string& crystal, double ca, double pyramid, OrientationParams o, double w) {
    return Population{crystal == "pyramidal" ? makePyramidal(ca, pyramid, pyramid) : makeHexPrism(ca), o, w};
}

std::vector<Population> buildPopulations(const Options& opt) {
    std::vector<Population> pops;
    double tilt = opt.tilt >= 0 ? opt.tilt : 0.6;
    if (opt.preset == "classic") {
        // 22 deg halo + sun dogs + tangent arcs + parhelic circle + CZA.
        pops.push_back(makePopulation("hex", 1.0, 0, {OrientationMode::Random}, 0.4));
        pops.push_back(makePopulation("hex", 0.15, 0, {OrientationMode::Plate, tilt}, 0.35));
        pops.push_back(makePopulation("hex", 3.0, 0, {OrientationMode::Column, tilt}, 0.25));
        return pops;
    }
    if (opt.preset == "complex") {
        // A rich display: adds Parry and Lowitz crystals and thicker plates (120 deg parhelia).
        pops.push_back(makePopulation("hex", 1.0, 0, {OrientationMode::Random}, 0.25));
        pops.push_back(makePopulation("hex", 0.3, 0, {OrientationMode::Plate, tilt}, 0.3));
        pops.push_back(makePopulation("hex", 3.0, 0, {OrientationMode::Column, tilt}, 0.2));
        pops.push_back(makePopulation("hex", 3.0, 0, {OrientationMode::Parry, tilt, 1.0}, 0.15));
        OrientationParams lw{OrientationMode::Lowitz};
        lw.spinSigmaDeg = opt.spin >= 0 ? opt.spin : 25.0;
        pops.push_back(makePopulation("hex", 0.3, 0, lw, 0.1));
        return pops;
    }
    OrientationParams o;
    double ca = 1.0;
    std::string crystal = "hex";
    if (!parseOrientationMode(opt.preset.c_str(), o.mode)) {
        std::fprintf(stderr, "unknown preset '%s'\n", opt.preset.c_str());
        std::exit(2);
    }
    switch (o.mode) {
        case OrientationMode::Random: ca = 1.0; break;
        case OrientationMode::Plate: ca = 0.15; o.tiltSigmaDeg = 0.5; break;
        case OrientationMode::Column: ca = 3.0; o.tiltSigmaDeg = 0.5; break;
        case OrientationMode::Parry: ca = 3.0; o.tiltSigmaDeg = 0.5; o.rollSigmaDeg = 1.0; break;
        case OrientationMode::Lowitz: ca = 0.15; o.spinSigmaDeg = 20; break;
    }
    if (!opt.crystal.empty()) crystal = opt.crystal;
    if (opt.ca > 0) ca = opt.ca;
    if (!opt.orient.empty() && !parseOrientationMode(opt.orient.c_str(), o.mode)) {
        std::fprintf(stderr, "unknown orientation '%s'\n", opt.orient.c_str());
        std::exit(2);
    }
    if (opt.tilt >= 0) o.tiltSigmaDeg = opt.tilt;
    if (opt.roll >= 0) o.rollSigmaDeg = opt.roll;
    if (opt.spin >= 0) o.spinSigmaDeg = opt.spin;
    pops.push_back(makePopulation(crystal, ca, opt.pyramid, o, 1.0));
    return pops;
}

SimJob makeJob(const Options& opt) {
    SimJob job;
    job.populations = buildPopulations(opt);
    job.sun.elevationDeg = opt.sunElev;
    job.sun.azimuthDeg = opt.sunAz;
    job.sun.pointSource = opt.pointSun;
    job.monoWavelengthNm = opt.mono;
    job.maxInteractions = opt.maxInteractions;
    return job;
}

struct Traced {
    std::vector<float> img;  // normalized equirect
    std::vector<double> classShare;
    double droppedShare = 0;
    double seconds = 0;
    Vec3 sunDir;
};

Traced trace(const SimJob& job, const Options& opt, uint64_t seed) {
    struct Acc {
        SkyMap map;
        std::vector<double> classWeight;
        double dropped = 0;
    };
    const PreparedJob prepared(job, seed);
    const int W = opt.res, H = opt.res / 2;
    const auto nClasses = static_cast<size_t>(PathClass::Count);
    std::vector<Vec3> classColor(nClasses);
    for (size_t i = 0; i < nClasses; ++i) classColor[i] = pathClassColor(static_cast<PathClass>(i));

    auto t0 = std::chrono::steady_clock::now();
    Acc acc = runParallel<Acc>(
        prepared, static_cast<uint64_t>(opt.rays), seed, opt.threads,
        [&] { return Acc{SkyMap(W, H), std::vector<double>(nClasses, 0.0), 0}; },
        [&](Acc& a, const RaySample& s) {
            a.map.addLaunchedWeight(s.weight);
            if (!s.valid) {
                a.dropped += s.weight;
                return;
            }
            const Crystal& c = job.populations[static_cast<size_t>(s.population)].crystal;
            auto k = static_cast<size_t>(classifyPath(c, s.path));
            a.classWeight[k] += s.weight;
            a.map.deposit(s.skyDir, opt.ophan ? classColor[k] * s.weight : s.rgb);
        },
        [](Acc& a, Acc& b) {
            a.map.merge(b.map);
            for (size_t i = 0; i < a.classWeight.size(); ++i) a.classWeight[i] += b.classWeight[i];
            a.dropped += b.dropped;
        });
    Traced t;
    t.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    t.img = acc.map.normalized();
    double total = acc.map.launchedWeight();
    for (double w : acc.classWeight) t.classShare.push_back(w / total);
    t.droppedShare = acc.dropped / total;
    t.sunDir = prepared.sunDir();
    return t;
}

// Linear RGB views of the equirect map. Pixels outside the disc stay black;
// `horizon` marks pixels lying on the horizon (for drawing a reference line).
struct View {
    int size;
    std::vector<float> rgb;
    std::vector<uint8_t> horizon;
    std::vector<float> lumAwayFromSun;
};

View renderSunView(const Traced& t, const Options& opt) {
    const int W = opt.res, H = opt.res / 2, S = opt.viewSize;
    const Vec3 sun = t.sunDir;
    Vec3 up = std::fabs(sun.z) > 0.9999 ? Vec3{0, 1, 0} : normalize(Vec3{0, 0, 1} - sun * sun.z);
    Vec3 right = cross(sun, up);
    View v{S, std::vector<float>(static_cast<size_t>(S) * S * 3, 0.0f), std::vector<uint8_t>(static_cast<size_t>(S) * S, 0), {}};
    const double pxDeg = 2 * opt.viewRadius / S;
    for (int j = 0; j < S; ++j)
        for (int i = 0; i < S; ++i) {
            double x = (i + 0.5) / S * 2 - 1, y = 1 - (j + 0.5) / S * 2;
            double r = std::sqrt(x * x + y * y);
            if (r > 1) continue;
            double rho = deg2rad(r * opt.viewRadius), psi = std::atan2(y, x);
            Vec3 d = sun * std::cos(rho) + (right * std::cos(psi) + up * std::sin(psi)) * std::sin(rho);
            Vec3 c = SkyMap::sample(t.img, W, H, d);
            size_t k = static_cast<size_t>(j) * S + i;
            v.rgb[k * 3] = static_cast<float>(c.x);
            v.rgb[k * 3 + 1] = static_cast<float>(c.y);
            v.rgb[k * 3 + 2] = static_cast<float>(c.z);
            v.horizon[k] = std::fabs(rad2deg(elevationOf(d))) < 0.6 * pxDeg;
            if (rad2deg(rho) > 5.0) v.lumAwayFromSun.push_back(static_cast<float>(0.2126 * c.x + 0.7152 * c.y + 0.0722 * c.z));
        }
    return v;
}

View renderAllSky(const Traced& t, const Options& opt) {
    const int W = opt.res, H = opt.res / 2, S = opt.viewSize;
    View v{S, std::vector<float>(static_cast<size_t>(S) * S * 3, 0.0f), std::vector<uint8_t>(static_cast<size_t>(S) * S, 0), {}};
    for (int j = 0; j < S; ++j)
        for (int i = 0; i < S; ++i) {
            double x = (i + 0.5) / S * 2 - 1, y = 1 - (j + 0.5) / S * 2;
            double r = std::sqrt(x * x + y * y);
            if (r > 1) continue;
            double zen = r * kPi / 2, az = std::atan2(-x, y);
            Vec3 d{std::sin(zen) * std::sin(az), std::sin(zen) * std::cos(az), std::cos(zen)};
            Vec3 c = SkyMap::sample(t.img, W, H, d);
            size_t k = static_cast<size_t>(j) * S + i;
            v.rgb[k * 3] = static_cast<float>(c.x);
            v.rgb[k * 3 + 1] = static_cast<float>(c.y);
            v.rgb[k * 3 + 2] = static_cast<float>(c.z);
        }
    return v;
}

// Auto exposure: the 99.5th percentile of luminance more than 5 deg from the sun maps to white.
float autoExposureRef(View v) {
    if (v.lumAwayFromSun.empty()) return 1;
    auto& l = v.lumAwayFromSun;
    size_t k = static_cast<size_t>(0.995 * static_cast<double>(l.size() - 1));
    std::nth_element(l.begin(), l.begin() + static_cast<std::ptrdiff_t>(k), l.end());
    return std::max(l[k], 1e-12f);
}

void encode(View& v, float scale) {
    for (float& x : v.rgb) x = srgbEncode(x * scale);
    for (size_t k = 0; k < v.horizon.size(); ++k)
        if (v.horizon[k])
            for (int c = 0; c < 3; ++c) v.rgb[k * 3 + static_cast<size_t>(c)] = std::max(v.rgb[k * 3 + static_cast<size_t>(c)], 0.35f);
}

bool writeProfile(const std::string& path, const Traced& t, const Options& opt) {
    const int W = opt.res, H = opt.res / 2, nb = 1800;
    std::vector<Vec3> sum(nb);
    std::vector<double> wsum(nb, 0.0);
    for (int y = 0; y < H; ++y) {
        double e = kPi / 2 - kPi * (y + 0.5) / H;
        double wpix = std::cos(e);
        for (int x = 0; x < W; ++x) {
            Vec3 d = dirFromAltAz(e, kTwoPi * (x + 0.5) / W);
            auto b = static_cast<size_t>(std::min(nb - 1, static_cast<int>(rad2deg(angleBetween(d, t.sunDir)) * 10)));
            size_t k = (static_cast<size_t>(y) * W + x) * 3;
            sum[b] += Vec3{t.img[k], t.img[k + 1], t.img[k + 2]} * wpix;
            wsum[b] += wpix;
        }
    }
    FILE* f = std::fopen(path.c_str(), "w");
    if (!f) return false;
    std::fprintf(f, "angle_deg,r,g,b\n");
    for (size_t b = 0; b < static_cast<size_t>(nb); ++b) {
        Vec3 m = wsum[b] > 0 ? sum[b] / wsum[b] : Vec3{};
        std::fprintf(f, "%.2f,%.6g,%.6g,%.6g\n", (static_cast<double>(b) + 0.5) * 0.1, m.x, m.y, m.z);
    }
    std::fclose(f);
    return true;
}

void printStats(const Traced& t, const Options& opt) {
    std::printf("traced in %.2f s (%.2f M rays/s), dropped %.3f%%\n", t.seconds, opt.rays / t.seconds * 1e-6,
                100 * t.droppedShare);
    for (size_t i = 0; i < t.classShare.size(); ++i) {
        Vec3 c = pathClassColor(static_cast<PathClass>(i));
        std::printf("  %-22s %7.3f%%%s\n", pathClassName(static_cast<PathClass>(i)), 100 * t.classShare[i],
                    opt.ophan ? (std::string("   color ") + std::to_string(c.x).substr(0, 4) + "," +
                                 std::to_string(c.y).substr(0, 4) + "," + std::to_string(c.z).substr(0, 4))
                                    .c_str()
                              : "");
    }
}

}  // namespace

int main(int argc, char** argv) {
    Options opt;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "missing value for %s\n", a.c_str());
                std::exit(2);
            }
            return argv[++i];
        };
        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "--preset") opt.preset = next();
        else if (a == "--crystal") opt.crystal = next();
        else if (a == "--ca") opt.ca = std::atof(next());
        else if (a == "--pyramid") opt.pyramid = std::atof(next());
        else if (a == "--orient") opt.orient = next();
        else if (a == "--tilt") opt.tilt = std::atof(next());
        else if (a == "--roll") opt.roll = std::atof(next());
        else if (a == "--spin") opt.spin = std::atof(next());
        else if (a == "--sun-elev") opt.sunElev = std::atof(next());
        else if (a == "--sun-az") opt.sunAz = std::atof(next());
        else if (a == "--point-sun") opt.pointSun = true;
        else if (a == "--ophan") opt.ophan = true;
        else if (a == "--mono") opt.mono = std::atof(next());
        else if (a == "--rays") opt.rays = parseCount(next());
        else if (a == "--max-interactions") opt.maxInteractions = std::atoi(next());
        else if (a == "--res") opt.res = std::atoi(next());
        else if (a == "--view-size") opt.viewSize = std::atoi(next());
        else if (a == "--view-radius") opt.viewRadius = std::atof(next());
        else if (a == "--exposure") opt.exposure = std::atof(next());
        else if (a == "--sweep") {
            opt.sweepParam = next();
            opt.sweepFrom = std::atof(next());
            opt.sweepTo = std::atof(next());
            opt.frames = std::atoi(next());
        }
        else if (a == "--fps") opt.fps = std::atoi(next());
        else if (a == "--threads") opt.threads = static_cast<unsigned>(std::atoi(next()));
        else if (a == "--seed") opt.seed = std::strtoull(next(), nullptr, 10);
        else if (a == "--out") opt.out = next();
        else { std::fprintf(stderr, "unknown option %s\n", a.c_str()); usage(); return 2; }
    }
    if (!opt.sweepParam.empty() && opt.sweepParam != "elev" && opt.sweepParam != "tilt" && opt.sweepParam != "spin") {
        std::fprintf(stderr, "--sweep parameter must be elev, tilt or spin\n");
        return 2;
    }

    if (auto slash = opt.out.find_last_of('/'); slash != std::string::npos) {
        std::string cmd = "mkdir -p '" + opt.out.substr(0, slash) + "'";
        if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "warning: could not create output folder\n");
    }

    SimJob job;
    try {
        job = makeJob(opt);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "crystal error: %s\n", e.what());
        return 2;
    }
    std::printf("Ophan CPU reference: %.0f rays%s, %s%s\n", opt.rays, opt.frames > 0 ? " per frame" : "",
                opt.mono > 0 ? "monochromatic" : "full spectrum", opt.ophan ? ", Ophan path coloring" : "");
    for (const auto& p : job.populations)
        std::printf("  population: %s c/a-based, %s, tilt %.2f, weight %.2f, %zu faces\n", p.crystal.name().c_str(),
                    orientationModeName(p.orientation.mode), p.orientation.tiltSigmaDeg, p.weight, p.crystal.faces().size());

    // ------------------------------------------------------------ single frame
    if (opt.frames <= 0) {
        Traced t = trace(job, opt, opt.seed);
        printStats(t, opt);
        bool ok = writeExrRgb(opt.out + "_equirect.exr", opt.res, opt.res / 2, t.img);
        View sunView = renderSunView(t, opt), sky = renderAllSky(t, opt);
        float scale = static_cast<float>(opt.exposure) / autoExposureRef(sunView);
        encode(sunView, scale);
        encode(sky, scale);
        ok &= writePng16Rgb(opt.out + "_sun.png", sunView.size, sunView.size, sunView.rgb);
        ok &= writePng16Rgb(opt.out + "_allsky.png", sky.size, sky.size, sky.rgb);
        ok &= writeProfile(opt.out + "_profile.csv", t, opt);
        std::printf("wrote %s_{equirect.exr,sun.png,allsky.png,profile.csv}%s\n", opt.out.c_str(), ok ? "" : " (with errors)");
        return ok ? 0 : 1;
    }

    // ------------------------------------------------------------ time-lapse
    // Exposure is fixed from the first frame so brightness changes are real, not auto-gain.
    float scale = 0;
    const int S = opt.viewSize;
    for (int f = 0; f < opt.frames; ++f) {
        double t01 = opt.frames > 1 ? static_cast<double>(f) / (opt.frames - 1) : 0.0;
        double value = opt.sweepFrom + (opt.sweepTo - opt.sweepFrom) * t01;
        Options fo = opt;
        if (opt.sweepParam == "elev") fo.sunElev = value;
        if (opt.sweepParam == "tilt") fo.tilt = value;
        if (opt.sweepParam == "spin") fo.spin = value;
        SimJob fj = makeJob(fo);
        Traced t = trace(fj, fo, opt.seed + static_cast<uint64_t>(f));
        View sunView = renderSunView(t, fo), sky = renderAllSky(t, fo);
        if (f == 0) scale = static_cast<float>(opt.exposure) / autoExposureRef(sunView);
        encode(sunView, scale);
        encode(sky, scale);
        std::vector<float> frame(static_cast<size_t>(2 * S) * S * 3, 0.0f);
        for (int j = 0; j < S; ++j)
            for (int i = 0; i < S; ++i)
                for (int c = 0; c < 3; ++c) {
                    size_t src = (static_cast<size_t>(j) * S + i) * 3 + c;
                    frame[(static_cast<size_t>(j) * 2 * S + i) * 3 + c] = sunView.rgb[src];
                    frame[(static_cast<size_t>(j) * 2 * S + S + i) * 3 + c] = sky.rgb[src];
                }
        char name[64];
        std::snprintf(name, sizeof name, "_f%04d.png", f);
        writePng16Rgb(opt.out + name, 2 * S, S, frame);
        std::printf("frame %d/%d  %s = %.2f  (%.2f s)\n", f + 1, opt.frames, opt.sweepParam.c_str(), value, t.seconds);
        std::fflush(stdout);
    }
    if (std::system("command -v ffmpeg >/dev/null 2>&1") == 0) {
        std::string cmd = "ffmpeg -loglevel error -y -framerate " + std::to_string(opt.fps) + " -i '" + opt.out +
                          "_f%04d.png' -c:v libx264 -pix_fmt yuv420p -crf 16 '" + opt.out + ".mp4'";
        if (std::system(cmd.c_str()) == 0) std::printf("wrote %s.mp4\n", opt.out.c_str());
    }
    return 0;
}
