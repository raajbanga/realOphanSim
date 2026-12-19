# Ophan: Real-Time Ice Halo Simulator — PRD

> **Status (December 2026):** M1 to M5 are built: CPU reference, GPU tracer and viewer, sky, veil and snowfield,
> the full crystal system with OBJ crystals, Ophan coloring, the time-lapse, the crystal inset and screenshots.
> Not built: the fisheye all-sky view, location presets beyond the snowfield, animating tilt or spin in the
> time-lapse, and the bounded-walking stretch goal. See the [README](README.md) for usage.

## 1. What this is

A native desktop app that simulates atmospheric ice-crystal halos from first principles and renders them in a photoreal sky. You stand in a real-looking landscape, look around with the mouse, and watch a full halo display (the "wheels within wheels") build up from millions of simulated light rays.

It's a physics instrument that happens to look like a photograph, not a game.

## 2. Goals

1. **Physically correct.** Every halo comes from ray-tracing sunlight through ice crystals with Snell's law and the Fresnel equations. Nothing is painted by hand.
2. **Photoreal.** It should be hard to tell a screenshot from a real halo photo: physically based sky, HDR, a realistic snow landscape, camera-like exposure.
3. **Show the ophan.** Make it obvious how the rings arise, move and transform as conditions change. The headline feature is an animated time-lapse with Ophan-mode path coloring: as the sun climbs, the sun dogs slide outward, the parhelic circle stays put, the tangent arcs close into the circumscribed halo and the circumzenithal arc fades. Different wheels move in different directions at the same time.
4. **Simple.** One fixed observer, one window, a small control panel.

## 3. Non-goals

- Free walking or flying. The camera rotates in place. Bounded walking (a few tens of meters around the start point) is a stretch goal: halos are fixed relative to the sun, so walking only demonstrates that they follow the observer.
- VR.
- Game features: characters, scoring, menus beyond the control panel.
- Weather simulation beyond a thin ice-crystal cloud layer.
- Diffraction and wave optics in v1 (geometric optics only, like HaloSim and CrystalTrace).

## 4. User experience

- **Main view:** full-screen sky and landscape from a fixed spot. Mouse drag to look, scroll to zoom (field of view 10°–120°, plus an optional fisheye all-sky mode).
- **Halo build-up:** rays accumulate continuously, so the halo sharpens over a few seconds and restarts when a parameter changes.
- **Control panel** (collapsible, Dear ImGui):
  - Sun elevation (−2° to 90°) and azimuth
  - Location preset (snowfield first, more later)
  - Crystal population mixer: up to 4 populations, each with shape, orientation mode, tilt spread and weight
  - Cloud optical thickness, i.e. how strong the halo is versus the sky
  - Ray budget per frame, exposure
  - **Ophan mode:** color rays by path (see §6.4)
  - **Time-lapse (headline):** animate the sun elevation, and optionally crystal tilt σ or Lowitz spin, with Ophan coloring on, so each wheel's motion can be followed. Play, pause, scrub, loop.
  - Presets of known halo displays
  - Screenshot (16-bit PNG and EXR)
- **Crystal inset** (toggle): a small 3D view of one crystal with a handful of live ray paths drawn through it.

## 5. Locations

Each location is a Blender-built environment exported as glTF.

| Priority | Location | Notes |
|---|---|---|
| P0 | Arctic snowfield | Flat to gently rolling snow, distant low ridgeline, a few half-buried posts or poles for scale. Where real full displays are most often photographed. |
| P1 | Open grassland | Winter-dry grass, no structures. |
| P2 | Ancient river plain | Reeds, slow river with sky reflection, mudbrick ruins on the horizon. |

Requirements for each location:

- Real-world scale (meters) with the camera at 1.7 m eye height.
- PBR materials (base color, roughness, normal); snow gets subsurface-like softening.
- A horizon line that is roughly level, so the parhelic circle and sun-dog geometry read correctly.
- Lit only by the simulated sun and sky. No baked lighting that could contradict the sun position.

## 6. Physics specification

### 6.1 Crystals

- Defined as convex polyhedra by their face planes (normal + offset).
- Built-in shapes: hexagonal plate, hexagonal column, pyramidal (with configurable pyramid face angles), plus custom shapes.
- Custom crystals are modeled in Blender as low-poly, flat-faced convex meshes and exported as OBJ. A loader converts the mesh faces into planes and rejects non-convex input.
- Parameter: aspect ratio c/a = prism length ÷ face-to-face width of the hexagon (plates < 1, columns > 1), plus optional per-face distance offsets for irregular prisms.

