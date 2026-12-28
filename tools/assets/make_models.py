"""Generates the built-in control models: assets/controls/<type>/model.glb.

Any glTF 2.0 binary with the same node names can replace them, e.g. one exported from Blender.
make_models.py [wheel handlebar ...]: only these functions.
Metres, +Y up, -Z away from the pilot. Every mesh node becomes a part that the control can move.
"""
import json
import math
import pathlib
import re
import struct
import sys

import numpy as np

OUT = pathlib.Path(__file__).resolve().parents[2] / "assets" / "controls"
SIDES = 40
BODY, RUBBER, METAL = (0.055, 0.06, 0.07), (0.022, 0.023, 0.026), (0.33, 0.35, 0.38)
RED = (0.62, 0.04, 0.02)
LIGHT = (0.8, 0.8, 0.8)  # luminous in the hologram style: the lighter the grey, the more it shines


def loft(rings, power=2.0, axis="y", cut=None, around=SIDES):
    """Closed surface through rings (along, half_a, half_b, offset_a, offset_b). power 2: ellipse, 8: rounded box.
    cut: instead a box with its corners cut off, by this share of the shorter side."""
    pts = []
    for along, ha, hb, oa, ob in rings:
        if cut is not None:
            c = cut * min(ha, hb)
            outline = [(ha, hb - c), (ha - c, hb), (c - ha, hb), (-ha, hb - c), (-ha, c - hb), (c - ha, -hb), (ha - c, -hb), (ha, c - hb)]
        else:
            outline = []
            for k in range(around):
                c, s = math.cos(2 * math.pi * k / around), math.sin(2 * math.pi * k / around)
                r = (abs(c) ** power + abs(s) ** power) ** (-1 / power)
                outline.append((ha * r * c, hb * r * s))
        pts += [(x + oa, along, z + ob) for x, z in outline]
    n, sides = len(rings), len(pts) // len(rings)
    first, last = rings[0], rings[-1]
    pts += [(first[3], first[0], first[4]), (last[3], last[0], last[4])]
    tri = []
    for k in range(sides):
        e = (k + 1) % sides
        for i in range(0, (n - 1) * sides, sides):
            tri += [(i + k, i + k + sides, i + e), (i + e, i + k + sides, i + e + sides)]
        tri += [(n * sides, k, e), (n * sides + 1, (n - 1) * sides + e, (n - 1) * sides + k)]
    p = np.array(pts)
    if axis == "x":
        p = p[:, [1, 0, 2]] * (1, -1, 1)
    elif axis == "z":
        p = p[:, [0, 2, 1]] * (1, -1, 1)
    return p, np.array(tri)


def slab(bottom, top, a, b, x=0, z=0, cut=0.0):
    return loft([(bottom, a, b, x, z), (top, a, b, x, z)], cut=cut)


def shaded(p, tri, crease=40):
    """Splits vertices at sharp edges and returns positions, normals, indices."""
    face = np.cross(p[tri[:, 1]] - p[tri[:, 0]], p[tri[:, 2]] - p[tri[:, 0]])
    area = np.linalg.norm(face, axis=1)
    keep = area > 1e-14
    tri, face, area = tri[keep], face[keep], area[keep]
    unit = face / area[:, None]
    users = [[] for _ in p]
    for f, t in enumerate(tri):
        for v in t:
            users[v].append(f)
    limit = math.cos(math.radians(crease))
    pos, nrm, idx, seen = [], [], [], {}
    for f, t in enumerate(tri):
        for v in t:
            near = [g for g in users[v] if unit[g] @ unit[f] >= limit]
            normal = face[near].sum(0)
            normal = normal / np.linalg.norm(normal)
            key = (v, *np.round(normal, 3))
            if key not in seen:
                seen[key] = len(pos)
                pos.append(p[v])
                nrm.append(normal)
            idx.append(seen[key])
    return np.array(pos, "f4"), np.array(nrm, "f4"), np.array(idx, "u4")


def read_control(type_name):
    text = (OUT / type_name / "control.json").read_text(encoding="utf-8")
    return json.loads(re.sub(r"//.*", "", text))


def rotate_x(mesh, degrees, about):
    p, tri = mesh
    a = math.radians(degrees)
    m = np.array([[1, 0, 0], [0, math.cos(a), -math.sin(a)], [0, math.sin(a), math.cos(a)]])
    return (p - about) @ m.T + about, tri


def knob(center, radius, height, tilt=0, power=2.0):
    x, y, z = center
    e = min(radius, height) * 0.3
    mesh = loft([(y, radius, radius, x, z), (y + height - e, radius, radius, x, z), (y + height, radius - e, radius - e, x, z)], power)
    return rotate_x(mesh, tilt, np.array(center))


def write(type_name, nodes, normals=None, folder=OUT):
    """nodes: {node name: [(mesh, colour)]}. normals(node, points, theirs): other ones, for a surface that goes on in the next node."""
    blob, views, accessors, materials, meshes = b"", [], [], [], []

    def accessor(a, kind, component, target):
        nonlocal blob
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes, "target": target})
        blob += a.tobytes()
        accessors.append({"bufferView": len(views) - 1, "componentType": component, "count": len(a), "type": kind})
        if kind == "VEC3":
            accessors[-1].update(min=a.min(0).tolist(), max=a.max(0).tolist())
        return len(accessors) - 1

    for name, parts in nodes.items():
        primitives = []
        for mesh, colour in parts:
            pos, nrm, idx = shaded(*mesh)
            if normals:
                nrm = normals(name, pos, nrm).astype(nrm.dtype)
            materials.append({"pbrMetallicRoughness": {"baseColorFactor": [*colour, 1.0], "metallicFactor": 0.0}})
            primitives.append({"attributes": {"POSITION": accessor(pos, "VEC3", 5126, 34962),
                                              "NORMAL": accessor(nrm, "VEC3", 5126, 34962)},
                               "indices": accessor(idx, "SCALAR", 5125, 34963), "material": len(materials) - 1})
        meshes.append({"primitives": primitives})
    doc = {"asset": {"version": "2.0", "generator": "AnyCockpit make_models.py"}, "scene": 0,
           "scenes": [{"nodes": list(range(len(nodes)))}],
           "nodes": [{"name": n, "mesh": i} for i, n in enumerate(nodes)],
           "meshes": meshes, "materials": materials, "accessors": accessors, "bufferViews": views,
           "buffers": [{"byteLength": len(blob)}]}
    text = json.dumps(doc, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    folder = folder / type_name
    folder.mkdir(parents=True, exist_ok=True)
    (folder / "model.glb").write_bytes(
        struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob)) + struct.pack("<I4s", len(text), b"JSON") + text +
        struct.pack("<I4s", len(blob), b"BIN\0") + blob)
    print(type_name, len(blob) // 1024, "KB")


# The heads: the upper part of every controller, for the right hand; the left one is its mirror image. All are in one space, that of the
# Quest 3 controller: handle along +Z, the palm where held_buttons.cpp has it. assets/heads/<id>/head.json has what moves; here is the look.
# The places are in the coordinates of the face (x, height over it, down it), measured on the models that come with SteamVR relative to the
# palm; those of PS VR2 Sense are estimated from its icon in SteamVR, no model of it is there.
HEAD_OUT = OUT.parent / "heads"


def face_of(degrees, roll=0, sx=1):
    a, c = math.radians(degrees), math.radians(roll * sx)
    slope = np.array([[1, 0, 0], [0, math.cos(a), math.sin(a)], [0, -math.sin(a), math.cos(a)]])
    return slope @ np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])


FACE = face_of(35.4)  # of the Quest 3


def on_face(mesh, face=FACE):
    """From face coordinates (x, height over the face, down the face) to the controller's."""
    p, tri = mesh
    return p @ face.T, tri


def stroke(x1, z1, x2, z2, y, width=.0005):
    """A flat line of a letter."""
    a = math.atan2(x2 - x1, z2 - z1)
    p, tri = slab(y, y + .0003, width, math.hypot(x2 - x1, z2 - z1) / 2 + width)
    m = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
    return p @ m.T + ((x1 + x2) / 2, 0, (z1 + z2) / 2), tri


