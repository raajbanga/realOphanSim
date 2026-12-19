#version 450
#extension GL_GOOGLE_include_directive : require
// Landscape: snow lit by the simulated sun (shadow-mapped) and sky, with aerial perspective.
#include "sky_common.glsl"
#include "lighting.glsl"
layout(set = 1, binding = 0) uniform sampler2D shadowMap;  // depth, compared manually (no comparison samplers on MoltenVK)
layout(set = 1, binding = 1) uniform sampler2D snowSlopes; // rg: surface slopes of an 8 m tile of wind-packed snow
layout(location = 0) in vec3 vPos;
layout(location = 1) in vec3 vNormal;
layout(location = 2) in vec4 vMat;
layout(location = 0) out vec4 outColor;

float sunVisibility(vec3 p, vec3 n) {
    vec4 sc = F.lightViewProj * vec4(p + n * 0.05, 1.0);
    vec3 c = sc.xyz / sc.w;
    vec2 uv = c.xy * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0))) || c.z > 1.0) return 1.0;
    // Bilinear-weighted PCF over a 4x4 texel footprint.
    vec2 size = vec2(textureSize(shadowMap, 0));
    vec2 st = uv * size - 0.5;
    vec2 f = fract(st);
    ivec2 base = ivec2(floor(st)) - 1;
    float s = 0.0, wsum = 0.0;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            float w = (x == 0 ? 1.0 - f.x : (x == 3 ? f.x : 1.0)) * (y == 0 ? 1.0 - f.y : (y == 3 ? f.y : 1.0));
            ivec2 q = clamp(base + ivec2(x, y), ivec2(0), ivec2(size) - 1);
            s += w * (c.z - 0.0006 <= texelFetch(shadowMap, q, 0).r ? 1.0 : 0.0);
            wsum += w;
        }
    return s / wsum;
}

void main() {
    // Surface detail from two scales of the precomputed snow tile; mipmapping fades it with distance.
    vec3 toEye = F.camPos.xyz - vPos;
    float dist = length(toEye);
    vec2 slope = texture(snowSlopes, vPos.xy / 8.0).rg + 0.5 * texture(snowSlopes, vPos.xy / 1.9 + 0.37).rg;
    slope *= exp(-dist / 120.0);  // beyond ~100 m the relief is sub-pixel; let the geometry carry the shading
    vec3 ng = normalize(vNormal);
    vec3 n = normalize(ng + vec3(-slope, 0.0) * ng.z);
    vec3 albedo = vMat.rgb;
    vec3 V = toEye / dist, L = F.sunDir.xyz;

    // Snow scatters below its surface: a slightly wrapped Lambert lobe, plus a weak broad forward lobe.
    float NdotL = dot(n, L);
    float diffuse = max(0.0, (NdotL + 0.12) / 1.12);
    float forward = 0.05 * pow(max(dot(reflect(-V, n), L), 0.0), 4.0) * max(NdotL, 0.0);
    float vis = sunVisibility(vPos, ng);
    vec3 Lo = Lgt.sunIlluminance.rgb * vis * (albedo / PI * diffuse + forward);
    // Sky light on the visible part of the dome, plus light bounced from surrounding snow.
    vec3 Eground = (Lgt.sunIlluminance.rgb * max(L.z, 0.0) + Lgt.skyIrradiance.rgb) * F.groundAlbedo.rgb;
    Lo += albedo / PI * (Lgt.skyIrradiance.rgb * (0.5 + 0.5 * n.z) + Eground * (0.5 - 0.5 * n.z));

    // Aerial perspective: extinction near the ground plus in-scattered horizon sky.
    vec3 T = exp(-sampleMedium(0.1).extinction * dist * 1e-3);
    vec3 horizon = skyRadiance(normalize(vec3(-V.xy, max(-V.z, 0.0) + 0.003)));
    outColor = vec4(Lo * T + horizon * (1.0 - T), 1.0);
}
