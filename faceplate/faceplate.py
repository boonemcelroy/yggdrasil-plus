"""Builds and renders the plugin's front panel in Blender.

    pip install bpy numpy pillow shapely
    python3 faceplate/faceplate.py --out assets [--width 3600] [--samples 128] [--blend faceplate/panel.blend]

Everything is modelled in millimetres. The positions were measured on the
maker's product photograph of the black unit, after solving the camera from
the 16 x 13 inch case and the three round buttons and flattening the front.
x runs right from the case's left edge, y runs up from its bottom edge and z
runs towards the viewer, with the front surface at 0.

Writes panel_off.png, panel_on.png (every lamp lit), panel_down.png (every
button pressed) and layout.json, which gives each part's place in pixels.
"""
import argparse
import json
import math
import os

import bpy
import numpy as np
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector
from shapely.geometry import LineString, Point

W, H = 406.4, 71.0          # case: 16 inches wide
BEND = 11.0                 # radius of the folded top edge
SHEET = 2.0
FRAME = (-6.0, -15.0, W + 6.0, H + 4.0)   # what the picture shows

ROW = 28.4                  # height of the buttons, slots and lamps
SLOT_H = 8.2
SMALL_HOLE, BIG_HOLE = 8.2, 11.1
SMALL_CAP, BIG_CAP = 6.35, 9.65
LEFT, CENTRE, RIGHT = 154.6, 266.1, 355.6
SLOTS = ((LEFT, 245.3), (287.3, RIGHT))
LAMP_Z = -4.6               # the lamp bar sits behind the front
PITCH = 6.35                # lamps are on a quarter-inch grid
LAMPS = {"lim": 166.3, "singular": 166.3 + PITCH,
         "44": 207.7, "x1": 207.7 + PITCH, "48": 207.7 + 2 * PITCH, "x2": 207.7 + 3 * PITCH, "x4": 207.7 + 4 * PITCH,
         "x8": 207.7 + 5 * PITCH,
         "in1": 291.0, "in2": 291.0 + PITCH, "in3": 291.0 + 2 * PITCH, "in4": 291.0 + 3 * PITCH, "in5": 291.0 + 4 * PITCH,
         "nos": 335.8, "invert": 335.8 + PITCH}
SENSOR = 190.6
LEGEND_Y = 40.4


# ---------------------------------------------------------------- materials
def material(name, colour, rough=0.5, metal=0.0, emit=None, grain=None, spun=False):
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
    if spun:                                # lathe-turned face
        tangent = nodes.new("ShaderNodeTangent")
        tangent.direction_type, tangent.axis = "RADIAL", "Z"
        b.inputs["Anisotropic"].default_value = 0.18
        links.new(tangent.outputs["Tangent"], b.inputs["Tangent"])
    return m


# ---------------------------------------------------------------- geometry
def loc(x, y, z=0.0):
    return (x - W / 2, y - H / 2, z)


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


