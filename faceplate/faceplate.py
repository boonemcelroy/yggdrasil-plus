"""Builds and renders the plugin's window in Blender: the whole unit on a black glass table.

    pip install bpy numpy pillow shapely
    python3 faceplate/faceplate.py --out assets [--width 2880] [--samples 160] [--blend faceplate/panel.blend]

Everything is modelled in millimetres. The sizes, the camera and the light were
all solved from the maker's product photograph of the black unit, so the picture
has the photograph's viewpoint and proportions. x runs right from the case's
left edge, y up from its bottom edge and z towards the viewer, with the front
surface at 0. The table is at y = -FLOOR.

Writes panel_off.png, panel_on.png (every lamp lit), panel_down.png (every
button pressed) and layout.json, which gives each part's place in pixels,
together with its reflection's.
"""
import argparse
import json
import math
import os

import bpy
import numpy as np
from mathutils import Matrix, Vector
from shapely.geometry import LineString, Point, Polygon, box

W, H, D = 406.4, 71.4, 338.0   # case: 16 inches wide
BEND = 11.0                 # radius of the folded top edge
SHEET = 2.0
FLOOR = 8.1                 # height of the feet

ROW = 29.55                 # height of the buttons, slots and lamps
SLOT_H = 8.2
SMALL_HOLE, BIG_HOLE = 8.25, 11.25
SMALL_CAP, BIG_CAP = 6.4, 9.7
LEFT, CENTRE, RIGHT = 157.1, 268.6, 358.2
SLOTS = ((LEFT, 247.8), (289.8, RIGHT))
LAMP_Z = -4.2               # the lamp bar sits behind the front
PITCH = 6.35                # lamps are on a quarter-inch grid
LAMPS = {"lim": 169.1, "singular": 169.1 + PITCH,
         "44": 210.5, "x1": 210.5 + PITCH, "48": 210.5 + 2 * PITCH, "x2": 210.5 + 3 * PITCH, "x4": 210.5 + 4 * PITCH,
         "x8": 210.5 + 5 * PITCH,
         "in1": 293.8, "in2": 293.8 + PITCH, "in3": 293.8 + 2 * PITCH, "in4": 293.8 + 3 * PITCH, "in5": 293.8 + 4 * PITCH,
         "nos": 338.6, "invert": 338.6 + PITCH}
SENSOR = 193.5
LEGEND_Y = 41.25
EMBLEM = (24.6, 29.9, 32.8, 35.1)
WORDMARK = (38.05, 31.2)
TOP_EMBLEM = (107.2, 158.6, 146.6, 183.4)          # x and depth
VENT_X, VENT_DEPTH, VENT_STEP = (249.3, 272.0), (104.0, 179.6), 5.82
FEET = ((16.5, 26.0), (W - 16.5, 26.0), (16.5, D - 12.0), (W - 16.5, D - 12.0))

CONTRAST = 1.2              # the photograph's own
MIRROR = (0.11, 0.11, 0.11)     # how much the table reflects

# The photograph: 1920 x 1117, focal length and centre in pixels, and the
# camera's pose as x right, y down, z into the picture
PHOTO = (1920, 1117)
FOCAL, CENTRE_PX = 8257.0, (937.5, 572.7)
ROTATION, SHIFT = (0.2295, 0.4357, 0.0607), (-242.0, -4.8, 2409.9)


