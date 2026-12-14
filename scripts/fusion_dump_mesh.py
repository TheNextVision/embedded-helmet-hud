import array
import json
import os

import adsk.core
import adsk.fusion

# Fusion fuehrt Skripte ohne __file__ aus, daher absoluter Pfad.
OUT = os.path.join("docs", "fusion")


def run(context):
    app = adsk.core.Application.get()
    design = adsk.fusion.Design.cast(app.activeProduct)
    if not design or design.rootComponent.meshBodies.count == 0:
        print("Kein Mesh gefunden")
        return

    body = design.rootComponent.meshBodies.item(0)
    mesh = body.displayMesh
    coords = list(mesh.nodeCoordinatesAsFloat)
    indices = list(mesh.nodeIndices)

    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, "nodes.f32"), "wb") as handle:
        array.array("f", coords).tofile(handle)
    with open(os.path.join(OUT, "tris.i32"), "wb") as handle:
        array.array("i", indices).tofile(handle)

    meta = {
        "source_body": body.name,
        "node_count": len(coords) // 3,
        "triangle_count": len(indices) // 3,
        "is_closed": bool(body.isClosed),
    }
    with open(os.path.join(OUT, "meta.json"), "w", encoding="utf-8") as handle:
        json.dump(meta, handle, indent=2)
    print("Dump: %d Knoten, %d Dreiecke -> %s" % (len(coords) // 3, len(indices) // 3, OUT))