def flat(name, polygon, z, mat):
    """A flat face with holes, from a shapely polygon."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions, cu.fill_mode = "2D", "BOTH"
    for coords in [polygon.exterior.coords] + [i.coords for i in polygon.interiors]:
        sp = cu.splines.new("POLY")
        sp.points.add(len(coords) - 2)
        for p, (x, y) in zip(sp.points, coords[:-1]):
            p.co = (x - W / 2, y - H / 2, 0, 1)
        sp.use_cyclic_u = True
    ob = add(bpy.data.objects.new(name, cu), mat)
    ob.location.z = z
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


def ink(shape, mat):
    for part in getattr(shape, "geoms", [shape]):
        flat("print", part, 0.03, mat)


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


def printing(mat):
    # Emblem: our own, in the place and size of the maker's mark. A held (stepped) wave in a frame.
    x0, y0, x1, y1 = 21.8, 29.0, 30.0, 34.2
    pen = 0.62
    ink(line([(x0 + pen / 2, y0 + pen / 2), (x1 - pen / 2, y0 + pen / 2), (x1 - pen / 2, y1 - pen / 2),
              (x0 + pen / 2, y1 - pen / 2), (x0 + pen / 2, y0 + pen / 2 - pen / 2)], pen), mat)
    ink(line([(23.2, 31.6), (24.3, 31.6), (24.3, 32.9), (25.9, 32.9), (25.9, 30.3), (27.5, 30.3), (27.5, 31.6), (28.6, 31.6)],
             pen), mat)

    word("YGGDRASIL", 35.3, 30.3, 4.05, 1.32, 2.5, 0.36, mat)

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
    from shapely.geometry import Polygon
    ink(Polygon([(x - .85, y - .4), (x + .85, y - .4), (x, y + .95)]), mat)
    x = LAMPS["invert"]
    ink(line([(x - .8, y - .8), (x + .8, y + .8)], 0.46).union(line([(x - .8, y + .8), (x + .8, y - .8)], 0.46)), mat)


# ---------------------------------------------------------------- the unit
def build():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    black = material("black coating", (0.0135, 0.0135, 0.0142), 0.44, 0.0, grain=(3.0, 0.12, 0.6))
    edge = material("sheet edge", (0.018, 0.018, 0.019), 0.5)
    bar = material("lamp bar", (0.27, 0.271, 0.283), 0.5, 0.2, grain=(3.2, 0.06, 0.4))
    white = material("grey print", (0.235, 0.243, 0.27), 0.6)
    aluminium = material("turned aluminium", (0.90, 0.905, 0.91), 0.36, 1.0, spun=True)
    rubber = material("rubber foot", (0.010, 0.010, 0.010), 0.6)
    dark = material("inside", (0.0015, 0.0015, 0.0015), 1.0)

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
    from shapely.geometry import Polygon
    front = Polygon(corners + [(W, H - BEND), (0, H - BEND)])
    chamfer = 0.28
    for hole in holes:
        front = front.difference(hole.buffer(chamfer))
    flat("front", front, 0.0, black)
    for hole in holes:
        # shapely runs exterior rings clockwise or not: make them anticlockwise, so the offset points outwards
        coords = ring(hole) if hole.exterior.is_ccw else ring(hole)[::-1]
        wall("cut", coords, [(chamfer, 0.0), (0.08, -0.08), (0.0, -chamfer), (0.0, -SHEET)], edge)
    steps, verts, faces = 48, [], []
    for i in range(steps + 1):
        a = math.pi / 2 * i / steps
        y, z = H - BEND + BEND * math.sin(a), -BEND + BEND * math.cos(a)
        verts += [loc(0, y, z), loc(W, y, z)]
    verts += [loc(0, H, -330), loc(W, H, -330)]
    for i in range(steps + 1):
        faces.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    mesh("bend", verts, faces, black, True)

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
            glass = material("lamp " + n, (0.055, 0.052, 0.054), 0.3, emit=(1.0, 0.975, 0.87))
            lathe("lamp " + n, [(0, LAMP_Z - 0.25), (0.8, LAMP_Z - 0.4), (1.13, LAMP_Z - 0.7), (1.13, LAMP_Z - 3)], LAMPS[n], ROW,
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

    for x in (29.0, W - 29.0):
        verts, n = [], 48
        for y, radius in ((0.0, 5.4), (-6.4, 5.4), (-7.4, 5.0)):
            verts += [loc(x + radius * math.cos(2 * math.pi * i / n), y, -26 + radius * math.sin(2 * math.pi * i / n)) for i in range(n)]
        mesh("foot", verts, [(k * n + i, k * n + (i + 1) % n, (k + 1) * n + (i + 1) % n, (k + 1) * n + i) for k in (0, 1) for i in range(n)],
             rubber, True)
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
    return ob


def studio(width, samples):
    sc = bpy.context.scene
    # A long soft box above and in front draws the highlight along the bend; a
    # large dim one near the camera shows the texture and the aluminium.
    light("above", (-60, 420, 960), (900, 190), (0, 30, 0), 9.8e6, (1.0, 0.99, 0.97))
    light("front", (-70, 10, 1250), (1100, 560), (0, 0, 0), 1.0e6, (0.99, 0.99, 1.0))
    sc.world = bpy.data.worlds.new("world")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[1].default_value = 0.0

    x0, y0, x1, y1 = FRAME
    distance = 3000.0
    cam = bpy.data.cameras.new("camera")
    cam.sensor_width, cam.clip_end = 36, 6000
    cam.lens = 36 * distance / (x1 - x0)
    ob = add(bpy.data.objects.new("camera", cam), None)
    centre = loc((x0 + x1) / 2, (y0 + y1) / 2)
    ob.location = (centre[0], centre[1], distance)
    sc.camera = ob

    r = sc.render
    r.engine = "CYCLES"
    r.resolution_x = width
    r.resolution_y = 2 * round(width * (y1 - y0) / (x1 - x0) / 2)
    r.image_settings.file_format = "PNG"
    r.image_settings.color_mode = "RGB"
    sc.view_settings.view_transform = "Standard"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.cycles.max_bounces = 5
    sc.cycles.seed = 1
    return sc


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--width", type=int, default=3600)
    ap.add_argument("--samples", type=int, default=128)
    ap.add_argument("--blend")
    ap.add_argument("--only-off", action="store_true", help="skip the lit and pressed pictures")
    args = ap.parse_args()

    lamps, caps = build()
    sc = studio(args.width, args.samples)
    os.makedirs(args.out, exist_ok=True)
    if args.blend:
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(args.blend))

    def render(name):
        sc.render.filepath = os.path.join(os.path.abspath(args.out), name)
        bpy.ops.render.render(write_still=True)

    render("panel_off.png")
    if args.only_off:
        return

    # Only the row of buttons and lamps changes in the other two pictures.
    rw, rh = sc.render.resolution_x, sc.render.resolution_y

    def pixels(x, y):
        p = world_to_camera_view(sc, sc.camera, Vector(loc(x, y)))
        return p.x * rw, (1 - p.y) * rh

    scale = rw / (FRAME[2] - FRAME[0])
    sc.render.use_border = True
    ax, ay = pixels(LEFT - 14, ROW + 14)
    bx, by = pixels(RIGHT + 14, ROW - 14)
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
    left, top = round(ax), round(ay)
    unlit = Image.open(os.path.join(args.out, "panel_off.png")).convert("RGB").crop((left, top, left + strip[0], top + strip[1]))
    extra = np.clip(np.asarray(lit, float) - np.asarray(unlit, float) - 12, 0, 255).astype(np.uint8)
    glow = np.asarray(Image.fromarray(extra).filter(ImageFilter.GaussianBlur(0.85 * scale)), float)
    Image.fromarray(np.clip(np.asarray(lit, float) + 0.8 * glow, 0, 255).astype(np.uint8)).save(path)
    layout = {"width": rw, "height": rh, "strip": [round(ax), round(ay), *strip], "lamps": {}, "buttons": {}}
    half = PITCH / 2
    for n, x in LAMPS.items():
        cx, cy = pixels(x, ROW)
        layout["lamps"][n] = [round(cx - half * scale), round(cy - half * scale), round(2 * half * scale), round(2 * half * scale)]
    for n, x, radius in (("left", LEFT, SMALL_HOLE), ("centre", CENTRE, BIG_HOLE), ("right", RIGHT, SMALL_HOLE)):
        cx, cy = pixels(x, ROW)
        layout["buttons"][n] = [round(cx, 1), round(cy, 1), round(radius * scale, 1)]
    with open(os.path.join(args.out, "layout.json"), "w") as f:
        json.dump(layout, f, indent=1)


main()