# ---------------------------------------------------------------- materials
def material(name, colour, rough=0.5, metal=0.0, emit=None, grain=None, spun=False, coat=False):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nodes, links = m.node_tree.nodes, m.node_tree.links
    b = nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*colour, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = 0.0
    if grain:                               # fine, even texture of the coating
        scale, distance, strength = grain
        place = nodes.new("ShaderNodeNewGeometry")
        noise = nodes.new("ShaderNodeTexNoise")
        noise.inputs["Scale"].default_value = scale
        noise.inputs["Detail"].default_value = 2.0
        bump = nodes.new("ShaderNodeBump")
        bump.inputs["Strength"].default_value = strength
        bump.inputs["Distance"].default_value = distance
        links.new(place.outputs["Position"], noise.inputs["Vector"])
        links.new(noise.outputs["Fac"], bump.inputs["Height"])
        links.new(bump.outputs["Normal"], b.inputs["Normal"])
    if coat:                                # powder coating: a soft sheen without the long tail of the standard shader
        base, sheen = nodes.new("ShaderNodeBsdfDiffuse"), nodes.new("ShaderNodeBsdfGlossy")
        fresnel, mix = nodes.new("ShaderNodeFresnel"), nodes.new("ShaderNodeMixShader")
        base.inputs["Color"].default_value = (*colour, 1)
        sheen.distribution = "BECKMANN"
        sheen.inputs["Roughness"].default_value = rough
        links.new(fresnel.outputs[0], mix.inputs[0])
        links.new(base.outputs[0], mix.inputs[1])
        links.new(sheen.outputs[0], mix.inputs[2])
        links.new(mix.outputs[0], nodes["Material Output"].inputs["Surface"])
        if grain:
            for shader in (base, sheen):
                links.new(bump.outputs["Normal"], shader.inputs["Normal"])
        nodes.remove(b)
        return m
    if spun:                                # lathe-turned face
        tangent = nodes.new("ShaderNodeTangent")
        tangent.direction_type, tangent.axis = "RADIAL", "Z"
        b.inputs["Anisotropic"].default_value = 0.18
        links.new(tangent.outputs["Tangent"], b.inputs["Tangent"])
    return m


# ---------------------------------------------------------------- geometry
def loc(x, y, z=0.0):
    return (x, y, z)


ON_FRONT = Matrix.Identity(4)
ON_TOP = Matrix.Translation((0, H, 0)) @ Matrix.Rotation(-math.pi / 2, 4, "X")   # (x, depth)
ON_SIDE = Matrix.Translation((W, 0, 0)) @ Matrix.Rotation(math.pi / 2, 4, "Y")   # (depth, height)


def add(obj, mat):
    bpy.context.collection.objects.link(obj)
    if mat:
        obj.data.materials.append(mat)
    return obj


def mesh(name, verts, faces, mat, smooth=False):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    me.update()
    if smooth:
        me.shade_smooth()
    return add(bpy.data.objects.new(name, me), mat)


def ring(polygon):
    return list(polygon.exterior.coords)[:-1]