ROUND = [(math.cos(a), math.sin(a)) for a in np.arange(13) * math.pi / 6]
LETTERS = {"A": [(-1, 1, 0, -1), (0, -1, 1, 1), (-.5, .3, .5, .3)],
           "B": [(-.7, -1, -.7, 1), (-.7, -1, .5, -1), (.5, -1, .7, -.5), (.7, -.5, .4, 0), (-.7, 0, .4, 0), (.4, 0, .8, .5),
                 (.8, .5, .5, 1), (.5, 1, -.7, 1)],
           "X": [(-.8, -1, .8, 1), (.8, -1, -.8, 1)],
           "Y": [(-.8, -1, 0, 0), (.8, -1, 0, 0), (0, 0, 0, 1)],
           "cross": [(-.9, -.9, .9, .9), (.9, -.9, -.9, .9)], "circle": [(*p, *q) for p, q in zip(ROUND, ROUND[1:])],
           "square": [(-.85, -.85, .85, -.85), (.85, -.85, .85, .85), (.85, .85, -.85, .85), (-.85, .85, -.85, -.85)],
           "triangle": [(0, -1.05, 1, .7), (1, .7, -1, .7), (-1, .7, 0, -1.05)]}

# face: height of the surface. shell: middle and half size of the face, and how much its corners are cut (0: an oval). stick: where it is and
# how large. lower, upper: letters of the left and the right hand, then the place, then the radius. trigger: how far it is from that of the Quest 3.
HEADS = {
    "quest": {"face": -.0285, "shell": (-.0075, .040, .0335, .0335, .5), "stick": (.0052, .032, 1), "trigger": (0, 0, 0),
              "lower": ("X", "A", -.0062, .0491, .0052), "upper": ("Y", "B", -.0164, .0359, .0052)},
    "pico": {"face": -.0110, "shell": (.0045, .044, .0350, .0350, 0), "stick": (.0143, .0392, .9), "trigger": (.0220, -.0030, -.0060),
             "lower": ("X", "A", .0054, .0582, .0055), "upper": ("Y", "B", -.0032, .0459, .0055)},
    "index": {"face": -.0200, "shell": (-.0010, .033, .0320, .0330, .7), "stick": (.0152, .0260, 1.05), "trigger": (.0090, -.0010, -.0060),
              "lower": ("A", "A", -.0180, .0419, .0047), "upper": ("B", "B", -.0196, .0291, .0047), "pad": (-.0022, .0335, .0080, .0140)},
    "frame": {"face": -.0135, "shell": (-.0165, .039, .0365, .0365, .35), "stick": (-.0288, .0475, 1.2), "trigger": (.0027, -.0010, -.0080),
              "lower": ("", "A", -.0007, .0465, .0047), "upper": ("", "B", .0072, .0368, .0047), "more": (("X", -.0104, .0386), ("Y", -.0025, .0289)), "dpad": (-.0016, .0377, .0125)},
    "psvr2": {"face": -.0285, "shell": (-.0045, .040, .0330, .0340, 0), "stick": (.0060, .033, 1), "trigger": (.0040, 0, 0),
              "lower": ("square", "cross", -.0070, .0480, .0050), "upper": ("triangle", "circle", -.0125, .0368, .0050)}}


def read_head(name):
    return json.loads((HEAD_OUT / name / "head.json").read_text(encoding="utf-8"))


def head(sx, name="quest"):
    """The upper part of the controller for one hand, sx = 1 right, -1 left."""
    look, about = HEADS[name], read_head(name)
    face, top = face_of(about["face_deg"], about.get("face_roll_deg", 0), sx), look["face"]
    put = lambda mesh: on_face(mesh, face)

    def cap(letter, x, z, radius, colour=METAL, ink=LIGHT):
        size, high = radius * .46, top + .0025
        return [(put(knob((x * sx, top - .0005, z), radius, .0030)), colour)] + [
            (put(stroke(x * sx + a * size, z + b * size, x * sx + c * size, z + d * size, high)), ink) for a, b, c, d in LETTERS[letter]]

    cx, cz, a, b, cut = look["shell"]
    c = cx * sx
    ring = lambda y, by, dz=0, shift=1: (y, a - by, b - by, c * shift, cz + dz)  # of the shell, narrower by so much
    form = {"cut": cut} if cut else {"power": 2.3}
    x, z, size = look["stick"][0] * sx, look["stick"][1], look["stick"][2]
    under, slim = -.0550, max(0, top + .0285) * .9  # all are as deep, so that the necks that hold them meet them; a high one is slimmer below, or it would hide its trigger
    shell = [(put(loft([(under, .017, .017, c * .6, cz + .010), (top - .0155, a - .0045 - slim, b - .0035 - slim, c, cz + .003 + slim * .6), ring(top - .0065, 0), ring(top - .0015, .0015), ring(top, .0040)], **form)), BODY),
             (put(loft([(top - .0005, .0100 * size, .0100 * size, x, z), (top + .0007, .0095 * size, .0095 * size, x, z)])), RUBBER)]
    side = loft([(-.0195, .0085, .0040, 0, .0878), (-.0150, .0105, .0055, 0, .0878)], axis="x", cut=.6)
    shell.append(((side[0] * (sx, 1, 1), side[1]), METAL))
    if "pad" in look:  # to be stroked with the thumb; it has no meaning here
        px, pz, pa, pb = look["pad"]
        shell += [(put(loft([(top - .0005, pa + k, pb + k, px * sx, pz), (top + h, pa + k, pb + k, px * sx, pz)], power=3)), ink) for k, h, ink in ((.0008, .0014, LIGHT), (0, .0018, RUBBER))]
    # A thin light around the face; it brightens while the thumb is on its rest.
    outer, inner = [put(loft([ring(y, by), ring(y + .0008, by)], **form)) for y, by in ((top - .0001, .0045), (top + .0001, .0057))]
    move = np.array(look["trigger"]) * (sx, 1, 1)
    trigger = loft([(-.0410, .0095, .0040, -.0127 * sx, .0580), (-.0360, .0125, .0085, -.0127 * sx, .0545),
                    (-.0280, .0140, .0130, -.0127 * sx, .0490), (-.0160, .0140, .0140, -.0127 * sx, .0470)], cut=.6)
    disc = lambda *rings: put(loft([(top + h, r * size, r * size, x, z) for h, r in rings]))
    ministick = [(disc((-.0005, .0035), (.0070, .0035)), METAL), (disc((.0060, .0075), (.0080, .0088), (.0100, .0080)), METAL),
                 (disc((.0099, .0066), (.0104, .0066)), LIGHT), (disc((.0099, .0052), (.0106, .0052)), METAL)]
    parts = {"handle": shell, "rest": [(outer, LIGHT), (inner, BODY)], "trigger": [((trigger[0] + move, trigger[1]), RED)], "ministick": ministick}
    if "dpad" in look and sx < 0:  # its lower arm is the lower button, the rest of it the upper one
        px, pz, long = look["dpad"]
        arm, wide = (long - .0040) / 2, .0038
        parts["lower"], parts["upper"] = [], []
        for part, dx, dz in (("lower", 0, 1), ("upper", 0, -1), ("upper", 1, 0), ("upper", -1, 0)):
            at = (px * sx + dx * (.0040 + arm), pz + dz * (.0040 + arm))
            parts[part] += [(put(slab(top - .0005, top + .0025, *((arm, wide) if dx else (wide, arm)), *at, cut=.4)), METAL),
                            (put(slab(top + .0024, top + .0029, *((.0018, .0006) if dx else (.0006, .0018)), *at)), LIGHT)]
        parts["upper"].append((put(slab(top - .0005, top + .0022, .0040, .0040, px * sx, pz)), METAL))
    else:
        for part in ("lower", "upper"):
            left, right, *at = look[part]
            parts[part] = cap(right if sx > 0 else left, *at)
        for letter, *at in look.get("more", ()):  # buttons that have no meaning here
            shell += cap(letter, *at, look["lower"][4], BODY, METAL)
    return parts


def heads():
    for name in HEADS:
        write(name, {f"{part}_{side}": meshes for side, sx in (("right", 1), ("left", -1)) for part, meshes in head(sx, name).items()}, folder=HEAD_OUT)


def grip():
    """What the fingers close around, in the controller's space. Rings (z, half x, half y, x, -y)."""
    rings = [(.064, .0120, .0140, 0, .004), (.078, .0160, .0200, 0, .002), (.092, .0150, .0190, 0, .002), (.112, .0150, .0185, 0, .002),
             (.132, .0160, .0190, 0, .002), (.144, .0180, .0205, 0, .002), (.150, .0180, .0205, 0, .002), (.155, .0120, .0140, 0, .002)]
    parts = [(loft(rings, axis="z", cut=.62), BODY), (loft([(.1395, .0184, .0210, 0, .002), (.1410, .0184, .0210, 0, .002)], axis="z", cut=.62), LIGHT)]
    for x in (-.0156, .0156):  # light strips along the grip
        parts.append((loft([(.104, .0008, .0014, x, 0), (.130, .0008, .0014, x, 0)], axis="z"), LIGHT))
    return parts


