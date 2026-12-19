<div align="center">

<img src="docs/icon.svg" width="140" alt="Ophan icon: a ring around the sun, crossed by two arcs">

<h1>Ophan</h1>

<p>
<b>Wheels within wheels, from first principles.</b><br>
A real-time simulator of the rings and arcs that ice crystals paint around the sun.<br>
Every halo comes from billions of traced light rays. Nothing is drawn by hand.
</p>

[![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)](#quick-start)
[![Vulkan 1.3](https://img.shields.io/badge/Vulkan-1.3-AC162C?logo=vulkan&logoColor=white)](#how-it-works)
[![macOS and Linux](https://img.shields.io/badge/macOS%20%7C%20Linux-supported-444)](#quick-start)
[![Blender](https://img.shields.io/badge/Blender-assets-E87D0D?logo=blender&logoColor=white)](#using-the-viewer)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

[Features](#features) · [Screenshots](#screenshots) · [What makes each ring](#what-makes-each-ring) · [Ophan mode](#ophan-mode) ·
[How it works](#how-it-works) · [Is it right?](#is-it-right) · [Quick start](#quick-start) · [Viewer](#using-the-viewer) · [Credits](#credits)

<img src="docs/media/hero.jpg" width="100%" alt="A full halo display over a snowfield, simulated: the 22 degree ring, sun dogs, tangent arcs, parhelic circle, circumzenithal arc and 46 degree ring">

<sub>Simulated, not painted: a complex halo display with the sun 22° up, from 6 billion traced rays.</sub>

</div>

On a cold day, thin high cloud is made of tiny six-sided ice crystals. Each one bends sunlight like a prism, and together they paint
rings, spots and arcs across the sky. Ophan traces that light, ray by ray, to show how each shape arises and how it moves as the sun climbs.

It is named after the _ophanim_ of Ezekiel's vision, the "wheels within wheels", which some read as a description of such a display.

## Features

- **Real physics**: every ray refracts and reflects by Snell's law and the Fresnel equations, with the measured optics of ice.
- **Real time**: about a billion rays a second on an Apple M4 Pro. Change anything, and a new halo builds up in a second or two.
- **Ophan mode**: colors each ray by its path through the crystal, so you can see which ray made which ring.
- **Time-lapse**: raises the sun a step at a time and simulates every frame.
- **Ten presets**: from sun dogs to rare Lowitz arcs. Or mix up to four kinds of crystal of your own.
- **Your own crystals**: any closed, convex, flat-faced shape modeled in Blender.
- **A real sky**: air, a veil of ice cloud and a snowfield, all lit by the same sun.
- **Checked**: tested against textbook values, and against a slower, simpler tracer.

## Screenshots

<img src="docs/media/timelapse.gif" width="100%" alt="Time-lapse: the sun rises from 2 to 62 degrees. Left, natural color; right, each ray colored by its path through the crystal.">

<sub><b>The sun rising from 2° to 62°.</b> Left: what your eye sees. Right: the same light in <a href="#ophan-mode">Ophan mode</a>.
<a href="docs/media/timelapse.mp4">Watch it in full quality</a>.</sub>

<table>
  <tr>
    <td width="50%"><img src="docs/media/sunrise.jpg" alt="Classic display just after sunrise"><br><sub><b>Just after sunrise</b>: sun dogs, tangent arcs in a V, and warm light on the snow</sub></td>
    <td width="50%"><img src="docs/media/cha.jpg" alt="Circumhorizontal arc under a high sun"><br><sub><b>High summer sun</b>: a flat rainbow band, possible only when the sun is above 58°</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/media/parry.jpg" alt="Parry arcs"><br><sub><b>Parry arcs</b>: columns that keep two side faces level add arcs above the ring</sub></td>
    <td width="50%"><img src="docs/media/parry_ophan.jpg" alt="Parry arcs in Ophan mode"><br><sub><b>The same, in Ophan mode</b>: nearly all of it is one family of rays</sub></td>
  </tr>
</table>

## What makes each ring

Three things decide the shape: the form of the crystal, the way it floats, and the path light takes through it. From the inside out:

| Feature | What makes it |
|---|---|
| **22° halo**, the ring around the sun | Randomly tumbling crystals; light passes through two side faces at 60° to each other |
| **Sun dogs**, the bright colored spots either side | The same path, but through flat, horizontal plate crystals |
| **Upper tangent arc**, the gull-wing on top of the ring | Horizontal column crystals |
| **Parhelic circle**, the white band through the sun | Light reflected off the vertical faces of flat crystals; it stays at the sun's height |
| **Circumzenithal arc**, the rainbow-colored smile high up | Plates again, light in through the top face and out a side face (a 90° prism) |
| **46° halo** and **Parry arcs** | Rarer paths and rarer crystal orientations |

As the sun climbs, some arcs slide outward, one stays at a fixed height, two close into a ring and one fades away.

## Ophan mode

Every ray gets the color of its route through the crystal, instead of its real color. Follow one family through a time-lapse, or switch
families off to see what each one adds.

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

The **crystal inset** in the corner of the viewer shows the crystal turning slowly, with live rays drawn through it in the same colors.

## How it works

```mermaid
flowchart LR
    C["Crystals<br/>shape and how they float"] --> T["Trace the rays<br/>on the graphics card"]
    S["Sunlight<br/>color and height"] --> T
    T --> M["Map of the whole sky"]
    M --> V["Sky, cloud and snow"]
    V --> P["Live view, picture<br/>or time-lapse"]
```

1. **Crystals.** Choose up to four kinds: plates, columns, pointed crystals or a shape of your own. Each kind tumbles, lies flat or points
   sideways.
2. **Rays.** Each simulated sunbeam picks a random crystal and a random color of sunlight. At every face it reflects or passes through, with
   the odds that physics gives.
3. **The halo.** Each ray's final direction is recorded on a map of the whole sky. Billions of them turn noise into a sharp halo.
4. **The scene.** The map is drawn into a physically modeled sky. The camera exposes like a real one, so sunlit snow sits just under white.
5. **The time-lapse.** The sun rises a quarter of a degree, enough rays build up, and a frame is saved. Then it repeats.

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

## Is it right?

| Check | What is tested |
| :--- | :--- |
| **Against theory** | The inner edges of the 22° and 46° rings, red inside and blue outside |
| **Sun dogs** | They sit outside the 22° ring, move outward as the sun rises, and vanish near 61° |
| **GPU against CPU** | Eight crystal and orientation cases must match a slow double-precision tracer |
| **Unit tests** | Optics, energy conservation, color, crystal shapes, orientations, the OBJ loader and textures |

The graphics card puts the inner edge of the 22° halo at **21.90°**. Theory says 21.915°.

It uses geometric optics only: light bends and bounces, but is not simulated as a wave. The glow close to the sun is modeled separately.

## Quick start

Requires macOS on Apple silicon, or Linux with a Vulkan 1.3 graphics card.

**1. Install the tools.** On macOS:

```bash
brew install cmake ninja glfw glm glslang molten-vk vulkan-loader vulkan-headers ffmpeg
```

On Linux, install GLFW, GLM, glslang and the Vulkan loader and headers from your distribution, with CMake and Ninja. ffmpeg is only
needed for time-lapse videos.

**2. Build it.**

```bash
cmake -S . -B build -G Ninja && cmake --build build
```

**3. Run it.**

```bash
./build/ophan_viewer
```

To run the tests:

```bash
ctest --test-dir build --output-on-failure
```

## Using the viewer

<img src="docs/media/viewer.jpg" width="100%" alt="The viewer: control panel on the left, live halo display in Ophan colors, crystal inset bottom right">

| Control | What it does |
| :--- | :--- |
| Drag | Look around |
| Scroll | Zoom |
| `Space` | Play the time-lapse |
| `H` | Hide the panel |
| `P` | Save a screenshot |
| `Esc` | Quit |

| Panel | What it does |
|---|---|
| **Sun** | Elevation and azimuth. *Face the sun* turns the camera toward it. |
| **Time-lapse** | Steps the sun 0.25° at a time between two heights, each step once it has gathered the chosen number of rays. |
| **Crystals** | Ten presets of known displays, or build your own mix of up to four populations: shape, c/a (plate to column), orientation, tilt spread, weight. |
| **Ophan mode** | Color by ray path, switch path families on and off, show the crystal inset. |
| **Sky and camera** | Veil thickness and texture, halo on/off, field of view, exposure. |

Screenshots go to `out/screenshots/` as a 16-bit PNG and a linear HDR EXR.

<details>
<summary><b>From the command line</b>: pictures and videos without the window</summary>

One picture, saved once 2 billion rays have built up:

```bash
./build/ophan_viewer --preset "Complex display" --ophan --sun-elev 25 --fov 100 --pitch 30 \
    --width 1920 --height 1080 --ssaa 2 --rays 2 --screenshot out/complex
```

A time-lapse from 2° to 62° in 241 frames, with 384 million rays each:

```bash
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

</details>

<details>
<summary><b>Custom crystals</b>: bring a shape from Blender</summary>

1. Model a closed, convex mesh with flat faces. Its up axis (+Z) becomes the crystal's c-axis.
2. Export it as OBJ.
3. Pick _Custom (OBJ)_ as a population's shape, or pass `--obj`.

Faces that line up with real ice faces are recognized, so Ophan mode colors them correctly. `assets/crystals/` has two examples: a
triangular plate and a scalene column. To build them again:

```bash
blender --background --factory-startup --python tools/blender/build_crystals.py
```

To build the snowfield again:

```bash
blender --background --factory-startup --python tools/blender/build_snowfield.py
```

</details>

<details>
<summary><b>The CPU tracer</b>: the slow, simple version that the GPU is checked against</summary>

It writes the full sky as EXR, a view centered on the sun, a fisheye of the whole sky and a radiance profile:

```bash
./build/ophan_cpu_reference --preset classic --sun-elev 20 --rays 100M --out out/classic
```

</details>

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

World axes: +x east, +y north, +z up. The crystal's c-axis is +z, and the normal of prism face _k_ is at azimuth _k_ · 60°.

## Credits

**Science**

- Ice optics: [Warren and Brandt (2008)](https://doi.org/10.1029/2007JD009744), _Optical constants of ice from the ultraviolet to the microwave_
- Sky: [Hillaire (2020)](https://doi.org/10.1111/cgf.14050), _A Scalable and Production Ready Sky and Atmosphere Rendering Technique_
- Color matching: [Wyman, Sloan and Shirley (2013)](https://jcgt.org/published/0002/02/01/)

**Halo simulators that came before**

- [HaloSim](https://www.atoptics.co.uk/halosim.htm), by Les Cowley and Michael Schroeder: the method follows it
- [Lumice](https://github.com/LoveDaisy/Lumice), by LoveDaisy
- [HaloRay](https://github.com/naavis/haloray), by naavis
- [CrystalTrace](https://amt.copernicus.org/articles/18/7853/2025/), by Forster, Weber and Mayer (2025)

**Built with**

- [Vulkan](https://www.vulkan.org) and [MoltenVK](https://github.com/KhronosGroup/MoltenVK): graphics
- [GLFW](https://www.glfw.org) and [Dear ImGui](https://github.com/ocornut/imgui): window and panel
- [cgltf](https://github.com/jkuhlmann/cgltf) and [GLM](https://github.com/g-truc/glm): models and math

## License

[MIT](LICENSE), © 2026 Raaj Banga.