def flat(name, polygon, z, mat, plane=ON_FRONT):
    """A flat face with holes, from a shapely polygon."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions, cu.fill_mode = "2D", "BOTH"
    for coords in [polygon.exterior.coords] + [i.coords for i in polygon.interiors]:
        sp = cu.splines.new("POLY")
        sp.points.add(len(coords) - 2)
        for p, (x, y) in zip(sp.points, coords[:-1]):
            p.co = (x, y, 0, 1)
        sp.use_cyclic_u = True
    ob = add(bpy.data.objects.new(name, cu), mat)
    ob.matrix_world = plane @ Matrix.Translation((0, 0, z))
    return ob


def wall(name, coords, profile, mat):
    """Sweeps (outward offset, z) pairs along a closed outline."""
    p = np.array(coords)
    t = np.roll(p, -1, 0) - np.roll(p, 1, 0)
    t /= np.linalg.norm(t, axis=1)[:, None]
    normal = np.c_[t[:, 1], -t[:, 0]]
    n = len(p)
    verts = [loc(*(p[i] + normal[i] * o), z) for o, z in profile for i in range(n)]
    faces = [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i)
             for k in range(len(profile) - 1) for i in range(n)]
    return mesh(name, verts, faces, mat, True)


def lathe(name, profile, x, y, mat, n=128):
    """Surface of revolution from (radius, z) pairs, starting on the axis. Its origin is its own centre."""
    verts, faces = [(0, 0, profile[0][1])], []
    for r, z in profile[1:]:
        verts += [(r * math.cos(2 * math.pi * i / n), r * math.sin(2 * math.pi * i / n), z) for i in range(n)]
    faces += [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
    for k in range(len(profile) - 2):
        a, b = 1 + k * n, 1 + (k + 1) * n
        faces += [(a + i, b + i, b + (i + 1) % n, a + (i + 1) % n) for i in range(n)]
    ob = mesh(name, verts, faces, mat, True)
    ob.modifiers.new("edges", "EDGE_SPLIT").split_angle = math.radians(12)
    ob.location = loc(x, y)
    return ob


# ---------------------------------------------------------------- printing
# Square lettering drawn as strokes on a box 0..1 wide and 0..1 high.
GLYPHS = {
    "Y": [[(0, 1), (0, .5), (1, .5), (1, 1)], [(.5, .5), (.5, 0)]],
    "G": [[(1, 1), (0, 1), (0, 0), (1, 0), (1, .5), (.27, .5)]],
    "D": [[(0, 0), (0, 1), (.88, 1), (1, .8), (1, 0), (0, 0)]],
    "R": [[(0, 0), (0, 1), (1, 1), (1, .5), (0, .5)], [(.86, .5), (.86, 0)]],
    "A": [[(0, 0), (0, 1), (1, 1), (1, 0)], [(0, .5), (1, .5)]],
    "S": [[(1, 1), (0, 1), (0, .5), (1, .5), (1, 0), (0, 0)]],
    "I": [[(.5, 0), (.5, 1)]],
    "L": [[(0, 1), (0, 0), (1, 0)]],
    "X": [[(0, 0), (1, 1)], [(0, 1), (1, 0)]],
    "1": [[(.25, .8), (.62, 1), (.62, 0)]],
    "2": [[(0, 1), (1, 1), (1, .5), (0, .5), (0, 0), (1, 0)]],
    "4": [[(.78, 0), (.78, 1), (0, .32), (1, .32)]],
    "8": [[(0, 0), (0, 1), (1, 1), (1, 0), (0, 0)], [(0, .5), (1, .5)]],
}


def ink(shape, mat, plane=ON_FRONT):
    for part in getattr(shape, "geoms", [shape]):
        flat("print", part, 0.03, mat, plane)


def line(points, width):
    return LineString(points).buffer(width / 2, cap_style="flat", join_style="mitre")


def strokes(glyph, x, y, w, h, pen, mat):
    shape = None
    for path in GLYPHS[glyph]:
        s = line([(x + pen / 2 + a * (w - pen), y + pen / 2 + b * (h - pen)) for a, b in path], pen)
        shape = s if shape is None else shape.union(s)
    ink(shape, mat)


def word(text, x, y, w, gap, h, pen, mat):
    for c in text:
        narrow = pen * 1.6 if c == "I" else w
        strokes(c, x, y, narrow, h, pen, mat)
        x += narrow + gap


def small(text, cx, mat):
    w, gap, h = 1.42, 0.3, 1.5
    word(text, cx - (len(text) * w + (len(text) - 1) * gap) / 2, LEGEND_Y - h / 2, w, gap, h, 0.27, mat)


def emblem(place, mat, plane=ON_FRONT):
    """Our own mark, in the place and size of the maker's: a held (stepped) wave in a frame."""
    x0, y0, x1, y1 = place
    k = (x1 - x0) / 8.2
    pen = 0.62 * k
    ink(box(x0, y0, x1, y1).difference(box(x0 + pen, y0 + pen, x1 - pen, y1 - pen)), mat, plane)
    wave = [(1.4, 2.6), (2.5, 2.6), (2.5, 3.9), (4.1, 3.9), (4.1, 1.3), (5.7, 1.3), (5.7, 2.6), (6.8, 2.6)]
    ink(line([(x0 + a * k, y0 + b * (y1 - y0) / 5.2) for a, b in wave], pen), mat, plane)