def seated(parts, at, sx=0):
    """Parts from the controller's space to where "head" in control.json says, for one hand: sx = 1 right, -1 left."""
    zero, palm, out = np.zeros(3), np.array([0, .003, .097]), []  # as in held_buttons.cpp
    there = rotate_x((palm[None], None), at["tilt_deg"], zero)[0][0] + at["position"] + (sx * at.get("apart", 0), 0, 0)
    for (p, tri), colour in parts:
        mesh = rotate_x(rotate_z((p - palm, tri), sx * at.get("roll_deg", 0)), at["tilt_deg"], zero)
        p, tri = rotate_y(mesh, sx * at.get("yaw_deg", 0))
        out.append(((p + there, tri), colour))
    return out


def all_heads(at):
    """Every head where it stands on a control. They are not written with it; it must have room for them."""
    return {f"{name}_{part}_{side}": seated(parts, at, sx) for name in HEADS for side, sx in (("right", 1), ("left", -1)) for part, parts in head(sx, name).items()}


def set_up(nodes, control, lean):
    """Whole nodes from the space of a wheel or a bar to that of the control, and whether they and the heads stay inside its bounds."""
    own, nodes = nodes, {**nodes, **all_heads(control["head"])}
    nodes = {name: [((lambda m: (m[0] + control["center"], m[1]))(rotate_x(mesh, lean, np.zeros(3))), colour) for mesh, colour in parts] for name, parts in nodes.items()}
    reach = max(np.linalg.norm(m[0] - control["bounds"]["center"], axis=1).max() for parts in nodes.values() for m, _ in parts)
    print(f"  reaches {reach:.3f} of {control['bounds']['radius']} m")
    assert reach < control["bounds"]["radius"]
    return {name: nodes[name] for name in own}


def with_head(type_name, base, handle, more=None):
    """Puts the grip where control.json says, leaves room for the head and writes the model. more: other nodes, which stay inside the base."""
    control = read_control(type_name)
    at = control["head"]

    rolled = "roll_deg" in at  # then the whole handle is another one for each hand: `handle` is that for the right
    nodes = {"base": base} if rolled else {"base": base, "handle": handle + seated(grip(), at)}
    nodes.update(more or {})
    if rolled:
        for side, sx in (("right", 1), ("left", -1)):
            nodes[f"handle_{side}"] = (handle if sx > 0 else mirrored(handle)) + seated(grip(), at, sx)
    write(type_name, nodes)
    # The model must stay inside its bounds in every position.
    center, moving = np.array(control["bounds"]["center"]), np.concatenate([m[0] for n, parts in {**nodes, **all_heads(at)}.items() if not n.startswith("base") for m, _ in parts])
    if "travel" in control:
        places = [moving, moving + control["travel"]]
    elif "swing_deg" in control:
        places = [rotate_x((moving - control["pivot"], None), a, np.zeros(3))[0] + control["pivot"] for a in np.linspace(0, 45, 10)]  # the most that can be set
    else:
        pivot, r = np.array(control["pivot"]), math.radians(control["range_deg"])
        up = moving - pivot  # the farthest a point gets on a tilt in any direction, whatever the twist
        out, y = np.hypot(up[:, 0], up[:, 2]), up[:, 1]
        angles = np.arctan2(out, y)
        far = np.minimum(angles + r * math.sqrt(2), math.pi)
        length = np.linalg.norm(up, axis=1)
        places = [np.stack([length * np.sin(a), length * np.cos(a), 0 * a], 1) + pivot for a in (far, np.maximum(angles - r * math.sqrt(2), 0))]
    reach = max(np.linalg.norm(p - center, axis=1).max() for p in places)
    print(f"  reaches {reach:.3f} of {control['bounds']['radius']} m")
    assert reach < control["bounds"]["radius"]


def stick():
    # Layers with gaps between them instead of one block.
    base = [(slab(0, .003, .074, .074, cut=.5), BODY),
            (loft([(.008, .070, .070, 0, 0), (.022, .070, .070, 0, 0), (.032, .056, .056, 0, 0)], cut=.5), BODY),
            (loft([(.0325, .043, .043, 0, 0), (.034, .043, .043, 0, 0)]), LIGHT),
            (loft([(.0325, .040, .040, 0, 0), (.0350, .040, .040, 0, 0)]), RUBBER),
            (slab(.0325, .0345, .0018, .006, 0, .050), LIGHT)]  # straight ahead
    handle = [(loft([(y, r, r, 0, z), (y + .002, r, r, 0, z)]), METAL) for y, r, z in ((.045, .029, .001), (.054, .025, .004), (.063, .022, .008), (.072, .020, .011))]
    handle.append((loft([(.036, .008, .008, 0, 0), (.060, .008, .008, 0, .006), (.092, .008, .008, 0, .013)]), LIGHT))
    # Turns with the handle, so that yaw can be seen against the mark on the base.
    handle.append((slab(.0385, .0415, .0030, .011, 0, .033), LIGHT))
    with_head("stick_basic", base, handle)


def stick_center():
    """Stands on the floor between the knees, as in a fighter."""
    base = [(slab(0, .003, .092, .092, cut=.4), BODY),
            (loft([(.007, .086, .086, 0, 0), (.018, .086, .086, 0, 0), (.026, .072, .072, 0, 0)], cut=.4), BODY),
            (loft([(.0265, .060, .060, 0, 0), (.028, .060, .060, 0, 0)]), LIGHT),
            (loft([(.0265, .057, .057, 0, 0), (.029, .057, .057, 0, 0)]), RUBBER),
            (slab(.0265, .0285, .0020, .007, 0, .065), LIGHT)]  # straight ahead
    # A gaiter, then a long shaft that bends round the seat and comes back under the hand.
    handle = [(loft([(y, r, r, 0, 0), (y + .004, r, r, 0, 0)]), RUBBER if i % 2 else METAL)
              for i, (y, r) in enumerate(((.036, .046), (.047, .041), (.058, .035), (.069, .030), (.080, .025)))]
    bend = [(.034, .0130, 0), (.095, .0130, -.004), (.150, .0125, -.013), (.210, .0120, -.017), (.270, .0115, -.012), (.325, .0110, .001), (.378, .0110, .012)]
    handle.append((loft([(y, r, r, 0, z) for y, r, z in bend], power=2.5), METAL))
    handle.append((loft([(y, .0016, .0010, 0, z + r + .0003) for y, r, z in bend[1:-1]]), LIGHT))  # on the pilot's side
    for y, z in ((.105, -.0055), (.330, .0022)):
        handle.append((loft([(y, .0165, .0165, 0, z), (y + .010, .0165, .0165, 0, z)], cut=.5), BODY))
    # Turns with the handle, so that yaw can be seen against the mark on the base.
    handle.append((slab(.0315, .0345, .0032, .014, 0, .047), LIGHT))
    with_head("stick_center", base, handle)


def mirrored(parts):
    return [((mesh[0] * (-1, 1, 1), mesh[1][:, ::-1]), colour) for mesh, colour in parts]


def throttle_base():
    base = [(slab(0, .003, .054, .137, cut=.45), BODY),
            (loft([(.008, .050, .133, 0, 0), (.034, .050, .133, 0, 0), (.044, .038, .121, 0, 0)], cut=.45), BODY),
            (slab(.0442, .0450, .0075, .100, cut=.9), RUBBER)]
    for x in (-.0095, .0095):  # rails
        base.append((slab(.0442, .0456, .0008, .098, x, 0), LIGHT))
    return base


def mode_base():
    """Wider than that of a throttle, with room for names on both sides of the slot, and a frame around them."""
    base = [(slab(0, .003, .064, .137, cut=.4), BODY),
            (loft([(.008, .060, .133, 0, 0), (.036, .060, .133, 0, 0), (.044, .050, .121, 0, 0)], cut=.4), BODY),
            (slab(.0442, .0450, .0075, .100, cut=.9), RUBBER)]
    for x in (-.0465, .0465):
        base.append((slab(.0430, .0480, .0022, .096, x, 0, cut=.6), METAL))
        base.append((slab(.0478, .0484, .0008, .090, x, 0), LIGHT))
    for z in (-.110, .110):
        base.append((slab(.0430, .0500, .030, .0040, 0, z, cut=.6), METAL))
    return base


def throttle():
    arm = [(loft([(.042, .005, .013, 0, .08), (.060, .005, .012, 0, .084), (.082, .007, .010, 0, .096)], cut=.6), METAL)]
    with_head("throttle_basic", throttle_base(), arm)
    with_head("mode_lever", mode_base(), arm)


