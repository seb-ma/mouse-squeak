#!/usr/bin/python3
"""Draws the 1:1 cardboard templates (board outline and parts to try in the shell).

Run with a Python which has KiCad's pcbnew module; Inkscape converts the drawing to PDF:
    ./make_template.py
"""
import math
import os
import subprocess
import tempfile

import pcbnew

HERE = os.path.dirname(os.path.abspath(__file__))
BOARD = os.path.join(HERE, "..", "squeak.kicad_pcb")
PDF = os.path.join(HERE, "squeak_template.pdf")

M = pcbnew.ToMM
out = []


def line(x0, y0, x1, y1, w=0.2, dash="", color="#000", opacity=1):
    out.append(f'<line x1="{x0:.3f}" y1="{y0:.3f}" x2="{x1:.3f}" y2="{y1:.3f}" stroke="{color}" '
               f'stroke-width="{w}" stroke-opacity="{opacity}" stroke-linecap="round" stroke-dasharray="{dash}"/>')


def rect(x, y, w, h, dash="", sw=0.2, color="#000", r=0):
    out.append(f'<rect x="{x:.3f}" y="{y:.3f}" width="{w}" height="{h}" rx="{r}" ry="{r}" fill="none" '
               f'stroke="{color}" stroke-width="{sw}" stroke-dasharray="{dash}"/>')


def circle(x, y, r, dash="", sw=0.2, color="#000"):
    out.append(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="{r}" fill="none" stroke="{color}" '
               f'stroke-width="{sw}" stroke-dasharray="{dash}"/>')


def text(x, y, s, size=2.6, anchor="start", bold=False, color="#000"):
    out.append(f'<text x="{x:.2f}" y="{y:.2f}" font-family="sans-serif" font-size="{size}" fill="{color}" '
               f'text-anchor="{anchor}" font-weight="{"bold" if bold else "normal"}">{s}</text>')


def cross(x, y):
    line(x - 2, y, x + 2, y)
    line(x, y - 2, x, y + 2)
    circle(x, y, 0.8)


def lens(x, y):
    """LM19-LSI lens, 18.85 x 21.15 with round corners."""
    rect(x - 18.85 / 2, y - 21.15 / 2, 18.85, 21.15, sw=0.45, color="#c00", r=7)


# Board: PCB point (128, 57) is placed at (20, 30) on the page
dx, dy = 20 - 128, 30 - 57
board = pcbnew.LoadBoard(BOARD)

for d in board.GetDrawings():
    if d.GetLayer() != pcbnew.Edge_Cuts:
        continue
    shape = d.GetShape()
    if shape == pcbnew.SHAPE_T_CIRCLE:
        c = d.GetCenter()
        circle(M(c.x) + dx, M(c.y) + dy, M(d.GetRadius()))
        continue
    a, z = d.GetStart(), d.GetEnd()
    if shape != pcbnew.SHAPE_T_ARC:
        line(M(a.x) + dx, M(a.y) + dy, M(z.x) + dx, M(z.y) + dy)
        continue
    (ax, ay), (bx, by), (cx, cy) = [(M(p.x), M(p.y)) for p in (a, d.GetArcMid(), z)]
    den = 2 * (ax * (by - cy) + bx * (cy - ay) + cx * (ay - by))
    ux = ((ax * ax + ay * ay) * (by - cy) + (bx * bx + by * by) * (cy - ay) + (cx * cx + cy * cy) * (ay - by)) / den
    uy = ((ax * ax + ay * ay) * (cx - bx) + (bx * bx + by * by) * (ax - cx) + (cx * cx + cy * cy) * (bx - ax)) / den
    radius = math.hypot(ax - ux, ay - uy)
    sweep = 1 if (bx - ax) * (cy - ay) - (by - ay) * (cx - ax) > 0 else 0
    out.append(f'<path d="M {ax + dx:.3f} {ay + dy:.3f} A {radius:.3f} {radius:.3f} 0 0 {sweep} '
               f'{cx + dx:.3f} {cy + dy:.3f}" fill="none" stroke="#000" stroke-width="0.2"/>')

for f in board.GetFootprints():
    ref = f.GetReference()
    if ref not in ("SW3", "SW4", "SW5", "J1", "J2", "DPT1", "D1", "D2", "U1", "U3"):
        continue
    # real outline of the part (Fab layer), without the courtyard margin
    pts = [(M(p.x), M(p.y)) for g in f.GraphicalItems()
           if g.GetLayer() == pcbnew.F_Fab and g.GetClass() == "PCB_SHAPE"
           for p in (g.GetStart(), g.GetEnd())]
    if pts:
        x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts)
        y0, y1 = min(p[1] for p in pts), max(p[1] for p in pts)
    else:
        bb = f.GetBoundingBox(False)
        x0, x1, y0, y1 = M(bb.GetLeft()), M(bb.GetRight()), M(bb.GetTop()), M(bb.GetBottom())
    rect(x0 + dx, y0 + dy, round(x1 - x0, 2), round(y1 - y0, 2), sw=0.12)
    text(M(f.GetPosition().x) + dx, M(f.GetPosition().y) + dy + 1, ref, 2.4, "middle")

