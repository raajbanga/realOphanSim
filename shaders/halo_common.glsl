// Shared definitions for halo simulation shaders. Mirrors src/core (CPU reference).
#ifndef HALO_COMMON_GLSL
#define HALO_COMMON_GLSL

const float PI = 3.14159265358979;
const float TWO_PI = 6.28318530717959;
const int MAX_POLY = 12;
const int NUM_CLASSES = 9;

// Must match GpuFace in src/sim/gpu_sim.cpp (std430).
struct Face {
    vec4 plane;            // xyz outward normal, w offset
    vec4 info;             // x area, y kind (0 prism, 1 basal, 2 pyramidal, 3 custom), z kindIndex, w vertex count
    vec4 cdf[3];           // fan-triangle cumulative area fractions (up to 10 triangles)
    vec4 verts[MAX_POLY];  // polygon vertices (xyz)
};

struct Population {
    uvec4 a;  // x faceStart, y faceCount, z orientation mode, w spinUniform
    vec4 b;   // x cumulative weight, y tilt sigma (rad), z roll sigma (rad), w spin sigma (rad)
    vec4 c;   // x 1 / mean projected area
};

layout(std140, set = 0, binding = 0) uniform SimParams {
    vec4 sunDir;     // xyz, w = cos(sun angular radius)
    vec4 sunT1;
    vec4 sunT2;
    vec4 mono;       // x wavelength (0 = full spectrum), y refractive index at that wavelength
    uvec4 counts;    // x populations, y max interactions, z map width, w map height
    uvec4 run;       // x path-class mask, y unused, z ophan mode, w rays per thread
    vec4 specRange;  // x min nm, y max nm, z inverse-CDF table size, w spectral table size
    vec4 classColor[NUM_CLASSES];
} P;

layout(std430, set = 0, binding = 1) readonly buffer Faces { Face faces[]; };
layout(std430, set = 0, binding = 2) readonly buffer Pops { Population pops[]; };
layout(std430, set = 0, binding = 3) readonly buffer InvCdf { float invCdf[]; };  // wavelength at u = i/(N-1)
layout(std430, set = 0, binding = 4) readonly buffer Spec { vec4 spec[]; };       // per nm: rgb weight, n

// ---------------------------------------------------------------- RNG (PCG, 32-bit)
uint rngState;
uint pcgHash(uint v) {
    uint s = v * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}
uint nextU() {
    uint s = rngState;
    rngState = s * 747796405u + 2891336453u;
    uint w = ((s >> ((s >> 28u) + 4u)) ^ s) * 277803737u;
    return (w >> 22u) ^ w;
}
float rnd() { return float(nextU() >> 8) * (1.0 / 16777216.0); }
float rndNormal() {
    float u1 = 1.0 - rnd();
    float u2 = rnd();
    return sqrt(-2.0 * log(u1)) * cos(TWO_PI * u2);
}

// ---------------------------------------------------------------- rotations (columns = crystal axes in world)
mat3 rotX(float a) { float c = cos(a), s = sin(a); return mat3(vec3(1, 0, 0), vec3(0, c, s), vec3(0, -s, c)); }
mat3 rotY(float a) { float c = cos(a), s = sin(a); return mat3(vec3(c, 0, -s), vec3(0, 1, 0), vec3(s, 0, c)); }
mat3 rotZ(float a) { float c = cos(a), s = sin(a); return mat3(vec3(c, s, 0), vec3(-s, c, 0), vec3(0, 0, 1)); }

mat3 quatToMat(vec4 q) {
    float x = q.x, y = q.y, z = q.z, w = q.w;
    return mat3(vec3(1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)),
                vec3(2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)),
                vec3(2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)));
}