def throttle_flat():
    """The hand lies on top. The arm comes from behind to the end of the grip and leaves room for the fingers."""
    way = [(.042, .0055, .0120, 0, .080), (.056, .0060, .0115, .002, .084), (.070, .0070, .0110, .009, .094), (.084, .0085, .0110, .018, .104), (.096, .0095, .0115, .025, .111),
           (.104, .0090, .0110, .028, .113)]
    arm = [(loft(way, cut=.6), METAL)]
    with_head("throttle_flat", throttle_base(), arm)
    with_head("mode_lever_flat", mode_base(), arm)


def throttle_twin():
    """Two levers side by side under one handle, which goes to the chosen one or stands on both, and the switch that chooses."""
    control = read_control("throttle_twin")
    side, (_, _, z) = control["gap"] / 2, control["foot"]
    middle, (_, y, near), step = z + control["travel"][2] / 2, control["selector"]["center"], control["selector"]["step"]
    base = [(slab(0, .003, .064, .1635, cut=.4), BODY),
            (loft([(.008, .060, .1595, 0, 0), (.036, .060, .1595, 0, 0), (.044, .050, .1480, 0, 0)], cut=.4), BODY),
            (slab(.0438, .0446, step + .010, .0045, 0, near, cut=.9), RUBBER)]
    more = {"base_selector": [(loft([(.0446, .0095, .0085, 0, near), (.0500, .0095, .0085, 0, near), (.0530, .0075, .0065, 0, near)], cut=.5), METAL),
                              (slab(.0528, .0536, .0009, .0055, 0, near), LIGHT)]}
    for n, x in enumerate((-side, side), 1):
        base.append((slab(.0442, .0450, .0065, .094, x, middle, cut=.9), RUBBER))
        for edge in (-.0085, .0085):
            base.append((slab(.0442, .0456, .0007, .092, x + edge, middle), LIGHT))
        more[f"base_lever_{n}"] = [(loft([(.042, .0045, .0130, x, z), (.060, .0045, .0120, x, z - .003), (.082, .0050, .0100, x, z - .010)], cut=.6), METAL),
                                   (loft([(.080, .0120, .0150, x, z - .012), (.089, .0135, .0170, x, z - .012), (.092, .0115, .0150, x, z - .012)], cut=.5), BODY),
                                   (slab(.0918, .0924, .0085, .0010, x, z - .012), LIGHT)]
    saddle = [(loft([(.0925, .0110, .0160, 0, z - .013), (.1040, .0090, .0140, 0, z - .015)], cut=.5), METAL)]
    with_head("throttle_twin", base, saddle, more)


def collective():
    """Lies beside the seat with its axis behind the hand; drawn at the bottom of its travel."""
    control = read_control("collective_basic")
    at, (_, y, z) = control["head"], control["pivot"]

    def placed(mesh):  # from the space of the controller, whose handle points straight at the axis
        p, tri = rotate_x(mesh, at["tilt_deg"], np.zeros(3))
        return p + at["position"], tri

    base = [(slab(0, .003, .060, .092, z=z - .02, cut=.4), BODY),
            (loft([(.007, .052, .080, 0, z - .02), (.020, .052, .080, 0, z - .02), (.028, .040, .066, 0, z - .02)], cut=.4), BODY),
            (loft([(x, .0008, .060, -.0285, z - .02) for x in (-.034, -.032)], axis="x"), LIGHT),
            (loft([(x, .0008, .060, -.0285, z - .02) for x in (.032, .034)], axis="x"), LIGHT)]
    for x in (-.030, .030):  # the cheeks that hold the axis
        base.append((loft([(x - .005, .030, .026, -y + .012, z), (x + .005, .030, .026, -y + .012, z)], axis="x", cut=.6), BODY))
        base.append((loft([(x - .0062, .011, .011, -y, z), (x + .0062, .011, .011, -y, z)], axis="x"), METAL))
    long = .497  # from the head to the axis
    tube = [(placed(loft([(.150, .0135, .0135, 0, .002), (.300, .0135, .0135, 0, .002), (long, .0150, .0150, 0, .002)], axis="z")), METAL),
            (placed(loft([(long - .020, .0200, .0190, 0, 0), (long + .020, .0200, .0190, 0, 0)], axis="z", cut=.5)), BODY)]
    for a in (.175, .330):
        tube.append((placed(loft([(a, .0175, .0175, 0, .002), (a + .012, .0175, .0175, 0, .002)], axis="z", cut=.5)), BODY))
    tube.append((placed(loft([(.200, .0016, .0008, 0, -.0118), (.318, .0016, .0008, 0, -.0118)], axis="z")), LIGHT))
    with_head("collective_basic", base, tube)


def handbrake():
    """Comes out of a boot between the seats; drawn when it is down."""
    control = read_control("handbrake_basic")
    at, (_, y, z) = control["head"], control["pivot"]
    long = math.hypot(at["position"][1] - y, z - at["position"][2])

    def placed(mesh):  # from the space of the controller, whose handle points straight at the axis
        p, tri = rotate_x(mesh, at["tilt_deg"], np.zeros(3))
        return p + at["position"], tri

    base = [(slab(0, .003, .044, .115, z=.075, cut=.4), BODY),
            (loft([(.007, .036, .062, 0, .118), (.016, .036, .062, 0, .118), (.050, .024, .036, 0, .138), (.064, .019, .022, 0, .146)], cut=.5), BODY),
            (loft([(.016, .0368, .0628, 0, .118), (.0175, .0362, .0612, 0, .1185)], cut=.5), LIGHT)]
    for x in (-.026, .026):
        base.append((loft([(x - .001, .0008, .040, -.0035, .005), (x + .001, .0008, .040, -.0035, .005)], axis="x"), LIGHT))
    lever = [(placed(loft([(.150, .0115, .0115, 0, .002), (long, .0125, .0125, 0, 0)], axis="z")), METAL),
             (placed(loft([(.158, .0160, .0160, 0, .002), (.172, .0160, .0160, 0, .002)], axis="z", cut=.5)), BODY)]
    with_head("handbrake_basic", base, lever)


def torus(radius, tube_r, tube_z, sides=16, steps=72):
    """A ring in the XY plane round +Z. Smooth: glowing edges would break up into dashes on it."""
    a = np.arange(steps) * 2 * math.pi / steps
    b = (np.arange(sides) + .5) * 2 * math.pi / sides
    p = np.array([[(radius + tube_r * math.cos(v)) * math.cos(u), (radius + tube_r * math.cos(v)) * math.sin(u), tube_z * math.sin(v)] for u in a for v in b])
    tri = []
    for i in range(steps):
        for k in range(sides):
            q = [i * sides + k, (i + 1) % steps * sides + k, (i + 1) % steps * sides + (k + 1) % sides, i * sides + (k + 1) % sides]
            tri += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    return p, np.array(tri)


def rotate_z(mesh, degrees):
    p, tri = mesh
    a = math.radians(degrees)
    return p @ np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]]).T, tri


def pipe(points, r, sides=12):
    """A round tube through the points, thick as r says: one number or one for each."""
    points = np.array(points, float)
    r = np.broadcast_to(r, len(points))
    way = np.diff(points, axis=0)
    way /= np.linalg.norm(way, axis=1)[:, None]
    along = np.vstack([way[:1], way[:-1] + way[1:], way[-1:]])
    along /= np.linalg.norm(along, axis=1)[:, None]
    u = np.cross(along[0], (0, 1, 0) if abs(along[0][1]) < .9 else (1, 0, 0))
    rings = []
    for at, d, size in zip(points, along, r):
        u = u - d * (u @ d)
        u /= np.linalg.norm(u)
        v = np.cross(d, u)
        rings += [at + size * (math.cos(a) * u + math.sin(a) * v) for a in np.arange(sides) * 2 * math.pi / sides]
    n = len(points)
    tri = []
    for i in range(n - 1):
        for k in range(sides):
            q = [i * sides + k, i * sides + (k + 1) % sides, (i + 1) * sides + (k + 1) % sides, (i + 1) * sides + k]
            tri += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    for k in range(sides):
        tri += [(n * sides, (k + 1) % sides, k), (n * sides + 1, (n - 1) * sides + k, (n - 1) * sides + (k + 1) % sides)]
    return np.array(rings + [points[0], points[-1]]), np.array(tri)


def curve(points, steps=6):
    """More points between these, so that a tube through them has no corners."""
    q = np.array([2 * np.array(points[0], float) - points[1], *points, 2 * np.array(points[-1], float) - points[-2]], float)
    t = np.arange(steps)[:, None] / steps
    parts = [.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(q, q[1:], q[2:], q[3:])]
    return np.vstack([*parts, q[-2:-1]])


