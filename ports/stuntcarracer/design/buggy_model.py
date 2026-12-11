"""Build the Switchyard buggy GLB and the offline buggy and course viewer."""

from base64 import b64encode
from collections import defaultdict
from math import cos, pi, sin, sqrt, tau
from pathlib import Path
import argparse
import json
import struct


DESIGN = Path(__file__).resolve().parent
FRONT_WHEEL = (.86, 1.14, .318, .205)
REAR_WHEEL = (.80, -1.19, .331, .305)


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def scale(a, s):
    return tuple(x * s for x in a)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    x, y, z = a
    u, v, w = b
    return (y*w - z*v, z*u - x*w, x*v - y*u)


def unit(a):
    return scale(a, 1 / sqrt(dot(a, a)))


def linear_rgb(hex_color):
    srgb = bytes.fromhex(hex_color)
    return [(c / 255 / 12.92 if c <= 10 else ((c / 255 + .055) / 1.055) ** 2.4)
            for c in srgb] + [1]


MATERIALS = {
    "Cage orange": ("F35724", .24, .34),
    "Weld collars": ("C23D1C", .42, .43),
    "Slate panels": ("324B5C", .52, .39),
    "Slate highlights": ("557180", .52, .38),
    "Rubber": ("20242B", 0, .96),
    "Tread": ("2C3239", 0, .90),
    "Black steel": ("232D33", .58, .46),
    "Machined aluminum": ("A7B8BE", .63, .37),
    "Spring yellow": ("E8A837", .36, .38),
    "Seat fabric": ("33393F", 0, .99),
    "Seat piping": ("48535A", 0, .89),
    "Harness": ("CE4B27", 0, .78),
    "Gauge face": ("121B22", 0, .62),
    "Gauge markings": ("E5EBDE", .05, .55),
    "Course needle": ("46D8B8", .18, .43),
    "Tail lamp": ("F23134", .08, .33),
}


