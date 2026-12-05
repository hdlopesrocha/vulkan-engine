#!/usr/bin/env python3
"""Download Lisbon's main highways from OpenStreetMap and write GeoJSON.

The output is a plain GeoJSON FeatureCollection of LineStrings for every OSM
way tagged motorway/trunk/primary (and their _link variants) that intersects
the Lisbon scene crop.  The engine loads that file directly; this script is
the reproducible source pipeline.

Data: (c) OpenStreetMap contributors, ODbL 1.0.
https://www.openstreetmap.org/copyright

Examples
--------
    ./scripts/fetch_lisbon_roads.py
    ./scripts/fetch_lisbon_roads.py --out /tmp/roads.geojson --keep-raw /tmp/osm.json

The Overpass bbox defaults to the Lisbon metropolitan area.  The crop filter
uses the UTM 29N extents from scenes/LisbonGeoreference.hpp so the stored file
matches the scene exactly.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

# ---------------------------------------------------------------------------
# Scene crop (UTM 29N).  Keep in sync with scenes/LisbonGeoreference.hpp.
# ---------------------------------------------------------------------------
CENTER_E = 493600.0
CENTER_N = 4283000.0
IMAGE_W = 320
IMAGE_H = 400
PIXEL_M = 125.0
CROP_E0 = CENTER_E - 0.5 * PIXEL_M * IMAGE_W
CROP_E1 = CENTER_E + 0.5 * PIXEL_M * IMAGE_W
CROP_N1 = CENTER_N + 0.5 * PIXEL_M * IMAGE_H
CROP_N0 = CENTER_N - 0.5 * PIXEL_M * IMAGE_H

DEFAULT_BBOX = "38.55,-9.35,38.90,-8.85"

# `possible` mirrors: the first that answers a real extract wins.
OVERPASS_MIRRORS = (
    "https://overpass-api.de/api/interpreter",
    "https://overpass.kumi.systems/api/interpreter",
    "https://overpass.private.coffee/api/interpreter",
)

HIGHWAY_QUERY = (
    "motorway|trunk|primary|motorway_link|trunk_link|primary_link"
)

USER_AGENT = (
    "vulkan-engine-lisbon-roads/1.0 "
    "(reproducible OSM extract for the Lisbon scene; ODbL attribution)"
)

# Properties copied from OSM.  Everything the runtime width/height rules need
# is here, so the C++ side never has to consult OSM again.
TAG_KEYS = (
    "highway",
    "name",
    "ref",
    "lanes",
    "oneway",
    "bridge",
    "tunnel",
    "layer",
    "maxspeed",
    "surface",
    "width",
)


# ---------------------------------------------------------------------------
# WGS84 -> UTM 29N (no external dependencies)
# ---------------------------------------------------------------------------
def wgs84_to_utm29(lat_deg: float, lon_deg: float) -> tuple[float, float]:
    """Forward Transverse Mercator on WGS84 for UTM zone 29N."""
    a = 6378137.0
    f = 1.0 / 298.257223563
    k0 = 0.9996
    false_easting = 500000.0
    zone = 29
    e2 = f * (2.0 - f)
    ep2 = e2 / (1.0 - e2)

    phi = math.radians(lat_deg)
    lam = math.radians(lon_deg)
    lon0 = math.radians((zone - 1) * 6 - 180 + 3)

    sin_phi = math.sin(phi)
    cos_phi = math.cos(phi)
    tan_phi = math.tan(phi)
    n = a / math.sqrt(1.0 - e2 * sin_phi * sin_phi)
    t = tan_phi * tan_phi
    c = ep2 * cos_phi * cos_phi
    aa = cos_phi * (lam - lon0)

    m = a * (
        (1.0 - e2 / 4.0 - 3.0 * e2**2 / 64.0 - 5.0 * e2**3 / 256.0) * phi
        - (3.0 * e2 / 8.0 + 3.0 * e2**2 / 32.0 + 45.0 * e2**3 / 1024.0)
        * math.sin(2.0 * phi)
        + (15.0 * e2**2 / 256.0 + 45.0 * e2**3 / 1024.0)
        * math.sin(4.0 * phi)
        - (35.0 * e2**3 / 3072.0) * math.sin(6.0 * phi)
    )

    easting = false_easting + k0 * n * (
        aa
        + (1.0 - t + c) * aa**3 / 6.0
        + (5.0 - 18.0 * t + t * t + 72.0 * c - 58.0 * ep2) * aa**5 / 120.0
    )
    northing = k0 * (
        m
        + n
        * tan_phi
        * (
            aa**2 / 2.0
            + (5.0 - t + 9.0 * c + 4.0 * c * c) * aa**4 / 24.0
            + (61.0 - 58.0 * t + t * t + 600.0 * c - 330.0 * ep2)
            * aa**6
            / 720.0
        )
    )
    return easting, northing


# ---------------------------------------------------------------------------
# Crop clipping (Liang-Barsky in UTM)
# ---------------------------------------------------------------------------
def clip_segment(
    p0: tuple[float, float], p1: tuple[float, float]
) -> tuple[tuple[float, float], tuple[float, float]] | None:
    """Clip a UTM segment to the scene crop. Returns the clipped endpoints."""
    x0, y0 = p0
    x1, y1 = p1
    dx = x1 - x0
    dy = y1 - y0
    t0, t1 = 0.0, 1.0

    for p, q in (
        (-dx, x0 - CROP_E0),
        (dx, CROP_E1 - x0),
        (-dy, y0 - CROP_N0),
        (dy, CROP_N1 - y0),
    ):
        if abs(p) < 1e-12:
            if q < 0.0:
                return None
            continue
        r = q / p
        if p < 0.0:
            if r > t1:
                return None
            if r > t0:
                t0 = r
        else:
            if r < t0:
                return None
            if r < t1:
                t1 = r

    return (
        (x0 + t0 * dx, y0 + t0 * dy),
        (x0 + t1 * dx, y0 + t1 * dy),
    )


def clip_way(
    coords: list[tuple[float, float]],
    utm: list[tuple[float, float]],
) -> list[list[float]]:
    """Clip a polyline to the crop, returning lon/lat vertices."""
    out: list[list[float]] = []
    for i in range(len(coords) - 1):
        clipped = clip_segment(utm[i], utm[i + 1])
        if clipped is None:
            continue
        (e0, n0), (e1, n1) = clipped
        # Interpolate the original lon/lat along the same parametric range.
        src0, src1 = utm[i], utm[i + 1]
        seg_e = src1[0] - src0[0]
        seg_n = src1[1] - src0[1]
        length_sq = seg_e * seg_e + seg_n * seg_n
        if length_sq < 1e-12:
            continue
        t0 = ((e0 - src0[0]) * seg_e + (n0 - src0[1]) * seg_n) / length_sq
        t1 = ((e1 - src0[0]) * seg_e + (n1 - src0[1]) * seg_n) / length_sq
        t0 = min(max(t0, 0.0), 1.0)
        t1 = min(max(t1, 0.0), 1.0)
        a = [
            round(coords[i][0] + (coords[i + 1][0] - coords[i][0]) * t0, 6),
            round(coords[i][1] + (coords[i + 1][1] - coords[i][1]) * t0, 6),
        ]
        b = [
            round(coords[i][0] + (coords[i + 1][0] - coords[i][0]) * t1, 6),
            round(coords[i][1] + (coords[i + 1][1] - coords[i][1]) * t1, 6),
        ]
        if not out:
            out.append(a)
        if a != out[-1]:
            out.append(a)
        if b != out[-1]:
            out.append(b)
    return out


# ---------------------------------------------------------------------------
# Overpass download
# ---------------------------------------------------------------------------
def build_query(bbox: str) -> str:
    return (
        "[out:json][timeout:180];"
        f'way["highway"~"^({HIGHWAY_QUERY})$"]({bbox});'
        "out geom;"
    )


def post_overpass(url: str, query: str, timeout: float) -> dict:
    body = urllib.parse.urlencode({"data": query}).encode("utf-8")
    request = urllib.request.Request(
        url,
        data=body,
        headers={
            "User-Agent": USER_AGENT,
            "Content-Type": "application/x-www-form-urlencoded",
            "Accept": "application/json",
        },
        method="POST",
    )
    with urllib.request.urlopen(request, timeout=timeout) as response:
        raw = response.read()
    payload = json.loads(raw)
    if "elements" not in payload:
        raise ValueError("Overpass response has no elements")
    return payload


def download(query: str, timeout: float) -> dict:
    last_error: Exception | None = None
    for attempt in range(2):
        for url in OVERPASS_MIRRORS:
            try:
                print(f"[roads] POST {url}", flush=True)
                payload = post_overpass(url, query, timeout)
                print(
                    f"[roads] {len(payload['elements'])} ways "
                    f"({payload.get('osm3s', {}).get('timestamp_osm_base', '?')})",
                    flush=True,
                )
                return payload
            except (urllib.error.URLError, TimeoutError, ValueError, json.JSONDecodeError) as exc:
                last_error = exc
                print(f"[roads]   failed: {exc}", file=sys.stderr, flush=True)
        if attempt == 0:
            print("[roads] retrying all mirrors in 10 s", file=sys.stderr, flush=True)
            time.sleep(10.0)
    raise SystemExit(f"[roads] every Overpass mirror failed: {last_error}")


# ---------------------------------------------------------------------------
# GeoJSON conversion
# ---------------------------------------------------------------------------
def convert(payload: dict) -> dict:
    features: list[dict] = []
    way_count = 0

    for element in payload.get("elements", []):
        if element.get("type") != "way":
            continue
        geometry = element.get("geometry")
        if not geometry or len(geometry) < 2:
            continue
        tags = element.get("tags", {})
        highway = tags.get("highway")
        if not highway:
            continue

        coords = [(float(p["lon"]), float(p["lat"])) for p in geometry]
        utm = [wgs84_to_utm29(lat, lon) for lon, lat in coords]
        clipped = clip_way(coords, utm)
        if len(clipped) < 2:
            continue

        properties = {
            "osm_id": int(element["id"]),
            "highway": highway,
        }
        for key in TAG_KEYS:
            if key in tags and tags[key] not in ("", None):
                properties[key] = tags[key]

        features.append(
            {
                "type": "Feature",
                "id": int(element["id"]),
                "properties": properties,
                "geometry": {"type": "LineString", "coordinates": clipped},
            }
        )
        way_count += 1

    features.sort(key=lambda feature: feature["id"])
    south_west = round_deg(CROP_E0, CROP_N0)
    north_east = round_deg(CROP_E1, CROP_N1)
    bbox = [south_west[0], south_west[1], north_east[0], north_east[1]]
    return {
        "type": "FeatureCollection",
        "name": "lisbon_highways",
        "description": (
            "OpenStreetMap motorway/trunk/primary ways clipped to the Lisbon "
            "satellite scene crop (UTM 29N 473600-513600 E, "
            "4258000-4308000 N)."
        ),
        "source": "https://www.openstreetmap.org",
        "attribution": "(c) OpenStreetMap contributors, ODbL 1.0",
        "licence": "https://opendatacommons.org/licenses/odbl/1-0/",
        "query_timestamp": payload.get("osm3s", {}).get("timestamp_osm_base"),
        "crs": {
            "type": "name",
            "properties": {"name": "urn:ogc:def:crs:OGC:1.3:CRS84"},
        },
        "bbox": bbox,
        "features": features,
        "_way_count": way_count,
    }


def round_deg(easting: float, northing: float) -> list[float]:
    """Crop corners in WGS84 for the GeoJSON bbox member.

    The inverse projection is only used for this metadata field; a short
    iterative inverse keeps the script dependency-free.
    """
    lon = -9.14
    lat = 38.72
    for _ in range(12):
        e, n = wgs84_to_utm29(lat, lon)
        lon += (easting - e) / (111320.0 * math.cos(math.radians(lat)))
        lat += (northing - n) / 110574.0
    return [round(lon, 6), round(lat, 6)]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser.add_argument(
        "--out",
        default=os.path.join(root, "roads", "lisbon_highways.geojson"),
        help="GeoJSON output path (default: roads/lisbon_highways.geojson)",
    )
    parser.add_argument(
        "--bbox",
        default=DEFAULT_BBOX,
        help=f"Overpass (south,west,north,east) bbox (default: {DEFAULT_BBOX})",
    )
    parser.add_argument(
        "--timeout", type=float, default=240.0, help="HTTP timeout in seconds"
    )
    parser.add_argument(
        "--keep-raw",
        metavar="PATH",
        help="Also store the raw Overpass JSON at PATH (not committed)",
    )
    args = parser.parse_args()

    query = build_query(args.bbox)
    payload = download(query, args.timeout)
    if args.keep_raw:
        with open(args.keep_raw, "w", encoding="utf-8") as handle:
            json.dump(payload, handle)
        print(f"[roads] raw response: {args.keep_raw}")

    collection = convert(payload)
    way_count = collection.pop("_way_count")

    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    tmp = args.out + ".tmp"
    with open(tmp, "w", encoding="utf-8") as handle:
        json.dump(collection, handle, ensure_ascii=False, separators=(",", ":"))
        handle.write("\n")
    os.replace(tmp, args.out)

    counts: dict[str, int] = {}
    points = 0
    for feature in collection["features"]:
        highway = feature["properties"]["highway"]
        counts[highway] = counts.get(highway, 0) + 1
        points += len(feature["geometry"]["coordinates"])

    size_mb = os.path.getsize(args.out) / (1024.0 * 1024.0)
    print(f"[roads] wrote {args.out} ({size_mb:.2f} MiB)")
    print(f"[roads] {way_count} ways, {points} points")
    for key in sorted(counts):
        print(f"[roads]   {key:14s} {counts[key]:5d}")
    print("[roads] attribution: (c) OpenStreetMap contributors, ODbL 1.0")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
