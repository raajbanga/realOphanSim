// Sky radiance for a world-space view direction: atmosphere, cirrostratus veil and sun.
//
// The veil is a thin plane-parallel ice cloud with extinction optical thickness tau. Large ice
// crystals have extinction efficiency 2: half of the removed light is diffracted into a narrow
// forward peak (the bright aureole around the sun), half is refracted and reflected by the crystal
// faces with the simulated phase function (the halo map).
#ifndef SKY_COMMON_GLSL
#define SKY_COMMON_GLSL
#include "atmosphere.glsl"

layout(set = 0, binding = 2) uniform sampler2D transmittanceLut;
layout(set = 0, binding = 3) uniform sampler2D multiScatterLut;
layout(set = 0, binding = 4) uniform sampler2D skyViewLut;
layout(set = 0, binding = 5) uniform sampler2D haloMap;     // equirect, phase function / 4pi (sr^-1)
layout(set = 0, binding = 9) uniform sampler2D cirrusTex;   // r: zero-mean, unit-variance thickness variation

vec3 transmittanceToTop(float rKm, float mu) {
    return textureLod(transmittanceLut, transmittanceUv(rKm, mu), 0).rgb;
}

// Clear-sky radiance in direction v (world, z up).
vec3 skyRadiance(vec3 v) {
    float h = F.radii.x + F.radii.z;
    vec2 sunH = F.sunDir.xy, vH = v.xy;
    float cosLV = (dot(sunH, sunH) > 1e-8 && dot(vH, vH) > 1e-8) ? dot(normalize(sunH), normalize(vH)) : 1.0;
    float Rb = F.radii.x;
    bool hitsGround = v.z < -sqrt(max(0.0, 1.0 - (Rb * Rb) / (h * h)));
    return textureLod(skyViewLut, skyViewUv(h, v.z, cosLV, hitsGround), 0).rgb;
}

// Where v meets the cloud plane, in texture tiles. Valid for v.z > 0.
vec2 cloudUv(vec3 v) {
    return v.xy / max(v.z, 0.02) * (F.cloud.y / F.cloud.w);
}

// Optical thickness along the vertical at the point the view ray crosses the cloud.
// grad: (d/dx, d/dy) of cloudUv for filtering.
float veilTau(vec3 v, vec4 grad) {
    float n = textureGrad(cirrusTex, cloudUv(v), grad.xy, grad.zw).r;
    return F.cloud.x * max(0.05, 1.0 + F.cloud.z * n);
}

vec3 haloPhase(vec3 v) {
    float az = atan(v.x, v.y);
    float el = asin(clamp(v.z, -1.0, 1.0));
    return textureLod(haloMap, vec2(az / (2.0 * PI) + 1.0, 0.5 - el / PI), 0).rgb;
}

// Forward diffraction peak of the crystals (normalized phase / 4pi, small-angle), convolved with the sun
// disc. Two Gaussians stand in for a size distribution of ~20-100 um crystals.
float diffractionPhase(float theta) {
    const float s1 = radians(0.4), s2 = radians(1.5);
    float g1 = exp(-0.5 * theta * theta / (s1 * s1)) / (2.0 * PI * s1 * s1);
    float g2 = exp(-0.5 * theta * theta / (s2 * s2)) / (2.0 * PI * s2 * s2);
    return 0.8 * g1 + 0.2 * g2;
}

// Full sky radiance. sunPixel: angular pixel size (rad) for an antialiased sun disc; 0 omits the disc;
// < 0 also omits the diffraction aureole (ambient.comp adds that analytically).
vec3 skyWithVeil(vec3 v, vec4 cloudGrad, float sunPixel) {
    vec3 sun = F.sunDir.xyz;
    float rObs = F.radii.x + F.radii.z;
    float theta = 2.0 * asin(clamp(0.5 * length(v - sun), 0.0, 1.0));
    vec3 L = skyRadiance(v);
    float tauV = 0.0;
    if (v.z > 0.0 && F.cloud.x > 0.0) {
        float muV = max(v.z, 0.02), muS = max(sun.z, 0.02);
        float tau = veilTau(v, cloudGrad);
        float rCloud = F.radii.x + F.cloud.y;
        // Sunlight arriving at the cloud, and the path from the cloud down to the observer.
        vec3 Ecloud = F.sunDir.w * transmittanceToTop(rCloud, sun.z) * smoothstep(-0.03, 0.0, sun.z);
        vec3 Tdown = clamp(transmittanceToTop(rObs, v.z) / max(transmittanceToTop(rCloud, v.z), vec3(1e-6)), 0.0, 1.0);
        // Single scattering transmitted through a slab: E P muS/(muV-muS) (e^-tau/muV - e^-tau/muS).
        float a = tau / muS, b = tau / muV;
        float slab = abs(muS - muV) < 1e-3 ? b * exp(-b) : muS / (muV - muS) * (exp(-b) - exp(-a));
        vec3 phase = vec3(sunPixel >= 0.0 ? 0.5 * diffractionPhase(theta) : 0.0);
        if (F.flags.x > 0.5) phase += 0.5 * haloPhase(v);
        // Clear-sky light from above the cloud (about a third of the total) is attenuated by it.
        L = L * (0.65 + 0.35 * exp(-b)) + Ecloud * phase * max(slab, 0.0) * Tdown;
        tauV = b;
    }
    if (sunPixel > 0.0) {
        float R = acos(F.sunParams.x);
        float cover = clamp((R - theta) / sunPixel + 0.5, 0.0, 1.0);
        if (cover > 0.0) {
            float rr = min(theta / R, 1.0);
            float mu = sqrt(max(0.0, 1.0 - rr * rr));
            vec3 u = vec3(0.50, 0.60, 0.72) * F.sunParams.z / 0.6;  // limb darkening, bluer limbs darker
            vec3 limb = (1.0 - u * (1.0 - mu)) / (1.0 - u / 3.0);
            vec3 Lsun = F.sunDir.w / F.sunParams.y * limb * transmittanceToTop(rObs, v.z) * exp(-tauV);
            L += Lsun * cover;
        }
    }
    return L;
}
#endif