def spots(control, sx, points):
    """Points of the controller where its head stands on the wheel or the bar."""
    return seated([((np.array(points, float), None), None)], control["head"], sx)[0][0][0]


RIM_PIECES = 72


def wheel():
    """The rim is in pieces: where a hand is, the head of the controller takes the place of some of them, see wheel.cpp."""
    control = read_control("wheel_basic")
    rim = control["rim"]
    hub = -.030  # the hub lies deeper than the rim

    def on_rim(degrees, r=rim):
        return r * math.cos(math.radians(degrees)), r * math.sin(math.radians(degrees)), 0

    def arc(first, last, tube_r, tube_z, z=0, steps=3, sides=16):
        a = np.radians(np.linspace(first, last, steps + 1))
        b = (np.arange(sides) + .5) * 2 * math.pi / sides
        p = np.array([[(rim + tube_r * math.cos(v)) * math.cos(u), (rim + tube_r * math.cos(v)) * math.sin(u), z + tube_z * math.sin(v)] for u in a for v in b])
        tri = []
        for i in range(steps):
            for k in range(sides):
                q = [i * sides + k, (i + 1) * sides + k, (i + 1) * sides + (k + 1) % sides, i * sides + (k + 1) % sides]
                tri += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
        return p, np.array(tri)

    def sleeve(first, last, tube_r, tube_z):  # with closed ends
        p, tri = arc(first, last, tube_r, tube_z)
        n, sides = len(p), 16
        ends = np.array([on_rim(first), on_rim(last)])
        caps = [t for k in range(sides) for t in ((n, (k + 1) % sides, k), (n + 1, n - sides + k, n - sides + (k + 1) % sides))]
        return np.vstack([p, ends]), np.vstack([tri, caps])

    step = 360 / RIM_PIECES
    pieces = {}
    for k in range(RIM_PIECES):
        a = k * step
        pieces[f"rim_{k:02}"] = [(arc(a - step / 2, a + step / 2, .0130, .0145, steps=1), BODY), (arc(a - step / 2, a + step / 2, .0011, .0011, .0143, steps=1, sides=12), LIGHT)]
    # Straight ahead can be seen by the light at the top.
    p, tri = loft([(-.007, .0145, .0165, 0, 0), (.007, .0145, .0165, 0, 0)], axis="x", cut=.55)
    pieces[f"rim_{RIM_PIECES // 4:02}"].append(((p + (0, rim, 0), tri), LIGHT))
    parts = []
    for degrees in (0, 180, 270):  # spokes, from the hub up to the rim
        spoke = loft([(.040, .017, .0035, 0, hub), (.095, .013, .0035, 0, hub + .008), (rim - .010, .010, .0035, 0, -.004)], cut=.6)
        parts.append((rotate_z(spoke, degrees - 90), METAL))
        light = loft([(.055, .0016, .0008, 0, hub + .0062), (.090, .0016, .0008, 0, hub + .0112)], cut=.5)
        parts.append((rotate_z(light, degrees - 90), LIGHT))
    parts += [(loft([(hub - .012, .046, .046, 0, 0), (hub + .008, .046, .046, 0, 0), (hub + .014, .036, .036, 0, 0)], axis="z", cut=.5), BODY),
              (loft([(hub + .0142, .024, .024, 0, 0), (hub + .0150, .024, .024, 0, 0)], axis="z", cut=.5), LIGHT),
              (loft([(hub + .0142, .021, .021, 0, 0), (hub + .0156, .021, .021, 0, 0)], axis="z", cut=.5), BODY)]
    # The rim ends in a sleeve on either side of the head, and a neck goes round behind it from one to the other.
    under = spots(control, 1, [on_face(((-.006, -.048, .048), None))[0], on_face(((-.006, -.0455, .022), None))[0], (-.009, -.0275, .009)])
    neck = [(sleeve(4, 8.6, .0158, .0172), BODY), (sleeve(33.5, 39.5, .0158, .0172), BODY), (sleeve(37.6, 38.6, .0164, .0178), LIGHT),
            (pipe(curve([*under, on_rim(35.5), on_rim(39)]), .0115), BODY)]

    def round_rim(name, points, theirs):
        if not name.startswith("rim_"):
            return theirs
        q = rotate_x((points - control["center"], None), control["rake_deg"], np.zeros(3))[0]
        off = q - q * (1, 1, 0) * (rim / np.hypot(q[:, 0], q[:, 1]))[:, None]
        n = off / (.0130 ** 2, .0130 ** 2, .0145 ** 2)
        radial = np.hypot(off[:, 0], off[:, 1])
        on_it = np.abs((radial / .0130) ** 2 + (off[:, 2] / .0145) ** 2 - 1) < .01
        n = rotate_x((n / np.linalg.norm(n, axis=1)[:, None], None), -control["rake_deg"], np.zeros(3))[0]
        return np.where(on_it[:, None], n, theirs)

    write("wheel_basic", set_up({"base": column(), "wheel": parts, **pieces, "neck_right": neck, "neck_left": mirrored(neck)}, control, -control["rake_deg"]), round_rim)


def column():
    return [(loft([(-.150, .026, .026, 0, 0), (-.050, .032, .032, 0, 0)], axis="z", cut=.5), BODY),
            (loft([(-.0485, .036, .036, 0, 0), (-.0460, .036, .036, 0, 0)], axis="z", cut=.5), LIGHT)]


def wheel_formula():
    """A racing car: no rim, a grip for each hand on a box between them, paddles behind it for the gas and the brake."""
    control = read_control("wheel_formula")
    rim, (px, py, pz) = control["rim"], control["paddle_pivot"]

    def plate(z1, z2, a, b, y=0, x=0, cut=.3):
        return loft([(z1, a, b, x, -y), (z2, a, b, x, -y)], axis="z", cut=cut)

    parts = [(loft([(-.036, .070, .040, 0, 0), (-.026, .092, .058, 0, 0), (-.010, .096, .062, 0, 0), (-.004, .088, .054, 0, 0)], axis="z", cut=.45), BODY),
             (plate(-.0042, -.0030, .058, .031, -.002, cut=.2), LIGHT), (plate(-.0040, -.0022, .0555, .0285, -.002, cut=.2), RUBBER)]  # a dark screen
    for i in range(-4, 5):  # lights over it, the middle one marks straight ahead
        parts.append((plate(-.0042, -.0026, .0032, .0042 if i == 0 else .0022, .041, i * .012), LIGHT))
    behind = spots(control, 1, [on_face(((-.026, -.043, .046), None))[0]])[0]  # the upper one holds the head from below, the face stays free
    arms = [(loft([(x, h, d, -y, z) for x, h, d, y, z in way], axis="x", cut=.5), METAL) for way in (
        ((.080, .015, .0070, behind[1], -.024), (.092, .013, .0065, behind[1], -.026), (behind[0], .010, .0060, behind[1], behind[2])),
        ((.080, .013, .0070, -.040, -.020), (.112, .010, .0065, -.047, -.012), (rim, .008, .0060, -.050, -.003)))]
    parts += arms + mirrored(arms) + seated(grip(), control["head"], 1) + seated(grip(), control["head"], -1)
    parts += [(loft([(-.046, .036, .036, 0, 0), (-.035, .036, .036, 0, 0)], axis="z", cut=.5), METAL)]  # the quick release
    paddle = [(loft([(px, .012, .0016, -py, pz), (px + .025, .016, .0016, -py, pz), (px + .056, .018, .0016, -py - .003, pz + .002)], axis="x", cut=.5), METAL),
              (loft([(px + .048, .013, .0004, -py - .003, pz + .0036), (px + .051, .013, .0004, -py - .003, pz + .0036)], axis="x"), LIGHT)]
    nodes = {"base": column(), "wheel": parts, "paddle_right": paddle, "paddle_left": mirrored(paddle)}
    write("wheel_formula", set_up(nodes, control, -control["rake_deg"]))


def rotate_y(mesh, degrees):
    p, tri = mesh
    a = math.radians(degrees)
    return p @ np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]]).T, tri


