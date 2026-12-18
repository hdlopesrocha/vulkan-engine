#!/usr/bin/env python3
"""Download real-world scene woodland from OpenStreetMap and write GeoJSON.

Writes one plain GeoJSON FeatureCollection per site, clipped to that scene's
UTM crop: every landuse=forest / natural=wood area, with multipolygon relations
assembled and inner rings (clearings) kept.

The engine loads the files directly; this script is the reproducible source
pipeline.  Data: (c) OpenStreetMap contributors, ODbL 1.0.
https://www.openstreetmap.org/copyright

Examples
--------
    ./scripts/fetch_osm_forest.py                 # both sites
    ./scripts/fetch_osm_forest.py --site lisbon
    ./scripts/fetch_osm_forest.py --site madeira --keep-raw /tmp/madeira_forest.json

The Overpass bbox of each site covers its scene crop; the crop filter uses the
UTM extents from src/world/scenes/LisbonGeoreference.hpp and src/world/scenes/MadeiraGeoreference.hpp
so the stored file matches the scene exactly.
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
# Scene crops. Keep in sync with src/world/scenes/<Scene>Georeference.hpp.
# ---------------------------------------------------------------------------
SITES = {
    "lisbon": {
        "name": "lisbon_forest",
        "zone": 29,
        "center_e": 493600.0,
        "center_n": 4283000.0,
        "image_w": 320,
        "image_h": 400,
        "pixel": 125.0,
        "bbox": "38.47,-9.31,38.93,-8.84",
        "out": ("assets", "osm", "forest", "lisbon_forest.geojson"),
        "description": (
            "OpenStreetMap landuse=forest and natural=wood areas clipped to the "
            "Lisbon satellite scene crop (UTM 29N 473600-513600 E, "
            "4258000-4308000 N)."
        ),
    },
    "madeira": {
        "name": "madeira_forest",
        "zone": 28,
        "center_e": 333000.0,
        "center_n": 3626500.0,
        "image_w": 560,
        "image_h": 440,
        "pixel": 200.0,
        "bbox": "32.30,-17.40,33.20,-16.20",
        "out": ("assets", "osm", "forest", "madeira_forest.geojson"),
        "description": (
            "OpenStreetMap landuse=forest and natural=wood areas clipped to the "
            "Madeira satellite scene crop (UTM 28N 277000-389000 E, "
            "3582500-3670500 N)."
        ),
    },
}

# `possible` mirrors: the first that answers a real extract wins.
OVERPASS_MIRRORS = (
    "https://overpass-api.de/api/interpreter",
    "https://overpass.kumi.systems/api/interpreter",
    "https://overpass.private.coffee/api/interpreter",
)

FOREST_TAG_KEYS = (
    "landuse",
    "natural",
    "name",
    "leaf_type",
    "leaf_cycle",
)

USER_AGENT = (
    "vulkan-engine-osm-forest/1.0 "
    "(reproducible OSM woodland extract for the engine scenes; ODbL attribution)"
)


def crop_bounds(site: dict) -> tuple[float, float, float, float]:
    half_e = 0.5 * site["pixel"] * site["image_w"]
    half_n = 0.5 * site["pixel"] * site["image_h"]
    return (
        site["center_e"] - half_e,
        site["center_e"] + half_e,
        site["center_n"] - half_n,
        site["center_n"] + half_n,
    )


# ---------------------------------------------------------------------------
# WGS84 -> UTM (no external dependencies)
# ---------------------------------------------------------------------------
def wgs84_to_utm(lat_deg: float, lon_deg: float, zone: int) -> tuple[float, float]:
    """Forward Transverse Mercator on WGS84 for a northern UTM zone."""
    a = 6378137.0
    f = 1.0 / 298.257223563
    k0 = 0.9996
    false_easting = 500000.0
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


def in_crop(easting: float, northing: float, site: dict) -> bool:
    e0, e1, n0, n1 = crop_bounds(site)
    return e0 <= easting <= e1 and n0 <= northing <= n1


# ---------------------------------------------------------------------------
# Crop clipping
# ---------------------------------------------------------------------------
def clip_ring(ring, site: dict):
    """Sutherland-Hodgman polygon clip against the scene crop (in UTM)."""
    if len(ring) < 3:
        return []
    e0, e1, n0, n1 = crop_bounds(site)

    def inside(point, edge):
        x, y = point
        if edge == 0:
            return x >= e0
        if edge == 1:
            return x <= e1
        if edge == 2:
            return y >= n0
        return y <= n1

    def intersect(a, b, edge):
        ax, ay = a
        bx, by = b
        if edge in (0, 1):
            x = e0 if edge == 0 else e1
            if abs(bx - ax) < 1e-12:
                return (x, ay)
            t = (x - ax) / (bx - ax)
            return (x, ay + t * (by - ay))
        y = n0 if edge == 2 else n1
        if abs(by - ay) < 1e-12:
            return (ax, y)
        t = (y - ay) / (by - ay)
        return (ax + t * (bx - ax), y)

    ring = list(ring)
    for edge in range(4):
        if not ring:
            break
        output = []
        previous = ring[-1]
        for current in ring:
            if inside(current, edge):
                if not inside(previous, edge):
                    output.append(intersect(previous, current, edge))
                output.append(current)
            elif inside(previous, edge):
                output.append(intersect(previous, current, edge))
            previous = current
        ring = output
    return ring


def join_rings(segments):
    """Stitch way fragments into closed rings, dropping degenerate ones."""
    rings = []
    pending = [list(segment) for segment in segments if len(segment) >= 2]
    while pending:
        ring = pending.pop(0)
        for _ in range(len(pending) + 1):
            if ring[0] == ring[-1] and len(ring) >= 4:
                break
            extended = False
            for index, other in enumerate(pending):
                if other[0] == ring[-1]:
                    ring.extend(other[1:])
                elif other[-1] == ring[-1]:
                    ring.extend(reversed(other[:-1]))
                elif other[-1] == ring[0]:
                    ring = other[:-1] + ring
                elif other[0] == ring[0]:
                    ring = list(reversed(other[1:])) + ring
                else:
                    continue
                pending.pop(index)
                extended = True
                break
            if not extended:
                break
        if ring[0] == ring[-1] and len(ring) >= 4:
            rings.append(ring)
    return rings


# ---------------------------------------------------------------------------
# Overpass download
# ---------------------------------------------------------------------------
def build_forest_query(bbox: str) -> str:
    return (
        "[out:json][timeout:180];"
        "("
        f'way["landuse"="forest"]({bbox});'
        f'way["natural"="wood"]({bbox});'
        f'relation["landuse"="forest"]({bbox});'
        f'relation["natural"="wood"]({bbox});'
        ");"
        "out geom tags;"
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
    if not raw.startswith(b"{"):
        # Overpass reports backend failures as a small XHTML document.
        text = raw.decode("utf-8", "replace")
        message = "Overpass error"
        for line in text.splitlines():
            if "Error</strong>" in line or "error:" in line:
                message = line.strip()[:200]
                break
        raise ValueError(message)
    payload = json.loads(raw)
    if "elements" not in payload:
        raise ValueError("Overpass response has no elements")
    return payload


def download(query: str, timeout: float) -> dict:
    last_error: Exception | None = None
    for attempt in range(3):
        for url in OVERPASS_MIRRORS:
            try:
                print(f"[osm] POST {url}", flush=True)
                payload = post_overpass(url, query, timeout)
                print(
                    f"[osm] {len(payload['elements'])} elements "
                    f"({payload.get('osm3s', {}).get('timestamp_osm_base', '?')})",
                    flush=True,
                )
                return payload
            except (urllib.error.URLError, TimeoutError, ValueError, json.JSONDecodeError) as exc:
                last_error = exc
                print(f"[osm]   failed: {exc}", file=sys.stderr, flush=True)
        if attempt < 2:
            print("[osm] retrying all mirrors in 15 s", file=sys.stderr, flush=True)
            time.sleep(15.0)
    raise SystemExit(f"[osm] every Overpass mirror failed: {last_error}")


# ---------------------------------------------------------------------------
# GeoJSON conversion
# ---------------------------------------------------------------------------
def round_deg(easting: float, northing: float, site: dict):
    """Inverse-project a UTM point for the clipped-ring fallback."""
    lon = -16.78
    lat = 32.77
    if site["zone"] == 29:
        lon, lat = -9.14, 38.72
    for _ in range(12):
        e, n = wgs84_to_utm(lat, lon, site["zone"])
        lon += (easting - e) / (111320.0 * math.cos(math.radians(lat)))
        lat += (northing - n) / 110574.0
    return lon, lat


def forest_way_feature(element, site: dict) -> dict | None:
    geometry = element.get("geometry")
    if not geometry or len(geometry) < 3:
        return None
    coords = [(float(p["lon"]), float(p["lat"])) for p in geometry]
    if coords[0] != coords[-1]:
        coords.append(coords[0])
    utm = [wgs84_to_utm(lat, lon, site["zone"]) for lon, lat in coords]
    if not any(in_crop(e, n, site) for e, n in utm):
        clipped = clip_ring(utm, site)
        if len(clipped) < 3:
            return None
        ring = [list(round_deg(e, n, site)) for e, n in clipped]
    else:
        ring = [[round(lon, 6), round(lat, 6)] for lon, lat in coords]
    if ring[0] != ring[-1]:
        ring.append(ring[0])
    if len(ring) < 4:
        return None
    return feature_from(element, ring)


def forest_relation_feature(element, site: dict) -> dict | None:
    outers = []
    inners = []
    for member in element.get("members", []):
        if member.get("type") != "way" or "geometry" not in member:
            continue
        geometry = member["geometry"]
        if len(geometry) < 2:
            continue
        segment = [(float(p["lon"]), float(p["lat"])) for p in geometry]
        if member.get("role") == "inner":
            inners.append(segment)
        else:
            outers.append(segment)
    outer_rings = [ring for ring in join_rings(outers) if len(ring) >= 4]
    if not outer_rings:
        return None
    inner_rings = [ring for ring in join_rings(inners) if len(ring) >= 4]

    lon_lat_rings = []
    for ring in outer_rings:
        clipped = clip_ring(
            [wgs84_to_utm(lat, lon, site["zone"]) for lon, lat in ring], site)
        if len(clipped) >= 3:
            lon_lat_rings.append([list(round_deg(e, n, site)) for e, n in clipped])
    if not lon_lat_rings:
        return None

    holes = []
    for ring in inner_rings:
        clipped = clip_ring(
            [wgs84_to_utm(lat, lon, site["zone"]) for lon, lat in ring], site)
        if len(clipped) >= 3:
            holes.append([list(round_deg(e, n, site)) for e, n in clipped])

    # Attach holes to the first ring; forest multipolygons in this extract are
    # simple single-outer areas.
    lon_lat_rings[0] = [lon_lat_rings[0]] + holes
    if len(lon_lat_rings) == 1:
        geometry = {"type": "Polygon", "coordinates": lon_lat_rings[0]}
    else:
        geometry = {"type": "MultiPolygon", "coordinates": lon_lat_rings}

    properties = {"osm_id": int(element["id"])}
    tags = element.get("tags", {})
    for key in FOREST_TAG_KEYS:
        if key in tags and tags[key] not in ("", None):
            properties[key] = tags[key]
    return {
        "type": "Feature",
        "id": int(element["id"]),
        "properties": properties,
        "geometry": geometry,
    }


def feature_from(element, ring) -> dict:
    tags = element.get("tags", {})
    properties = {"osm_id": int(element["id"])}
    for key in FOREST_TAG_KEYS:
        if key in tags and tags[key] not in ("", None):
            properties[key] = tags[key]
    return {
        "type": "Feature",
        "id": int(element["id"]),
        "properties": properties,
        "geometry": {"type": "Polygon", "coordinates": [ring]},
    }


def convert_forest(payload: dict, site: dict) -> dict:
    features = []
    for element in payload.get("elements", []):
        element_type = element.get("type")
        if element_type == "way":
            feature = forest_way_feature(element, site)
        elif element_type == "relation":
            feature = forest_relation_feature(element, site)
        else:
            continue
        if feature is not None:
            features.append(feature)
    features.sort(key=lambda feature: feature["id"])
    return collection(
        name=site["name"],
        description=site["description"],
        payload=payload,
        features=features,
        site=site,
        feature_count=len(features),
    )


def collection(name, description, payload, features, site, feature_count) -> dict:
    e0, e1, n0, n1 = crop_bounds(site)
    south_west = round_deg(e0, n0, site)
    north_east = round_deg(e1, n1, site)
    return {
        "type": "FeatureCollection",
        "name": name,
        "description": description,
        "source": "https://www.openstreetmap.org",
        "attribution": "(c) OpenStreetMap contributors, ODbL 1.0",
        "licence": "https://opendatacommons.org/licenses/odbl/1-0/",
        "query_timestamp": payload.get("osm3s", {}).get("timestamp_osm_base"),
        "crs": {
            "type": "name",
            "properties": {"name": "urn:ogc:def:crs:OGC:1.3:CRS84"},
        },
        "bbox": [south_west[0], south_west[1], north_east[0], north_east[1]],
        "features": features,
        "_feature_count": feature_count,
    }


def write_collection(path: str, output: dict) -> None:
    output = dict(output)
    output.pop("_feature_count", None)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as handle:
        json.dump(output, handle, ensure_ascii=False, separators=(",", ":"))
        handle.write("\n")
    os.replace(tmp, path)


def report(path: str, output: dict) -> None:
    size_mb = os.path.getsize(path) / (1024.0 * 1024.0)
    print(f"[osm] wrote {path} ({size_mb:.2f} MiB)")
    print(f"[osm] {output['_feature_count']} features")
    counts: dict[str, int] = {}
    for feature in output["features"]:
        properties = feature["properties"]
        value = properties.get("landuse", properties.get("natural", "?"))
        counts[value] = counts.get(value, 0) + 1
    for value in sorted(counts):
        print(f"[osm]   {value:14s} {counts[value]:5d}")
    print("[osm] attribution: (c) OpenStreetMap contributors, ODbL 1.0")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser.add_argument(
        "--site",
        choices=("all", *SITES),
        default="all",
        help="Scene to fetch (default: all)",
    )
    parser.add_argument(
        "--out",
        help="Override the output path (single site only)",
    )
    parser.add_argument(
        "--timeout", type=float, default=300.0, help="HTTP timeout in seconds"
    )
    parser.add_argument(
        "--keep-raw",
        metavar="PATH",
        help="Also store the raw Overpass response at PATH (site suffix added)",
    )
    args = parser.parse_args()

    if args.out and args.site == "all":
        parser.error("--out needs a single --site")
    sites = SITES if args.site == "all" else {args.site: SITES[args.site]}

    for key, site in sites.items():
        payload = download(build_forest_query(site["bbox"]), args.timeout)
        if args.keep_raw:
            path = f"{args.keep_raw}.{key}.json"
            with open(path, "w", encoding="utf-8") as handle:
                json.dump(payload, handle)
            print(f"[osm] raw response: {path}")
        output = convert_forest(payload, site)
        out = args.out or os.path.join(root, *site["out"])
        write_collection(out, output)
        report(out, output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