class Buggy:
    def __init__(self):
        self.parts = defaultdict(lambda: ([], [], []))

    def mesh(self, part, material, points, normals, triangles):
        positions, directions, indices = self.parts[part, material]
        start = len(positions)
        positions.extend(points)
        directions.extend(normals)
        indices.extend(start + i for triangle in triangles for i in triangle)

    def shell(self, part, material, points, faces):
        center = tuple(sum(axis) / len(points) for axis in zip(*points))
        for face in faces:
            corners = [points[i] for i in face]
            a, b, c = corners[:3]
            normal = unit(cross(sub(b, a), sub(c, a)))
            if dot(normal, sub(a, center)) < 0:
                corners.reverse()
                normal = scale(normal, -1)
            self.mesh(part, material, corners, [normal] * len(face),
                      [(0, i, i + 1) for i in range(1, len(face) - 1)])

    def box(self, part, material, center, dimensions,
            axes=((1, 0, 0), (0, 1, 0), (0, 0, 1))):
        side, up, forward = (scale(axis, d / 2) for axis, d in zip(axes, dimensions))
        points = [add(center, add(scale(side, x), add(scale(up, y), scale(forward, z))))
                  for z in (-1, 1) for y in (-1, 1) for x in (-1, 1)]
        self.shell(part, material, points,
                   [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1),
                    (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])

    def panel(self, part, material, outline, depth):
        count = len(outline)
        faces = [tuple(range(count)), tuple(range(count, 2 * count))]
        faces.extend((i, (i + 1) % count, (i + 1) % count + count, i + count)
                     for i in range(count))
        self.shell(part, material, outline + [add(p, depth) for p in outline], faces)

    def ring_mesh(self, part, material, rings, normals, closed=False):
        sides = len(rings[0])
        segments = len(rings) if closed else len(rings) - 1
        triangles = []
        for i in range(segments):
            for j in range(sides):
                a = i * sides + j
                b = i * sides + (j + 1) % sides
                c = (i + 1) % len(rings) * sides + (j + 1) % sides
                d = (i + 1) % len(rings) * sides + j
                triangles.extend(((a, b, c), (a, c, d)))
        self.mesh(part, material, sum(rings, []), sum(normals, []), triangles)

    def tube(self, part, material, centers, radius, sides=12, closed=False, *, ring_radii=None):
        count = len(centers)
        tangents = [unit(sub(centers[(i + 1) % count if closed else min(i + 1, count - 1)],
                             centers[(i - 1) % count if closed else max(i - 1, 0)]))
                    for i in range(count)]
        reference = min(((1, 0, 0), (0, 1, 0), (0, 0, 1)),
                        key=lambda axis: max(abs(dot(t, axis)) for t in tangents))
        rings, normals = [], []
        radii = ring_radii if ring_radii is not None else [radius] * count
        for center, tangent, ring_radius in zip(centers, tangents, radii, strict=True):
            u = unit(cross(tangent, reference))
            v = cross(tangent, u)
            directions = [add(scale(u, cos(tau * j / sides)), scale(v, sin(tau * j / sides)))
                          for j in range(sides)]
            rings.append([add(center, scale(d, ring_radius)) for d in directions])
            normals.append(directions)
        self.ring_mesh(part, material, rings, normals, closed)
        if closed:
            return
        for index, normal in [(0, scale(tangents[0], -1)), (-1, tangents[-1])]:
            ring = rings[index] if index == -1 else list(reversed(rings[index]))
            self.mesh(part, material, [centers[index]] + ring, [normal] * (sides + 1),
                      [(0, j + 1, (j + 1) % sides + 1) for j in range(sides)])

    def tire(self, part, center, radius, width, *, sides=40, blocks=24):
        # The first and last rings form the bead around the rim.
        profile = [(-.47, .55), (-.50, .68), (-.50, .88), (-.42, .96),
                   (-.30, 1), (.30, 1), (.42, .96), (.50, .88),
                   (.50, .68), (.47, .55)]
        rings, normals = [], []
        for i, (axial, radial) in enumerate(profile):
            prev_a, prev_r = profile[max(i - 1, 0)]
            next_a, next_r = profile[min(i + 1, len(profile) - 1)]
            rings.append([])
            normals.append([])
            for j in range(sides):
                angle = tau * j / sides
                rings[-1].append(add(center, (axial * width,
                                              cos(angle) * radial * radius,
                                              sin(angle) * radial * radius)))
                normals[-1].append(unit(((prev_r - next_r) * radius,
                                         cos(angle) * (next_a - prev_a) * width,
                                         sin(angle) * (next_a - prev_a) * width)))
        self.ring_mesh(part, "Rubber", rings, normals)

        for row, shift in enumerate((-.31, -.10, .10, .31)):
            for i in range(blocks):
                angle = (i + (row % 2) * .5) * tau / blocks
                radial = (0, cos(angle), sin(angle))
                tangent = (0, -sin(angle), cos(angle))
                slant = .22 if shift > 0 else -.22
                side = add((cos(slant), 0, 0), scale(tangent, sin(slant)))
                tread_forward = cross(side, radial)
                block_center = add(center, add((shift * width, 0, 0), scale(radial, radius + .004)))
                self.box(part, "Tread", block_center, (.061, .034, .066),
                         (side, radial, tread_forward))

    def glb(self, name="Switchyard Buggy", materials=MATERIALS):
        binary = bytearray()
        accessors, views = [], []

        def accessor(data, component, layout, target, bounds=None):
            offset = len(binary)
            code = "f" if component == 5126 else "H"
            stride = 3 if layout == "VEC3" else 1
            payload = struct.pack(f"<{len(data)}{code}", *data)
            binary.extend(payload)
            binary.extend(bytes(-len(binary) % 4))
            views.append({"buffer": 0, "byteOffset": offset,
                          "byteLength": len(payload), "target": target})
            entry = {"bufferView": len(views) - 1, "componentType": component,
                     "count": len(data) // stride, "type": layout}
            if bounds:
                entry.update(min=bounds[0], max=bounds[1])
            accessors.append(entry)
            return len(accessors) - 1

        meshes = defaultdict(list)
        for (part, material), (positions, normals, indices) in self.parts.items():
            packed = [x for point in positions for x in point]
            # Compute the bounds from the same float32 values written into the buffer.
            points = list(struct.iter_unpack("<fff", struct.pack(f"<{len(packed)}f", *packed)))
            bounds = ([min(axis) for axis in zip(*points)], [max(axis) for axis in zip(*points)])
            position = accessor(packed, 5126, "VEC3", 34962, bounds)
            normal = accessor([x for n in normals for x in n], 5126, "VEC3", 34962)
            index = accessor(indices, 5123, "SCALAR", 34963)
            meshes[part].append({"attributes": {"POSITION": position, "NORMAL": normal},
                                 "indices": index, "material": list(materials).index(material)})

        document = {
            "asset": {"version": "2.0", "generator": "Switchyard buggy_model.py"},
            "scene": 0,
            "scenes": [{"name": name, "nodes": list(range(len(meshes)))}],
            "nodes": [{"name": part, "mesh": i} for i, part in enumerate(meshes)],
            "meshes": [{"name": part, "primitives": primitives} for part, primitives in meshes.items()],
            "materials": [{"name": name, "pbrMetallicRoughness": {
                "baseColorFactor": linear_rgb(color), "metallicFactor": metal,
                "roughnessFactor": roughness}} for name, (color, metal, roughness) in materials.items()],
            "accessors": accessors,
            "bufferViews": views,
            "buffers": [{"byteLength": len(binary)}],
        }
        encoded = json.dumps(document, separators=(",", ":")).encode()
        encoded += b" " * (-len(encoded) % 4)
        return (struct.pack("<4sII", b"glTF", 2, 28 + len(encoded) + len(binary))
                + struct.pack("<I4s", len(encoded), b"JSON") + encoded
                + struct.pack("<I4s", len(binary), b"BIN\0") + binary)


def build_chassis(car):
    for side in (-1, 1):
        def points(path):
            return [(side * x, y, z) for x, y, z in path]

        car.tube("Chassis and bumpers", "Cage orange",
                 points([(.22, .44, 1.44), (.38, .45, 1.08), (.54, .40, .56),
                         (.56, .39, -.81), (.46, .45, -1.40)]), .036)
        car.tube("Chassis and bumpers", "Black steel",
                 points([(.27, .35, 1.36), (.51, .31, .57), (.53, .31, -.87),
                         (.42, .37, -1.45)]), .048)
        car.tube("Chassis and bumpers", "Cage orange",
                 points([(.50, .79, .72), (.37, .53, 1.10), (.30, .39, 1.26)]), .036)
        car.panel("Bodywork", "Slate panels",
                  points([(.555, .34, .59), (.555, .34, -.91), (.555, .72, -.71),
                          (.555, .70, -.34), (.555, .61, .20)]), (-side * .036, 0, 0))
        car.panel("Bodywork", "Slate highlights",
                  points([(.561, .44, .36), (.561, .40, -.79), (.561, .49, -.76),
                          (.561, .49, .27)]), (-side * .012, 0, 0))
        car.box("Bodywork", "Tail lamp", (side * .35, .63, -1.49), (.14, .047, .035))

    for y, z, width in [(.36, .70, 1.02), (.35, -.95, 1.04), (.52, -1.47, .94)]:
        car.box("Chassis and bumpers", "Black steel", (0, y, z), (width, .11, .115))
    car.box("Bodywork", "Black steel", (0, .323, -.26), (1.02, .065, 2.05))
    car.panel("Bodywork", "Slate panels",
              [(-.49, .78, .71), (.49, .78, .71), (.13, .48, 1.48),
               (-.13, .48, 1.48)], (0, .045, 0))
    car.panel("Bodywork", "Slate panels",
              [(-.49, .78, .71), (-.13, .48, 1.48), (-.17, .383, 1.40),
               (-.47, .44, .71)], (.033, 0, 0))
    car.panel("Bodywork", "Slate panels",
              [(.49, .78, .71), (.13, .48, 1.48), (.17, .383, 1.40),
               (.47, .44, .71)], (-.033, 0, 0))
    car.panel("Bodywork", "Cage orange",
              [(-.142, .791, .80), (.142, .791, .80), (.065, .553, 1.41),
               (-.065, .553, 1.41)], (0, .012, 0))
    car.tube("Chassis and bumpers", "Cage orange",
             [(-.27, .425, 1.34), (-.16, .412, 1.49),
              (.16, .412, 1.49), (.27, .425, 1.34)], .041)
    car.box("Bodywork", "Black steel", (0, .477, 1.46), (.30, .074, .072))


def build_cage(car):
    # +Z is the front. Every front post foot is ahead of its roof joint.
    roof = [(0, 1.548, -.27), (.43, 1.545, -.27), (.50, 1.508, -.235),
            (.53, 1.44, -.18), (.52, 1.27, .071), (.50, .81, .72)]
    front_hoop = [(-x, y, z) for x, y, z in reversed(roof[1:])] + roof
    half_radii = [.030, .031, .040, .050, .050, .050]
    car.tube("Rearward-raked cage", "Cage orange", front_hoop, .050, 16,
             ring_radii=half_radii[:0:-1] + half_radii)
    car.tube("Rearward-raked cage", "Cage orange",
             [(-.53, .41, -.90), (-.49, 1.33, -.86), (-.44, 1.47, -.82),
              (.44, 1.47, -.82), (.49, 1.33, -.86), (.53, .41, -.90)], .044, 16)
    car.panel("Rearward-raked cage", "Slate panels",
              [(-.43, 1.545, -.31), (.43, 1.545, -.31), (.40, 1.486, -.83),
               (-.40, 1.486, -.83)], (0, .018, 0))
    for side in (-1, 1):
        def points(path):
            return [(side * x, y, z) for x, y, z in path]

        car.tube("Rearward-raked cage", "Cage orange",
                 points([(.49, 1.514, -.24), (.49, 1.496, -.53), (.455, 1.46, -.83)]), .043, 16)
        car.tube("Rearward-raked cage", "Cage orange",
                 points([(.47, 1.43, -.84), (.50, 1.13, -1.03), (.46, .47, -1.44)]), .039)
        car.tube("Rearward-raked cage", "Cage orange",
                 points([(.50, 1.12, -.86), (.54, .73, -.62), (.56, .68, -.22),
                         (.54, .60, .30), (.49, .80, .70)]), .038)
        car.tube("Rearward-raked cage", "Cage orange",
                 points([(.54, .40, -.78), (.53, .68, -.24)]), .031)
        car.tube("Rearward-raked cage", "Weld collars",
                 points([(.50, .80, .728), (.501, .84, .677)]), .059, 16)
        car.box("Rearward-raked cage", "Cage orange", (side * .50, .792, .71), (.126, .039, .14))
        for z in (.654, .762):
            car.tube("Rearward-raked cage", "Machined aluminum",
                     [(side * .533, .811, z), (side * .533, .823, z)], .011, 6)


def build_wheels(car):
    for front in (True, False):
        track, z, radius, width = FRONT_WHEEL if front else REAR_WHEEL
        for side in (-1, 1):
            center = (side * track, radius + .022, z)
            part = ("Front" if front else "Rear") + (" left wheel" if side < 0 else " right wheel")
            car.tire(part, center, radius, width)
            outer = side * (track + width * .49)
            car.tube(part, "Machined aluminum", [add(center, (-side * width * .5, 0, 0)),
                      (outer, center[1], z)], .55 * radius, 36)
            car.tube(part, "Black steel", [(outer, center[1], z), (outer + side * .009, center[1], z)],
                     .475 * radius, 32)
            car.tube(part, "Machined aluminum",
                     [(outer, center[1], z), (outer + side * .037, center[1], z)], .070, 18)
            for i in range(6):
                angle = i * tau / 6
                y, w = center[1] + cos(angle) * .12, z + sin(angle) * .12
                car.tube(part, "Machined aluminum",
                         [(outer + side * .013, center[1], z), (outer + side * .018, y, w)], .015, 8)

            upright_x = side * (track - width * .42)
            lower = (upright_x, center[1] - .064, z)
            upper = (upright_x - side * .032, center[1] + .143, z - .021)
            car.tube("Suspension", "Black steel", [lower, upper], .033)
            mount = .32 if front else .41
            for end, y in [(lower, .335), (upper, .47)]:
                for offset in (-.189, .152):
                    car.tube("Suspension", "Machined aluminum",
                             [(side * mount, y, z + offset), end], .021)
            if front:
                car.tube("Suspension", "Black steel",
                         [(side * .29, .39, z - .20), (upright_x, .40, z - .082)], .014)
            else:
                start = (side * .185, .36, z)
                hub = (upright_x, center[1], z)
                car.tube("Suspension", "Machined aluminum", [start, hub], .021)
                car.tube("Suspension", "Rubber", [hub, add(hub, (-side * .084, 0, 0))], .040, 14)

            bottom = (upright_x - side * .063, center[1] - .052, z + .03)
            top = (side * .40, .758, z - .225) if front else (side * .515, 1.10, z + .15)
            car.tube("Suspension", "Black steel", [bottom, top], .022)
            car.tube("Suspension", "Cage orange",
                     [(side * .38, .48, z - .045), top,
                      (side * .47, .61, z - .425)] if front else
                     [(side * .46, .51, z - .22), top, (side * .49, 1.19, z + .33)], .029)
            axis = sub(top, bottom)
            u = unit(cross(axis, (0, 0, 1)))
            v = cross(unit(axis), u)
            spring = []
            turns = 7 if front else 10
            steps = 16 * turns
            for j in range(steps + 1):
                t = j / steps
                angle = t * tau * turns
                coil = add(scale(u, .051 * cos(angle)), scale(v, .051 * sin(angle)))
                spring.append(add(add(bottom, scale(axis, .27 + .60 * t)), coil))
            car.tube("Suspension", "Spring yellow", spring, .0095, 8)
            for t in (.27, .87):
                collar = add(bottom, scale(axis, t))
                car.tube("Suspension", "Machined aluminum",
                         [collar, add(collar, scale(unit(axis), .019))], .060, 16)


def build_interior(car):
    car.panel("Dashboard", "Slate panels",
              [(.86 * x, y, z) for x, y, z in [
                  (-.61, .63, .635), (.61, .63, .635), (.59, .77, .605),
                  (.42, .905, .575), (.20, .905, .575), (.08, .86, .585),
                  (-.08, .86, .585), (-.20, .905, .575), (-.42, .905, .575),
                  (-.59, .77, .605)]], (0, -.022, .14))
    for x, color in [(-.275, "Course needle"), (.275, "Spring yellow")]:
        y = .805
        car.tube("Dashboard", "Machined aluminum", [(x, y, .56), (x, y, .50)], .107, 40)
        car.tube("Dashboard", "Gauge face", [(x, y, .50), (x, y, .493)], .094, 40)
        for i in range(11):
            angle = (.22 + i * .156) * pi
            inner = .065 if i % 5 == 0 else .074
            marks = [(x + cos(angle) * r, y + sin(angle) * r, .488) for r in (inner, .084)]
            car.tube("Dashboard", "Gauge markings", marks, .0025, 6)
        angle = .65 if x > 0 else -.65
        car.tube("Dashboard", color,
                 [(x, y, .484), (x + .077 * cos(angle), y + .077 * sin(angle), .484)], .005, 8)
        car.tube("Dashboard", "Machined aluminum", [(x, y, .485), (x, y, .479)], .011, 12)
        car.box("Dashboard", "Slate highlights", (x, y - .05, .488), (.054, .020, .009))
    for x in (-.048, 0, .048):
        car.box("Dashboard", "Cage orange", (x, .72, .592), (.019, .027, .017))

    car.tube("Steering wheel", "Black steel", [(0, .70, .64), (0, .83, .23)], .038)
    ring = [(1.10 * .184 * cos(a), .83 + .152 * sin(a), .206 + .035 * sin(a))
            for a in (i * tau / 40 for i in range(40))]
    car.tube("Steering wheel", "Rubber", ring, .029, 12, closed=True)
    for x in (-1, 1):
        car.tube("Steering wheel", "Slate highlights",
                 [(0, .82, .219), (x * .180, .842, .208)], .018)
    car.tube("Steering wheel", "Slate highlights", [(0, .82, .218), (0, .691, .176)], .019)
    car.box("Steering wheel", "Cage orange", (0, .828, .193), (.15, .076, .054))

    part = "Driver seat and harness"
    car.box(part, "Black steel", (0, .435, -.33), (.58, .14, .64))
    car.box(part, "Seat fabric", (0, .51, -.27), (.46, .10, .55))
    car.panel(part, "Seat fabric", [(-.265, .52, -.59), (.265, .52, -.59),
              (.24, 1.09, -.79), (.15, 1.20, -.83), (-.15, 1.20, -.83),
              (-.24, 1.09, -.79)], (0, 0, -.13))
    for side in (-1, 1):
        car.tube(part, "Seat piping", [(side * .26, .55, -.53),
                 (side * .264, .57, -.34), (side * .258, .56, -.07)], .048)
        car.panel(part, "Harness", [(side * x, y, z) for x, y, z in
                  [(.08, .60, -.555), (.15, .60, -.555), (.19, 1.04, -.754),
                   (.12, 1.04, -.754)]], (0, 0, -.016))
    car.box(part, "Machined aluminum", (0, .596, -.537), (.12, .06, .03))


def build_engine(car):
    rear = "Rear powertrain"
    car.box(rear, "Black steel", (0, .55, -1.16), (.53, .43, .50))
    car.box(rear, "Slate panels", (0, .78, -1.17), (.43, .073, .36))
    for z in (-1.02, -1.09, -1.16, -1.23, -1.30):
        car.box(rear, "Machined aluminum", (0, .825, z), (.43, .024, .022))
    car.box(rear, "Black steel", (0, 1.047, -1.03), (.54, .248, .083))
    for y in (.95, .985, 1.02, 1.055, 1.09, 1.125):
        car.box(rear, "Slate highlights", (0, y, -1.077), (.48, .013, .016))
    car.tube(rear, "Cage orange", [(-.52, 1.12, -1.03), (.52, 1.12, -1.03)], .032)
    car.tube(rear, "Machined aluminum",
             [(.23, .58, -1.06), (.34, .62, -1.10), (.43, .73, -1.21),
              (.43, .77, -1.38), (.36, .77, -1.42)], .030)
    car.tube(rear, "Machined aluminum", [(.35, .77, -1.42), (-.36, .77, -1.42)], .061, 24)
    car.tube(rear, "Machined aluminum", [(-.36, .77, -1.42), (-.43, .77, -1.435),
             (-.48, .78, -1.49)], .033)
    car.tube(rear, "Black steel", [(-.480, .780, -1.490), (-.485, .781, -1.496)], .024)


def main():
    from switchyard_track import build_track

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--track-glb", type=Path, help="also export the track as a separate GLB")
    args = parser.parse_args()
    car = Buggy()
    build_chassis(car)
    build_cage(car)
    build_wheels(car)
    build_interior(car)
    build_engine(car)
    binary = car.glb()
    (DESIGN / "switchyard-buggy.glb").write_bytes(binary)
    template = (DESIGN / "buggy_viewer.html.in").read_text(encoding="utf-8")
    viewer = template.replace("{{BUGGY_GLB_BASE64}}", b64encode(binary).decode("ascii"))
    track = build_track(Buggy)
    if args.track_glb:
        args.track_glb.write_bytes(track)
    viewer = viewer.replace("{{TRACK_GLB_BASE64}}", b64encode(track).decode("ascii"))
    for name, (x, z, _, _) in [("FRONT", FRONT_WHEEL), ("REAR", REAR_WHEEL)]:
        viewer = viewer.replace("{{" + name + "_WHEEL_XZ}}", f"{x}, {z}")
    (DESIGN / "switchyard-buggy-viewer.html").write_text(viewer, encoding="utf-8")


if __name__ == "__main__":
    main()
