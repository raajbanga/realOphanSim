#version 450
#extension GL_GOOGLE_include_directive : require
#include "sky_common.glsl"
#include "lighting.glsl"
layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec4 w = F.invViewRot * vec4(vUv * 2.0 - 1.0, 1.0, 1.0);
    vec3 v = normalize(w.xyz / w.w);
    // Derivatives in uniform control flow: cloud texture filtering and sun-disc antialiasing.
    vec2 cuv = cloudUv(vec3(v.xy, max(v.z, 0.02)));
    vec4 grad = vec4(dFdx(cuv), dFdy(cuv));
    float pixelAngle = max(length(dFdx(v)), length(dFdy(v)));
    vec3 L;
    if (v.z >= 0.0 || F.flags.y > 0.5) {
        L = skyWithVeil(v, grad, pixelAngle);
    } else {
        // No landscape loaded: a level snow plane fading into the horizon haze.
        float t = F.camPos.z / max(-v.z, 1e-4);
        vec3 E = Lgt.sunIlluminance.rgb * max(F.sunDir.z, 0.0) + Lgt.skyIrradiance.rgb;
        vec3 ground = F.groundAlbedo.rgb / PI * E;
        float fog = 1.0 - exp(-t / 40000.0);
        L = mix(ground, skyRadiance(normalize(vec3(v.xy, 0.0))), fog);
    }
    outColor = vec4(L, 1.0);
}