### 6.2 Optics (per ray)

- **Refractive index of ice, n(λ):** tabulated from Warren & Brandt (2008), interpolated. About 1.31 in visible light, higher toward blue.
- **Refraction:** Snell's law, n₁ sin θ₁ = n₂ sin θ₂, in vector form.
- **Reflection vs. transmission:** full unpolarized Fresnel equations (average of s and p). Choose the branch stochastically by probability (Russian roulette), as HaloSim does.
- **Total internal reflection** handled automatically when the transmission angle is undefined.
- **Termination:** the ray exits the crystal, or reaches a maximum of 8 internal interactions (configurable).
- **Absorption:** ignored in v1; it's negligible at visible wavelengths for crystals this small.

### 6.3 Orientations

Each crystal sample gets a random orientation drawn from its population's distribution. Vertical = local gravity.

| Mode | Definition | Produces |
|---|---|---|
| Random | Uniform over all 3D rotations | 22° and 46° halos |
| Plate | c-axis vertical ± Gaussian tilt σ; random rotation about c | Sun dogs, parhelic circle, circumzenithal and circumhorizontal arcs |
| Column | c-axis horizontal ± σ; random azimuth and roll | Tangent arcs, circumscribed halo |
| Parry | Column plus two prism faces held horizontal ± σ | Parry arcs |
| Lowitz | Plate spinning about a horizontal a-axis (the vertex-to-vertex diagonal), with a spin-angle distribution | Lowitz arcs |

### 6.4 Ray-path tracking ("Ophan mode")

- Each ray records its face sequence (e.g. entered face 3, left face 5).
- Path IDs are hashed into a small set of named classes: 60° prism, 90° prism, basal reflection, and so on.
- In Ophan mode, each class renders in its own color, and the panel lists the classes with on/off toggles. This shows directly that every "wheel" is a different route through the same hexagon.

### 6.5 Spectrum and sun

- Rays sample wavelengths 380–720 nm, weighted by the solar spectrum (v1: 5778 K blackbody approximation). The camera is white-balanced so the sun itself maps to neutral white.
- The sun is a 0.53° disc. Ray origins are jittered across it, which naturally blurs the halo edges as in real photos.
- The accumulated spectral radiance converts to CIE XYZ (1931 2° color-matching functions), then to linear sRGB.

### 6.6 Output of the simulation

- A radiance map over the sky sphere (equirectangular, e.g. 4096×2048, float RGB), accumulated progressively.
- It's normalized so cloud optical thickness scales halo brightness relative to the sky, rather than the halo being stuck on top.

## 7. Rendering specification

1. **Sky:** physically based atmospheric scattering, Hillaire 2020 (a scalable, production-ready sky and atmosphere technique), with precomputed lookup tables. Gives correct blue sky, sunset colors and horizon brightening for any sun elevation.
2. **Cirrostratus veil:** a thin, high, slightly textured cloud layer that dims and whitens the sky. This is the medium the halo crystals live in.
3. **Halo:** sample the radiance map and add it to the sky radiance (in HDR, before tonemapping).
4. **Sun:** disc with limb darkening at physical radiance.
5. **Landscape:** PBR shading lit by the sun (with shadows) plus image-based sky light from the current sky.
6. **Camera:** HDR with physical exposure (an incident-light reference toward the sun, plus EV compensation), and a hue-preserving display transform (Khronos PBR Neutral) so halo colors survive. Glare around the sun comes from the simulated diffraction aureole of the ice crystals, not from lens bloom. No gameplay-style effects.

## 8. Tech stack

| Area | Choice | Why |
|---|---|---|
| Language | C++20 | Native, fast, owns every equation |
| Graphics/compute | Vulkan 1.3 | One codebase for Windows and Mac (MoltenVK) |
| Shaders | GLSL → SPIR-V (glslang) | Standard for Vulkan |
| Window/input | GLFW | Small, cross-platform |
| Math | glm | Standard |
| UI | Dear ImGui | Fast tool UI |
| Assets | glTF 2.0 via cgltf; OBJ for crystals | Blender exports both natively |
| Image I/O | stb_image(_write), tinyexr | Screenshots and HDR textures |
| Build | CMake + vcpkg | Same on both platforms |

**Why not Unreal:** its strengths (worlds, characters, its own sky and lighting) aren't needed, and it would fight the custom physics and compute work.

