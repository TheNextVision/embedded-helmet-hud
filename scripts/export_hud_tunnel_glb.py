"""Read-only export of the Mark 8.5 HUD Tunnel + HUD Tunnel Mount assembly from the
active Fusion 360 document ('Mask with Electronics') into `showcase/assets/hud_tunnel.glb`.

Vertices and normals are transformed via Mask:1's inverse matrix into Three.js
FacePlate-local Y-up coordinates (meters) so the exported GLB aligns 1:1 with
`showcase/assets/helmet.glb`.

Usage:
  node scripts/fusion_mcp.mjs script scripts/export_hud_tunnel_glb.py --read-only
"""

import json
import math
import pathlib
import struct
import adsk.core
import adsk.fusion

OUT_GLB = (
    pathlib.Path(__file__).resolve().parents[1] / "showcase" / "assets" / "hud_tunnel.glb"
    if "__file__" in globals()
    else pathlib.Path("showcase") / "assets" / "hud_tunnel.glb"
)

GROUP_MATERIALS = {
    "HUD_Tunnel": {"baseColorFactor": [0.11, 0.13, 0.17, 1.0], "metallicFactor": 0.22, "roughnessFactor": 0.56},
    "HUD_Tunnel_Mount": {"baseColorFactor": [0.14, 0.17, 0.24, 1.0], "metallicFactor": 0.24, "roughnessFactor": 0.52},
    "Fresnel_Linse": {"baseColorFactor": [0.66, 0.92, 1.0, 0.68], "metallicFactor": 0.05, "roughnessFactor": 0.08},
    "Combiner": {"baseColorFactor": [0.42, 0.91, 1.0, 0.56], "metallicFactor": 0.05, "roughnessFactor": 0.05},
    "Hardware_Screws": {"baseColorFactor": [0.80, 0.83, 0.87, 1.0], "metallicFactor": 0.90, "roughnessFactor": 0.26},
    "Hardware_Inserts": {"baseColorFactor": [0.85, 0.64, 0.29, 1.0], "metallicFactor": 0.88, "roughnessFactor": 0.30},
    "ST7789_PCB": {"baseColorFactor": [0.08, 0.25, 0.50, 1.0], "metallicFactor": 0.25, "roughnessFactor": 0.38},
    "ST7789_Gold": {"baseColorFactor": [0.89, 0.73, 0.35, 1.0], "metallicFactor": 0.92, "roughnessFactor": 0.22},
    "ST7789_Solder": {"baseColorFactor": [0.82, 0.85, 0.89, 1.0], "metallicFactor": 0.88, "roughnessFactor": 0.25},
    "ST7789_Black": {"baseColorFactor": [0.08, 0.09, 0.12, 1.0], "metallicFactor": 0.15, "roughnessFactor": 0.50},
    "ST7789_FPC": {"baseColorFactor": [0.78, 0.48, 0.15, 1.0], "metallicFactor": 0.45, "roughnessFactor": 0.30},
    "ST7789_Ceramic": {"baseColorFactor": [0.73, 0.57, 0.36, 1.0], "metallicFactor": 0.15, "roughnessFactor": 0.42},
    "ST7789_Screen": {"baseColorFactor": [0.02, 0.04, 0.06, 1.0], "metallicFactor": 0.10, "roughnessFactor": 0.12},
}


def classify_body(occ_name, body_name, appearance_name):
    if "HUD Tunnel Mount" in occ_name:
        return "HUD_Tunnel_Mount"
    if "HUD Tunnel" in occ_name:
        return "HUD_Tunnel"
    if "Fresnel" in occ_name:
        return "Fresnel_Linse"
    if "Combiner" in occ_name:
        return "Combiner"
    if "Zylinderschraube" in occ_name or "Unterlegscheibe" in occ_name:
        return "Hardware_Screws"
    if "Gewindeeinsatz" in occ_name:
        return "Hardware_Inserts"
    if "ST7789" in occ_name:
        if "Bestückungsdruck" in body_name:
            return None
        if appearance_name in ("Lötstoppmaske - Blau", "Leiterbahnen unter der Lötstoppmaske"):
            return "ST7789_PCB"
        if appearance_name == "Vergoldete Kontakte":
            return "ST7789_Gold"
        if appearance_name == "Metallisierte Bohrungen und Lötstellen":
            return "ST7789_Solder"
        if appearance_name == "Polyimid - bernsteinfarben":
            return "ST7789_FPC"
        if appearance_name == "Keramikkondensatoren":
            return "ST7789_Ceramic"
        if appearance_name == "TFT-Deckglas" or "Bildfläche" in body_name:
            return "ST7789_Screen"
        return "ST7789_Black"
    return "HUD_Tunnel"


