"""Build and insert detailed ESP32-S3-WROOM-1-N16R8 and MPU-92.65 IMU models
into the active Fusion 360 assembly ('Mask with Electronics').

Usage:
  node scripts/fusion_mcp.mjs script scripts/fusion_model_electronics.py --read-only
  node scripts/fusion_mcp.mjs script scripts/fusion_model_electronics.py
"""

import math
import adsk.core
import adsk.fusion

MM = 0.1  # Fusion internal unit is cm (1 mm = 0.1 cm)

ESP_NAME = "ESP32-S3-WROOM-1-N16R8"
MPU_NAME = "MPU-92.65 IMU"


def find_appearance_library(app):
    for name in ("Fusion-Darstellungsbibliothek", "Fusion 360 Appearance Library"):
        lib = app.materialLibraries.itemByName(name)
        if lib:
            return lib
    for i in range(app.materialLibraries.count):
        lib = app.materialLibraries.item(i)
        if lib.appearances.count > 100 and (
            "Darstellung" in lib.name or "Appearance" in lib.name
        ):
            return lib
    return None


def get_or_create_appearance(design, lib, target_name, source_names, rgb=None):
    existing = design.appearances.itemByName(target_name)
    if existing:
        return existing

    src = None
    if lib:
        for sname in source_names:
            src = lib.appearances.itemByName(sname)
            if src:
                break
    if not src and design.appearances.count > 0:
        src = design.appearances.item(0)
    if not src:
        return None

    app_copy = design.appearances.addByCopy(src, target_name)
    if rgb is not None:
        r, g, b = rgb
        color = adsk.core.Color.create(r, g, b, 255)
        for prop_id in ("opaque_albedo", "surface_albedo", "metal_f0"):
            prop = app_copy.appearanceProperties.itemById(prop_id)
            if prop and hasattr(prop, "value"):
                try:
                    prop.value = color
                except Exception:
                    pass
    return app_copy


def build_appearances(app, design):
    lib = find_appearance_library(app)
    return {
        "pcb_black": get_or_create_appearance(
            design,
            lib,
            "PCB - Schwarz Matt",
            ["Kunststoff - matt (Schwarz)", "Plastic - Matte (Black)"],
            rgb=(26, 28, 32),
        ),
        "pcb_blue": get_or_create_appearance(
            design,
            lib,
            "PCB - Blau MPU",
            [
                "Kunststoff - glänzend (Blau)",
                "Farbe - Emaille glänzend (Blau)",
                "Plastic - Glossy (Blue)",
            ],
            rgb=(18, 72, 152),
        ),
        "rf_shield": get_or_create_appearance(
            design,
            lib,
            "RF Shield - Edelstahl",
            [
                "Edelstahl - gebürstet, gerade, lang",
                "Aluminium - satiniert",
                "Stainless Steel - Brushed Linear Long",
            ],
        ),
        "gold": get_or_create_appearance(
            design,
            lib,
            "Kontakt - Gold",
            ["Gold - poliert", "Gold - Polished"],
        ),
        "solder": get_or_create_appearance(
            design,
            lib,
            "Loetzinn - Silber",
            ["Aluminium - poliert", "Edelstahl - poliert", "Aluminum - Polished"],
        ),
        "ic_black": get_or_create_appearance(
            design,
            lib,
            "IC - Schwarz Matt",
            ["Kunststoff - matt (Schwarz)", "Plastic - Matte (Black)"],
            rgb=(20, 22, 25),
        ),
        "tantal_yellow": get_or_create_appearance(
            design,
            lib,
            "Tantal - Gelb",
            ["Kunststoff - glänzend (Gelb)", "Plastic - Glossy (Yellow)"],
            rgb=(228, 172, 32),
        ),
        "ceramic": get_or_create_appearance(
            design,
            lib,
            "Keramik - Beige",
            ["Kunststoff - matt (Gelb)", "Kunststoff - glänzend (Gelb)"],
            rgb=(182, 142, 92),
        ),
        "antenna_copper": get_or_create_appearance(
            design,
            lib,
            "Antenne - Kupfer Dunkel",
            ["Kunststoff - matt (Schwarz)", "Kupfer - Roh"],
            rgb=(58, 52, 46),
        ),
        "silk_white": get_or_create_appearance(
            design,
            lib,
            "Bestueckungsdruck - Weiss",
            ["Kunststoff - matt (Weiß)", "Plastic - Matte (White)"],
            rgb=(235, 240, 245),
        ),
    }


