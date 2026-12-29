#!/usr/bin/env python3
"""Makes assets/map.bin, the country borders and coastlines on the radar.

    python3 tools/map/make_map.py [folder with the two .geojson files]

Needs numpy. Without a folder it downloads the data: Natural Earth 1:10m, public domain.

Format: "MAP1", then lines of at most 127 points. Each line has
    3 bytes  longitude of the first point, 3 bytes latitude, in steps of 1/500 degree
    1 byte   number of points, plus 128 for a coast
    1 byte   how far the line gets from its first point, in 32 steps, rounded up
    2 bytes  per following point: steps east and north from the previous one, signed
"""
import json
import math
import os
import struct
import sys
import urllib.request
from collections import defaultdict

import numpy as np

SOURCE = "https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/"
FILES = [("ne_10m_admin_0_boundary_lines_land.geojson", 0), ("ne_10m_coastline.geojson", 128)]
STEPS = 500          # per degree, about 220 m
TOLERANCE_KM = 0.6   # lines may be this far off: a third of a pixel at 200 km
SMALLEST_KM = 2      # leave out smaller islands
KM_PER_DEGREE = 111.2


def load(name):
    if len(sys.argv) > 1:
        data = open(os.path.join(sys.argv[1], name), "rb").read()
    else:
        data = urllib.request.urlopen(SOURCE + name).read()
    lines = []
    for feature in json.loads(data)["features"]:
        g = feature["geometry"]
        if g:
            lines += g["coordinates"] if g["type"] == "MultiLineString" else [g["coordinates"]]
    return [[tuple(p[:2]) for p in line] for line in lines]


def join(lines):
    """Joins lines wherever exactly two of them meet."""
    ends = defaultdict(list)
    for i, line in enumerate(lines):
        ends[line[0]].append(i)
        ends[line[-1]].append(i)
    used, out = set(), []

    def extend(line):
        while True:
            here = ends[line[-1]]
            if len(here) != 2:
                return line
            rest = [i for i in here if i not in used]
            if len(rest) != 1:
                return line
            used.add(rest[0])
            other = lines[rest[0]]
            line = line + (other if other[0] == line[-1] else other[::-1])[1:]

    for i, line in enumerate(lines):
        if i not in used:
            used.add(i)
            out.append(extend(extend(line)[::-1]))
    return out


def simplify(points):
    """Douglas-Peucker."""
    p = np.array(points, float)
    q = np.c_[p[:, 0] * math.cos(math.radians(p[:, 1].mean())), p[:, 1]] * KM_PER_DEGREE
    keep = np.zeros(len(p), bool)
    keep[[0, -1]] = True
    todo = [(0, len(p) - 1)]
    while todo:
        a, b = todo.pop()
        if b - a < 2:
            continue
        d, v = q[b] - q[a], q[a + 1:b] - q[a]
        length = d @ d
        t = np.clip(v @ d / length, 0, 1) if length > 0 else np.zeros(len(v))
        off = np.hypot(*(v - t[:, None] * d).T)
        i = int(off.argmax())
        if off[i] > TOLERANCE_KM:
            i += a + 1
            keep[i] = True
            todo += [(a, i), (i, b)]
    return p[keep]


def encode(p, kind):
    steps = [tuple(int(v) for v in np.round(x * STEPS)) for x in p]
    dense = [steps[0]]
    for x, y in steps[1:]:  # long straight parts need points in between
        px, py = dense[-1]
        if (x, y) == (px, py):
            continue
        n = math.ceil(max(abs(x - px), abs(y - py)) / 126)
        dense += [(px + round((x - px) * i / n), py + round((y - py) * i / n)) for i in range(1, n + 1)]
    out, i = b"", 0
    while i < len(dense) - 1:
        x0, y0 = dense[i]
        n, reach = 1, 0
        while n < 127 and i + n < len(dense):
            far = max(reach, abs(dense[i + n][0] - x0), abs(dense[i + n][1] - y0))
            if far > 32 * 40:  # keep lines compact, so most can be skipped at a glance
                break
            n, reach = n + 1, far
        out += struct.pack("<i", x0)[:3] + struct.pack("<i", y0)[:3]
        out += bytes([n | kind, math.ceil(reach / 32)])
        for a, b in zip(dense[i:i + n - 1], dense[i + 1:i + n]):
            out += struct.pack("bb", b[0] - a[0], b[1] - a[1])
        i += n - 1
    return out


data = b"MAP1"
for name, kind in FILES:
    before, count = len(data), 0
    for line in join(load(name)):
        lon, lat = zip(*line)
        if max(lat) < -60:  # Antarctica
            continue
        size = max(max(lon) - min(lon), max(lat) - min(lat)) * KM_PER_DEGREE
        if kind and size < SMALLEST_KM:
            continue
        data += encode(simplify(line), kind)
        count += 1
    print(name, count, "lines,", (len(data) - before) // 1024, "KB")
path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../assets/map.bin")
open(path, "wb").write(data)
print("assets/map.bin:", len(data) // 1024, "KB")
