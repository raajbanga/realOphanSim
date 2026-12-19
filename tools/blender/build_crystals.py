"""Builds the example custom crystals in assets/crystals/ as OBJ (c-axis = +z).

Run headless:
    blender --background --factory-startup --python tools/blender/build_crystals.py

Each crystal is a hexagonal prism whose six side faces sit at different distances from the
axis (their "apothems"), extruded along the c-axis. Unequal apothems give the triangular and
scalene habits real ice often grows. Model your own the same way: any closed, convex,
flat-faced mesh exported with +Z up works in the viewer.
"""
import math
import os

import bmesh
import bpy

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "assets", "crystals")


def hexagon(apothems):
    """Corners of a hexagon whose side k has its outward normal at k*60 deg."""
    pts = []
    for k in range(6):
        a1, a2 = apothems[k], apothems[(k + 1) % 6]
        t1, t2 = math.radians(60 * k), math.radians(60 * (k + 1))
        # Intersect x cos t + y sin t = a for consecutive sides.
        det = math.cos(t1) * math.sin(t2) - math.sin(t1) * math.cos(t2)
        x = (a1 * math.sin(t2) - a2 * math.sin(t1)) / det
        y = (math.cos(t1) * a2 - math.cos(t2) * a1) / det
        pts.append((x, y))
    return pts


def build(name, apothems, length):
    mesh = bpy.data.meshes.new(name)
    bm = bmesh.new()
    ring = hexagon(apothems)
    for z in (-length / 2, length / 2):
        for x, y in ring:
            bm.verts.new((x, y, z))
    bmesh.ops.convex_hull(bm, input=bm.verts)
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(0.1), verts=bm.verts, edges=bm.edges)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    path = os.path.join(OUT, name + ".obj")
    bpy.ops.wm.obj_export(filepath=path, export_selected_objects=True, forward_axis="Y", up_axis="Z",
                          export_materials=False, export_uv=False, export_normals=False)
    print("wrote", path)


bpy.ops.wm.read_factory_settings(use_empty=True)
os.makedirs(OUT, exist_ok=True)
# Triangular plate: alternate side faces pushed out, so three long and three short sides.
build("triangular_plate", [0.5, 0.8, 0.5, 0.8, 0.5, 0.8], 0.25)
# Scalene column: six sides at uneven distances, a common habit of growing columns.
build("scalene_column", [0.5, 0.62, 0.44, 0.58, 0.5, 0.68], 2.2)
