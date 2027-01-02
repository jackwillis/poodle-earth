#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Build the bundled GATL atlas from Natural Earth shapefile ZIPs (stdlib only).

    build_atlas.py COASTLINE.zip BORDERS.zip OUT.gatl [--lakes LAKES.zip]

The source ZIPs are verified against the SHA-256 values below; a mismatch is an error unless
--allow-hash-mismatch is given (the provenance text then records the actual hashes). See
docs/atlas-format.md for the output format. --lakes adds the shores of the main lakes to the
coastline layer.
"""
import argparse
import hashlib
import math
import struct
import sys
import zlib
import zipfile

MAGIC = b"GATL"
SHAPES = {3: "PolyLine", 5: "Polygon"}
VERSION = 1
LAYER_COASTLINE = 1
LAYER_BORDER = 2
MAX_POLYLINES = 65536
MAX_POINTS_PER_POLYLINE = 65535
MAX_POINTS = 1000000
MAX_TEXT = 4096
STEP = 360.0 / 65536.0

# name, expected ZIP SHA-256, shapefile member, URL, layer
SOURCES = {
    "coastline": {
        "title": "Natural Earth 1:110m coastline",
        "sha256": "664449b39070027e882abb295974d182afec18ca21107273d17e9e8bf6f64817",
        "member": "ne_110m_coastline",
        "url": "https://naturalearth.s3.amazonaws.com/110m_physical/ne_110m_coastline.zip",
        "layer": LAYER_COASTLINE,
    },
    "borders": {
        "title": "Natural Earth 1:110m admin-0 boundary lines (land)",
        "sha256": "bb2954981570498a4b4344f8e83fa54caa5858e15e800094112407d2bd2f940d",
        "member": "ne_110m_admin_0_boundary_lines_land",
        "url": "https://naturalearth.s3.amazonaws.com/110m_cultural/"
        "ne_110m_admin_0_boundary_lines_land.zip",
        "layer": LAYER_BORDER,
    },
    "lakes": {
        "title": "Natural Earth 1:50m lakes",
        "sha256": "f28d42c286d96b57a17aac2cbeb432f8c65532c20063495711fbc64e24666df3",
        "member": "ne_50m_lakes",
        "url": "https://naturalearth.s3.amazonaws.com/50m_physical/ne_50m_lakes.zip",
        "layer": LAYER_COASTLINE,
    },
}

# The lakes drawn (owner, 2027-01-02, #53): Natural Earth's MIN_ZOOM up to this.
LAKE_MAX_ZOOM = 2.0
LAKE_MIN_RING_KM2 = 200.0  # smaller rings (parts and islands) are left out
LAKE_TOLERANCE = 0.05  # degrees; the coastline around them is the 1:110m one


def quantize(lon, lat):
    """Returns (lon_q, lat_q). Longitude +180 wraps to 0: the same point as -180 on a sphere."""
    qlon = math.floor((lon + 180.0) / STEP + 0.5) % 65536
    qlat = math.floor((lat + 90.0) / STEP + 0.5)
    return qlon, min(max(qlat, 0), 32768)


def read_records(shp, shape=3):
    """Each record's parts as lists of (lon, lat), original vertices, in file order. Shape 3 is
    PolyLine and 5 is Polygon; the two have the same layout."""
    if len(shp) < 100 or struct.unpack_from(">I", shp)[0] != 9994:
        raise ValueError("not a shapefile")
    if struct.unpack_from("<II", shp, 28) != (1000, shape):
        raise ValueError("expected %s shapefile" % SHAPES[shape])
    records = []
    offset = 100
    while offset < len(shp):
        if offset + 8 > len(shp):
            raise ValueError("truncated record header")
        _, words = struct.unpack_from(">II", shp, offset)
        offset += 8
        record = shp[offset : offset + words * 2]
        offset += words * 2
        if len(record) != words * 2 or len(record) < 44 or struct.unpack_from("<I", record)[0] != shape:
            raise ValueError("invalid %s record" % SHAPES[shape])
        parts, points = struct.unpack_from("<II", record, 36)
        if len(record) < 44 + 4 * parts + 16 * points:
            raise ValueError("truncated %s record" % SHAPES[shape])
        starts = list(struct.unpack_from("<" + "I" * parts, record, 44)) + [points]
        coords = [
            struct.unpack_from("<dd", record, 44 + 4 * parts + 16 * i) for i in range(points)
        ]
        lines = []
        for a, b in zip(starts, starts[1:]):
            if not 0 <= a <= b <= points:
                raise ValueError("invalid part index")
            part = coords[a:b]
            for lon, lat in part:
                if not (math.isfinite(lon) and math.isfinite(lat)):
                    raise ValueError("non-finite coordinate")
                if not -180.001 <= lon <= 180.001 or not -90.0 <= lat <= 90.0:
                    raise ValueError("coordinate out of range")
            lines.append([(max(-180.0, min(180.0, lon)), lat) for lon, lat in part])
        records.append(lines)
    return records


def read_polylines(shp):
    """Parts of every PolyLine record, in file order."""
    return [line for record in read_records(shp) for line in record]


def read_numbers(dbf, name):
    """One numeric DBF column, by case-insensitive name."""
    count, header, width = struct.unpack_from("<IHH", dbf, 4)
    at, start = 32, 1
    while dbf[at] != 0x0D:
        size = dbf[at + 16]
        if dbf[at : at + 11].split(b"\0")[0].decode("ascii").lower() == name.lower():
            rows = [dbf[header + i * width :][:width] for i in range(count)]
            if any(len(row) != width or row[:1] != b" " for row in rows):
                raise ValueError("truncated or deleted DBF record")
            return [float(row[start : start + size]) for row in rows]
        at, start = at + 32, start + size
    raise ValueError("no DBF column " + name)


def ring_km2(ring):
    """Area of a ring on a local flat projection; good enough to sort lakes from ponds."""
    lon0 = ring[0][0]
    flat = [((lon - lon0) * math.cos(math.radians(lat)), lat) for lon, lat in ring]
    twice = sum(x * v - u * y for (x, y), (u, v) in zip(flat, flat[1:] + flat[:1]))
    return abs(twice) / 2 * 111.2**2


def simplified(ring, tolerance):
    """Douglas-Peucker in degrees, longitude scaled by the latitude. The ends and the middle
    vertex stay, so that a closed ring cannot collapse to its first point."""
    stops = sorted({0, len(ring) // 2, len(ring) - 1})
    keep, work = set(stops), list(zip(stops, stops[1:]))
    while work:
        a, b = work.pop()
        shrink = math.cos(math.radians((ring[a][1] + ring[b][1]) / 2))
        ax, ay, bx, by = ring[a][0] * shrink, ring[a][1], ring[b][0] * shrink, ring[b][1]
        length = (bx - ax) ** 2 + (by - ay) ** 2
        worst, at = tolerance, None
        for i in range(a + 1, b):
            x, y = ring[i][0] * shrink, ring[i][1]
            t = ((x - ax) * (bx - ax) + (y - ay) * (by - ay)) / length if length else 0.0
            t = max(0.0, min(1.0, t))
            away = math.hypot(x - ax - t * (bx - ax), y - ay - t * (by - ay))
            if away > worst:
                worst, at = away, i
        if at is not None:
            keep.add(at)
            work += [(a, at), (at, b)]
    return [ring[i] for i in sorted(keep)]


def lake_shores(shp, dbf):
    """The chosen lakes' rings, islands included, simplified and quantized."""
    records, zooms = read_records(shp, 5), read_numbers(dbf, "min_zoom")
    if len(records) != len(zooms):
        raise ValueError("shape and attribute counts differ")
    rings = [
        quantized_polyline(simplified(ring, LAKE_TOLERANCE))
        for record, zoom in zip(records, zooms)
        if zoom <= LAKE_MAX_ZOOM
        for ring in record
        if ring_km2(ring) >= LAKE_MIN_RING_KM2
    ]
    return [ring for ring in rings if ring and len(ring) > 3]


