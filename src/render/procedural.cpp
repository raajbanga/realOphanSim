#include "render/procedural.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <thread>

namespace ophan {

namespace {

// Periodic 2D gradient (Perlin) noise. (x, y) in lattice units; the lattice repeats every
// (px, py) cells, so the field tiles.
uint32_t hash3(int32_t x, int32_t y, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(x) * 0x8da6b343u ^ static_cast<uint32_t>(y) * 0xd8163841u ^ seed * 0xcb1ab31fu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}

float gradNoise(float x, float y, int px, int py, uint32_t seed) {
    const float x0f = std::floor(x), y0f = std::floor(y);
    const float fx = x - x0f, fy = y - y0f;
    const int x0 = static_cast<int>(x0f), y0 = static_cast<int>(y0f);
    auto corner = [&](int dx, int dy) {
        int ix = ((x0 + dx) % px + px) % px, iy = ((y0 + dy) % py + py) % py;
        float a = static_cast<float>(hash3(ix, iy, seed) & 0xffffu) * (6.2831853f / 65536.0f);
        return std::cos(a) * (fx - dx) + std::sin(a) * (fy - dy);
    };
    auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
    const float u = fade(fx), v = fade(fy);
    const float a = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * u;
    const float b = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * u;
    return (a + (b - a) * v) * 1.4142f;  // roughly [-1, 1]
}

// Periodic fbm over the unit tile (u, v in [0, 1)), base lattice (px, py) cells.
float fbm(float u, float v, int px, int py, int octaves, uint32_t seed, float gain = 0.5f) {
    float s = 0, a = 1, norm = 0;
    for (int o = 0; o < octaves; ++o) {
        s += a * gradNoise(u * px, v * py, px, py, seed + static_cast<uint32_t>(o) * 101u);
        norm += a;
        a *= gain;
        px *= 2;
        py *= 2;
    }
    return s / norm;
}

template <class F>
void parallelRows(int n, F f) {
    unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    std::vector<std::thread> pool;
    for (unsigned t = 0; t < threads; ++t)
        pool.emplace_back([&, t] {
            for (int y = static_cast<int>(t); y < n; y += static_cast<int>(threads)) f(y);
        });
    for (auto& th : pool) th.join();
}

void standardize(std::vector<float>& f) {
    double sum = 0, sq = 0;
    for (float x : f) sum += x;
    const double mean = sum / f.size();
    for (float x : f) sq += (x - mean) * (x - mean);
    const double sd = std::sqrt(sq / f.size());
    for (float& x : f) x = static_cast<float>((x - mean) / std::max(sd, 1e-9));
}

}  // namespace

std::vector<float> makeCirrusField(int n) {
    std::vector<float> f(static_cast<size_t>(n) * n);
    parallelRows(n, [&](int y) {
        for (int x = 0; x < n; ++x) {
            float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
            // Large-scale curvature of the fibers (domain warp), so streaks bend and fan out.
            float wu = u + 0.12f * fbm(u, v, 2, 2, 3, 11u);
            float wv = v + 0.18f * fbm(u, v, 2, 2, 3, 23u);
            // Fibers: lattice 3x finer across the wind than along it; few octaves so they stay soft.
            float fibers = fbm(wu, wv, 2, 6, 4, 37u, 0.5f);
            // Broad patchiness so the veil is thicker in places.
            float patches = fbm(u + 0.3f * (wu - u), v, 2, 2, 4, 53u);  // warp offset only: stays periodic
            f[static_cast<size_t>(y) * n + x] = 0.45f * fibers + 0.75f * patches;
        }
    });
    standardize(f);
    return f;
}

std::vector<float> makeSnowSlopeField(int n, float tileMeters, float ampMeters) {
    std::vector<float> h(static_cast<size_t>(n) * n);
    parallelRows(n, [&](int y) {
        for (int x = 0; x < n; ++x) {
            float u = (x + 0.5f) / n, v = (y + 0.5f) / n;
            float wu = u + 0.05f * fbm(u, v, 3, 3, 3, 71u);
            // Sastrugi: sharp-crested ridges elongated along the wind (+x).
            float r = 1.0f - std::fabs(fbm(wu, v, 2, 7, 4, 83u));
            float ridges = r * r;
            float drifts = fbm(u, v, 2, 2, 4, 97u);
            float grain = fbm(u, v, 32, 32, 3, 131u);
            h[static_cast<size_t>(y) * n + x] = 0.55f * ridges + 0.35f * drifts + 0.04f * grain;
        }
    });
    standardize(h);
    const float texel = tileMeters / n;
    std::vector<float> slopes(static_cast<size_t>(n) * n * 2);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            auto at = [&](int i, int j) { return h[static_cast<size_t>((j + n) % n) * n + (i + n) % n] * ampMeters; };
            slopes[(static_cast<size_t>(y) * n + x) * 2 + 0] = (at(x + 1, y) - at(x - 1, y)) / (2 * texel);
            // Texture rows run toward -v; world +y is up the texture, so flip.
            slopes[(static_cast<size_t>(y) * n + x) * 2 + 1] = (at(x, y - 1) - at(x, y + 1)) / (2 * texel);
        }
    return slopes;
}

}  // namespace ophan
