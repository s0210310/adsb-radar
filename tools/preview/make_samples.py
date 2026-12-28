#!/usr/bin/env python3
"""Writes the sample responses used by the checks: python3 make_samples.py

Everything is invented. Only the format follows what adsb.fi and adsb.lol send.
The files are committed, so this is only needed to change them.
"""
import gzip
import json
import math
import random

HOME_LAT, HOME_LON = 50.9014, 4.4844  # Brussels Airport, as in src/config.h
NOW = 1800000000
rnd = random.Random(1)

TYPES = {  # category: (type, description)
    "A1": [("C172", "CESSNA 172")],
    "A2": [("C25A", "CESSNA CITATION CJ2")],
    "A3": [("A320", "AIRBUS A-320"), ("B738", "BOEING 737-800"), ("E190", "EMBRAER 190")],
    "A5": [("A359", "AIRBUS A-350-900"), ("B77W", "BOEING 777-300ER")],
    "A7": [("EC35", "AIRBUS HELICOPTERS EC-135/635")],
    "C2": [("", "")],
}


def aircraft(n, category, ground, distance=None):
    kind, desc = rnd.choice(TYPES[category])
    bearing = rnd.uniform(0, 360)
    if distance is None:
        distance = rnd.uniform(0.2, 1.5) if ground else 98 * math.sqrt(rnd.uniform(0.002, 1))
    lat = HOME_LAT + distance * math.cos(math.radians(bearing)) / 60
    lon = HOME_LON + distance * math.sin(math.radians(bearing)) / 60 / math.cos(math.radians(HOME_LAT))
    slow = category in ("A1", "A7")
    alt = rnd.randrange(800, 2500, 25) if slow else rnd.randrange(3000, 41000, 25)
    a = {"hex": "%06x" % (0xF00000 + n), "type": "adsb_icao", "flight": "%-8s" % ("TEST%d" % n),
         "r": "X-T%03d" % n, "t": kind, "desc": desc, "alt_baro": "ground" if ground else alt}
    if ground:
        a.update(gs=round(rnd.uniform(0, 20), 1), true_heading=round(rnd.uniform(0, 360), 2))
    else:
        a.update(alt_geom=alt + 150, gs=round(rnd.uniform(70, 130) if slow else 250 + alt / 170, 1),
                 track=round(rnd.uniform(0, 360), 2), track_rate=0.0, roll=0.18,
                 baro_rate=rnd.choice([0, 0, 64, -1280, 1856]))
    a.update(squawk="1000", emergency="none", category=category, nav_qnh=1012.8,
             lat=round(lat, 6), lon=round(lon, 6), nic=8, rc=186, seen_pos=round(rnd.uniform(0, 3), 3),
             version=2, nac_p=9, sil=3, sil_type="perhour", alert=0, spi=0, mlat=[], tisb=[],
             messages=1000 + n, seen=0.0, rssi=-5.5, dst=round(distance, 3), dir=round(bearing, 1))
    if category == "C2":
        for key in ("r", "t", "desc"):
            del a[key]
    return a


def lines(items):
    return ",\n".join(json.dumps(a, separators=(",", ":")) for a in items)


# 95 entries like adsb.lol sends: 76 flying, 12 on the ground, 7 airport vehicles
flying = [aircraft(1, "A3", False), aircraft(2, "A7", False)]
flying[0].update(t="BCS3", desc="AIRBUS A220-300", alt_baro=30000, gs=441.5, baro_rate=1152,
                 lat=51.234567, lon=3.456789, seen_pos=0.0)
flying[1].update(alt_baro=-125, seen_pos=40.5)  # below sea level pressure, and an old position
flying += [aircraft(3 + i, c, False) for i, c in
           enumerate(["A3"] * 55 + ["A5"] * 13 + ["A7"] * 4 + ["A1", "A2"])]
rest = [aircraft(100 + i, c, True) for i, c in enumerate(["A3"] * 10 + ["A5"] * 2 + ["C2"] * 7)]
tail = flying[2:] + rest
rnd.shuffle(tail)
everything = flying[:2] + tail
with open("sample-ac.json", "w") as f:
    f.write('{"ac":[\n%s\n]\n,"msg": "No error"\n,"now": %d001\n,"total": %d\n,"ctime": %d001\n,"ptime": 0\n}\n'
            % (lines(everything), NOW, len(everything), NOW))

# 7 entries like adsb.fi sends, one of them a vehicle
few = [aircraft(200 + i, c, g, d) for i, (c, g, d) in enumerate(
    [("A5", False, 24), ("A3", True, 0.6), ("A3", False, 9), ("C2", True, 0.4),
     ("A3", True, 1.1), ("A5", True, 0.9), ("A3", False, 3)])]
with open("sample-aircraft.json", "w") as f:
    f.write('{"now": %d.001\n,"aircraft":[\n%s\n]\n,"resultCount": %d\n,"ptime": 0.009\n}\n'
            % (NOW, lines(few), len(few)))

# The course of one descending aircraft: straight, two turns, a slow curve, final approach
points = []
lat, lon, track, alt, speed, t = 51.35, 3.60, 150.0, 9000.0, 280.0, 200.0
for i in range(92):
    turn = 3.0 if 20 <= i < 38 else -2.5 if 50 <= i < 62 else 0.4 if i >= 70 else 0
    extra = None
    if i % 4 == 3:
        extra = {"type": "adsb_icao", "flight": "TEST1   ", "alt_geom": int(alt) + 150, "ias": int(speed),
                 "track": round(track, 1), "squawk": "1000", "emergency": "none", "category": "A3",
                 "nav_qnh": 1012.8, "nic": 8, "rc": 186, "version": 2, "nac_p": 9, "nac_v": 1, "sil": 3,
                 "sil_type": "perhour", "gva": 2, "sda": 2, "alert": 0, "spi": 0}
    points.append([round(t, 2), round(lat, 6), round(lon, 6), int(alt / 25) * 25, round(speed, 1),
                   round(track, 1), 0, -960, extra, "adsb_icao", int(alt / 25) * 25 + 150, -960,
                   int(speed), 0.0])
    dt = rnd.uniform(3.2, 6.8)
    nm = speed * dt / 3600
    track = (track + turn * dt / 3) % 360
    lat += nm * math.cos(math.radians(track)) / 60
    lon += nm * math.sin(math.radians(track)) / 60 / math.cos(math.radians(lat))
    t, alt, speed = t + dt, alt - 16 * dt, max(135.0, speed - 0.3 * dt)
text = ('{"icao":"f00001",\n"r":"X-T001",\n"t":"A320",\n"dbFlags":0,"desc":"AIRBUS A-320",\n"version": "sample",\n'
        '"timestamp": %d.150,\n"trace":[\n%s\n]}\n'
        % (NOW, ",\n".join(json.dumps(p, separators=(",", ":")) for p in points)))
with open("sample-trace.json.gz", "wb") as f:
    f.write(gzip.compress(text.encode(), 9, mtime=0))
print("trace: %d characters, last point %s, %s, ends at %.0f s" % (len(text), points[-1][1], points[-1][2], points[-1][0]))
