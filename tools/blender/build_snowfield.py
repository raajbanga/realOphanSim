"""Builds the P0 Arctic snowfield location (PRD §5) and exports assets/locations/snowfield.glb.

Run headless:
    blender --background --factory-startup --python tools/blender/build_snowfield.py

Conventions: Blender world, meters, +X east, +Y north, +Z up. The observer stands at the
origin (eye height 1.7 m). The glTF exporter converts to glTF's Y-up; the app converts back.

Design notes:
  * Terrain is a polar grid: rings spaced geometrically from 0.5 m to 7 km, so detail is
    dense near the observer and sparse at the horizon.
  * Near field: gently rolling snow with wind drifts (amplitude ~0.3-1 m).
  * Skyline: hills 1.5-7 km out, up to ~290 m (about 3 degrees) to the north and only
    ~30 m to the south, where the sun stands by default, so low halos stay visible.
  * One plain PBR snow material; the app adds precomputed snow-surface detail.
  * No lights or baked lighting: the app lights the scene from the simulated sun and sky.
"""
import math
import os

import bpy
import bmesh

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "locations", "snowfield.glb")


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def hash2(ix, iy):
    n = (ix * 374761393 + iy * 668265263) & 0xFFFFFFFF
    n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((n ^ (n >> 16)) & 0xFFFFFF) / float(0xFFFFFF)


def vnoise(x, y):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    ux, uy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b = hash2(ix, iy), hash2(ix + 1, iy)
    c, d = hash2(ix, iy + 1), hash2(ix + 1, iy + 1)
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy


def fbm(x, y, octaves=5):
    s, a, f = 0.0, 0.5, 1.0
    for _ in range(octaves):
        s += a * vnoise(x * f, y * f)
        a *= 0.5
        f *= 2.03
    return s


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3 - 2 * t)


def height(x, y):
    r = math.hypot(x, y)
    az = math.atan2(x, y)  # from north, clockwise (east positive)
    # Near field: gentle swells and drifts, levelled right around the observer.
    swell = (fbm(x / 160.0, y / 160.0) - 0.5) * 1.6
    drifts = (fbm(x / 11.0 + 3.1, y / 30.0 - 1.7, 4) - 0.5) * 0.45
    near = (swell + drifts) * (smoothstep(3.0, 30.0, r) * 0.85 + 0.15)
    # Skyline: hills 1.5-7 km out. Highest to the north (a ridge ~3 deg high), low to the south so a
    # low sun and the parhelic circle stay clear of the horizon.
    north = max(0.0, math.cos(az))
    amplitude = 30.0 + 260.0 * north ** 1.5
    # Sample on a circle (sin, cos of azimuth) so the skyline has no seam due south.
    ridged = 1.0 - abs(2.0 * fbm(4.0 * math.sin(az) + 10.0, 4.0 * math.cos(az) + r / 2500.0, 5) - 1.0)
    shape = 0.35 + 0.65 * ridged ** 1.5
    hills = amplitude * shape * smoothstep(1200.0, 4500.0, r)
    # Broad undulation in the middle distance.
    mid = 9.0 * smoothstep(150.0, 1500.0, r) * (fbm(x / 900.0 + 7.0, y / 900.0, 3) - 0.5)
    return near + hills + mid


def build_terrain():
    rings, segments = 200, 1440
    r0, r1 = 0.5, 7000.0
    bm = bmesh.new()
    center = bm.verts.new((0.0, 0.0, height(0.0, 0.0)))
    ring_verts = []
    for i in range(rings):
        r = r0 * (r1 / r0) ** (i / (rings - 1))
        row = []
        for j in range(segments):
            a = 2 * math.pi * j / segments
            x, y = r * math.sin(a), r * math.cos(a)
            row.append(bm.verts.new((x, y, height(x, y))))
        ring_verts.append(row)
    for j in range(segments):
        bm.faces.new((center, ring_verts[0][(j + 1) % segments], ring_verts[0][j]))
    for i in range(rings - 1):
        a, b = ring_verts[i], ring_verts[i + 1]
        for j in range(segments):
            k = (j + 1) % segments
            bm.faces.new((a[j], a[k], b[k], b[j]))
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.normal_update()
    mesh = bpy.data.meshes.new("Snowfield")
    bm.to_mesh(mesh)
    bm.free()
    for p in mesh.polygons:
        p.use_smooth = True
    obj = bpy.data.objects.new("Snowfield", mesh)
    bpy.context.collection.objects.link(obj)
    obj.data.materials.append(make_material("Snow", (0.92, 0.94, 0.97, 1.0), 0.55))
    return obj


def make_material(name, color, roughness, metallic=0.0):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    return mat


def main():
    clear_scene()
    build_terrain()
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.abspath(OUT), export_format="GLB", export_apply=True,
                              export_yup=True, export_materials="EXPORT")
    print("wrote", os.path.abspath(OUT))


main()
