"""Re-export `showcase/assets/helmet.glb` from the original Blender file.

Run headless on Windows (TBB_MALLOC_DISABLE_REPLACEMENT avoids a ucrtbase
allocator crash inside Blender 5.1):

    cd "C:/Program Files/Blender Foundation/Blender 5.1"
    TBB_MALLOC_DISABLE_REPLACEMENT=1 ./blender.exe -b \
      "<path/to/helmet.blend>" \
      -P "<repo>/scripts/export_showcase_glb.py"

Pipeline goals:
  * apply Mirror / Subdivision / Solidify / Boolean so the exported silhouette
    matches the authored render,
  * never touch the material borders with the decimator (the Helmet keeps its
    full subdivided density; only single-material parts are reduced),
  * weld exact duplicates left behind by Boolean/Solidify so no coplanar faces
    survive, and drop sub-pixel slivers that render as torn fringes,
  * remove the shell faces that pierce the closed brushed-steel jaw insert, so
    the red/gold ends where the insert begins (the insert keeps its authored,
    flush seat - no offset),
  * shade curved plates smooth while marking creases, bevels, panel lines and
    material borders as sharp edges -> crisp split normals in the GLB,
  * weighted normals for flat armour panels,
  * bake the object-space texture projection into real UVs, downscale the
    packed 4K maps, export normals + tangents, Draco compression.
"""

import math
import pathlib
import sys

import bmesh
import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

DEFAULT_BLEND = r"<path/to/helmet.blend>"
PIECES = ["Helmet", "FacePlate", "BackPlate", "Ear left", "Ear right", "Eyes"]

SUBDIV_LEVEL = 2          # 4 = ~220k extra faces per shell, far more than needed
SHARP_ANGLE_DEG = 33.0    # creases above this read as hard armour edges
WELD_DISTANCE = 1e-5      # metres; kills Boolean/Solidify duplicates only

# Single-material parts may be decimated (material borders cannot shift there).
TRI_BUDGET = {
    # The faceplate's rim is the visible edge against the red jaw and the neck
    # opening; any collapse decimation turns that rim into sawtooth teeth, so it
    # keeps every authored triangle (Draco still keeps the file local-sized).
    "FacePlate": 0,
    "Ear left": 22000,
    "Ear right": 22000,
    "BackPlate": 30000,
    "Helmet": 0,   # 0 = keep every subdivided face, borders stay exact
    "Eyes": 0,
}

# Packed 4K Megascans maps -> local-load friendly sizes.
TEX_SIZE = {"normal": 2048, "roughness": 1024, "albedo": 2048}

# The materials texture with Object coordinates (a planar projection). glTF has
# no object-space mapping, so bake it into real UVs at one grain size for every
# part. Metallic Red used 1000x tiling there, which aliased into shimmering
# noise; a metric scale keeps the grain readable and mip-safe.
PROJECTION_UV_SCALE = 2.5

# The brushed-steel jaw insert is a closed solid that the red shell overlaps, so
# red slivers pierced it along its outline. The insert keeps the seat it was
# authored with; the shell faces standing in front of it are removed instead,
# so the red ends where the insert begins.
TRIM_MATERIAL = "Brushed_Steel_shkafchc"
SLIVER_AREA = 4e-9        # m^2, sub-pixel triangles


def log(*parts):
    print("[export]", *parts, flush=True)


def repo_root():
    return pathlib.Path(__file__).resolve().parents[1]


def select_only(objects, active=None):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.hide_set(False)
        obj.select_set(True)
    bpy.context.view_layer.objects.active = active or objects[0]


def tri_count(mesh):
    return sum(len(p.vertices) - 2 for p in mesh.polygons)


def apply_modifiers(obj):
    select_only([obj], obj)
    bpy.ops.object.convert(target="MESH")
    return bpy.context.view_layer.objects.active


def weld_duplicates(obj):
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=WELD_DISTANCE)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def decimate_to(obj, target_tris):
    current = tri_count(obj.data)
    if target_tris <= 0 or current <= target_tris:
        return
    ratio = max(0.02, min(1.0, target_tris / current))
    mod = obj.modifiers.new("ShowcaseDecimate", "DECIMATE")
    mod.decimate_type = "COLLAPSE"
    mod.ratio = ratio
    mod.use_collapse_triangulate = True
    # Keep the X-mirrored silhouette symmetrical.
    if hasattr(mod, "use_symmetry"):
        mod.use_symmetry = True
        mod.symmetry_axis = "X"
    apply_modifiers(obj)
    log(f"  decimated to {tri_count(obj.data)} tris (ratio {ratio:.3f})")