def pt(x_mm, y_mm, z_mm=0.0):
    return adsk.core.Point3D.create(x_mm * MM, y_mm * MM, z_mm * MM)


def offset_plane(comp, z_mm):
    if abs(z_mm) < 1e-6:
        return comp.xYConstructionPlane
    pin = comp.constructionPlanes.createInput()
    pin.setByOffset(
        comp.xYConstructionPlane, adsk.core.ValueInput.createByReal(z_mm * MM)
    )
    return comp.constructionPlanes.add(pin)


def add_rect(sk, x0, y0, x1, y1):
    sk.sketchCurves.sketchLines.addTwoPointRectangle(pt(x0, y0), pt(x1, y1))


def add_centered_rect(sk, cx, cy, w, h):
    add_rect(sk, cx - w * 0.5, cy - h * 0.5, cx + w * 0.5, cy + h * 0.5)


def extrude_all_profiles(
    comp,
    sk,
    dist_mm,
    op=adsk.fusion.FeatureOperations.NewBodyFeatureOperation,
    appearance=None,
    name_prefix=None,
    participant_bodies=None,
    loop_count=None,
):
    profs = adsk.core.ObjectCollection.create()
    for i in range(sk.profiles.count):
        p = sk.profiles.item(i)
        if loop_count is not None and p.profileLoops.count != loop_count:
            continue
        profs.add(p)
    if profs.count == 0:
        return []

    ex_in = comp.features.extrudeFeatures.createInput(profs, op)
    ex_in.setDistanceExtent(False, adsk.core.ValueInput.createByReal(dist_mm * MM))
    if participant_bodies:
        ex_in.participantBodies = participant_bodies
    feat = comp.features.extrudeFeatures.add(ex_in)

    bodies = []
    for i in range(feat.bodies.count):
        b = feat.bodies.item(i)
        if name_prefix:
            b.name = f"{name_prefix}" if feat.bodies.count == 1 else f"{name_prefix}_{i + 1:02d}"
        if appearance:
            b.appearance = appearance
        bodies.append(b)
    return bodies


