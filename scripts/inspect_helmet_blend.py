"""Read-only inspection of the helmet pieces (run headless, no writes).

    cd "C:/Program Files/Blender Foundation/Blender 5.1"
    TBB_MALLOC_DISABLE_REPLACEMENT=1 ./blender.exe -b \
      "D:/.../AI_eigenerHelm-45_Originaltexturen_Studio.blend" \
      -P "<repo>/scripts/inspect_helmet_blend.py"

Prints, per piece: modifiers, materials + base colour, UV layers, material
border edges, open edges, and how many shell faces overlap the brushed-steel
insert (the jaw speck).
"""

import json

import bmesh
import bpy
from mathutils.bvhtree import BVHTree

PIECES = ["Helmet", "FacePlate", "BackPlate", "Ear left", "Ear right", "Eyes"]
INSERT = "Brushed_Steel_shkafchc"

report = {"objects": {}, "insert": {}}

for name in PIECES:
    obj = bpy.data.objects.get(name)
    if obj is None:
        report["objects"][name] = "MISSING"
        continue
    mesh = obj.data
    materials = [m.name if m else None for m in mesh.materials]
    border = 0
    open_edges = 0
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.edges.ensure_lookup_table()
    for edge in bm.edges:
        faces = edge.link_faces
        if len(faces) != 2:
            open_edges += 1
        elif faces[0].material_index != faces[1].material_index:
            border += 1
    bm.free()

    nodes = {}
    for mat in mesh.materials:
        if not mat or not mat.use_nodes:
            continue
        info = {"base": [round(c, 4) for c in mat.diffuse_color], "nodes": []}
        for node in mat.node_tree.nodes:
            entry = {"type": node.type}
            if node.type == "TEX_IMAGE" and node.image:
                entry["image"] = node.image.name
            if node.type == "BSDF_PRINCIPLED":
                entry["metallic"] = round(node.inputs["Metallic"].default_value, 3)
                entry["roughness"] = round(node.inputs["Roughness"].default_value, 3)
                bc = node.inputs["Base Color"]
                entry["baseColorLinked"] = bc.is_linked
                entry["baseColor"] = [round(c, 4) for c in bc.default_value]
            if node.type == "MAPPING":
                entry["vector_type"] = getattr(node, "vector_type", None)
            info["nodes"].append(entry)
        nodes[mat.name] = info

    report["objects"][name] = {
        "vertices": len(mesh.vertices),
        "polygons": len(mesh.polygons),
        "modifiers": [(m.type, m.name) for m in obj.modifiers],
        "materials": materials,
        "uv_layers": [uv.name for uv in mesh.uv_layers],
        "material_border_edges": border,
        "open_edges": open_edges,
        "dimensions": [round(v, 4) for v in obj.dimensions],
        "material_info": nodes,
    }


# Where does the steel insert live and how badly does the shell overlap it?
for name in ("Helmet", "FacePlate"):
    obj = bpy.data.objects.get(name)
    if obj is None:
        continue
    mesh = obj.data
    names = [m.name if m else None for m in mesh.materials]
    if INSERT not in names:
        continue
    idx = names.index(INSERT)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table()
    insert_faces = [f for f in bm.faces if f.material_index == idx]
    other = [f for f in bm.faces if f.material_index != idx]
    if not insert_faces:
        bm.free()
        continue
    center = sum((v.co for v in bm.verts), __import__("mathutils").Vector()) / max(1, len(bm.verts))
    coords = [v.co.copy() for v in bm.verts]
    tree = BVHTree.FromPolygons(
        coords,
        list({v.index for v in bm.verts}) and [[v.index for v in f.verts] for f in insert_faces],
    )
    overlaps = 0
    distances = []
    for face in other:
        point = face.calc_center_median()
        loc, normal, index, dist = tree.find_nearest(point, 0.02)
        if loc is None:
            continue
        distances.append(dist)
        if (point - loc).dot(normal) > 1e-5:
            overlaps += 1
    report["insert"][name] = {
        "steel_faces": len(insert_faces),
        "shell_faces": len(other),
        "faces_in_front_within_20mm": overlaps,
        "min_distance": round(min(distances), 6) if distances else None,
        "center": [round(c, 4) for c in center],
    }
    bm.free()

print("HELMET_INSPECT_JSON " + json.dumps(report))