**Mac caveat:** MoltenVK translates Vulkan to Metal and supports compute shaders, but some features are limited. Testing on Mac starts at milestone 2, not at the end.

## 9. Architecture

```
src/
  core/      crystal geometry, optics, orientation sampling, spectrum (pure C++, no GPU)
  sim/       GPU ray-trace compute pipeline + radiance accumulation
  render/    sky LUTs, cloud layer, landscape PBR, sun, post-processing
  assets/    glTF scenes, OBJ crystals, location presets
  app/       window, camera, ImGui panel, presets, screenshots
tools/
  cpu_reference/  CPU tracer that writes PNG/EXR; the source of truth for testing
shaders/
assets/
  locations/  snowfield.glb, grassland.glb, riverplain.glb
  crystals/   *.obj
```

- `core/` compiles both into the CPU reference tool and as shared logic mirrored by the GPU shaders. The GPU output must match the CPU reference.
- A simulation "job" = crystal populations + sun position + wavelength range. Any change resets the accumulation.

## 10. Milestones and acceptance criteria

**M1: CPU reference tracer (physics proof)**
- Writes all-sky EXR/PNG images for random, plate and column crystals.
- Measured with a point sun at 550 nm (n = 1.3110): the 22° halo inner edge at 21.92° ± 0.05° and the 46° halo at 45.95° ± 0.1°, the analytic minimum deviations for 60° and 90° prisms. Real-image edges sit lower because the red edge leads: full-spectrum minimum deviations at 700 nm are 21.60° and 45.07°. With a 0.53° sun the measured edges are ≈21.9° and ≈45.2°.
- Red inner edge and bluish outer fringe present.
- Sun dogs sit outside the 22° halo and move outward as the sun rises, matching Bravais' formula for their azimuth. The direct 60° prism path disappears at 60.7° sun elevation at 550 nm (60.2°–60.9° across the spectrum).

**M2: GPU sim + bare viewer**
- Vulkan compute output matches the CPU reference within noise on all M1 cases.
- At least 10 million rays per second on a mid-range GPU.
- Mouse-look viewer with simple sky. Runs on Windows and Mac.

**M3: Photoreal sky + snowfield**
- Hillaire sky, cirrostratus veil, sun disc, HDR camera, filmic tonemap.
- Snowfield glTF location from Blender, lit by sun and sky.
- Acceptance: side-by-side with reference halo photos, a viewer can't immediately pick the render.

**M4: Full crystal system**
- Parry and Lowitz modes, population mixer, Blender OBJ crystals.
- Presets for several well-documented displays (e.g. classic 22° + sun dogs + upper tangent arc; a complex display with parhelic circle and 120° parhelia).

**M5: Ophan mode + polish**
- Ray-path coloring with class toggles and the animated time-lapse (headline feature, §2.3), crystal inset, screenshots.
- Stretch: bounded walking.
- Grassland and river-plain locations.

## 11. Validation

- Unit tests: Snell and Fresnel against analytic values; energy conservation (R + T = 1); orientation sampler histograms.
- Golden images from the CPU reference, compared automatically against GPU output.
- Qualitative comparison against HaloSim / Lumice output for the same crystals and sun elevation.

## 12. Prior art to study (check licenses before reusing any code)

- **HaloSim 3** (Les Cowley, Michael Schroeder): the reference method.
- **Lumice** / **ice_halo_sim** (LoveDaisy): C++ halo tracer, OBJ crystals, path filters.
- **HaloRay** (naavis): GPU-accelerated progressive accumulation.
- **CrystalTrace** (Forster, Weber, Mayer 2025): peer-reviewed Monte Carlo tracer for oriented crystals.
- **Hillaire 2020:** "A Scalable and Production Ready Sky and Atmosphere Rendering Technique."
- **Warren & Brandt 2008:** optical constants of ice.

## 13. Risks

| Risk | Mitigation |
|---|---|
| Physics subtly wrong while looking plausible | CPU reference + measured-angle tests before any graphics work |
| MoltenVK gaps on Mac | Test on Mac from M2; keep compute shaders to core Vulkan features |
| Halo looks stuck on top of the sky instead of part of it | Add halo radiance in HDR before tonemapping, scaled by cloud thickness |
| Noise takes too long to clear | Progressive accumulation, importance-sample the sun disc, adjustable ray budget |
| Scope creep toward "game" | Non-goals list; camera stays fixed |
