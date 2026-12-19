// Physically based atmosphere after Hillaire 2020, "A Scalable and Production Ready Sky and
// Atmosphere Rendering Technique" (EGSR). Planet frame: center at origin, observer on +z.
#ifndef ATMOSPHERE_GLSL
#define ATMOSPHERE_GLSL
#include "frame.glsl"

struct Medium { vec3 scattering; vec3 extinction; vec3 scatR; vec3 scatM; };

Medium sampleMedium(float hKm) {
    hKm = max(hKm, 0.0);
    float dR = exp(-hKm / F.rayleigh.w);
    float dM = exp(-hKm / F.mieScat.w);
    float dO = max(0.0, 1.0 - abs(hKm - 25.0) / 15.0);
    Medium m;
    m.scatR = F.rayleigh.rgb * dR;
    m.scatM = F.mieScat.rgb * dM;
    m.scattering = m.scatR + m.scatM;
    m.extinction = m.scatR + F.mieExt.rgb * dM + F.ozone.rgb * dO;
    return m;
}

// Distance to the nearest intersection with a sphere of radius R in front of o (or -1).
float raySphere(vec3 o, vec3 d, float R) {
    float b = dot(o, d);
    float c = dot(o, o) - R * R;
    float disc = b * b - c;
    if (disc < 0.0) return -1.0;
    float s = sqrt(disc);
    float t0 = -b - s, t1 = -b + s;
    if (t0 >= 0.0) return t0;
    if (t1 >= 0.0) return t1;
    return -1.0;
}

// Transmittance LUT parameterization (Bruneton 2017).
vec2 transmittanceUv(float r, float mu) {
    float Rb = F.radii.x, Rt = F.radii.y;
    float H = sqrt(Rt * Rt - Rb * Rb);
    float rho = sqrt(max(0.0, r * r - Rb * Rb));
    float disc = r * r * (mu * mu - 1.0) + Rt * Rt;
    float d = max(0.0, -r * mu + sqrt(max(disc, 0.0)));
    float dMin = Rt - r, dMax = rho + H;
    return vec2((d - dMin) / (dMax - dMin), rho / H);
}
void transmittanceParams(vec2 uv, out float r, out float mu) {
    float Rb = F.radii.x, Rt = F.radii.y;
    float H = sqrt(Rt * Rt - Rb * Rb);
    float rho = H * uv.y;
    r = sqrt(rho * rho + Rb * Rb);
    float dMin = Rt - r, dMax = rho + H;
    float d = dMin + uv.x * (dMax - dMin);
    mu = d == 0.0 ? 1.0 : (H * H - rho * rho - d * d) / (2.0 * r * d);
    mu = clamp(mu, -1.0, 1.0);
}

float rayleighPhase(float c) { return 3.0 / (16.0 * PI) * (1.0 + c * c); }
float miePhase(float g, float c) {  // Cornette-Shanks
    float k = 3.0 / (8.0 * PI) * (1.0 - g * g) / (2.0 + g * g);
    return k * (1.0 + c * c) / pow(1.0 + g * g - 2.0 * g * c, 1.5);
}

// Sky-view LUT parameterization (Hillaire 2020, non-linear around the horizon).
vec2 skyViewUv(float viewHeight, float cosViewZenith, float cosLightView, bool hitsGround) {
    float Rb = F.radii.x;
    float vHorizon = sqrt(max(0.0, viewHeight * viewHeight - Rb * Rb));
    float beta = acos(clamp(vHorizon / viewHeight, -1.0, 1.0));
    float zenithHorizon = PI - beta;
    float vz = acos(clamp(cosViewZenith, -1.0, 1.0));
    vec2 uv;
    if (!hitsGround) {
        float c = clamp(vz / zenithHorizon, 0.0, 1.0);
        c = 1.0 - sqrt(1.0 - c);
        uv.y = c * 0.5;
    } else {
        float c = clamp((vz - zenithHorizon) / beta, 0.0, 1.0);
        uv.y = sqrt(c) * 0.5 + 0.5;
    }
    uv.x = sqrt(clamp(-cosLightView * 0.5 + 0.5, 0.0, 1.0));
    return uv;
}
void skyViewParams(vec2 uv, float viewHeight, out float cosViewZenith, out float cosLightView) {
    float Rb = F.radii.x;
    float vHorizon = sqrt(max(0.0, viewHeight * viewHeight - Rb * Rb));
    float beta = acos(clamp(vHorizon / viewHeight, -1.0, 1.0));
    float zenithHorizon = PI - beta;
    float vz;
    if (uv.y < 0.5) {
        float c = 1.0 - 2.0 * uv.y;
        c = 1.0 - c * c;
        vz = zenithHorizon * c;
    } else {
        float c = uv.y * 2.0 - 1.0;
        vz = zenithHorizon + beta * c * c;
    }
    cosViewZenith = cos(vz);
    float c = uv.x * uv.x;
    cosLightView = -(c * 2.0 - 1.0);
}
#endif
