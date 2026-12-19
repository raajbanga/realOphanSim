// M2 acceptance: GPU (Vulkan compute) output must match the CPU reference within noise,
// and the GPU must trace at least 10 M rays/s.
//
// "Within noise" is measured, not assumed: for each case the CPU reference is run twice
// with different seeds, and the GPU-vs-CPU difference must not exceed the CPU-vs-CPU
// difference by more than 25%. Exit code 77 = skipped (no Vulkan device).
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "core/optics.hpp"
#include "core/path_class.hpp"
#include "core/sky_map.hpp"
#include "core/tracer.hpp"
#include "io/image_io.hpp"
#include "sim/gpu_sim.hpp"

using namespace ophan;

namespace {

struct Case {
    std::string name;
    SimJob job;
    bool ophan = false;
};

SimJob single(Crystal c, OrientationParams o, double elev, double mono = 0, bool point = false) {
    SimJob j;
    j.populations.push_back({std::move(c), o, 1.0});
    j.sun.elevationDeg = elev;
    j.sun.pointSource = point;
    j.monoWavelengthNm = mono;
    return j;
}

std::vector<Case> cases() {
    std::vector<Case> v;
    v.push_back({"random 550nm point sun", single(makeHexPrism(1.0), {OrientationMode::Random}, 20, 550, true)});
    v.push_back({"random full spectrum", single(makeHexPrism(1.0), {OrientationMode::Random}, 20)});
    v.push_back({"plate", single(makeHexPrism(0.3), {OrientationMode::Plate, 0.5}, 20)});
    v.push_back({"column", single(makeHexPrism(3.0), {OrientationMode::Column, 0.5}, 30)});
    v.push_back({"parry", single(makeHexPrism(3.0), {OrientationMode::Parry, 0.5, 1.0}, 20)});
    OrientationParams lw{OrientationMode::Lowitz};
    lw.spinSigmaDeg = 25;
    v.push_back({"lowitz", single(makeHexPrism(0.3), lw, 20)});
    v.push_back({"pyramidal random", single(makePyramidal(1.0, 0.6, 0.6), {OrientationMode::Random}, 20)});
    Case c{"complex (ophan colors)", {}, true};
    c.job.sun.elevationDeg = 25;
    c.job.populations.push_back({makeHexPrism(1.0), {OrientationMode::Random}, 0.25});
    c.job.populations.push_back({makeHexPrism(0.3), {OrientationMode::Plate, 0.6}, 0.3});
    c.job.populations.push_back({makeHexPrism(3.0), {OrientationMode::Column, 0.6}, 0.2});
    c.job.populations.push_back({makeHexPrism(3.0), {OrientationMode::Parry, 0.6, 1.0}, 0.15});
    c.job.populations.push_back({makeHexPrism(0.3), lw, 0.1});
    v.push_back(std::move(c));
    return v;
}

std::vector<float> cpuMap(const SimJob& job, bool ophan, int W, int H, uint64_t rays, uint64_t seed) {
    PreparedJob pj(job, seed);
    SkyMap m = runParallel<SkyMap>(
        pj, rays, seed, 0, [&] { return SkyMap(W, H); },
        [&](SkyMap& m, const RaySample& s) {
            m.addLaunchedWeight(s.weight);
            if (!s.valid) return;
            if (ophan) {
                const Crystal& c = job.populations[static_cast<size_t>(s.population)].crystal;
                m.deposit(s.skyDir, pathClassColor(classifyPath(c, s.path)) * s.weight);
            } else {
                m.deposit(s.skyDir, s.rgb);
            }
        },
        [](SkyMap& a, SkyMap& b) { a.merge(b); });
    return m.normalized();
}

// Average a normalized equirect map into coarse bins (solid-angle weighted), luminance only... per channel.
std::vector<double> coarse(const std::vector<float>& img, int W, int H, int f) {
    int cw = W / f, ch = H / f;
    std::vector<double> out(static_cast<size_t>(cw) * ch * 3, 0.0), wsum(static_cast<size_t>(cw) * ch, 0.0);
    for (int y = 0; y < H; ++y) {
        double e = kPi / 2 - kPi * (y + 0.5) / H, w = std::cos(e);
        for (int x = 0; x < W; ++x) {
            size_t b = static_cast<size_t>(y / f) * cw + static_cast<size_t>(x / f);
            for (int c = 0; c < 3; ++c) out[b * 3 + c] += img[(static_cast<size_t>(y) * W + x) * 3 + c] * w;
            wsum[b] += w;
        }
    }
    for (size_t b = 0; b < wsum.size(); ++b)
        for (int c = 0; c < 3; ++c) out[b * 3 + c] /= std::max(wsum[b], 1e-30);
    return out;
}

// Relative L1 difference over bins where the reference is significant (> 2% of its max),
// excluding bins within 1.5 deg of the sun (the forward-scattering spike).
double relL1(const std::vector<double>& a, const std::vector<double>& ref, int cw, int ch, const Vec3& sun) {
    auto nearSun = [&](int x, int y) {
        Vec3 d = dirFromAltAz(kPi / 2 - kPi * (y + 0.5) / ch, kTwoPi * (x + 0.5) / cw);
        return rad2deg(angleBetween(d, sun)) < 1.5 + 180.0 / ch;
    };
    double mx = 0;
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x)
            if (!nearSun(x, y))
                for (int c = 0; c < 3; ++c) mx = std::max(mx, ref[(static_cast<size_t>(y) * cw + x) * 3 + c]);
    double num = 0, den = 0;
    for (int y = 0; y < ch; ++y)
        for (int x = 0; x < cw; ++x) {
            if (nearSun(x, y)) continue;
            for (int c = 0; c < 3; ++c) {
                size_t i = (static_cast<size_t>(y) * cw + x) * 3 + c;
                if (ref[i] < 0.02 * mx) continue;
                num += std::fabs(a[i] - ref[i]);
                den += ref[i];
            }
        }
    return den > 0 ? num / den : 0;
}