mat3 sampleOrientation(Population p) {
    uint mode = p.a.z;
    if (mode == 0u) {  // random (Shoemake)
        float u1 = rnd(), u2 = rnd(), u3 = rnd();
        float a = sqrt(1.0 - u1), b = sqrt(u1);
        return quatToMat(vec4(a * sin(TWO_PI * u2), a * cos(TWO_PI * u2), b * sin(TWO_PI * u3), b * cos(TWO_PI * u3)));
    }
    if (mode == 1u) {  // plate
        float tilt = abs(rndNormal() * p.b.y);
        float tiltDir = TWO_PI * rnd();
        float spin = TWO_PI * rnd();
        return rotZ(tiltDir) * rotX(tilt) * rotZ(spin);
    }
    if (mode == 2u || mode == 3u) {  // column / Parry
        float az = TWO_PI * rnd();
        float elev = rndNormal() * p.b.y;
        float roll = mode == 2u ? TWO_PI * rnd() : rndNormal() * p.b.z;
        return rotZ(az) * rotY(PI / 2.0 - elev) * rotZ(roll);
    }
    // Lowitz
    float az = TWO_PI * rnd();
    float spin = p.a.w != 0u ? TWO_PI * rnd() : rndNormal() * p.b.w;
    return rotZ(az) * rotX(spin) * rotZ(radians(-30.0));
}

// ---------------------------------------------------------------- optics
float fresnelR(float n1, float n2, float cosI) {
    cosI = clamp(cosI, 0.0, 1.0);
    float sinT = n1 / n2 * sqrt(max(0.0, 1.0 - cosI * cosI));
    if (sinT >= 1.0) return 1.0;
    float cosT = sqrt(1.0 - sinT * sinT);
    float rs = (n1 * cosI - n2 * cosT) / (n1 * cosI + n2 * cosT);
    float rp = (n1 * cosT - n2 * cosI) / (n1 * cosT + n2 * cosI);
    return 0.5 * (rs * rs + rp * rp);
}

vec3 refractDir(vec3 d, vec3 n, float eta) {  // n faces the incident side; caller guarantees no TIR
    float cosI = -dot(d, n);
    float k = max(0.0, 1.0 - eta * eta * (1.0 - cosI * cosI));
    return normalize(d * eta + n * (eta * cosI - sqrt(k)));
}

float projectedArea(uint start, uint count, vec3 d) {
    float a = 0.0;
    for (uint i = start; i < start + count; ++i) a += faces[i].info.x * max(0.0, -dot(faces[i].plane.xyz, d));
    return a;
}

// Returns the color class (see PathClass in src/core/path_class.hpp).
uint classify(uint firstFace, uint lastFace, uint count, bool externalRefl) {
    if (externalRefl) return 0u;
    if (count < 2u) return 8u;
    uint kin = uint(faces[firstFace].info.y), kout = uint(faces[lastFace].info.y);
    if (count > 2u) {
        if (kin == 1u && kout == 1u) return 5u;
        if (kin == 0u && kout == 0u) return 6u;
        return 7u;
    }
    if (dot(faces[firstFace].plane.xyz, faces[lastFace].plane.xyz) < -1.0 + 1e-5) return 3u;
    if (kin == 2u || kout == 2u) return 4u;
    if (kin == 0u && kout == 0u) {
        int diff = (int(faces[lastFace].info.z) - int(faces[firstFace].info.z) + 6) % 6;
        if (diff == 2 || diff == 4) return 1u;
    }
    if ((kin == 0u && kout == 1u) || (kin == 1u && kout == 0u)) return 2u;
    return 8u;
}