def handlebar_ends(control):
    """What both handlebars have at the hands, for the right one. The head of the controller sits at the inner end of the grip and rolls
    with it, so the bar goes round below it and carries the grip in a ring; the lever stands in front of the trigger."""
    center, sweep, drop, pivot = np.array(control["grip"]["center"]), control["sweep_deg"], control.get("drop_deg", 0), np.array(control["lever_pivot"])

    def on_grip(mesh):  # from the grip's own space: +X outwards, +Y up, +Z to the rider
        p, tri = rotate_y(rotate_z(mesh, -drop), -sweep)
        return p + center, tri

    def at(*points):
        return [tuple(p) for p in on_grip((np.array(points, float), None))[0]]

    def tube(x1, x2, r, cut=None):
        return loft([(x1, r, r, 0, 0), (x2, r, r, 0, 0)], axis="x", cut=cut)

    held = [(on_grip(tube(-.026, .058, .0160)), RUBBER), (on_grip(tube(.0540, .0560, .0172)), LIGHT)]
    for degrees in range(0, 360, 60):  # ribs; the light one on top shows how far the throttle is open
        mesh = loft([(-.018, .0009, .0016, -.0163, 0), (.050, .0009, .0016, -.0163, 0)], axis="x")
        held.append((on_grip(rotate_x(mesh, degrees, np.zeros(3))), METAL if degrees else LIGHT))
    ring = [(on_grip(tube(-.0300, -.0205, .0205)), BODY), (on_grip(tube(-.0215, -.0200, .0212)), LIGHT)]
    low = at((-.066, -.058, -.012), (-.036, -.056, -.004), (-.0255, -.046, 0), (-.0255, -.012, 0))
    local = rotate_z(rotate_y(((pivot - center)[None], None), sweep), drop)[0][0]
    perch = [(pipe(at((-.062, -.057, -.012), (local[0], -.040, local[2] * .75), local - (0, .006, 0)), .0062), METAL),
             (on_grip(slab(local[1] - .008, local[1] + .008, .0095, .0095, local[0], local[2], cut=.5)), METAL)]
    lever = [(loft([(x, .0045, w, 0, z) for x, w, z in ((-.004, .0085, 0), (.030, .0070, -.006), (.085, .0060, -.008), (.130, .0055, -.002), (.152, .0050, .006))],
                   axis="x", cut=.5), METAL),
             (loft([(x, .0048, .0010, 0, z) for x, z in ((.045, -.0067), (.110, -.0047))], axis="x"), LIGHT)]
    lever = [((lambda m: (m[0] + pivot, m[1]))(rotate_y(rotate_z(mesh, -drop), -sweep)), colour) for mesh, colour in lever]
    weight = (on_grip(tube(.0600, .0740, .0135, cut=.4)), METAL)  # at the end
    return low, held, lever, ring + perch + [weight]


def write_handlebar(type_name, control, base, bar, held, lever):
    nodes = {"base": base, "bar": bar + mirrored(held), "throttle": held, "brake_lever": lever, "clutch_lever": mirrored(lever)}
    write(type_name, set_up(nodes, control, control["rake_deg"]))


def handlebar():
    control = read_control("handlebar_basic")
    low, held, lever, ends = handlebar_ends(control)
    arm = [(pipe([(.020, -.002, -.004), (.075, .002, -.006), (.130, -.006, -.002), *low], .0095), METAL)] + ends
    top = [(slab(-.012, .010, .050, .026, cut=.6), BODY), (slab(.0102, .0112, .0020, .018, 0, 0), LIGHT)]  # straight ahead
    base = [(loft([(-.110, .020, .020, 0, 0), (-.036, .024, .024, 0, 0)], cut=.5), BODY),
            (loft([(-.034, .046, .030, 0, 0), (-.022, .046, .030, 0, 0)], cut=.6), BODY),
            (loft([(-.0215, .034, .022, 0, 0), (-.0200, .034, .022, 0, 0)], cut=.6), LIGHT),
            (slab(-.028, -.024, .0020, .010, 0, -.040), LIGHT)]
    write_handlebar("handlebar_basic", control, base, top + arm + mirrored(arm), held, lever)


def handlebar_sport():
    """Two short bars clamped to the tubes of the fork, low and swept back, with a small dash between them."""
    control = read_control("handlebar_sport")
    low, held, lever, ends = handlebar_ends(control)
    fork = .088
    arm = [(slab(-.060, .016, .0185, .0185, fork, -.030, cut=.5), METAL), (slab(.0162, .0172, .0120, .0120, fork, -.030, cut=.5), LIGHT),
           (slab(-.028, -.002, .0260, .0240, fork, -.030, cut=.5), BODY),  # the clamp
           (pipe([(fork + .010, -.018, -.028), (fork + .040, -.032, -.018), *low], .0098), METAL)] + ends
    top = [(loft([(.004, .070, .021, 0, -.024), (.012, .070, .021, 0, -.024)], cut=.6), BODY), (slab(-.004, .0050, .030, .036, 0, -.006, cut=.6), BODY),
           (slab(.0122, .0130, .0020, .016, 0, -.024), LIGHT)]  # straight ahead
    lean = lambda mesh: rotate_x(mesh, 38, np.array([0, .020, -.062]))
    dash = [(lean(slab(.012, .026, .066, .034, 0, -.075, cut=.4)), BODY), (lean(slab(.0262, .0272, .056, .0255, 0, -.075, cut=.3)), LIGHT),
            (lean(slab(.0262, .0280, .0540, .0235, 0, -.075, cut=.3)), RUBBER)]
    for i in range(-3, 4):
        dash.append((lean(slab(.0278, .0288, .0045, .0014, i * .0135, -.092)), LIGHT))
    base = [(loft([(-.110, .020, .020, 0, 0), (-.050, .026, .026, 0, 0)], cut=.5), BODY),
            (loft([(-.050, .062, .024, 0, -.016), (-.040, .062, .024, 0, -.016)], cut=.6), BODY),
            (loft([(-.0395, .050, .017, 0, -.016), (-.0380, .050, .017, 0, -.016)], cut=.6), LIGHT)]
    write_handlebar("handlebar_sport", control, base, top + dash + arm + mirrored(arm), held, lever)


def yoke():
    """A shaft out of a box, and on it a hub with a horn for each hand: they go out low and rise into the lower ends of the grips."""
    control = read_control("yoke_basic")
    end = spots(control, 1, [(0, 0, .149), (0, 0, .160)])  # of the right grip, and on past it
    horn = [(pipe(curve([(.030, -.020, -.040), (.075, -.050, -.036), (.118, -.0830, end[1][2] - .008), (end[1][0] - .006, end[1][1] - .006, end[1][2] - .001), end[0]]),
                  [.0135] * 18 + [.0125] * 6 + [.0120]), METAL)]
    stay = [(pipe(curve([(.040, .012, -.040), (.075, .006, -.038), (.098, -.022, -.034), (.112, -.075, -.024)]), .0075), METAL)]
    hub = [(loft([(-.066, .040, .036, 0, 0), (-.056, .056, .046, 0, 0), (-.030, .056, .046, 0, 0), (-.022, .048, .038, 0, 0)], axis="z", cut=.45), BODY),
           (loft([(-.0222, .030, .022, 0, 0), (-.0208, .030, .022, 0, 0)], axis="z", cut=.3), LIGHT), (loft([(-.0220, .028, .020, 0, 0), (-.0200, .028, .020, 0, 0)], axis="z", cut=.3), RUBBER),
           (slab(.0455, .0475, .0028, .012, 0, -.043, cut=.5), LIGHT),  # shows how far it is turned
           (loft([(-.330, .0150, .0150, 0, 0), (-.060, .0150, .0150, 0, 0)], axis="z"), METAL), (loft([(-.074, .024, .024, 0, 0), (-.064, .024, .024, 0, 0)], axis="z"), RUBBER)]
    base = [(loft([(-.345, .058, .046, 0, 0), (-.335, .066, .054, 0, 0), (-.165, .066, .054, 0, 0), (-.155, .058, .046, 0, 0)], axis="z", cut=.35), BODY),
            (loft([(-.1552, .031, .031, 0, 0), (-.1525, .029, .029, 0, 0)], axis="z"), LIGHT), (loft([(-.1550, .027, .027, 0, 0), (-.1505, .023, .023, 0, 0)], axis="z"), RUBBER),
            (loft([(-.166, .060, .075, 0, -.245), (-.156, .054, .069, 0, -.245), (-.150, .034, .052, 0, -.245), (-.050, .034, .052, 0, -.245)], cut=.35), METAL)]
    parts = hub + horn + stay + mirrored(horn + stay) + seated(grip(), control["head"], 1) + seated(grip(), control["head"], -1)
    write("yoke_basic", set_up({"base": base, "yoke": parts}, control, 0))