double integral(const std::vector<float>& img, int W, int H, int channel) {
    double s = 0;
    for (int y = 0; y < H; ++y) {
        double eTop = kPi / 2 - kPi * y / H, eBot = kPi / 2 - kPi * (y + 1) / H;
        double dO = kTwoPi / W * (std::sin(eTop) - std::sin(eBot));
        for (int x = 0; x < W; ++x) s += img[(static_cast<size_t>(y) * W + x) * 3 + channel] * dO;
    }
    return s;
}

// Rising edge of the radial luminance profile around the sun in [lo, hi] degrees.
double profileEdge(const std::vector<float>& img, int W, int H, const Vec3& sun, double lo, double hi, double bin) {
    auto nb = static_cast<size_t>(90.0 / bin);
    std::vector<double> sum(nb, 0.0), wsum(nb, 0.0);
    for (int y = 0; y < H; ++y) {
        double e = kPi / 2 - kPi * (y + 0.5) / H, w = std::cos(e);
        for (int x = 0; x < W; ++x) {
            Vec3 d = dirFromAltAz(e, kTwoPi * (x + 0.5) / W);
            auto b = static_cast<size_t>(rad2deg(angleBetween(d, sun)) / bin);
            if (b >= nb) continue;
            sum[b] += img[(static_cast<size_t>(y) * W + x) * 3 + 1] * w;
            wsum[b] += w;
        }
    }
    double best = -1e30, at = 0;
    for (auto i = static_cast<size_t>(lo / bin) + 1; i <= static_cast<size_t>(hi / bin); ++i) {
        double a = sum[i] / std::max(wsum[i], 1e-30), b = sum[i - 1] / std::max(wsum[i - 1], 1e-30);
        if (a - b > best) { best = a - b; at = (static_cast<double>(i)) * bin; }
    }
    return at;
}

double runGpu(gfx::VkContext& ctx, GpuHaloSim& sim, const SimJob& job, bool ophan, uint64_t rays) {
    sim.setJob(job, ophan);
    const uint32_t batch = 4u << 20;
    const int batchesPerSubmit = 8;
    auto t0 = std::chrono::steady_clock::now();
    uint64_t done = 0;
    while (done < rays) {
        VkCommandBuffer cmd = ctx.beginOneTime();
        for (int b = 0; b < batchesPerSubmit && done < rays; ++b) {
            auto n = static_cast<uint32_t>(std::min<uint64_t>(batch, rays - done));
            sim.recordBatch(cmd, n);
            done += n;
        }
        ctx.endOneTime(cmd);
    }
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

}  // namespace