def printing(mat):
    emblem(EMBLEM, mat)
    word("YGGDRASIL", *WORDMARK, 4.05, 1.32, 2.5, 0.36, mat)

    # Lamp legends
    x, y = LAMPS["lim"], LEGEND_Y
    ink(line([(x - 1.15, y + 0.75), (x + 1.15, y + 0.75)], 0.36), mat)
    ink(line([(x, y + 0.6), (x, y - 0.9)], 0.24), mat)
    x = LAMPS["singular"]
    ink(line([(x - 0.72, y + 0.9), (x - 1.05, y - 0.9)], 0.3), mat)
    ink(line([(x + 0.72, y + 0.9), (x + 1.05, y - 0.9)], 0.3), mat)
    for dy in (0.42, -0.36):
        ink(Point(x, y + dy).buffer(0.2), mat)
    for name in ("44", "x1", "48", "x2", "x4", "x8"):
        small(name.upper(), LAMPS[name], mat)

    # Inputs: USB, optical, coaxial, BNC, AES
    x = LAMPS["in1"]
    ink(line([(x - 1.4, y - .5), (x + 1.4, y - .5), (x + 1.4, y + .5), (x - 1.4, y + .5), (x - 1.4, y - .6)], 0.24), mat)
    x = LAMPS["in2"]
    ink(line([(x - .9, y - .8), (x + .9, y - .8), (x + .9, y + .8), (x - .9, y + .8), (x - .9, y - .95)], 0.32), mat)
    x = LAMPS["in3"]
    ink(Point(x, y).buffer(1.05).difference(Point(x, y).buffer(0.62)), mat)
    x = LAMPS["in4"]
    ring4 = Point(x, y).buffer(1.0).union(line([(x - 1.45, y), (x + 1.45, y)], 0.5)).difference(Point(x, y).buffer(0.58))
    ink(ring4, mat)
    x = LAMPS["in5"]
    for dx, dy in ((-0.8, 0.5), (0.8, 0.5), (0, -0.45)):
        ink(Point(x + dx, y + dy).buffer(0.27), mat)

    x = LAMPS["nos"]
    ink(line([(x - 1.1, y - .75), (x + 1.1, y - .75)], 0.42), mat)
    ink(Polygon([(x - .85, y - .4), (x + .85, y - .4), (x, y + .95)]), mat)
    x = LAMPS["invert"]
    ink(line([(x - .8, y - .8), (x + .8, y + .8)], 0.46).union(line([(x - .8, y + .8), (x + .8, y - .8)], 0.46)), mat)