def shifter():
    control = read_control("shifter_basic")
    top, y, r = control["plate_height"], control["grip"]["center"][1], .023
    # The slots and the numbers of the gears are drawn on the plate, because they are a setting.
    base = [(slab(0, .003, .054, .054, cut=.35), BODY), (slab(.007, top, .048, .048, cut=.35), BODY)]
    ball = [(y + r * .92 * math.sin(a), r * math.cos(a), r * math.cos(a), 0, 0) for a in np.radians(np.linspace(-70, 62, 14))]
    crown = y + r * .92 * math.sin(math.radians(62))
    lever = [(loft([(top - .002, .0042, .0042, 0, 0), (y - .030, .0052, .0052, 0, 0)]), METAL),
             (loft([(y - .031, .0100, .0100, 0, 0), (y - .029, .0110, .0110, 0, 0), (y - .021, .0085, .0085, 0, 0)]), METAL),
             (loft(ball), BODY), (loft([(crown, .0100, .0100, 0, 0), (crown + .0008, .0100, .0100, 0, 0)]), LIGHT),
             (loft([(crown, .0085, .0085, 0, 0), (crown + .0012, .0085, .0085, 0, 0)]), BODY)]
    write("shifter_basic", {"base": base, "handle": lever})


def plate():
    """Carries a small control and its label."""
    return slab(.0045, .006, .021, .0275, 0, .008, cut=.35), BODY


def button():
    base = [plate(), (loft([(.0062, .0158, .0158, 0, 0), (.0075, .0158, .0158, 0, 0)]), METAL),
            (loft([(.0062, .0140, .0140, 0, 0), (.0080, .0140, .0140, 0, 0)]), RUBBER)]
    cap = [(loft([(.0185, .0130, .0130, 0, 0), (.0212, .0130, .0130, 0, 0), (.0220, .0120, .0120, 0, 0)]), RED),
           (loft([(.0085, .0035, .0035, 0, 0), (.0185, .0035, .0035, 0, 0)]), METAL)]
    write("button_round", {"base": base, "cap": cap})


def toggle():
    base = [plate(), (slab(.0062, .0075, .0065, .0145, cut=.6), METAL), (slab(.0062, .0080, .0048, .0128, cut=.6), RUBBER)]
    bat = [(loft([(.008, .0028, .0028, 0, 0), (.026, .0034, .0034, 0, 0)], cut=.6), METAL),
           (loft([(.027, .0052, .0052, 0, 0), (.037, .0060, .0060, 0, 0), (.039, .0045, .0045, 0, 0)], cut=.6), LIGHT)]
    # The lid is a shell that the lever fits into; on its hinge at the far side.
    lid = [(slab(.0425, .0445, .0125, .0215, 0, 0, cut=.3), RED), (slab(.0100, .0425, .0125, .0010, 0, .0205), RED),
           (slab(.0443, .0450, .0090, .0010, 0, .013), LIGHT)]
    for x in (-.0115, .0115):
        lid.append((slab(.0100, .0425, .0010, .0205, x, 0), RED))
    lid.append((loft([(-.0125, .0022, .0022, -.022, -.0205), (.0125, .0022, .0022, -.022, -.0205)], axis="x"), METAL))
    write("toggle", {"base": base, "bat": bat, "cover": lid})


def gear_lever():
    """A lever with a wheel at its end, as in every aircraft whose gear goes up."""
    y, z, top = .002, -.004, .068
    base = [(slab(.0045, .006, .0215, .0570, cut=.3), BODY), (slab(.0062, .0078, .0085, .0330, 0, z, cut=.6), METAL), (slab(.0062, .0084, .0045, .0300, 0, z, cut=.6), RUBBER)]
    lever = [(loft([(y + .002, .0032, .0045, 0, z), (top - .010, .0030, .0038, 0, z)], cut=.6), METAL),
             (loft([(-.0070, .0180, .0180, -top, z), (-.0055, .0200, .0200, -top, z), (.0055, .0200, .0200, -top, z), (.0070, .0180, .0180, -top, z)], axis="x"), RUBBER),
             (loft([(-.0078, .0105, .0105, -top, z), (.0078, .0105, .0105, -top, z)], axis="x"), METAL),
             (loft([(-.0084, .0040, .0040, -top, z), (.0084, .0040, .0040, -top, z)], axis="x"), LIGHT)]
    write("gear_lever", {"base": base, "bat": lever})


def pull_handle():
    """A loop for the whole hand, striped so that nobody takes it by accident."""
    y, z, wide = .036, -.003, .034
    base = [(slab(.0045, .006, .046, .0275, 0, .008, cut=.3), BODY), (slab(.0062, .0080, .0385, .0095, 0, z, cut=.6), METAL), (slab(.0062, .0086, .0355, .0065, 0, z, cut=.6), RUBBER)]
    bar = [(loft([(-wide, .0070, .0070, -y, z), (wide, .0070, .0070, -y, z)], axis="x", cut=.5), RED)]
    bands = []
    for x in (-.024, -.008, .008, .024):
        bands.append((loft([(x - .004, .0073, .0073, -y, z), (x + .004, .0073, .0073, -y, z)], axis="x", cut=.5), RUBBER))
    write("pull_handle", {"base": base, "handle": bar, "handle_bands": bands})


def knob_of(radius, bottom, top):
    """A fluted knob with a line that shows where it points."""
    parts = [(loft([(bottom, radius * 1.18, radius * 1.18, 0, 0), (bottom + .003, radius * 1.1, radius * 1.1, 0, 0)]), METAL),
             (loft([(bottom + .003, radius, radius, 0, 0), (top - .002, radius * .94, radius * .94, 0, 0), (top, radius * .82, radius * .82, 0, 0)]), BODY)]
    for a in range(0, 360, 30):  # ribs for the fingers
        if a:
            parts.append((rotate_y(slab(bottom + .004, top - .003, .0012, .0012, 0, -radius * .98), a), METAL))
    parts.append((slab(top - .0005, top + .0006, .0011, radius * .36, 0, -radius * .44), LIGHT))
    parts.append((slab(bottom + .004, top - .001, .0014, .0014, 0, -radius * .98), LIGHT))
    return parts


def knob_round():
    write("knob_round", {"base": [plate(), (loft([(.0062, .0165, .0165, 0, 0), (.0075, .0165, .0165, 0, 0)]), RUBBER)], "knob": knob_of(.0125, .0078, .0285)})


def selector():
    base = [(slab(.0045, .006, .0492, .056, 0, .0025, cut=.3), BODY), (loft([(.0062, .0225, .0225, 0, 0), (.0075, .0215, .0215, 0, 0)]), RUBBER)]
    write("selector_dial", {"base": base, "knob": knob_of(.0170, .0078, .0335)})


def slider():
    base = [(slab(.0045, .006, .0215, .0570, cut=.3), BODY), (slab(.0062, .0075, .0062, .0470, 0, -.007, cut=.6), METAL),
            (slab(.0062, .0080, .0030, .0430, 0, -.007, cut=.6), RUBBER)]
    # At the near end of the slot, where the level is 0.
    cap = [(slab(.0070, .0130, .0022, .0045, 0, .031), METAL),
           (loft([(.0120, .0110, .0075, 0, .031), (.0190, .0105, .0068, 0, .031), (.0205, .0092, .0055, 0, .031)], cut=.4), BODY),
           (slab(.0203, .0211, .0088, .0009, 0, .031), LIGHT)]
    write("slider_panel", {"base": base, "cap": cap})


def keyboard():
    # The keys float over a thin sheet.
    base = [(slab(.0060, .0070, .197, .079, cut=.16), BODY)]
    # A key cap in the box -1..1, stretched to the size of every key.
    block = [(slab(-1, 1, 1, 1, cut=.22), BODY)]
    write("keyboard_basic", {"base": base, "block": block})
    write("numpad_basic", {"base": [(slab(.0060, .0070, .0385, .0502, cut=.16), BODY)], "block": block})
    write("media_basic", {"base": [(slab(.0060, .0070, .0485, .0270, cut=.16), BODY)], "block": block})


def grid():
    # Everything is drawn from this one shape, because the number of cells is a setting.
    for name in ("grid_panel", "window_panel", "mfd_panel"):
        write(name, {"block": [(slab(-1, 1, 1, 1, cut=.12), BODY)]})


GREEN, GOLD, HOLLY, SNOW = (.02, .22, .06), (.75, .42, .05), (.55, .02, .02), (.72, .78, .85)


def ball(center, r, sides=7):
    x, y, z = center
    return loft([(y + r * math.sin(a), r * math.cos(a), r * math.cos(a), x, z) for a in np.radians(np.linspace(-80, 80, sides))], around=12)


def moved_by(mesh, by):
    return mesh[0] + np.array(by), mesh[1]