int main(int argc, char** argv) {
    bool quick = argc > 1 && std::strcmp(argv[1], "--quick") == 0;
    gfx::VkContext ctx;
    try {
        ctx.init({}, false);
    } catch (const std::exception& e) {
        std::printf("SKIP: no usable Vulkan device (%s)\n", e.what());
        return 77;
    }
    std::printf("GPU: %s\n", ctx.deviceName().c_str());

    const int W = 1024, H = 512, F = 8;  // coarse bins: 2.8 x 2.8 deg
    const uint64_t cpuRays = quick ? 4'000'000 : 16'000'000;
    const uint64_t gpuRays = quick ? 32'000'000 : 128'000'000;
    int failures = 0;

    GpuHaloSim sim;
    sim.init(ctx, W, H);
    for (const Case& c : cases()) {
        double secs = runGpu(ctx, sim, c.job, c.ophan, gpuRays);
        std::vector<float> g = sim.readNormalized();
        std::vector<float> c1 = cpuMap(c.job, c.ophan, W, H, cpuRays, 101);
        std::vector<float> c2 = cpuMap(c.job, c.ophan, W, H, cpuRays, 202);
        Vec3 sun = PreparedJob(c.job).sunDir();
        auto G = coarse(g, W, H, F), C1 = coarse(c1, W, H, F), C2 = coarse(c2, W, H, F);
        double noise = relL1(C2, C1, W / F, H / F, sun);
        double diff = relL1(G, C1, W / F, H / F, sun);
        double ig = integral(g, W, H, 1), ic = integral(c1, W, H, 1);
        // GPU has 8x the rays, so its own noise is small: expect diff ~ noise / sqrt(2) .. noise.
        bool ok = diff <= 1.25 * noise + 0.002 && std::fabs(ig - ic) < 0.01;
        std::printf("%-26s GPU %6.1f M rays/s | GPU-CPU %.4f vs CPU-CPU %.4f | energy GPU %.4f CPU %.4f  %s\n",
                    c.name.c_str(), gpuRays / secs * 1e-6, diff, noise, ig, ic, ok ? "OK" : "FAIL");
        if (!ok) ++failures;
    }

    // Throughput on the classic production setting (full spectrum, 2048x1024 map, 3 populations).
    {
        GpuHaloSim big;
        big.init(ctx, 2048, 1024);
        Case cl = cases().back();
        cl.ophan = false;
        runGpu(ctx, big, cl.job, false, 16'000'000);  // warm-up
        double secs = runGpu(ctx, big, cl.job, false, 256'000'000);
        double rate = 256.0 / secs;
        std::printf("throughput (complex display, full spectrum): %.1f M rays/s  %s (need >= 10)\n", rate,
                    rate >= 10 ? "OK" : "FAIL");
        if (rate < 10) ++failures;

        // 22 deg halo edge from the GPU alone (550 nm, point sun), at full resolution.
        SimJob mono = cases()[0].job;
        runGpu(ctx, big, mono, false, 512'000'000);
        std::vector<float> g = big.readNormalized();
        Vec3 sun = PreparedJob(mono).sunDir();
        double n = iceRefractiveIndex(550);
        double expect = rad2deg(2 * std::asin(n * 0.5)) - 60;
        double edge = profileEdge(g, 2048, 1024, sun, 19, 25, 0.1);
        std::printf("GPU 22 deg edge: %.2f deg (analytic %.3f)  %s\n", edge, expect,
                    std::fabs(edge - expect) <= 0.15 ? "OK" : "FAIL");
        if (std::fabs(edge - expect) > 0.15) ++failures;
        writeExrRgb("out/gpu_random550_equirect.exr", 2048, 1024, g);
        big.destroy();
    }
    sim.destroy();
    ctx.destroy();
    std::printf("%s\n", failures ? "GPU COMPARISON FAILED" : "GPU matches CPU reference");
    return failures ? 1 : 0;
}
