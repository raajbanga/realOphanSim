#version 450
#extension GL_GOOGLE_include_directive : require
// Supersample resolve, exposure and display transform.
// Exposure is physical rather than metered: a white Lambertian surface lit by the current sun and sky
// maps to display white, so snow always reads as snow and time-lapses never pump.
#include "frame.glsl"
#include "lighting.glsl"
layout(set = 0, binding = 6) uniform sampler2D hdrImage;
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

// Khronos PBR Neutral: keeps hue and saturation below the highlight shoulder (faithful halo colors).
vec3 pbrNeutral(vec3 c) {
    const float startCompression = 0.8 - 0.04, desaturation = 0.15;
    float x = min(c.r, min(c.g, c.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    c -= offset;
    float peak = max(c.r, max(c.g, c.b));
    if (peak < startCompression) return c;
    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    c *= newPeak / peak;
    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(c, vec3(newPeak), g);
}

vec3 srgbEncode(vec3 l) {
    l = clamp(l, 0.0, 1.0);
    return mix(12.92 * l, 1.055 * pow(l, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), l));
}

void main() {
    int ss = int(F.flags.z + 0.5);
    ivec2 base = ivec2(gl_FragCoord.xy) * ss;
    vec3 c = vec3(0);
    for (int y = 0; y < ss; ++y)
        for (int x = 0; x < ss; ++x) c += texelFetch(hdrImage, base + ivec2(x, y), 0).rgb;
    c /= float(ss * ss);
    float exposure = 0.8 * exp2(F.flags.w) / whiteReference();  // white card -> 0.8, below the highlight shoulder
    vec3 mapped = pbrNeutral(c * exposure);
    // Triangular-ish dither against banding in smooth skies.
    float n = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    outColor = vec4(srgbEncode(mapped) + n / 255.0, 1.0);
}