def build_esp32_s3(root, apps):
    # Origin & orientation inside upper Passung of uC Compartment:
    # World X = local X; World Z = local Y (antenna UP); World Y = -local Z (shield DOWN into Passung)
    xf = adsk.core.Matrix3D.create()
    xf.setWithCoordinateSystem(
        pt(0.0, 0.10, -2.225),
        adsk.core.Vector3D.create(1.0, 0.0, 0.0),
        adsk.core.Vector3D.create(0.0, 0.0, 1.0),
        adsk.core.Vector3D.create(0.0, -1.0, 0.0),
    )
    occ = root.occurrences.addNewComponent(xf)
    comp = occ.component
    comp.name = ESP_NAME

    # 1. Base PCB (18.00 x 25.50 x 0.80 mm)
    sk_pcb = comp.sketches.add(comp.xYConstructionPlane)
    sk_pcb.name = "ESP32_PCB"
    add_centered_rect(sk_pcb, 0.0, 0.0, 18.00, 25.50)
    pcb_body = extrude_all_profiles(
        comp,
        sk_pcb,
        0.80,
        appearance=apps["pcb_black"],
        name_prefix="ESP32_PCB",
    )[0]

    # 2. RF Shielding Cover (15.75 x 17.75 x 2.30 mm on Z = +0.80 -> Z = +3.10)
    pl_top = offset_plane(comp, 0.80)
    sk_shield = comp.sketches.add(pl_top)
    sk_shield.name = "ESP32_RF_Shield"
    add_rect(sk_shield, -7.875, -11.625, 7.875, 6.125)
    shield_body = extrude_all_profiles(
        comp,
        sk_shield,
        2.30,
        appearance=apps["rf_shield"],
        name_prefix="RF_Shield_Cover",
    )[0]

    # Small Pin-1 / vent circle cut (diam 1.20 mm, 0.30 mm deep) on shield top face
    pl_shield_top = offset_plane(comp, 3.10)
    sk_hole = comp.sketches.add(pl_shield_top)
    sk_hole.name = "ESP32_Shield_Pin1"
    sk_hole.sketchCurves.sketchCircles.addByCenterRadius(pt(-6.15, -9.90), 0.60 * MM)
    extrude_all_profiles(
        comp,
        sk_hole,
        -0.30,
        op=adsk.fusion.FeatureOperations.CutFeatureOperation,
        participant_bodies=[shield_body],
    )

    # Subtle 0.25 mm fillet on top perimeter edges of RF shield
    try:
        top_edges = adsk.core.ObjectCollection.create()
        for ei in range(shield_body.edges.count):
            e = shield_body.edges.item(ei)
            bb = e.boundingBox
            if (
                abs(bb.minPoint.z - 3.10 * MM) < 0.02 * MM
                and abs(bb.maxPoint.z - 3.10 * MM) < 0.02 * MM
                and e.length > 2.0 * MM
            ):
                top_edges.add(e)
        if top_edges.count > 0:
            fil_in = comp.features.filletFeatures.createInput()
            fil_in.addConstantRadiusEdgeSet(
                top_edges, adsk.core.ValueInput.createByReal(0.25 * MM), True
            )
            comp.features.filletFeatures.add(fil_in)
    except Exception:
        pass

    # 3. PCB Meander Antenna trace (single closed polygon) + test vias (Z = +0.80, +0.04 mm)
    sk_ant = comp.sketches.add(pl_top)
    sk_ant.name = "ESP32_Meander_Antenna"
    # Trace width 0.85 mm, single continuous stepped meander matching IMG_4061.HEIC
    ant_pts = [
        (-7.40, 7.10),
        (-7.40, 11.75),
        (-4.40, 11.75),
        (-4.40, 8.45),
        (-2.95, 8.45),
        (-2.95, 11.75),
        (0.25, 11.75),
        (0.25, 8.45),
        (1.70, 8.45),
        (1.70, 11.75),
        (4.90, 11.75),
        (4.90, 8.45),
        (6.55, 8.45),
        (6.55, 11.40),
        (7.40, 11.40),
        (7.40, 7.60),
        (4.05, 7.60),
        (4.05, 10.90),
        (2.55, 10.90),
        (2.55, 7.60),
        (-0.60, 7.60),
        (-0.60, 10.90),
        (-2.10, 10.90),
        (-2.10, 7.60),
        (-5.25, 7.60),
        (-5.25, 10.90),
        (-6.55, 10.90),
        (-6.55, 7.10),
    ]
    lines = sk_ant.sketchCurves.sketchLines
    for i in range(len(ant_pts)):
        x0, y0 = ant_pts[i]
        x1, y1 = ant_pts[(i + 1) % len(ant_pts)]
        lines.addByTwoPoints(pt(x0, y0), pt(x1, y1))
    extrude_all_profiles(
        comp,
        sk_ant,
        0.04,
        appearance=apps["antenna_copper"],
        name_prefix="Meander_Antenne",
    )

    # Two small gold RF test vias below antenna (from IMG_4061.HEIC)
    sk_vias = comp.sketches.add(pl_top)
    sk_vias.name = "ESP32_Antenna_Vias"
    sk_vias.sketchCurves.sketchCircles.addByCenterRadius(pt(2.80, 6.95), 0.32 * MM)
    sk_vias.sketchCurves.sketchCircles.addByCenterRadius(pt(5.20, 6.95), 0.32 * MM)
    extrude_all_profiles(
        comp,
        sk_vias,
        0.04,
        appearance=apps["gold"],
        name_prefix="Antennen_Via",
    )

    # 4. 40 Castellated Gold Edge Pads on BOTH Z = +0.80 (+0.04) and Z = 0.00 (-0.04)
    left_ys = [5.33 - i * 1.27 for i in range(14)]
    bot_xs = [-6.985 + i * 1.27 for i in range(12)]
    right_ys = [-11.18 + i * 1.27 for i in range(14)]

    def make_pads_sketch(plane, name):
        sk = comp.sketches.add(plane)
        sk.name = name
        # Keep 0.075 mm clearance from RF shield edge (±7.875, -11.625)
        for y in left_ys:
            add_rect(sk, -9.00, y - 0.40, -7.95, y + 0.40)
        for x in bot_xs:
            add_rect(sk, x - 0.40, -12.75, x + 0.40, -11.70)
        for y in right_ys:
            add_rect(sk, 7.95, y - 0.40, 9.00, y + 0.40)
        return sk

    sk_pads_top = make_pads_sketch(pl_top, "ESP32_Pads_Top")
    pads_top = extrude_all_profiles(
        comp,
        sk_pads_top,
        0.04,
        appearance=apps["gold"],
        name_prefix="Pad_Top",
    )

    sk_pads_bot = make_pads_sketch(comp.xYConstructionPlane, "ESP32_Pads_Bottom")
    # Also add exposed 3x3 GND/Thermal Pad 41 on underside (Z = 0.00 -> -0.04 mm, visible in helmet!)
    for gx in (-1.45, 0.0, 1.45):
        for gy in (-4.20, -2.75, -1.30):
            add_centered_rect(sk_pads_bot, gx, gy, 1.10, 1.10)
    pads_bot = extrude_all_profiles(
        comp,
        sk_pads_bot,
        -0.04,
        appearance=apps["gold"],
        name_prefix="Pad_Bottom",
    )

    # 5. Cut 40 castellated semi-circular edge notches (r = 0.25 mm) through PCB + top/bottom pads
    sk_cast = comp.sketches.add(comp.xYConstructionPlane)
    sk_cast.name = "ESP32_Castellations"
    circles = sk_cast.sketchCurves.sketchCircles
    for y in left_ys:
        circles.addByCenterRadius(pt(-9.00, y), 0.25 * MM)
    for x in bot_xs:
        circles.addByCenterRadius(pt(x, -12.75), 0.25 * MM)
    for y in right_ys:
        circles.addByCenterRadius(pt(9.00, y), 0.25 * MM)
    extrude_all_profiles(
        comp,
        sk_cast,
        0.86,
        op=adsk.fusion.FeatureOperations.CutFeatureOperation,
        participant_bodies=[pcb_body] + pads_top,
    )
    extrude_all_profiles(
        comp,
        sk_cast,
        -0.06,
        op=adsk.fusion.FeatureOperations.CutFeatureOperation,
        participant_bodies=pads_bot,
    )

    # White Pin-1 indicator dot on underside near Pad 1 (-6.90, +5.33)
    sk_pin1 = comp.sketches.add(comp.xYConstructionPlane)
    sk_pin1.name = "ESP32_Pad1_Silk"
    sk_pin1.sketchCurves.sketchCircles.addByCenterRadius(pt(-6.90, 5.33), 0.35 * MM)
    extrude_all_profiles(
        comp,
        sk_pin1,
        -0.03,
        appearance=apps["silk_white"],
        name_prefix="Pin1_Markierung",
    )

    return occ