def collect_meshes(occ, t_inv, buckets):
    if not occ.isLightBulbOn:
        return
    comp = occ.component
    occ_name = occ.name
    for bi in range(comp.bRepBodies.count):
        body = comp.bRepBodies.item(bi)
        if not body.isVisible:
            continue
        app_name = body.appearance.name if body.appearance else ""
        grp = classify_body(occ_name, body.name, app_name)
        if grp is None:
            continue

        b_proxy = body.createForAssemblyContext(occ)
        dm = b_proxy.meshManager.displayMeshes.bestMesh
        if not dm or dm.triangleCount == 0:
            continue

        coords = dm.nodeCoordinatesAsDouble
        norms = dm.normalVectorsAsDouble
        indices = dm.nodeIndices
        n_verts = len(coords) // 3
        if n_verts == 0 or len(norms) != len(coords):
            continue

        bucket = buckets.setdefault(grp, {"positions": [], "normals": [], "indices": []})
        base_idx = len(bucket["positions"]) // 3

        for vi in range(n_verts):
            wx = coords[vi * 3]
            wy = coords[vi * 3 + 1]
            wz = coords[vi * 3 + 2]
            p = adsk.core.Point3D.create(wx, wy, wz)
            p.transformBy(t_inv)
            tx = p.x * 0.01
            ty = p.z * 0.01
            tz = -p.y * 0.01
            bucket["positions"].extend((tx, ty, tz))

            nx = norms[vi * 3]
            ny = norms[vi * 3 + 1]
            nz = norms[vi * 3 + 2]
            nv = adsk.core.Vector3D.create(nx, ny, nz)
            nv.transformBy(t_inv)
            tnx = nv.x
            tny = nv.z
            tnz = -nv.y
            nlen = math.sqrt(tnx * tnx + tny * tny + tnz * tnz) or 1.0
            bucket["normals"].extend((tnx / nlen, tny / nlen, tnz / nlen))

        for idx in indices:
            bucket["indices"].append(base_idx + idx)

    for ci in range(occ.childOccurrences.count):
        collect_meshes(occ.childOccurrences.item(ci), t_inv, buckets)