def quantized_polyline(line):
    """Quantize and collapse consecutive duplicates; None if fewer than two points remain."""
    out = []
    for lon, lat in line:
        q = quantize(lon, lat)
        if not out or out[-1] != q:
            out.append(q)
    return out if len(out) >= 2 else None


def encode(layers, text):
    """layers: list of (layer_id, [[(lon_q, lat_q), ...], ...]); text: provenance str -> bytes."""
    table = bytearray()
    points = bytearray()
    polyline_count = 0
    point_count = 0
    for layer, lines in layers:
        for line in lines:
            if len(line) < 2 or len(line) > MAX_POINTS_PER_POLYLINE:
                raise ValueError("polyline point count out of range")
            table += struct.pack("<BBH", layer, 0, len(line))
            for qlon, qlat in line:
                points += struct.pack("<HH", qlon, qlat)
            polyline_count += 1
            point_count += len(line)
    if polyline_count > MAX_POLYLINES or point_count > MAX_POINTS:
        raise ValueError("atlas too large")
    raw = text.encode("utf-8")
    if len(raw) > MAX_TEXT or b"\0" in raw:
        raise ValueError("invalid provenance text")
    body = bytes(table) + bytes(points) + raw
    header = struct.pack(
        "<4sHHIIII", MAGIC, VERSION, 0, polyline_count, point_count, len(raw), zlib.crc32(body)
    )
    return header + body


