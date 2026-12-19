<div align="center">

<img src="docs/icon.svg" width="140" alt="Ophan icon: a ring around the sun, crossed by two arcs">

<h1>Ophan</h1>

<p>
<b>Wheels within wheels, from first principles.</b><br>
A real-time simulator of the rings and arcs that ice crystals paint around the sun.<br>
Every halo comes from billions of traced light rays. Nothing is drawn by hand.
</p>

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](#build-and-run)
[![Vulkan 1.3](https://img.shields.io/badge/Vulkan-1.3-AC162C?logo=vulkan&logoColor=white)](#how-it-works)
[![macOS · Linux](https://img.shields.io/badge/macOS%20·%20Linux-supported-000?logo=apple&logoColor=white)](#build-and-run)
[![Blender](https://img.shields.io/badge/Blender-assets-E87D0D?logo=blender&logoColor=white)](#custom-crystals)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

[What you are seeing](#what-you-are-seeing) · [Ophan mode](#ophan-mode-which-ray-made-which-ring) ·
[Gallery](#gallery) · [How it works](#how-it-works) · [Build and run](#build-and-run) ·
[Using the viewer](#using-the-viewer) · [Accuracy](#is-it-right)

<img src="docs/media/hero.jpg" width="100%" alt="A full halo display over a snowfield, simulated: the 22 degree ring, sun dogs, tangent arcs, parhelic circle, circumzenithal arc and 46 degree ring">

<sub>Simulated, not painted: a complex halo display with the sun 22° up, from 6 billion traced rays.</sub>

</div>

## What you are seeing

On a cold day, high thin cloud is made of tiny hexagonal ice crystals, each a fraction of a millimeter
across. They act like prisms. Sunlight that passes through one is bent by a fixed amount (about 22° for
the commonest path), so from where you stand all the bent light seems to come from a ring around the sun.
Different paths through the crystal (in one side and out another, or bounced off an inside face first)
bend light by different amounts. Crystals that float flat, or point sideways, or tumble at random, each
add their own shapes. Together they make a *halo display*: rings, spots and arcs that cross one another.

Ophan is named after the *ophanim* of Ezekiel's vision, the "wheels within wheels", which some read as a
description of exactly such a display. The goal of this project is to show how those wheels arise and how
they move: as the sun climbs, some arcs slide outward, one stays at a fixed height, two close into a ring
and one fades away, all at the same time and in different directions.

<img src="docs/media/timelapse.gif" width="100%" alt="Time-lapse: the sun rises from 2 to 62 degrees. Left, natural color; right, each ray colored by its path through the crystal.">

<sub>The sun rising from 2° to 62°. Left: what your eye sees. Right: the same light, colored by the path each
ray took through its crystal (see <a href="#ophan-mode-which-ray-made-which-ring">Ophan mode</a>). Full-quality video:
<a href="docs/media/timelapse.mp4">timelapse.mp4</a>.</sub>

The main features in the picture at the top, from the inside out:

| Feature | What makes it |
|---|---|
| **22° halo**, the ring around the sun | Randomly tumbling crystals; light passes through two side faces at 60° to each other |
| **Sun dogs**, the bright colored spots either side | The same path, but through flat, horizontal plate crystals |
| **Upper tangent arc**, the gull-wing on top of the ring | Horizontal column crystals |
| **Parhelic circle**, the white band through the sun | Light reflected off the vertical faces of flat crystals; it stays at the sun's height |
| **Circumzenithal arc**, the rainbow-colored smile high up | Plates again, light in through the top face and out a side face (a 90° prism) |
| **46° halo** and **Parry arcs** | Rarer paths and rarer crystal orientations |

## Ophan mode: which ray made which ring

Switch on *Ophan mode* and every ray is colored by the route it took through its crystal instead of by its
real color. Each family of rays becomes its own wheel, so you can follow one through a time-lapse, or
switch families off one at a time to see what each contributes.

<img src="docs/media/complex_ophan.jpg" width="100%" alt="The same halo display in Ophan mode, with each ray colored by its path class">

| Color | Name | Path through the crystal | Makes |
|---|---|---|---|
| <img src="docs/swatches/orange.svg" width="14" height="14" alt=""> | orange | through two side faces 60° apart | 22° halo, sun dogs, tangent arcs, Parry and Lowitz arcs |
| <img src="docs/swatches/blue.svg" width="14" height="14" alt=""> | blue | through a top or bottom face and a side face (90°) | 46° halo, circumzenithal and circumhorizontal arcs |
| <img src="docs/swatches/white.svg" width="14" height="14" alt=""> | white | reflected off the outside of a face | sun pillars, parhelic circle (part) |
| <img src="docs/swatches/magenta.svg" width="14" height="14" alt=""> | magenta | in a top or bottom face, bounced inside, out a top or bottom face | reflections near the sun and its mirror image |
| <img src="docs/swatches/cyan.svg" width="14" height="14" alt=""> | cyan | in a side face, bounced inside, out a side face | parhelic circle, 120° parhelia |
| <img src="docs/swatches/yellow.svg" width="14" height="14" alt=""> | yellow | other reflected paths | Wegener and other rare arcs |
| <img src="docs/swatches/green.svg" width="14" height="14" alt=""> | green | through pyramidal faces | odd-radius halos (9°, 18°, 20°, 23°, 24°, 35°) |
| <img src="docs/swatches/violet.svg" width="14" height="14" alt=""> | violet | any other direct path | |
| <img src="docs/swatches/gray.svg" width="14" height="14" alt=""> | gray | straight through two parallel faces | (no deviation, so it just adds to the sun) |

A small **crystal inset** in the corner of the viewer shows the crystal itself, turning slowly, with a
handful of live rays drawn through it in the same colors.

## Gallery

| | |
|---|---|
| <img src="docs/media/sunrise.jpg" alt="Classic display just after sunrise"> | <img src="docs/media/cha.jpg" alt="Circumhorizontal arc under a high sun"> |
| **Just after sunrise.** Sun dogs, the tangent arcs as a V and a low parhelic circle, warm light on the snow. | **High summer sun.** Flat plates make the circumhorizontal arc, a horizontal rainbow band low in the sky, only possible when the sun is above 58°. |
| <img src="docs/media/parry.jpg" alt="Parry arcs"> | <img src="docs/media/parry_ophan.jpg" alt="Parry arcs in Ophan mode"> |
| **Parry arcs.** Columns that keep two side faces horizontal add the arcs hugging the upper tangent arc. | **The same, in Ophan mode.** Nearly everything is the orange 60° family, sorted by crystal orientation. |

## How it works

Plain version, then the details.

1. **Crystals.** You choose up to four populations of crystals: their shape (a hexagonal plate, a column,
   a crystal with pointed ends, or any convex shape modeled in Blender) and how they float in the air
   (tumbling at random, lying flat, pointing sideways, and so on).
2. **Light rays.** The graphics card fires about a billion simulated sunbeams a second. Each one picks a
   random crystal from the mix, tilted the way that population likes to float, and a random color of
   sunlight. It enters the crystal, and at every face it either reflects or passes through, with the
   probabilities given by the physics of light (Snell's law and the Fresnel equations, using the measured
   refractive index of ice at that color). When it leaves, its direction is recorded on a map of the whole sky.
3. **The halo builds up.** Over a second or two, billions of recorded rays turn the sky map from
   noise into a sharp, colorful halo. Change anything and it starts again.
4. **The scene.** The halo map is drawn into a physically modeled sky: blue from the air, a thin
   ice-cloud veil that dims the sky and scatters the halo light, a glow around the sun from light bent at
   crystal edges, and a snowfield lit by the same sun and sky. The camera exposes like a real one, so
   sunlit snow sits just under white whatever the sun's height.
5. **The time-lapse.** Raise the sun a quarter of a degree, wait until enough rays have built up, save a
   frame, repeat. Because every frame is simulated, the arcs move exactly as the physics says they should.

<details>
<summary><b>Technical details</b></summary>

**Tracer** (`src/core/`, CPU reference; `shaders/halo_trace.comp`, GPU)
- Crystals are convex polyhedra defined by face planes; ray-face intersection is a plane test per face.
- Sun as a 0.53° disc, spectrum a 5778 K blackbody sampled by inverse CDF; ice index from Warren & Brandt (2008);
  color by CIE 1931 2° matching functions to linear sRGB.
- Orientation modes: random, plate (c-axis vertical, Gaussian tilt), column (c-axis horizontal), Parry
  (column plus two prism faces horizontal), Lowitz (plate spinning about a horizontal a-axis).
- Fresnel-weighted Monte Carlo choice of reflection or transmission at every face, up to 8 internal interactions.
- Each population's rays are weighted by its crystals' projected area seen from the sun.
- Rays are binned into a 2048 × 1024 equirectangular sky map with float atomics, then normalized to a
  phase function (per steradian) for rendering.

**Rendering** (`src/render/`, `shaders/`), Vulkan 1.3 with dynamic rendering, running on MoltenVK on macOS

| When | Work |
|---|---|
| Startup | Atmosphere transmittance and multiple-scattering lookup tables (Hillaire 2020); tileable cirrus and snow-surface textures |
| Sun moves | Sky-view lookup table; sun shadow map |
| Every frame | Halo rays; halo map published as a texture; sky and sun illuminance; sky, veil and landscape; display transform |

- **Veil:** single-scattering slab of optical thickness τ. Half its extinction is diffraction into a narrow
  forward peak (the aureole); half follows the simulated halo phase function.
- **Exposure:** an incident-light reading facing the sun, bounded by sky brightness near sunrise, plus EV
  compensation. No metering, so time-lapses never flicker.
- **Display transform:** Khronos PBR Neutral, which keeps halo hues and saturation below the highlight shoulder.
- **Snowfield:** a Blender-generated glTF terrain with distant ridges, wind-packed snow detail, soft sun
  shadows and aerial perspective.

</details>

## Build and run

macOS (Apple silicon) or Linux with a Vulkan 1.3 GPU.

```bash
brew install cmake ninja glfw glm glslang molten-vk vulkan-loader vulkan-headers ffmpeg   # macOS
```

```bash
cmake -S . -B build -G Ninja && cmake --build build
```

```bash
./build/ophan_viewer
```

On Linux, install the same packages from your distribution (GLFW, GLM, glslang, the Vulkan loader and
headers). ffmpeg is only needed to encode time-lapse videos. Run the tests with:

```bash
ctest --test-dir build --output-on-failure
```

## Using the viewer

<img src="docs/media/viewer.jpg" width="100%" alt="The viewer: control panel on the left, live halo display in Ophan colors, crystal inset bottom right">

Drag to look around, scroll to zoom. `H` hides the panel, `Space` plays the time-lapse, `P` saves a screenshot.

| Panel | What it does |
|---|---|
| **Sun** | Elevation and azimuth. *Face the sun* turns the camera toward it. |
| **Time-lapse** | Steps the sun 0.25° at a time between two heights, each step once it has gathered the chosen number of rays. |
| **Crystals** | Ten presets of known displays, or build your own mix of up to four populations: shape, c/a (plate to column), orientation, tilt spread, weight. |
| **Ophan mode** | Color by ray path, switch path families on and off, show the crystal inset. |
| **Sky and camera** | Veil thickness and texture, halo on/off, field of view, exposure. |

Screenshots go to `out/screenshots/` as a 16-bit PNG and a linear HDR EXR.

### From the command line

Everything can run headless, for pictures and videos:

```bash
# One picture, saved once 2 billion rays have built up, 2x2 supersampled
./build/ophan_viewer --preset "Complex display" --ophan --sun-elev 25 --fov 100 --pitch 30 \
    --width 1920 --height 1080 --ssaa 2 --rays 2 --screenshot out/complex
```

```bash
# A time-lapse: sun from 2 to 62 degrees in 241 frames, 384 million rays per frame, encoded with ffmpeg
./build/ophan_viewer --preset "Complex display" --ophan --sweep-elev 2 62 241 --sweep-rays 384 \
    --width 1280 --height 720 --ssaa 2 --fov 100 --pitch 30 --screenshot out/timelapse/ophan
```

| Flag | Meaning |
|---|---|
| `--preset NAME` | One of the presets in the Crystals panel, e.g. `"Parry arcs"` |
| `--obj FILE` | Make population 1 a custom crystal from an OBJ file |
| `--ophan` | Color by ray path |
| `--sun-elev D`, `--sun-az D` | Sun position in degrees (azimuth from north, clockwise) |
| `--yaw D`, `--pitch D`, `--fov D` | Camera direction and field of view |
| `--tau T`, `--tex T` | Veil thickness (0 = clear sky) and texture |
| `--ev E`, `--no-halo` | Exposure compensation; hide the halo |
| `--width W`, `--height H`, `--ssaa N` | Output size in pixels and supersampling factor |
| `--screenshot PATH`, `--rays G` | Save `PATH.png` and `PATH.exr` once G billion rays have built up |
| `--ui` | With `--screenshot`: save the whole window, panel and inset included |
| `--sweep-elev A B N`, `--sweep-rays M`, `--fps F` | Time-lapse frames `PATH_fNNNN.png` and `PATH.mp4` |
| `--scene FILE.glb`, `--no-scene` | Another landscape, or a plain snow plane |

### Custom crystals

Any closed, convex, flat-faced mesh exported from Blender as OBJ (+Z up, which becomes the crystal's c-axis)
can be used: pick *Custom (OBJ)* as a population's shape, or pass `--obj`. Faces that line up with real ice
faces are recognized, so Ophan mode colors them correctly. Two examples are in `assets/crystals/`, built by
`tools/blender/build_crystals.py`: a triangular plate (used by the *Triangular plates* preset) and a
scalene column.

```bash
blender --background --factory-startup --python tools/blender/build_crystals.py
```

```bash
blender --background --factory-startup --python tools/blender/build_snowfield.py
```

### CPU reference tracer

`ophan_cpu_reference` is the slow, simple, double-precision version of the tracer that the GPU is checked
against. It writes a full-sky EXR, a sun-centered view, an all-sky fisheye and a radiance profile:

```bash
./build/ophan_cpu_reference --preset classic --sun-elev 20 --rays 100M --out out/classic
```

## Is it right?

- **Unit tests** check Snell's law and the Fresnel equations against textbook values, energy conservation,
  the color matching, crystal geometry, the orientation samplers, the OBJ loader, and that the procedural
  textures tile seamlessly.
- **Acceptance tests** trace real crystals and measure the halos against their analytic values: the inner
  edges of the 22° and 46° rings, red on the inside and blue on the outside, sun dogs that sit outside the
  22° ring and move outward as the sun rises, and sun dogs that vanish as the sun nears 61°.
- **GPU vs CPU** (`ctest -R gpu_vs_cpu`): eight crystal and orientation cases where the GPU sky map must match
  the CPU reference; the GPU's 22° halo inner edge lands at 21.90° against an analytic 21.915°.
  Throughput on an Apple M4 Pro is about 1 billion rays per second.

## Project layout

| Path | Contents |
|---|---|
| `src/core/` | Physics: crystals, OBJ loader, optics, orientations, spectrum, tracer, path classes. Pure C++. |
| `src/sim/` | The GPU halo tracer |
| `src/render/` | Sky, veil, landscape, procedural textures, exposure |
| `src/gfx/` | Vulkan context (MoltenVK-compatible) |
| `src/app/` | The viewer (GLFW + Dear ImGui) and presets |
| `shaders/` | GLSL compute and graphics shaders, compiled to SPIR-V at build time |
| `tools/` | CPU reference tracer, GPU comparison, Blender generators, `lookdev.sh` |
| `tests/` | Unit and acceptance tests |
| `assets/` | The snowfield and example crystals |
| [`PRD.md`](PRD.md) | The design document |

Conventions: world +x east, +y north, +z up; crystal c-axis +z, prism face k normal at azimuth k·60°.

## Credits

The method follows **HaloSim** (Les Cowley and Michael Schroeder). The sky is **Hillaire (2020)**, *A Scalable
and Production Ready Sky and Atmosphere Rendering Technique*. Ice optical constants are from **Warren and
Brandt (2008)**. The color-matching fit is **Wyman, Sloan and Shirley (2013)**. Also informed by
**Lumice** (LoveDaisy), **HaloRay** (naavis) and **CrystalTrace** (Forster, Weber and Mayer, 2025).
Built on Vulkan, MoltenVK, GLFW, Dear ImGui, cgltf and GLM.

## License

[MIT](LICENSE)