# ---------------------------------------------------------------- the unit
def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    black = material("black coating", (0.008, 0.008, 0.0083), 0.46, 0.0, grain=(2.1, 0.095, 0.9), coat=True)
    edge = material("sheet edge", (0.0030, 0.0030, 0.0032), 0.5)
    bar = material("lamp bar", (0.115, 0.116, 0.121), 0.6, 0.0, grain=(3.2, 0.06, 0.4), emit=(0.075, 0.075, 0.078))
    white = material("grey print", (0.10, 0.104, 0.115), 0.8, emit=(0.080, 0.083, 0.092))
    aluminium = material("turned aluminium", (0.90, 0.905, 0.91), 0.36, 1.0, spun=True)
    rubber = material("rubber foot", (0.020, 0.020, 0.020), 0.45)
    side = material("side panel", (0.0500, 0.0490, 0.0460), 0.5, 0.0, grain=(3.0, 0.05, 0.4))
    topink = material("top print", (0.0085, 0.0095, 0.0120), 0.42)
    cut = material("cut-out edge", (0.020, 0.020, 0.021), 0.45)
    dark = material("inside", (0.0005, 0.0005, 0.0005), 1.0)
    # A little of their own light, more of it in the mirror image, so that the table shows them as in the photograph
    for m, mirrored in ((white, 3.2), (bar, 1.2)):
        nodes, links = m.node_tree.nodes, m.node_tree.links
        path, gain = nodes.new("ShaderNodeLightPath"), nodes.new("ShaderNodeMath")
        gain.operation = "MULTIPLY_ADD"
        gain.inputs[1].default_value, gain.inputs[2].default_value = mirrored, 1.0
        links.new(path.outputs["Is Glossy Ray"], gain.inputs[0])
        links.new(gain.outputs[0], nodes["Principled BSDF"].inputs["Emission Strength"])
    for m, level in ((dark, 0.0), (edge, 0.1), (white, 0.1), (bar, 0.25)):
        m.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = level

    # Cut-outs: each slot runs into its button hole
    holes = []
    for (a, b), cx in zip(SLOTS, (LEFT, RIGHT)):
        slot = LineString([(a if a == cx else a + SLOT_H / 2, ROW), (b if b == cx else b - SLOT_H / 2, ROW)]).buffer(SLOT_H / 2, 24)
        hole = slot.union(Point(cx, ROW).buffer(SMALL_HOLE, 32))
        holes.append(hole.buffer(0.5).buffer(-0.5))
    holes.append(Point(CENTRE, ROW).buffer(BIG_HOLE, 48))

    # Front: flat up to the bend, then a quarter circle and the top
    r = 1.6
    corners = [(r + r * math.cos(t), r + r * math.sin(t)) for t in np.linspace(math.pi, 1.5 * math.pi, 9)]
    corners += [(W - r + r * math.cos(t), r + r * math.sin(t)) for t in np.linspace(1.5 * math.pi, 2 * math.pi, 9)]
    front = Polygon(corners + [(W, H - BEND), (0, H - BEND)])
    chamfer = 0.28
    for hole in holes:
        front = front.difference(hole.buffer(chamfer))
    flat("front", front, 0.0, black)
    for hole in holes:
        # shapely runs exterior rings clockwise or not: make them anticlockwise, so the offset points outwards
        coords = ring(hole) if hole.exterior.is_ccw else ring(hole)[::-1]
        wall("cut", coords, [(chamfer, 0.0), (0.08, -0.08), (0.0, -chamfer), (0.0, -SHEET)], cut)
    steps, verts, faces = 48, [], []
    for i in range(steps + 1):
        a = math.pi / 2 * i / steps
        y, z = H - BEND + BEND * math.sin(a), -BEND + BEND * math.cos(a)
        verts += [loc(0, y, z), loc(W, y, z)]
    for i in range(steps + 1):
        if i < steps:
            faces.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    mesh("bend", verts, faces, black, True)

    # Top, with its ventilation holes
    vents = [Point(x + 5.7 * i, depth + VENT_STEP * j).buffer(1.45, 8)
             for x in VENT_X for depth in VENT_DEPTH for i in range(3) for j in range(12)]
    top = Polygon([(0, BEND), (W, BEND), (W, D), (0, D)], [ring(v) for v in vents])
    flat("top", top, 0.0, black, ON_TOP)
    for v in vents:
        coords = ring(v) if v.exterior.is_ccw else ring(v)[::-1]
        wall("vent", coords, [(0, 0), (0, -SHEET)], dark).matrix_world = ON_TOP
    flat("under the vents", box(200, 60, 330, 280), -12, dark, ON_TOP)
    emblem(TOP_EMBLEM, topink, ON_TOP)

    # Right side: the cut edge of the folded sheet, a dark gap, and the side panel
    def outline(inset, bottom, rear):
        r = BEND - inset
        arc = [(inset + r - r * math.cos(t), H - inset - r + r * math.sin(t)) for t in np.linspace(0, math.pi / 2, 24)]
        return Polygon([(inset, bottom)] + arc + [(rear, H - inset), (rear, bottom)])
    fold = outline(0, 0, D).difference(outline(SHEET, -1, D + 1))
    flat("sheet edge", fold, -0.02, edge, ON_SIDE)
    flat("sheet core", outline(0.8, 0.5, D - 0.5).difference(outline(1.35, -1, D + 1)), 0.0, cut, ON_SIDE)
    flat("behind the gap", outline(SHEET - 0.1, 0.3, D - 0.3), -0.5, dark, ON_SIDE)
    panel = outline(SHEET + 1.3, 0.2, D - 1.2).buffer(-1.8).buffer(1.8, 12)
    flat("side panel", panel, -0.45, side, ON_SIDE)
    mesh("bottom", [(1, 0.4, -1), (W - 1, 0.4, -1), (W - 1, 0.4, -D), (1, 0.4, -D)], [(0, 1, 2, 3)], dark)

    # Behind the cut-outs
    back = [loc(1, 1, -9), loc(W - 1, 1, -9), loc(W - 1, H - BEND, -9), loc(1, H - BEND, -9)]
    mesh("inside", back, [(0, 1, 2, 3)], dark)
    lamps = {}
    for (a, b), names in zip(SLOTS, (("lim", "singular", "44", "x1", "48", "x2", "x4", "x8"),
                                     ("in1", "in2", "in3", "in4", "in5", "nos", "invert"))):
        lo, hi, half = (a if a == LEFT else a - 5), (b if b == RIGHT else b + 5), SLOT_H / 2 - 0.1
        strip = Polygon([(lo, ROW - half), (hi, ROW - half), (hi, ROW + half), (lo, ROW + half)])
        strip = strip.difference(Point(LEFT if a == LEFT else RIGHT, ROW).buffer(SMALL_CAP + 0.45, 48))
        for n in names:
            strip = strip.difference(Point(LAMPS[n], ROW).buffer(1.13, 16))
        if a == LEFT:
            strip = strip.difference(Point(SENSOR, ROW).buffer(2.65, 24))
        flat("lamp bar", strip, LAMP_Z, bar)
        for n in names:
            glass = material("lamp " + n, (0.050, 0.047, 0.045), 0.6, emit=(1.0, 0.975, 0.87))
            lathe("lamp " + n, [(0, LAMP_Z - 0.25), (0.95, LAMP_Z - 0.3), (1.13, LAMP_Z - 0.5), (1.13, LAMP_Z - 3)], LAMPS[n], ROW,
                  glass, 40)
            lamps[n] = glass
    # Remote-control sensor: a dark well with a small lens inside
    circle = [(SENSOR + 2.65 * math.cos(t), ROW + 2.65 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 64, endpoint=False)]
    wall("sensor well", circle, [(0, LAMP_Z), (0, LAMP_Z - 4)], edge)
    lens = material("sensor lens", (0.004, 0.004, 0.005), 0.12)
    lathe("sensor", [(0, LAMP_Z - 1.2), (1.2, LAMP_Z - 1.6), (1.9, LAMP_Z - 2.8), (1.95, LAMP_Z - 4)], SENSOR, ROW, lens, 48)

    # Buttons
    caps = {}
    for name, x, radius in (("left", LEFT, SMALL_CAP), ("centre", CENTRE, BIG_CAP), ("right", RIGHT, SMALL_CAP)):
        caps[name] = lathe(name + " button", [(0, -1.0), (radius * 0.5, -1.0), (radius - 0.3, -1.0), (radius - 0.06, -1.1), (radius, -1.35),
                                              (radius, -8.5)], x, ROW, aluminium)

    printing(white)

    for x, depth in FEET:
        verts, n = [], 48
        for y, radius in ((0.4, 6.8), (-1.2, 6.8), (-1.4, 5.6), (-FLOOR, 5.2)):
            verts += [loc(x + radius * math.cos(2 * math.pi * i / n), y, -depth + radius * math.sin(2 * math.pi * i / n)) for i in range(n)]
        mesh("foot", verts, [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for k in range(3) for i in range(n)],
             rubber, True)

    # Black glass: only a mirror image, dimmed
    glass = bpy.data.materials.new("black glass")
    glass.use_nodes = True
    nodes, links = glass.node_tree.nodes, glass.node_tree.links
    nodes.clear()
    mirror = nodes.new("ShaderNodeBsdfGlossy")
    mirror.inputs["Color"].default_value = (*MIRROR, 1)
    mirror.inputs["Roughness"].default_value = 0.0
    links.new(mirror.outputs[0], nodes.new("ShaderNodeOutputMaterial").inputs["Surface"])
    mesh("table", [(-3000, -FLOOR, 3000), (3000, -FLOOR, 3000), (3000, -FLOOR, -3000), (-3000, -FLOOR, -3000)], [(0, 1, 2, 3)], glass)
    return lamps, caps


