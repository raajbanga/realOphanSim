// Scene illuminance written by ambient.comp each frame and read by the shading and tonemap passes.
#ifndef LIGHTING_GLSL
#define LIGHTING_GLSL
// Fragment shaders only read it (MoltenVK lacks fragmentStoresAndAtomics); ambient.comp defines LIGHTING_WRITE.
#ifdef LIGHTING_WRITE
layout(std430, set = 0, binding = 8) buffer Lighting {
#else
layout(std430, set = 0, binding = 8) readonly buffer Lighting {
#endif
    vec4 skyIrradiance;   // rgb: sky (incl. veil and halo) irradiance on a horizontal surface
    vec4 sunIlluminance;  // rgb: direct sun illuminance at the observer, normal incidence
} Lgt;

// Exposure reference, as an incident-light meter pointed at the sun: radiance of a white Lambertian card
// facing the sun (direct sun at normal incidence plus half the sky). Keeps sunlit snow near display white at
// any sun elevation. Near sunrise the snow gets little direct light while the veil overhead is still in full
// sun, so the reference never drops below 1.6x the mean sky radiance: the sky is never exposed brighter
// than about 60% of display white on average.
float whiteReference() {
    const vec3 Y = vec3(0.2126, 0.7152, 0.0722);
    float card = dot(Lgt.sunIlluminance.rgb + 0.5 * Lgt.skyIrradiance.rgb, Y) / PI;
    float sky = dot(Lgt.skyIrradiance.rgb, Y) / PI;
    return max(max(card, 1.6 * sky), 1e-6);
}
#endif