def build_mpu_9265(root, apps):
    # Origin & orientation inside lower pocket of uC Compartment:
    # World X = -local X; World Z = local Y (VCC..GND UP); World Y = +local Z (SMD UP toward wearer)
    xf = adsk.core.Matrix3D.create()
    xf.setWithCoordinateSystem(
        pt(0.0, -2.00, -30.925),
        adsk.core.Vector3D.create(-1.0, 0.0, 0.0),
        adsk.core.Vector3D.create(0.0, 0.0, 1.0),
        adsk.core.Vector3D.create(0.0, 1.0, 0.0),
    )
    occ = root.occurrences.addNewComponent(xf)
    comp = occ.component
    comp.name = MPU_NAME

    # 1. Blue PCB (16.00 x 25.85 x 1.60 mm)
    sk_pcb = comp.sketches.add(comp.xYConstructionPlane)
    sk_pcb.name = "MPU_PCB"
    add_centered_rect(sk_pcb, 0.0, 0.0, 16.00, 25.85)
    pcb_body = extrude_all_profiles(
        comp,
        sk_pcb,
        1.60,
        appearance=apps["pcb_blue"],
        name_prefix="MPU_PCB",
    )[0]

    # Cut 2 x M3 mounting holes (diam 3.00 mm) and 10 x 2.54 mm header holes (diam 1.00 mm)
    header_x = -6.50
    header_ys = [(4.5 - k) * 2.54 for k in range(10)]
    mount_pts = [(5.50, 10.30), (5.50, -10.30)]

    sk_holes = comp.sketches.add(comp.xYConstructionPlane)
    sk_holes.name = "MPU_Drill_Holes"
    c = sk_holes.sketchCurves.sketchCircles
    for mx, my in mount_pts:
        c.addByCenterRadius(pt(mx, my), 1.50 * MM)
    for hy in header_ys:
        c.addByCenterRadius(pt(header_x, hy), 0.50 * MM)
    extrude_all_profiles(
        comp,
        sk_holes,
        1.60,
        op=adsk.fusion.FeatureOperations.CutFeatureOperation,
        participant_bodies=[pcb_body],
    )

    # 2. Plated Annular Rings on top face (Z = 1.60 -> +0.05 mm)
    # Kept strictly >= Z=0 on bottom (no protrusion below Y=-2.00 mm pocket floor!)
    pl_top = offset_plane(comp, 1.60)
    sk_rings = comp.sketches.add(pl_top)
    sk_rings.name = "MPU_Solder_Rings"
    rc = sk_rings.sketchCurves.sketchCircles
    for mx, my in mount_pts:
        rc.addByCenterRadius(pt(mx, my), 1.50 * MM)
        rc.addByCenterRadius(pt(mx, my), 2.10 * MM)
    for hy in header_ys:
        rc.addByCenterRadius(pt(header_x, hy), 0.50 * MM)
        rc.addByCenterRadius(pt(header_x, hy), 0.95 * MM)
    extrude_all_profiles(
        comp,
        sk_rings,
        0.05,
        appearance=apps["solder"],
        name_prefix="Loetring",
        loop_count=2,
    )

    # 3. Central QFN-24 Sensor IC (3.00 x 3.00 x 0.90 mm at (0.50, -0.80))
    qfn_cx, qfn_cy = 0.50, -0.80
    sk_qfn = comp.sketches.add(pl_top)
    sk_qfn.name = "MPU_QFN24_Body"
    add_centered_rect(sk_qfn, qfn_cx, qfn_cy, 3.00, 3.00)
    extrude_all_profiles(
        comp,
        sk_qfn,
        0.90,
        appearance=apps["ic_black"],
        name_prefix="QFN24_Sensor_IC",
    )

    # 24 QFN tinned contacts (6 per side, 0.40 mm pitch, flush outside 3.00 x 3.00 mm body)
    sk_qfn_pins = comp.sketches.add(pl_top)
    sk_qfn_pins.name = "MPU_QFN24_Pins"
    offsets = [(-1.0 + i * 0.40) for i in range(6)]
    for d in offsets:
        add_centered_rect(sk_qfn_pins, qfn_cx + d, qfn_cy + 1.64, 0.22, 0.28)
        add_centered_rect(sk_qfn_pins, qfn_cx + d, qfn_cy - 1.64, 0.22, 0.28)
        add_centered_rect(sk_qfn_pins, qfn_cx - 1.64, qfn_cy + d, 0.28, 0.22)
        add_centered_rect(sk_qfn_pins, qfn_cx + 1.64, qfn_cy + d, 0.28, 0.22)
    extrude_all_profiles(
        comp,
        sk_qfn_pins,
        0.25,
        appearance=apps["solder"],
        name_prefix="QFN24_Pin",
    )

    # 4. Yellow SMD Tantalum Capacitor C106 (1.60 x 3.20 x 1.60 mm at (4.20, -0.80))
    tant_cx, tant_cy = 4.20, -0.80
    sk_tant = comp.sketches.add(pl_top)
    sk_tant.name = "MPU_C106_Body"
    add_centered_rect(sk_tant, tant_cx, tant_cy, 1.60, 2.90)
    extrude_all_profiles(
        comp,
        sk_tant,
        1.60,
        appearance=apps["tantal_yellow"],
        name_prefix="Tantal_C106",
    )

    sk_tant_term = comp.sketches.add(pl_top)
    sk_tant_term.name = "MPU_C106_Terminals"
    add_centered_rect(sk_tant_term, tant_cx, tant_cy + 1.62, 1.40, 0.34)
    add_centered_rect(sk_tant_term, tant_cx, tant_cy - 1.62, 1.40, 0.34)
    extrude_all_profiles(
        comp,
        sk_tant_term,
        1.10,
        appearance=apps["solder"],
        name_prefix="Tantal_Kontakt",
    )

    # 5. SOT-23-5 3.3V LDO Regulator (1.60 x 2.90 x 1.10 mm at (0.50, +9.80))
    ldo_cx, ldo_cy = 0.50, 9.80
    sk_ldo = comp.sketches.add(pl_top)
    sk_ldo.name = "MPU_SOT23_Body"
    add_centered_rect(sk_ldo, ldo_cx, ldo_cy, 1.60, 2.90)
    extrude_all_profiles(
        comp,
        sk_ldo,
        1.10,
        appearance=apps["ic_black"],
        name_prefix="LDO_SOT23_5",
    )

    sk_ldo_pins = comp.sketches.add(pl_top)
    sk_ldo_pins.name = "MPU_SOT23_Leads"
    for dy in (-0.95, 0.0, 0.95):
        add_centered_rect(sk_ldo_pins, ldo_cx - 1.07, ldo_cy + dy, 0.54, 0.40)
    for dy in (-0.95, 0.95):
        add_centered_rect(sk_ldo_pins, ldo_cx + 1.07, ldo_cy + dy, 0.54, 0.40)
    extrude_all_profiles(
        comp,
        sk_ldo_pins,
        0.30,
        appearance=apps["solder"],
        name_prefix="LDO_Pin",
    )

    # 6. SMD 0603 Resistors & Ceramic Capacitors (matching IMG_4068.HEIC)
    resistors = [
        (-0.30, 5.30),
        (-0.30, 3.60),
        (2.30, 3.60),
        (-0.30, -5.20),
        (-0.30, -6.90),
    ]
    caps = [
        (0.50, 7.10),
        (2.30, 5.30),
        (2.30, -5.20),
        (2.30, -6.90),
    ]

    sk_res = comp.sketches.add(pl_top)
    sk_res.name = "MPU_0603_Resistors"
    for cx, cy in resistors:
        add_centered_rect(sk_res, cx, cy, 1.00, 0.80)
    extrude_all_profiles(
        comp,
        sk_res,
        0.55,
        appearance=apps["ic_black"],
        name_prefix="SMD_Widerstand",
    )

    sk_cap = comp.sketches.add(pl_top)
    sk_cap.name = "MPU_0603_Capacitors"
    for cx, cy in caps:
        add_centered_rect(sk_cap, cx, cy, 1.00, 0.80)
    extrude_all_profiles(
        comp,
        sk_cap,
        0.55,
        appearance=apps["ceramic"],
        name_prefix="SMD_Kondensator",
    )

    sk_smd_caps = comp.sketches.add(pl_top)
    sk_smd_caps.name = "MPU_0603_EndCaps"
    for cx, cy in resistors + caps:
        add_centered_rect(sk_smd_caps, cx - 0.65, cy, 0.30, 0.80)
        add_centered_rect(sk_smd_caps, cx + 0.65, cy, 0.30, 0.80)
    extrude_all_profiles(
        comp,
        sk_smd_caps,
        0.55,
        appearance=apps["solder"],
        name_prefix="SMD_Kontakt",
    )

    # 7. White Silkscreen Axis Marker (X/Y arrows + Z dot at bottom center, matching IMG_4068.HEIC)
    sk_silk = comp.sketches.add(pl_top)
    sk_silk.name = "MPU_Axis_Silkscreen"
    # Single clean L-shaped X/Y arrow polygon
    xy_pts = [
        (-0.32, -10.60),
        (-0.32, -8.85),
        (-0.62, -8.85),
        (-0.17, -8.15),
        (0.28, -8.85),
        (-0.02, -8.85),
        (-0.02, -10.30),
        (1.45, -10.30),
        (1.45, -10.00),
        (2.15, -10.45),
        (1.45, -10.90),
        (1.45, -10.60),
    ]
    slines = sk_silk.sketchCurves.sketchLines
    for i in range(len(xy_pts)):
        x0, y0 = xy_pts[i]
        x1, y1 = xy_pts[(i + 1) % len(xy_pts)]
        slines.addByTwoPoints(pt(x0, y0), pt(x1, y1))
    # Z axis dot beside corner
    sk_silk.sketchCurves.sketchCircles.addByCenterRadius(pt(-1.10, -9.85), 0.28 * MM)
    extrude_all_profiles(
        comp,
        sk_silk,
        0.02,
        appearance=apps["silk_white"],
        name_prefix="Achsen_Aufdruck",
    )

    return occ


