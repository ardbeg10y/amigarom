"""Build a preview mesh from the AROS Switchyard course controls."""

from math import cos, pi, sin
from pathlib import Path
from random import Random
import re


PORTS = Path(__file__).resolve().parents[2]
HALF_ROAD = 3.6
START = 7.0
PALETTE = {
    "Deck": ("373F50", 0, .93),
    "Deck joints": ("394153", 0, .93),
    "Lane paint": ("DFE5E0", 0, .9),
    "Edge paint": ("FFB341", 0, .72),
    "Edge joints": ("F48635", 0, .72),
    "Deck girder": ("98493D", .16, .68),
    "Trestles": ("754941", .12, .66),
    "Checkers": ("F3F3DF", 0, .85),
    "Black": ("171E29", 0, .68),
    "Gate markers": ("50B4AC", .15, .60),
    "Sand": ("B87356", 0, 1),
    "Stone": ("AD5F47", 0, 1),
    "Stone ledges": ("D28B60", 0, 1),
    "Stone cap": ("E3A370", 0, 1),
}

GLYPHS = {
    "S": ("111", "100", "111", "001", "111"),
    "T": ("111", "010", "010", "010", "010"),
    "A": ("010", "101", "111", "101", "101"),
    "R": ("110", "101", "110", "101", "101"),
    "F": ("111", "100", "110", "100", "100"),
    "I": ("111", "010", "010", "010", "111"),
    "N": ("101", "111", "111", "111", "101"),
    "H": ("101", "101", "111", "101", "101"),
}


class Course:
    def __init__(self):
        header = (PORTS / "stuntcarracer/src/scr_aros_course.h").read_text(encoding="utf-8")
        sections = header.split("static const course_section course[] = {", 1)[1].split("};", 1)[0]
        self.sections = [tuple(float(n.strip().rstrip("f")) for n in row.split(","))
                         for row in re.findall(r"\{([^}]+)\}", sections)]
        self.step = float(re.search(r"position = along / ([\d.]+)f", header)[1])
        self.floor = -self.sections[0][1]
        scale = float(re.search(r"distance_scale = ([\d.]+)f", header)[1])
        race = (PORTS / "lanracer/src/race.c").read_text(encoding="utf-8")
        gates = race.split("static const race_gate gates[GATES] = {", 1)[1].split("};", 1)[0]
        self.gates = [(int(distance) * scale, int(lane))
                      for distance, lane in re.findall(r"\{(\d+),\s*(\d+)\}", gates)]
        limits = (PORTS / "lanracer/src/race.h").read_text(encoding="utf-8")
        self.finish = round(int(re.search(r"COURSE_LENGTH = (\d+)", limits)[1]) * scale, 6)

    def point(self, along, across=0, lift=0):
        # Turn the AROS course 180 degrees so +Z points forward in the car mesh.
        position = min(max(along / self.step, 0), len(self.sections) - 1)
        i = min(int(position), len(self.sections) - 2)
        t = position - i
        sections = [self.sections[j] for j in (max(i - 1, 0), i, i + 1,
                                              min(i + 2, len(self.sections) - 1))]
        x, height, bank = (cubic(a, b, c, d, t) for a, b, c, d in zip(*sections))
        return (-x - across, height + self.floor + bank * across + lift, along)


def cubic(a, b, c, d, t):
    m0, m1 = (c - a) / 2, (d - b) / 2
    return b + t * (m0 + t * (3 * (c - b) - 2 * m0 - m1 + t * (2 * (b - c) + m0 + m1)))


def quad(mesh, material, points):
    for a, b, c in ((points[0], points[1], points[2]), (points[0], points[2], points[3])):
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - a[i] for i in range(3)]
        normal = (u[1]*v[2] - u[2]*v[1], u[2]*v[0] - u[0]*v[2], u[0]*v[1] - u[1]*v[0])
        length = sum(value * value for value in normal) ** .5
        mesh.mesh("Switchyard course", material, [a, b, c],
                  [tuple(value / length for value in normal)] * 3, [(0, 1, 2)])


def strip(mesh, course, start, end, left, right, material):
    quad(mesh, material, [course.point(s, offset)
                          for s, offset in [(start, left), (start, right), (end, right), (end, left)]])