def build_glb(buckets):
    bin_buf = bytearray()
    buffer_views = []
    accessors = []
    materials = []
    meshes = []
    nodes = []

    mat_index = {}
    for grp in buckets:
        props = GROUP_MATERIALS.get(
            grp, {"baseColorFactor": [0.6, 0.6, 0.6, 1.0], "metallicFactor": 0.2, "roughnessFactor": 0.5}
        )
        mat_def = {
            "name": grp,
            "pbrMetallicRoughness": {
                "baseColorFactor": props["baseColorFactor"],
                "metallicFactor": props["metallicFactor"],
                "roughnessFactor": props["roughnessFactor"],
            },
        }
        if props["baseColorFactor"][3] < 1.0:
            mat_def["alphaMode"] = "BLEND"
            mat_def["doubleSided"] = True
        mat_index[grp] = len(materials)
        materials.append(mat_def)

    total_tris = 0
    g_min = [float("inf"), float("inf"), float("inf")]
    g_max = [float("-inf"), float("-inf"), float("-inf")]

    for grp, data in buckets.items():
        pos = data["positions"]
        nrm = data["normals"]
        idx = data["indices"]
        v_count = len(pos) // 3
        i_count = len(idx)
        if v_count == 0 or i_count == 0:
            continue

        total_tris += i_count // 3

        xs = pos[0::3]
        ys = pos[1::3]
        zs = pos[2::3]
        p_min = [min(xs), min(ys), min(zs)]
        p_max = [max(xs), max(ys), max(zs)]
        for k in range(3):
            g_min[k] = min(g_min[k], p_min[k])
            g_max[k] = max(g_max[k], p_max[k])

        pos_bytes = struct.pack(f"<{len(pos)}f", *pos)
        nrm_bytes = struct.pack(f"<{len(nrm)}f", *nrm)
        idx_bytes = struct.pack(f"<{i_count}I", *idx)

        def append_view(raw, target):
            while len(bin_buf) % 4 != 0:
                bin_buf.append(0)
            off = len(bin_buf)
            bin_buf.extend(raw)
            bv_id = len(buffer_views)
            buffer_views.append({
                "buffer": 0,
                "byteOffset": off,
                "byteLength": len(raw),
                "target": target,
            })
            return bv_id

        bv_pos = append_view(pos_bytes, 34962)  # ARRAY_BUFFER
        bv_nrm = append_view(nrm_bytes, 34962)  # ARRAY_BUFFER
        bv_idx = append_view(idx_bytes, 34963)  # ELEMENT_ARRAY_BUFFER

        acc_pos = len(accessors)
        accessors.append({
            "bufferView": bv_pos,
            "componentType": 5126,  # FLOAT
            "count": v_count,
            "type": "VEC3",
            "min": p_min,
            "max": p_max,
        })
        acc_nrm = len(accessors)
        accessors.append({
            "bufferView": bv_nrm,
            "componentType": 5126,  # FLOAT
            "count": v_count,
            "type": "VEC3",
        })
        acc_idx = len(accessors)
        accessors.append({
            "bufferView": bv_idx,
            "componentType": 5125,  # UNSIGNED_INT
            "count": i_count,
            "type": "SCALAR",
        })

        mesh_id = len(meshes)
        meshes.append({
            "name": grp,
            "primitives": [{
                "attributes": {"POSITION": acc_pos, "NORMAL": acc_nrm},
                "indices": acc_idx,
                "material": mat_index[grp],
            }],
        })
        nodes.append({"name": grp, "mesh": mesh_id})

    while len(bin_buf) % 4 != 0:
        bin_buf.append(0)

    gltf = {
        "asset": {"version": "2.0", "generator": "Fusion360 HUD Tunnel Exporter"},
        "scene": 0,
        "scenes": [{"name": "HUD_Tunnel_Mark8_5", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_buf)}],
    }

    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_buf)
    header = struct.pack("<III", 0x46546C67, 2, total_len)
    json_chunk = struct.pack("<II", len(json_bytes), 0x4E4F534A) + json_bytes
    bin_chunk = struct.pack("<II", len(bin_buf), 0x004E4942) + bytes(bin_buf)
    return header + json_chunk + bin_chunk, total_tris, g_min, g_max


def run(_context: str):
    app = adsk.core.Application.get()
    doc = app.activeDocument
    if not doc or doc.name != "Mask with Electronics":
        raise RuntimeError(
            f"Erwartetes Dokument 'Mask with Electronics', aktiv: '{doc.name if doc else None}'"
        )

    design = adsk.fusion.Design.cast(app.activeProduct)
    root = design.rootComponent

    mask_occ = root.occurrences.itemByName("Mask:1")
    if not mask_occ:
        raise RuntimeError("Occurrence 'Mask:1' nicht gefunden.")
    t_inv = mask_occ.transform2.copy()
    t_inv.invert()

    targets = []
    for i in range(root.occurrences.count):
        occ = root.occurrences.item(i)
        if "Display Tunnel" in occ.name or "HUD Tunnel Mount" in occ.name:
            targets.append(occ)
    if not targets:
        raise RuntimeError("Keine HUD-Tunnel-Occurrences gefunden.")

    buckets = {}
    for occ in targets:
        collect_meshes(occ, t_inv, buckets)

    glb_bytes, total_tris, g_min, g_max = build_glb(buckets)
    OUT_GLB.parent.mkdir(parents=True, exist_ok=True)
    OUT_GLB.write_bytes(glb_bytes)

    for grp, data in buckets.items():
        print(f"  {grp:18s}: {len(data['indices']) // 3:6d} tris ({len(data['positions']) // 3:6d} verts)")
    print(f"Gesamt: {total_tris} tris -> {OUT_GLB} ({len(glb_bytes) / 1024:.1f} KB)")
    print(
        f"Three.js FacePlate bbox: "
        f"X=[{g_min[0]:.4f}..{g_max[0]:.4f}] "
        f"Y=[{g_min[1]:.4f}..{g_max[1]:.4f}] "
        f"Z=[{g_min[2]:.4f}..{g_max[2]:.4f}]"
    )