def remove_existing(root, name):
    for i in range(root.occurrences.count - 1, -1, -1):
        occ = root.occurrences.item(i)
        if occ.component and occ.component.name == name:
            occ.deleteMe()


def occ_world_bbox(occ):
    xf = occ.transform2
    xs, ys, zs = [], [], []
    for i in range(occ.component.bRepBodies.count):
        bb = occ.component.bRepBodies.item(i).boundingBox
        for x in (bb.minPoint.x, bb.maxPoint.x):
            for y in (bb.minPoint.y, bb.maxPoint.y):
                for z in (bb.minPoint.z, bb.maxPoint.z):
                    p = adsk.core.Point3D.create(x, y, z)
                    p.transformBy(xf)
                    xs.append(p.x)
                    ys.append(p.y)
                    zs.append(p.z)
    return (
        f"X=[{min(xs) / MM:.2f}..{max(xs) / MM:.2f}] "
        f"Y=[{min(ys) / MM:.2f}..{max(ys) / MM:.2f}] "
        f"Z=[{min(zs) / MM:.2f}..{max(zs) / MM:.2f}] mm"
    )


def run(_context: str):
    app = adsk.core.Application.get()
    doc = app.activeDocument
    if not doc:
        raise RuntimeError("Kein aktives Fusion-Dokument geoeffnet.")
    print(f"Aktives Dokument: {doc.name}")

    design = adsk.fusion.Design.cast(app.activeProduct)
    if not design:
        raise RuntimeError("Aktives Produkt ist kein Fusion-Design.")
    root = design.rootComponent

    if doc.name != "Mask with Electronics":
        raise RuntimeError(
            f"Erwartetes Dokument 'Mask with Electronics', gefunden: '{doc.name}'"
        )

    # Read-only safe inspection before creating anything
    comp_occ = root.occurrences.itemByName("uC Compartment:1")
    cover_occ = root.occurrences.itemByName("uC Comp Cover:1")
    print("uC Compartment gefunden:", comp_occ is not None)
    print("uC Comp Cover gefunden:", cover_occ is not None)

    # Remove previous runs cleanly for idempotency
    remove_existing(root, ESP_NAME)
    remove_existing(root, MPU_NAME)

    apps = build_appearances(app, design)
    esp_occ = build_esp32_s3(root, apps)
    mpu_occ = build_mpu_9265(root, apps)

    if app.activeViewport:
        app.activeViewport.refresh()
    adsk.doEvents()

    print(
        f"Erstellt: {esp_occ.name} ({esp_occ.component.bRepBodies.count} Koerper) -> "
        f"{occ_world_bbox(esp_occ)}"
    )
    print(
        f"Erstellt: {mpu_occ.name} ({mpu_occ.component.bRepBodies.count} Koerper) -> "
        f"{occ_world_bbox(mpu_occ)}"
    )

    # Interference check between new electronics and housing/cover
    targets = adsk.core.ObjectCollection.create()
    targets.add(esp_occ)
    targets.add(mpu_occ)
    if comp_occ:
        targets.add(comp_occ)
    if cover_occ:
        targets.add(cover_occ)

    if targets.count >= 2:
        inf_in = design.createInterferenceInput(targets)
        inf_in.areCoincidentFacesIncluded = False
        results = design.analyzeInterference(inf_in)
        print(f"Interferenzpruefung (ESP32, MPU, Compartment, Cover): {results.count} Kollision(en)")
        for idx in range(results.count):
            res = results.item(idx)
            e1 = getattr(res.entityOne, "name", str(res.entityOne))
            e2 = getattr(res.entityTwo, "name", str(res.entityTwo))
            vol_mm3 = res.interferenceBody.volume / (MM ** 3)
            print(f"  Kollision {idx + 1}: {e1} <-> {e2} (Volumen={vol_mm3:.4f} mm^3)")