# ---------------------------------------------------------------- light, camera, render
def light(name, centre, size, target, strength, colour=(1, 1, 1)):
    data = bpy.data.lights.new(name, "AREA")
    data.shape, data.size, data.size_y = "RECTANGLE", size[0], size[1]
    data.energy, data.color = strength, colour
    ob = bpy.data.objects.new(name, data)
    bpy.context.collection.objects.link(ob)
    ob.location = centre
    ob.rotation_euler = (Vector(target) - Vector(centre)).to_track_quat("-Z", "Y").to_euler()
    ob.visible_camera = False
    ob.visible_glossy = True
    return ob


def camera():
    flip = np.diag([1.0, -1.0, -1.0])
    turn = np.array(Matrix.Rotation(np.linalg.norm(ROTATION), 3, Vector(ROTATION)))
    r, t = flip @ turn @ flip, flip @ np.array(SHIFT)
    data = bpy.data.cameras.new("camera")
    data.sensor_fit, data.sensor_width, data.clip_end = "HORIZONTAL", 36, 9000
    data.lens = 36 * FOCAL / PHOTO[0]
    data.shift_x = (PHOTO[0] / 2 - CENTRE_PX[0]) / PHOTO[0]
    data.shift_y = (CENTRE_PX[1] - PHOTO[1] / 2) / PHOTO[0]
    ob = add(bpy.data.objects.new("camera", data), None)
    pose = np.eye(4)
    pose[:3, :3], pose[:3, 3] = r.T, -r.T @ t
    ob.matrix_world = Matrix(pose.tolist())
    bpy.context.scene.camera = ob