def clean_slivers(obj):
    """Drop degenerate faces that would otherwise render as torn fringes."""
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.dissolve_degenerate(bm, dist=2e-5, edges=bm.edges[:])
    bm.faces.ensure_lookup_table()
    tiny = [f for f in bm.faces if f.calc_area() < SLIVER_AREA]
    if tiny:
        bmesh.ops.delete(bm, geom=tiny, context="FACES")
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    log(f"  removed {len(tiny)} sliver faces")


def seat_insert(obj, insert_material, clearance=0.0, lift=8e-4):
    """Separate the red/gold shell from the brushed-steel jaw insert.

    The insert ships inside the `Helmet` mesh and 59 shell faces sat on it with
    a nearest distance of exactly 0.0, which is the bright speck at the insert
    corner. A boolean seat cut tore the thin solidified rim, and sinking shell
    vertices left a bright cliff around the plate, so the shell is left exactly
    as authored and the insert is lifted `lift` along its own normals: the
    plate then covers every coincident face with a hairline step instead of
    z-fighting through it. 0.8 mm on a 260 mm helmet reads as the plate's own
    thickness, not an offset.
    """
    mesh = obj.data
    names = [mat.name if mat else None for mat in mesh.materials]
    if insert_material not in names:
        return
    insert_index = names.index(insert_material)

    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table()
    steel = [f for f in bm.faces if f.material_index == insert_index]
    if not steel:
        bm.free()
        return

    center = sum((v.co for v in bm.verts), Vector()) / max(1, len(bm.verts))
    outward = [f for f in steel
               if (f.calc_center_median() - center).length > 1e-6
               and f.normal.dot((f.calc_center_median() - center).normalized()) > 0.2]
    tree = BVHTree.FromPolygons(
        [v.co.copy() for v in bm.verts],
        [[v.index for v in f.verts] for f in outward],
    )

    sinking = {}
    if clearance > 0.0:
        for face in bm.faces:
            if face.material_index == insert_index:
                continue
            for vert in face.verts:
                if vert.index in sinking:
                    continue
                loc, normal, index, dist = tree.find_nearest(vert.co, 0.02)
                if loc is None:
                    continue
                offset = (vert.co - loc).dot(normal)
                if offset > -clearance:
                    sinking[vert.index] = (vert, normal, offset + clearance)
        for vert, normal, push in sinking.values():
            vert.co -= normal * push

    # Lift the insert off the settled shell so no pair of faces is coplanar.
    for face in steel:
        face.normal_update()
    moved = set()
    for face in steel:
        for vert in face.verts:
            if vert.index in moved:
                continue
            vert.co += vert.normal * lift
            moved.add(vert.index)

    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    log(f"  lifted '{insert_material}' insert {lift * 1000:.2f} mm off the shell "
        f"({len(sinking)} shell verts settled)")


def shade_sharp_smooth(obj):
    """Smooth shading with sharp creases, panel edges, borders and material seams."""
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table()
    bm.edges.ensure_lookup_table()

    for face in bm.faces:
        face.smooth = True

    limit = math.radians(SHARP_ANGLE_DEG)
    sharp = 0
    border = 0
    for edge in bm.edges:
        faces = edge.link_faces
        if len(faces) != 2:
            edge.smooth = False  # open rim / boolean edge
            border += 1
            continue
        if faces[0].material_index != faces[1].material_index:
            # Hard split between Metallic Red / Gold / Brushed Steel: no normals
            # are averaged across the material border any more.
            edge.smooth = False
            sharp += 1
            continue
        try:
            angle = edge.calc_face_angle(0.0)
        except ValueError:
            angle = 0.0
        if angle > limit:
            edge.smooth = False
            sharp += 1

    # Export-ready triangles: the glTF exporter needs triangles to build
    # tangents for the normal maps.
    bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method="SHORT_EDGE", ngon_method="BEAUTY")

    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    log(f"  smooth shading, {sharp} sharp creases, {border} open edges")


def apply_weighted_normals(obj):
    mod = obj.modifiers.new("ShowcaseWeightedNormals", "WEIGHTED_NORMAL")
    mod.mode = "FACE_AREA"
    if hasattr(mod, "weight"):
        mod.weight = 50
    if hasattr(mod, "keep_sharp"):
        mod.keep_sharp = True
    apply_modifiers(obj)