def christmas_tree():
    """A toy for the top of the instruments: a tree on a spring in a foot of snow."""
    a = np.linspace(0, 2 * math.pi * 4, 4 * 14)
    base = [(loft([(0, .030, .030, 0, 0), (.006, .030, .030, 0, 0), (.012, .022, .022, 0, 0), (.014, .012, .012, 0, 0)]), SNOW),
            (pipe(np.stack([.0085 * np.cos(a), .013 + a / a[-1] * .020, .0085 * np.sin(a)], 1), .0013, sides=6), METAL)]
    tree = [(slab(.031, .046, .0065, .0065, cut=.5), (.20, .08, .03))]
    tiers = ((.042, .040, .036), (.066, .032, .034), (.088, .024, .032))  # where its lower edge is, how wide, how high
    for y, r, h in tiers:
        tree.append((loft([(y, r * .94, r * .94, 0, 0), (y + .003, r, r, 0, 0), (y + h, r * .22, r * .22, 0, 0)]), GREEN))
        tree.append((loft([(y + .0031, r * 1.012, r * 1.012, 0, 0), (y + .0052, r * .955, r * .955, 0, 0)]), SNOW))
    star = []
    for k in range(5):  # flat towards the pilot
        mesh = loft([(0, .0040, .0028, 0, 0), (.0135, .0004, .0004, 0, 0)], cut=.4)
        star.append((moved_by(rotate_z(mesh, 72 * k), (0, .128, 0)), GOLD))
    lights, balls = {1: [], 2: []}, []
    n = 0
    for (y, r, h), count in zip(tiers, (9, 7, 5)):
        for k in range(count):
            angle, up = 2 * math.pi * (k + .3 * n) / count, .42 if k % 2 else .28
            wide = r - (r * .78) * up + .0008
            at = (wide * math.cos(angle), y + .003 + (h - .003) * up, wide * math.sin(angle))
            if k % 3 == 2:
                balls.append((ball((at[0] * 1.03, at[1] - .003, at[2] * 1.03), .0042), HOLLY))
            else:
                lights[k % 3 + 1].append((ball(at, .0024, sides=5), GOLD))
        n += 1
    write("christmas_tree", {"base": base, "tree": tree + star + balls, "tree_lights_1": lights[1], "tree_lights_2": lights[2]})


def mistletoe():
    """Hangs from the canopy on a thread, with a red bow."""
    base = [(loft([(-.004, .016, .016, 0, 0), (0, .019, .019, 0, 0)]), METAL), (torus_flat(.0045, .0011, (0, -.0085, 0)), METAL)]
    sprig = [(loft([(-.062, .0007, .0007, 0, 0), (-.012, .0007, .0007, 0, 0)], around=6), GOLD), (ball((0, -.064, 0), .0050), HOLLY)]
    for side in (-1, 1):  # the bow
        loop = loft([(.002, .0015, .0022, 0, 0), (.012, .0075, .0030, 0, 0), (.020, .0085, .0030, 0, 0), (.0235, .0040, .0020, 0, 0)], cut=.5)
        tail = loft([(.002, .0018, .0010, 0, 0), (.026, .0042, .0010, 0, 0)], around=12)
        sprig += [(moved_by(rotate_z(loop, -72 * side), (0, -.064, 0)), HOLLY), (moved_by(rotate_z(tail, 158 * side), (0, -.064, .002)), HOLLY)]
    for k in range(9):
        turn, out, long = k * 137.5, 122 + 11 * (k % 4), .034 + .004 * (k % 3)
        leaf = loft([(.004, .0012, .0008, 0, 0), (long * .45, .0062, .0012, 0, 0), (long * .85, .0068, .0012, 0, 0), (long, .0028, .0008, 0, 0)], around=12)
        sprig.append((moved_by(rotate_y(rotate_z(leaf, out), turn), (0, -.066, 0)), GREEN))
    for k in range(7):
        angle = math.radians(k * 137.5 + 40)
        sprig.append((ball((.011 * math.cos(angle), -.078 - .0045 * (k % 3), .011 * math.sin(angle)), .0043), SNOW))
    write("mistletoe", {"base": base, "sprig": sprig})


def torus_flat(radius, tube_r, center):
    return moved_by(torus(radius, tube_r, tube_r, sides=8, steps=24), center)


def cup_holder(inner, high):
    """A foot and a ring on three posts; the thing stands in it."""
    wide = inner + .006
    base = [(slab(0, .003, wide, wide, cut=.35), BODY), (loft([(.003, wide - .002, wide - .002, 0, 0), (.0055, wide - .004, wide - .004, 0, 0)]), RUBBER)]
    base.append((moved_by(rotate_x(torus(inner + .0035, .0022, .0026, steps=48), 90, np.zeros(3)), (0, high, 0)), METAL))
    for k in range(3):
        a = math.radians(90 + 120 * k)
        base.append((slab(.004, high, .0028, .0028, (inner + .0035) * math.cos(a), (inner + .0035) * math.sin(a), cut=.4), METAL))
    return base


def turned_shape(profile):
    """A vessel turned on a lathe: (height, radius) up the outside and, for its hollow, down the inside."""
    n, rings = SIDES, len(profile)
    p = np.array([(r * math.cos(2 * math.pi * k / n), y, r * math.sin(2 * math.pi * k / n)) for y, r in profile for k in range(n)])
    tri = []
    for i in range(rings - 1):
        for k in range(n):
            a, b = i * n + k, i * n + (k + 1) % n
            tri += [(a, a + n, b), (b, a + n, b + n)]
    return p, np.array(tri)


def coffee_mug():
    foot, top, r, inner = .006, .098, .0400, .0368
    body = turned_shape([(foot, .0005), (foot, r - .003), (foot + .003, r), (top - .0015, r), (top, r - .0008), (top, inner + .0008), (top - .0015, inner), (foot + .006, inner), (foot + .006, .0005)])
    band = loft([(.028, r + .0004, r + .0004, 0, 0), (.0295, r + .0004, r + .0004, 0, 0)])
    ear = [(.0385, .080, 0), (.056, .080, 0), (.0655, .070, 0), (.0655, .042, 0), (.055, .031, 0), (.0385, .033, 0)]
    handle = [(pipe(curve(ear), .0052, sides=10), RED)]
    write("coffee_mug", {"base": cup_holder(r, .030), "mug": [(body, RED)], "trim": [(band, LIGHT)], "mug_handle_right": handle, "mug_handle_left": mirrored(handle),
                         "liquid": [(loft([(.0835, inner - .0035, inner - .0035, 0, 0), (.0840, inner - .0035, inner - .0035, 0, 0)]), (.106, .030, .004))]})


def drink_can():
    foot, r = .006, .0330
    body = turned_shape([(foot, .0005), (foot, .024), (foot + .007, r), (foot + .108, r), (foot + .117, .0268), (foot + .117, .0005)])
    trim = [(turned_shape([(foot + .1165, .0272), (foot + .1195, .0278), (foot + .1210, .0272), (foot + .1210, .0258), (foot + .1185, .0250), (foot + .1185, .0005)]), METAL),
            (loft([(foot + .1186, .0085, .0125, 0, -.004), (foot + .1196, .0080, .0120, 0, -.004)]), LIGHT), (loft([(foot + .1196, .0030, .0030, 0, .002), (foot + .1203, .0026, .0026, 0, .002)]), METAL)]
    for y in (.030, .104):
        trim.append((loft([(y, r + .0004, r + .0004, 0, 0), (y + .002, r + .0004, r + .0004, 0, 0)]), LIGHT))
    for side in (1, -1):  # a bolt of lightning, seen from both sides
        for x1, y1, x2, y2 in ((.007, .092, -.007, .068), (-.007, .068, .006, .070), (.006, .070, -.006, .044)):
            line = rotate_x(stroke(x1, -y1, x2, -y2, 0, .0016), 90, np.zeros(3))
            p = line[0].copy()
            angle, deep = p[:, 0] / r, r + .0002 + p[:, 2] * 1.0
            p = np.stack([deep * np.sin(angle), p[:, 1], deep * np.cos(angle)], 1)
            trim.append((rotate_y((p, line[1]), 0 if side > 0 else 180), LIGHT))
    write("drink_can", {"base": cup_holder(r, .045), "can": [(body, RED)], "trim": trim})


MAKERS = [heads, stick, stick_center, throttle, throttle_flat, throttle_twin, collective, wheel, wheel_formula, handlebar, handlebar_sport, yoke, shifter, handbrake, button, toggle, gear_lever, pull_handle, knob_round, selector, slider, keyboard, grid, christmas_tree, mistletoe, coffee_mug, drink_can]
for make in MAKERS:  # or only those named on the command line
    if not sys.argv[1:] or make.__name__ in sys.argv[1:]:
        make()