def pixels(x, y, z=0.0):
    """Where a point of the unit is in the photograph, from 0 to 1 across and down."""
    turn = np.array(Matrix.Rotation(np.linalg.norm(ROTATION), 3, Vector(ROTATION)))
    c = turn @ np.array([x, -y, -z]) + np.array(SHIFT)
    return (CENTRE_PX[0] + FOCAL * c[0] / c[2]) / PHOTO[0], (CENTRE_PX[1] + FOCAL * c[1] / c[2]) / PHOTO[1]


def softbox(azimuth, elevation):
    """Place of a studio light: degrees right of the front and above the table, 1.6 m from the unit."""
    a, e = math.radians(azimuth), math.radians(elevation)
    return (W / 2 + 1600 * math.cos(e) * math.sin(a), H / 2 + 1600 * math.sin(e), -D / 2 + 1600 * math.cos(e) * math.cos(a))


def studio(width, samples, lights):
    sc = bpy.context.scene
    for azimuth, elevation, size, colour in lights:
        strength = max(colour)
        light("softbox %d %d" % (azimuth, elevation), softbox(azimuth, elevation), (size, size), (W / 2, H / 2, -D / 2), strength,
              [c / strength for c in colour])
    # The table mirrors the unit, not the studio
    unit = bpy.data.collections.new("lit by the softboxes")
    for ob in bpy.data.objects:
        if ob.type in ("MESH", "CURVE") and ob.name != "table":
            unit.objects.link(ob)
    for ob in bpy.data.objects:
        if ob.type == "LIGHT":
            ob.light_linking.receiver_collection = unit
    sc.world = bpy.data.worlds.new("world")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0.0
    camera()

    r = sc.render
    r.engine = "CYCLES"
    r.resolution_x = width
    r.resolution_y = 2 * round(width * PHOTO[1] / PHOTO[0] / 2)
    r.image_settings.file_format = "PNG"
    r.image_settings.color_mode = "RGB"
    sc.view_settings.view_transform = "Standard"
    sc.view_settings.gamma = 1 / CONTRAST
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 6
    sc.cycles.seed = 1
    return sc