// Traces one ray. Returns false if dropped. Outputs sky direction, color weight, class.
bool traceOne(out vec3 skyDir, out vec3 color, out uint pathClass) {
    skyDir = vec3(0);
    color = vec3(0);
    pathClass = 0u;

    // Population.
    float u = rnd();
    uint pi = 0u;
    while (pi + 1u < P.counts.x && u >= pops[pi].b.x) ++pi;
    Population pop = pops[pi];
    uint fs = pop.a.x, fc = pop.a.y;

    // Wavelength.
    vec3 rgb = vec3(1);
    float n = P.mono.y;
    if (P.mono.x <= 0.0) {
        float N = P.specRange.z;
        float x = rnd() * (N - 1.0);
        uint i0 = uint(x);
        float lambda = mix(invCdf[i0], invCdf[min(i0 + 1u, uint(N) - 1u)], fract(x));
        float sx = clamp(lambda - P.specRange.x, 0.0, P.specRange.w - 1.001);
        uint s0 = uint(sx);
        vec4 sp = mix(spec[s0], spec[s0 + 1u], fract(sx));
        rgb = sp.rgb;
        n = sp.w;
    }

    // Point on the sun disc.
    vec3 toSun = P.sunDir.xyz;
    if (P.sunDir.w < 1.0) {
        float cosT = 1.0 - rnd() * (1.0 - P.sunDir.w);
        float sinT = sqrt(max(0.0, 1.0 - cosT * cosT));
        float phi = TWO_PI * rnd();
        toSun = normalize(P.sunDir.xyz * cosT + (P.sunT1.xyz * cos(phi) + P.sunT2.xyz * sin(phi)) * sinT);
    }

    mat3 R = sampleOrientation(pop);
    vec3 d = transpose(R) * (-toSun);
    float proj = projectedArea(fs, fc, d);
    if (proj <= 0.0) return false;
    float weight = proj * pop.c.x;

    // Entry face by projected area.
    float target = rnd() * proj, acc = 0.0;
    uint f = fs;
    for (uint i = fs; i < fs + fc; ++i) {
        float c = faces[i].info.x * max(0.0, -dot(faces[i].plane.xyz, d));
        if (c <= 0.0) continue;
        acc += c;
        f = i;
        if (target < acc) break;
    }
    vec3 nEntry = faces[f].plane.xyz;
    uint firstFace = f, lastFace = f, count = 1u;

    vec3 outDir;
    bool exited = false, ext = false;
    if (rnd() < fresnelR(1.0, n, -dot(d, nEntry))) {
        outDir = d - 2.0 * dot(d, nEntry) * nEntry;
        exited = true;
        ext = true;
    } else {
        // Uniform point on the entry face.
        float u1 = rnd();
        uint tri = 0u;
        uint ntri = uint(faces[f].info.w) - 2u;
        while (tri + 1u < ntri && u1 >= faces[f].cdf[tri >> 2u][tri & 3u]) ++tri;
        float su = sqrt(rnd()), u3 = rnd();
        vec3 p = faces[f].verts[0].xyz * (1.0 - su) + faces[f].verts[tri + 1u].xyz * (su * (1.0 - u3)) +
                 faces[f].verts[tri + 2u].xyz * (su * u3);
        d = refractDir(d, nEntry, 1.0 / n);

        for (uint k = 0u; k < P.counts.y; ++k) {
            float tMin = 1e30;
            uint g = 0xffffffffu;
            for (uint i = fs; i < fs + fc; ++i) {
                float dn = dot(faces[i].plane.xyz, d);
                if (dn <= 1e-7) continue;
                float t = (faces[i].plane.w - dot(faces[i].plane.xyz, p)) / dn;
                if (t < tMin) { tMin = t; g = i; }
            }
            if (g == 0xffffffffu) return false;
            p += d * max(tMin, 0.0);
            vec3 ng = faces[g].plane.xyz;
            lastFace = g;
            ++count;
            float cosInside = dot(d, ng);
            if (rnd() < fresnelR(n, 1.0, cosInside)) {
                d = normalize(d - 2.0 * cosInside * ng);
                continue;
            }
            outDir = refractDir(d, -ng, n);
            exited = true;
            break;
        }
    }
    if (!exited) return false;
    skyDir = -(R * outDir);
    pathClass = classify(firstFace, lastFace, count, ext);
    color = (P.run.z != 0u ? P.classColor[pathClass].rgb : rgb) * weight;
    return true;
}

#endif
