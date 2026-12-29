#!/usr/bin/env python3
"""Generate the simplified 3D models of the parts that have no freely licensed one.

Dimensions come from the manufacturers' datasheets (mm). Each model is drawn in
the frame of its footprint (same origin, Y up, Z = 0 on the board surface), so it
needs no offset, rotation or scale in KiCad.

Requires CadQuery (https://github.com/CadQuery/cadquery):
    python3 make_models.py
"""

from pathlib import Path

import cadquery as cq

OUT = Path(__file__).parent / "footprints"

BLACK = cq.Color(0.08, 0.08, 0.09)
DARK = cq.Color(0.18, 0.18, 0.2)
METAL = cq.Color(0.78, 0.78, 0.76)
RED = cq.Color(0.65, 0.08, 0.08)
WHITE = cq.Color(0.9, 0.9, 0.9)
CLEAR = cq.Color(0.75, 0.85, 0.9, 0.45)


def box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def cylinder(x, y, z0, z1, diameter):
    return cq.Workplane("XY").center(x, y).circle(diameter / 2).extrude(z1 - z0).translate((0, 0, z0))


def save(name, parts):
    assembly = cq.Assembly(name=name)
    for index, (shape, color) in enumerate(parts):
        assembly.add(shape, name=f"{name}_{index}", color=color)
    assembly.export(str(OUT / f"{name}.step"))


def d2f():
    """Omron D2F-01, pin plunger, straight PCB terminals. Origin on terminal 1."""
    center = 5.08  # middle terminal
    body = box(center - 6.4, center + 6.4, -2.9, 2.9, 0, 6.5)
    for x in (center - 3.25, center + 3.25):  # mounting holes, through the body
        hole = cq.Workplane("XZ").center(x, 1.5).circle(1.0).extrude(4, both=True)
        body = body.cut(hole)
    plunger_x = center + 3.25 - 5.2
    parts = [
        (body, BLACK),
        (box(plunger_x - 0.6, plunger_x + 0.6, -1.45, 1.45, 6.5, 7.5), RED),
    ]
    for x in (0, 5.08, 10.16):
        parts.append((box(x - 0.45, x + 0.45, -0.2, 0.2, -3.5, 0), METAL))
    save("squeak_D2F-01", parts)


def tact_switch():
    """Grayhill 95C06B2, 6 mm gull wing tactile switch, 5.0 mm high."""
    body = box(-3.1, 3.1, -3.1, 3.1, 0.1, 3.5).edges("|Z").fillet(0.25)
    parts = [
        (body, BLACK),
        (box(-3.0, 3.0, -3.0, 3.0, 3.5, 3.8).edges("|Z").fillet(0.25), METAL),
        (cylinder(0, 0, 3.8, 5.0, 3.5), DARK),
    ]
    for x in (-2.3, 2.3):
        for y in (-2.3, 2.3):
            parts.append((cylinder(x, y, 3.8, 4.0, 0.8), BLACK))
    for side in (-1, 1):
        for y in (-2.25, 2.25):
            lead = (
                cq.Workplane("XZ")
                .polyline([(3.1, 1.3), (3.6, 1.3), (3.8, 0.2), (4.5, 0.2), (4.5, 0), (3.6, 0), (3.4, 1.1), (3.1, 1.1)])
                .close()
                .extrude(0.35, both=True)
                .translate((0, y, 0))
            )
            if side < 0:
                lead = lead.mirror("YZ")
            parts.append((lead, METAL))
    save("squeak_95C06B", parts)


def pmw3360():
    """PixArt PMW3360DM-T2QU with its LM19-LSI lens. Origin on the footprint origin."""
    center = 0.507  # middle of the 16 pins
    bottom, top = 0.5, 2.41  # package, above the board
    pitch = 1.78
    row_1 = [-6.168 + i * pitch for i in range(8)]  # pins 1 to 8, at y = -5.35
    row_2 = [-5.278 + i * pitch for i in range(8)]  # pins 9 to 16, at y = +5.35
    posts = [(center - 6.77, -3.415), (center + 6.77, 3.415)]

    body = box(center - 8.1, center + 8.1, -4.55, 4.55, bottom, top)
    for x, y in posts:
        body = body.cut(cylinder(x, y, bottom, top, 1.0))
    parts = [
        (body, BLACK),
        (cylinder(center - 5.8, -3.0, top, top + 0.02, 0.7), WHITE),  # pin 1 mark
        (cylinder(0, 0, bottom - 0.25, bottom, 3.0), DARK),  # sensor aperture
        (cylinder(-4.0, 0, bottom - 0.5, bottom, 2.0), CLEAR),  # LED
    ]
    for xs, side in ((row_1, -1), (row_2, 1)):
        for x in xs:
            shoulder = box(x - 0.25, x + 0.25, *sorted((side * 4.55, side * 5.45)), 1.71, 1.91)
            pin = box(x - 0.25, x + 0.25, *sorted((side * 5.25, side * 5.45)), -2.1, 1.91)
            parts.append((shoulder.union(pin), METAL))

    # Lens, under the board: ribbed flange, housing and the two guide posts
    flange_bottom = -5.0
    ribs = 0.4  # height of the ridges under the flange
    lens_x0, lens_x1 = -11.37, 9.78

    def outline(inset, z0, z1):
        shape = box(lens_x0 + inset, lens_x1 - inset, -9.42 + inset, 9.43 - inset, z0, z1)
        return shape.edges("|Z").fillet(max(6.0 - inset, 1.0))

    lens = outline(0, flange_bottom + ribs, flange_bottom + 1.2)
    lens = lens.union(box(center - 8.25, center + 8.25, -4.23, 4.24, flange_bottom + 1.2, 0))
    for inset in (0, 2.4, 4.8):  # concentric ridges, 0.5 wide
        ridge = outline(inset, flange_bottom, flange_bottom + ribs)
        lens = lens.union(ridge.cut(outline(inset + 0.5, flange_bottom, flange_bottom + ribs)))
    lens = lens.cut(cylinder(0, 0, flange_bottom, 0, 3.2))
    lens = lens.cut(cylinder(-4.0, 0, -1.6, 0, 2.4))  # room for the LED
    lens = lens.union(cylinder(0, 0, flange_bottom + 1.0, flange_bottom + 1.6, 3.2))
    for x, y in posts:
        lens = lens.union(cylinder(x, y, -1.6, 3.5, 0.9))
    parts.append((lens, CLEAR))
    save("squeak_PMW3360", parts)


if __name__ == "__main__":
    d2f()
    tact_switch()
    pmw3360()
