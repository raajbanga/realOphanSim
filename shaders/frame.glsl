// Per-frame constants shared by all render shaders. Must match FrameUbo in src/render/renderer.cpp.
// World frame: meters, +x east, +y north, +z up. Atmosphere quantities in km.
#ifndef FRAME_GLSL
#define FRAME_GLSL
layout(std140, set = 0, binding = 0) uniform Frame {
    mat4 viewProj;
    mat4 invViewRot;     // clip -> world direction (rotation + projection only)
    mat4 lightViewProj;  // sun shadow map
    vec4 camPos;         // xyz meters
    vec4 sunDir;         // xyz unit, w sun illuminance at the top of the atmosphere
    vec4 sunParams;      // x cos(angular radius), y solid angle (sr), z limb darkening u
    vec4 rayleigh;       // rgb scattering /km, w scale height km
    vec4 mieScat;        // rgb scattering /km, w scale height km
    vec4 mieExt;         // rgb extinction /km, w Cornette-Shanks g
    vec4 ozone;          // rgb absorption /km
    vec4 radii;          // x planet radius km, y top of atmosphere km, z observer altitude km
    vec4 groundAlbedo;   // rgb
    vec4 cloud;          // x optical thickness, y height km, z texture amount (std dev), w texture tile km
    vec4 flags;          // x halo enabled, y landscape present, z supersampling factor, w EV compensation
    vec4 screen;         // xy HDR target size px, zw 1/size
} F;

const float PI = 3.14159265358979;
#endif