LIGHTS = [(-20, 0, 600, (25.28e6,) * 3), (5, 10, 600, (2.90e6,) * 3), (70, 8, 600, (28.39e6,) * 3), (-21, 28, 300, (17.91e6,) * 3), (130, 10, 600, (2.08e6,) * 3), (205, 14, 400, (0.042e6, 0.039e6, 0.038e6)), (215, 25, 400, (0.021e6, 0.020e6, 0.019e6)), (205, 50, 600, (1.102e6, 1.039e6, 1.003e6))]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--width", type=int, default=2880)
    ap.add_argument("--samples", type=int, default=160)
    ap.add_argument("--blend")
    ap.add_argument("--only-off", action="store_true", help="skip the lit and pressed pictures")
    args = ap.parse_args()

    lamps, caps = build()
    sc = studio(args.width, args.samples, LIGHTS)
    os.makedirs(args.out, exist_ok=True)
    if args.blend:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(args.blend))

    def render(name):
        sc.render.filepath = os.path.join(os.path.abspath(args.out), name)
        bpy.ops.render.render(write_still=True)

    render("panel_off.png")
    if args.only_off:
        return

    # Only the buttons, the lamps and their reflections change in the other two pictures.
    rw, rh = sc.render.resolution_x, sc.render.resolution_y

    def bounds(points):
        p = np.array([pixels(*q) for q in points]) * (rw, rh)
        return (*p.min(0), *p.max(0))

    mirrored = -2 * FLOOR - ROW
    ax, ay, bx, by = bounds([(x, y, 0) for x in (LEFT - 14, RIGHT + 14) for y in (ROW + 14, mirrored - 14)])
    ax, ay, bx, by = math.floor(ax), math.floor(ay), math.ceil(bx), math.ceil(by)
    scale = float(rw * (pixels(CENTRE + 5, ROW)[0] - pixels(CENTRE - 5, ROW)[0]) / 10)
    sc.render.use_border = True
    sc.render.border_min_x, sc.render.border_max_x = ax / rw, bx / rw
    sc.render.border_min_y, sc.render.border_max_y = 1 - by / rh, 1 - ay / rh
    sc.render.use_crop_to_border = True
    for glass in lamps.values():
        glass.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 0.95
    render("panel_on.png")
    for glass in lamps.values():
        glass.node_tree.nodes["Principled BSDF"].inputs["Emission Strength"].default_value = 0.0
    for cap in caps.values():
        cap.location.z -= 1.3
    render("panel_down.png")

    from PIL import Image, ImageFilter
    path = os.path.join(args.out, "panel_on.png")
    lit = Image.open(path).convert("RGB")
    strip = lit.size
    # Lens glow around each lit lamp, as an eye or a camera sees it
    left, top = ax, ay
    unlit = Image.open(os.path.join(args.out, "panel_off.png")).convert("RGB").crop((left, top, left + strip[0], top + strip[1]))
    extra = np.clip(np.asarray(lit, float) - np.asarray(unlit, float) - 12, 0, 255).astype(np.uint8)
    glow = np.asarray(Image.fromarray(extra).filter(ImageFilter.GaussianBlur(0.7 * scale)), float)
    Image.fromarray(np.clip(np.asarray(lit, float) + 0.8 * glow, 0, 255).astype(np.uint8)).save(path)
    layout = {"width": rw, "height": rh, "strip": [ax, ay, *strip], "lamps": {}, "symbols": {}, "buttons": {}}

    def place(points):
        x0, y0, x1, y1 = bounds(points)
        return [round(x0, 1), round(y0, 1), round(x1 - x0, 1), round(y1 - y0, 1)]

    # Each part has two places: itself and its reflection
    half = PITCH / 2
    for n, x in LAMPS.items():
        layout["lamps"][n] = [place([(x + dx, y + dy, LAMP_Z) for dx in (-half, half) for dy in (-half, half)]) for y in (ROW, mirrored)]
        layout["symbols"][n] = place([(x + dx, LEGEND_Y + dy, 0) for dx in (-half, half) for dy in (-2, 2)])
    for n, x, radius in (("left", LEFT, SMALL_HOLE), ("centre", CENTRE, BIG_HOLE), ("right", RIGHT, SMALL_HOLE)):
        layout["buttons"][n] = [place([(x + radius * math.cos(t), y + radius * math.sin(t), 0) for t in np.linspace(0, 2 * math.pi, 73)])
                                for y in (ROW, mirrored)]
    with open(os.path.join(args.out, "layout.json"), "w") as f:
        json.dump(layout, f, indent=1)


if __name__ == "__main__":
    main()