circle(168 + dx, 88.5 + dy, 1.5)
text(168 + dx + 2, 88.5 + dy, "cover boss", 2.2)

# Vibration motor: free spot behind the BUZ pads (no part under it)
circle(136.9 + dx, 84.6 + dy, 5, color="#c00", sw=0.35)
text(136.9 + dx, 84.6 + dy + 0.8, "motor", 2.2, "middle", color="#c00")

# Lens, centred on the optical centre of U3
lens(137.95 + dx, 106.62 + dy)
cross(137.95 + dx, 106.93 + dy)
line(128.5 + dx - 1, 111 + dy, 128.5 + dx - 6, 116 + dy, 0.15)
text(2.5, 119 + dy, "lens", 2.4)
text(2.5, 122 + dy, "(under the board)", 2)

# Light guide of the top cover, measured on photos: tip near D1, exit at the end of the slot
line(145.7 + dx, 95.5 + dy, 149.2 + dx, 112 + dy, 3, color="#06c", opacity=0.35)
circle(149.2 + dx, 112 + dy, 3, sw=0.4, color="#06c")
rect(144 + dx, 99 + dy, 8, 5, "1,0.6", 0.4, "#06c")
line(150 + dx, 101.5 + dy, 173 + dx, 101.5 + dy, 0.15)
text(174 + dx, 102.5 + dy, "guide support (3 mm thick)", 2.4)
line(152 + dx, 112 + dy, 173 + dx, 112 + dy, 0.15)
text(174 + dx, 113 + dy, "guide exit (slot)", 2.4)

# Suggested battery area
rect(144.5 + dx, 102 + dy, 20, 32, "1.5,1")
text(154.5 + dx, 118 + dy, "battery area", 2.6, "middle")
text(154.5 + dx, 121.5 + dy, "(to adjust)", 2.4, "middle")

text(20, 18, "Squeak: 1:1 templates", 5, bold=True)
text(20, 23, "Print at 100 % (actual size), without “fit to page”. Check the 100 mm bar.", 2.8)
line(20, 128, 120, 128, 0.3)
for i in range(11):
    line(20 + 10 * i, 126.5, 20 + 10 * i, 129.5, 0.3)
text(70, 133, "100 mm", 3, "middle")
text(20, 140, "Board seen from above, front of the mouse at the top.", 2.8)


def cells(y, title, batteries):
    text(135, y - 3, title, 3.4, bold=True)
    x = 135
    for name, w, h, thickness, capacity in batteries:
        rect(x, y, w, h)
        for k, s in enumerate([name, thickness + " thick", capacity]):
            text(x + w / 2, y + 9 + k * 5, s, 3 if k < 2 else 2.6, "middle", k == 0)
        text(x + w / 2, y + h - 3, f"{w} × {h}", 2.2, "middle")
        x += w + 4


text(135, 20, "Batteries to cut out (length: protection circuit included)", 3.4, bold=True)
cells(31, "Family 1: WITH the light guide", [
    ("402030", 20, 32, "4 mm", "~200 mAh"), ("602030", 20, 32, "6 mm", "~300 mAh"),
    ("502540", 25, 42, "5 mm", "~500 mAh"), ("603040", 30, 42, "6 mm", "~700 mAh")])
cells(83, "Family 2: WITHOUT the light guide", [
    ("802030", 20, 32, "8 mm", "~450 mAh"), ("102030", 20, 32, "10 mm", "~550 mAh"),
    ("802540", 25, 42, "8 mm", "~850 mAh"), ("103040", 30, 42, "10 mm", "~1200 mAh")])
text(135, 130, "The 25 and 30 mm sizes overflow the planned area: try them before choosing.", 2.6)

text(135, 140, "Other parts", 3.4, bold=True)
rect(135, 144, 15, 11)
text(142.5, 149, "speaker 1511", 2.2, "middle")
text(142.5, 153, "2.5 mm thick", 2.2, "middle")
circle(165, 149.5, 5)
text(165, 150, "motor", 2.2, "middle")
text(165, 158, "Ø 10, 2 mm thick", 2.4, "middle")
lens(190.5, 154.6)
cross(190.5, 154.9)
text(190.5, 149, "lens", 2.6, "middle")
text(190.5, 161, "18.85 × 21.15", 2.3, "middle")
text(135, 176, "Capacities and thicknesses are indicative: check the seller’s sheet.", 2.6)
text(135, 181, "Try with the cover closed, light guide in place then removed.", 2.6)

svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="297mm" height="210mm" viewBox="0 0 297 210">'
       + "".join(out) + "</svg>")
with tempfile.TemporaryDirectory() as tmp:
    src = os.path.join(tmp, "template.svg")
    with open(src, "w", encoding="utf-8") as fh:
        fh.write(svg)
    subprocess.run(["inkscape", src, "--export-type=pdf", f"--export-filename={PDF}"], check=True)