def draw_deck(mesh, course):
    lines = (START, course.finish)
    sections = sorted(set(range(-8, 257)) | {s + row * .5 for s in lines for row in range(3)})
    for start, end in zip(sections, sections[1:]):
        panel = int(start // 1)
        surface = "Deck" if panel % 4 else "Deck joints"
        line = next((s for s in lines if s <= start < s + 1), None)
        if line is not None:
            row = int((start - line) * 2)
            for i in range(12):
                left = -HALF_ROAD + .6 * i
                strip(mesh, course, start, end, left, left + .6,
                      "Checkers" if (i + row) % 2 else "Black")
        else:
            edge = "Edge paint" if panel % 6 < 4 else "Edge joints"
            dash = "Lane paint" if panel % 4 < 2 else surface
            limits = [-HALF_ROAD, -HALF_ROAD + .18, -1.25, -1.15, 1.15, 1.25,
                      HALF_ROAD - .18, HALF_ROAD]
            for left, right, paint in zip(limits, limits[1:], [edge, surface, dash,
                                                              surface, dash, surface, edge]):
                strip(mesh, course, start, end, left, right, paint)
        for side in (-1, 1):
            edge = side * HALF_ROAD
            wall = [course.point(s, edge, rise) for s, rise in
                    [(start, 0), (start, -.68), (end, -.68), (end, 0)]]
            quad(mesh, "Deck girder", wall if side > 0 else wall[::-1])
        if start % 9 == 0:
            draw_trestle(mesh, course, start)


def draw_trestle(mesh, course, at):
    x, y, z = course.point(at)
    for side in (-1, 1):
        bottom = (x + side * 2.23, course.floor + .12, z)
        top = (x + side * 2.62, y - .50, z)
        mesh.tube("Trestles", "Trestles", [bottom, top], .24, 4)
        mesh.box("Trestles", "Deck girder", bottom, (.88, .38, .88))
        mesh.tube("Trestles", "Trestles",
                  [bottom, (x - side * 1.95, y - 1.40, z)], .12, 4)
    mesh.box("Trestles", "Deck girder", (x, y - .64, z), (6.35, .55, .73))


def banner(mesh, course, at, title):
    x, y, z = course.point(at)
    group = title.title() + " gantry"
    for side in (-1, 1):
        post, foot, _ = course.point(at, side * 3.39)
        mesh.box(group, "Black", (post, (foot + y + 3.60) / 2, z),
                 (.14, y + 3.60 - foot, .18))
        mesh.box(group, "Deck girder", (post, foot + .04, z), (.36, .12, .38))
    mesh.box(group, "Black", (x, y + 3.31, z), (7.06, .77, .22))
    for side in (-1, 1):
        for row in range(3):
            for col in range(4):
                if (row + col) % 2 == 0:
                    mesh.box(group, "Checkers",
                             (x + side * 2.78 + (col - 1.5) * .14,
                              y + 3.31 + (row - 1) * .14, z - .113),
                             (.14, .14, .014))
    pixel = .091
    for letter, char in enumerate(title):
        for row, bits in enumerate(GLYPHS[char]):
            for i, bit in enumerate(bits):
                if bit == "1":
                    along_sign = 4 * letter + i - (4 * len(title) - 2) / 2
                    mesh.box(group, "Checkers",
                             (x - along_sign * pixel, y + 3.31 + (2 - row) * pixel, z - .113),
                             (pixel, pixel, .014))


def gate_markers(mesh, course):
    for at, lane in course.gates:
        across = (lane - 1) * 2.4
        x, y, z = course.point(at, across)
        for side in (-1, 1):
            post, foot, _ = course.point(at, across + side * 1.05)
            mesh.box("Speed gates", "Gate markers", (post, (foot + y + 2.68) / 2, z),
                     (.12, y + 2.68 - foot, .20))
        mesh.box("Speed gates", "Gate markers", (x, y + 2.67, z), (2.23, .15, .20))


def draw_canyon(mesh, course):
    rng = Random(19)
    mesh.box("Valley", "Sand", (0, course.floor - .62, 117), (1900, 1.0, 1900))
    for side in (-1, 1):
        for index in range(12):
            along = 6 + index * 27 + rng.uniform(-9, 9)
            x = side * (38 + rng.uniform(0, 18))
            width, depth = rng.uniform(10, 21), rng.uniform(11, 22)
            height = rng.uniform(8, 23)
            angles = [j * pi / 4 for j in range(8)]
            roughness = [rng.uniform(.76, 1.20) for _ in angles]
            rings = [[(x + cos(a) * width * radius * noise + height * .11 * level * side,
                       course.floor + height * level,
                       along + sin(a) * depth * radius * noise)
                      for a, noise in zip(angles, roughness)]
                     for level, radius in [(0, 1.18), (.42, .78), (.53, .71), (1, .56)]]
            for bottom, top, color in zip(rings, rings[1:], ["Stone", "Stone ledges", "Stone"]):
                for j in range(8):
                    k = (j + 1) % 8
                    quad(mesh, color, [bottom[j], top[j], top[k], bottom[k]])
            mesh.panel("Valley", "Stone cap", rings[-1], (0, -.10, 0))


def build_track(mesh_type):
    mesh = mesh_type()
    course = Course()
    draw_deck(mesh, course)
    draw_canyon(mesh, course)
    banner(mesh, course, START, "START")
    banner(mesh, course, course.finish, "FINISH")
    gate_markers(mesh, course)
    return mesh.glb("Switchyard Canyon", PALETTE)