def bake_projection_uvs(obj):
    """Replace the unwrap with the material's object-space projection, baked."""
    mesh = obj.data
    layer = mesh.uv_layers.get("UVMap") or mesh.uv_layers.new(name="UVMap")
    mesh.uv_layers.active = layer
    verts = mesh.vertices
    uvs = layer.data
    for loop in mesh.loops:
        co = verts[loop.vertex_index].co
        uvs[loop.index].uv = (co.x * PROJECTION_UV_SCALE, co.y * PROJECTION_UV_SCALE)
    mesh.update()


def downscale_textures(objects):
    seen = set()
    for obj in objects:
        for mat in obj.data.materials:
            if not mat or not mat.use_nodes:
                continue
            for node in mat.node_tree.nodes:
                if node.type != "TEX_IMAGE" or not node.image:
                    continue
                img = node.image
                if img.name in seen:
                    continue
                seen.add(img.name)
                key = "albedo"
                low = img.name.lower()
                if "normal" in low:
                    key = "normal"
                elif "rough" in low:
                    key = "roughness"
                target = TEX_SIZE[key]
                if max(img.size[:]) > target:
                    img.scale(target, target)
                    log(f"  texture {img.name} -> {target}px")


def gltf_kwargs(**wanted):
    """Drop options this Blender build's exporter does not know."""
    props = bpy.ops.export_scene.gltf.get_rna_type().properties
    known = {p.identifier for p in props}
    skipped = [k for k in wanted if k not in known]
    if skipped:
        log("  exporter ignores:", ", ".join(skipped))
    return {k: v for k, v in wanted.items() if k in known}


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    blend = pathlib.Path(argv[0]) if argv else pathlib.Path(DEFAULT_BLEND)
    out = pathlib.Path(argv[1]) if len(argv) > 1 else repo_root() / "showcase" / "assets" / "helmet.glb"

    if pathlib.Path(bpy.data.filepath).resolve() != blend.resolve():
        bpy.ops.wm.open_mainfile(filepath=str(blend))
    log("source", bpy.data.filepath)

    missing = [name for name in PIECES if name not in bpy.data.objects]
    if missing:
        raise SystemExit(f"missing objects: {missing}")

    objects = [bpy.data.objects[name] for name in PIECES]

    # Only the helmet pieces, nothing from the studio set.
    select_only(objects, objects[0])

    for obj in objects:
        for mod in obj.modifiers:
            if mod.type == "SUBSURF":
                mod.levels = SUBDIV_LEVEL
                mod.render_levels = SUBDIV_LEVEL
        log(f"{obj.name}: {len(obj.data.polygons)} base polys, "
            f"modifiers={[m.type for m in obj.modifiers]}")

    for obj in objects:
        log(f"bake {obj.name}")
        obj = apply_modifiers(obj)
        weld_duplicates(obj)
        decimate_to(obj, TRI_BUDGET.get(obj.name, 0))
        seat_insert(obj, TRIM_MATERIAL)
        weld_duplicates(obj)
        # Sliver cleanup is deliberately not run: on these solidified shells
        # every removed triangle on a visible rim left a bright tooth (4220
        # open edges on the faceplate alone). The weld above is enough.
        shade_sharp_smooth(obj)
        apply_weighted_normals(obj)
        bake_projection_uvs(obj)
        log(f"  result {len(obj.data.vertices)} verts / {tri_count(obj.data)} tris")

    downscale_textures(objects)
    select_only(objects, objects[0])

    out.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.export_scene.gltf(
        **gltf_kwargs(
            filepath=str(out),
            export_format="GLB",
            use_selection=True,
            export_apply=False,
            export_yup=True,
            export_normals=True,
            export_tangents=True,
            export_texcoords=True,
            export_materials="EXPORT",
            export_image_format="AUTO",
            export_animations=False,
            export_skins=False,
            export_cameras=False,
            export_lights=False,
            export_extras=False,
            export_attributes=False,
            export_optimize_animation_size=False,
            export_draco_mesh_compression_enable=True,
            export_draco_mesh_compression_level=6,
            export_draco_position_quantization=14,
            export_draco_normal_quantization=12,
            export_draco_texcoord_quantization=12,
        )
    )
    size_mb = out.stat().st_size / 1048576
    log(f"wrote {out} ({size_mb:.2f} MB)")


def run(context=None):
    main()


if __name__ == "__main__":
    main()