def provenance(infos):
    parts = ["Globe atlas, format GATL 1; quantized to 360/65536 degrees."]
    for name, info in infos.items():
        parts.append(
            f"{name}: {SOURCES[name]['title']} {info['version']}, {SOURCES[name]['url']}, "
            f"zip sha256 {info['sha256']}."
        )
    if "lakes" in infos:
        parts.append(
            f"Lake shores are in the coastline layer: MIN_ZOOM up to {LAKE_MAX_ZOOM:g}, rings of "
            f"{LAKE_MIN_RING_KM2:g} km2 or more, simplified to {LAKE_TOLERANCE:g} degrees."
        )
    parts.append(
        "License: public domain (https://www.naturalearthdata.com/about/terms-of-use/). "
        "Natural Earth draws de facto boundaries; borders are a cartographic reference layer, "
        "not a statement about sovereignty."
    )
    return " ".join(parts)


def load_source(name, path, allow_mismatch):
    with open(path, "rb") as f:
        data = f.read()
    digest = hashlib.sha256(data).hexdigest()
    expected = SOURCES[name]["sha256"]
    if digest != expected and not allow_mismatch:
        raise SystemExit(f"{name}: sha256 {digest} != expected {expected} (--allow-hash-mismatch)")
    with zipfile.ZipFile(path) as archive:
        shp = archive.read(SOURCES[name]["member"] + ".shp")
        version = archive.read(SOURCES[name]["member"] + ".VERSION.txt").decode("ascii").strip()
        dbf = archive.read(SOURCES[name]["member"] + ".dbf") if name == "lakes" else None
    return shp, {"sha256": digest, "version": version}, dbf


def build(coast_zip, borders_zip, allow_mismatch=False, lakes_zip=None):
    layers = []
    infos = {}
    for name, path in (("coastline", coast_zip), ("borders", borders_zip)):
        shp, infos[name], _ = load_source(name, path, allow_mismatch)
        lines = [quantized_polyline(line) for line in read_polylines(shp)]
        layers.append((SOURCES[name]["layer"], [line for line in lines if line]))
    if lakes_zip:
        shp, infos["lakes"], dbf = load_source("lakes", lakes_zip, allow_mismatch)
        layers.insert(1, (SOURCES["lakes"]["layer"], lake_shores(shp, dbf)))  # beside the coast
    return encode(layers, provenance(infos)), layers


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("coastline_zip")
    ap.add_argument("borders_zip")
    ap.add_argument("output")
    ap.add_argument("--lakes", metavar="LAKES.zip")
    ap.add_argument("--allow-hash-mismatch", action="store_true")
    args = ap.parse_args(argv)
    blob, layers = build(args.coastline_zip, args.borders_zip, args.allow_hash_mismatch, args.lakes)
    with open(args.output, "wb") as out:
        out.write(blob)
    labels = ("coastline", "lakes", "borders") if args.lakes else ("coastline", "borders")
    for (layer, lines), label in zip(layers, labels):
        print(f"{label}: {len(lines)} polylines, {sum(len(line) for line in lines)} points")
    print(f"{args.output}: {len(blob)} bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
