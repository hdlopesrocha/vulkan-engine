#!/usr/bin/env python3
"""Download real-world lakes and rivers from OpenStreetMap and write GeoJSON.

Writes one plain GeoJSON FeatureCollection per site, clipped to that scene's
UTM crop:

  * ``natural=water`` / ``landuse=reservoir`` / ``waterway=riverbank``
    polygons and multipolygons (lakes, reservoirs, wide riverbanks);
  * ``waterway=river`` / ``waterway=stream`` / ``waterway=canal`` ways.

The engine loads the files directly through ``OsmWaterAreas``; this script is
the reproducible source pipeline. Data: (c) OpenStreetMap contributors, ODbL
1.0. https://www.openstreetmap.org/copyright

Examples
--------
    ./scripts/fetch_osm_water.py                 # both sites
    ./scripts/fetch_osm_water.py --site lisbon
    ./scripts/fetch_osm_water.py --site madeira --keep-raw /tmp/madeira_water.json
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys

# The forest fetcher owns the site crops, projection helpers, Overpass mirror
# list and GeoJSON writer. Importing it keeps both extracts on one UTM/crop
# definition; `__main__` is guarded there.
from fetch_osm_forest import (  # noqa: E402
    SITES,
    USER_AGENT,
    clip_ring,
    collection,
    crop_bounds,
    download,
    in_crop,
    join_rings,
    report,
    round_deg,
    wgs84_to_utm,
    write_collection,
)

WATER_TAG_KEYS = (
    "natural",
    "water",
    "landuse",
    "waterway",
    "name",
    "width",
)

# Minimum inland feature size in the stored extract. The runtime repeats the
# filter against the DEM; this keeps the committed GeoJSON small.
MIN_LAKE_AREA_KM2 = 0.002
MIN_RIVER_LENGTH_KM = 0.30


def build_water_query(bbox: str) -> str:
    return (
        "[out:json][timeout:180];"
        "("
        f'way["natural"="water"]({bbox});'
        f'relation["natural"="water"]({bbox});'
        f'way["landuse"="reservoir"]({bbox});'
        f'relation["landuse"="reservoir"]({bbox});'
        f'way["waterway"="riverbank"]({bbox});'
        f'relation["waterway"="riverbank"]({bbox});'
        f'way["waterway"~"^(river|stream|canal)$"]({bbox});'
        ");"
        "out geom tags;"
    )


def utm_ring_area(ring) -> float:
    twice = 0.0
    for i, a in enumerate(ring):
        b = ring[(i + 1) % len(ring)]
        twice += a[0] * b[1] - b[0] * a[1]
    return abs(twice) * 0.5


def utm_line_length(points) -> float:
    total = 0.0
    for a, b in zip(points, points[1:]):
        total += math.hypot(b[0] - a[0], b[1] - a[1])
    return total


def properties_from(element) -> dict:
    properties = {"osm_id": int(element["id"])}
    tags = element.get("tags", {})
    for key in WATER_TAG_KEYS:
        if key in tags and tags[key] not in ("", None):
            properties[key] = tags[key]
    return properties


def water_way_feature(element, site: dict) -> dict | None:
    tags = element.get("tags", {})
    geometry = element.get("geometry")
    if not geometry or len(geometry) < 2:
        return None

    coords = [(float(p["lon"]), float(p["lat"])) for p in geometry]
    utm = [wgs84_to_utm(lat, lon, site["zone"]) for lon, lat in coords]

    waterway = tags.get("waterway")
    is_line = waterway in ("river", "stream", "canal")
    if is_line:
        if not any(in_crop(e, n, site) for e, n in utm):
            return None
        if utm_line_length(utm) < MIN_RIVER_LENGTH_KM * 1000.0:
            return None
        return {
            "type": "Feature",
            "id": int(element["id"]),
            "properties": properties_from(element),
            "geometry": {
                "type": "LineString",
                "coordinates": [[round(lon, 6), round(lat, 6)] for lon, lat in coords],
            },
        }

    if len(coords) < 3:
        return None
    if coords[0] != coords[-1]:
        coords.append(coords[0])
        utm.append(utm[0])

    if not any(in_crop(e, n, site) for e, n in utm):
        clipped = clip_ring(utm, site)
        if len(clipped) < 3 or utm_ring_area(clipped) < MIN_LAKE_AREA_KM2 * 1.0e6:
            return None
        ring = [list(round_deg(e, n, site)) for e, n in clipped]
    else:
        if utm_ring_area(utm) < MIN_LAKE_AREA_KM2 * 1.0e6:
            return None
        ring = [[round(lon, 6), round(lat, 6)] for lon, lat in coords]
    if ring[0] != ring[-1]:
        ring.append(ring[0])
    if len(ring) < 4:
        return None
    return {
        "type": "Feature",
        "id": int(element["id"]),
        "properties": properties_from(element),
        "geometry": {"type": "Polygon", "coordinates": [ring]},
    }


def water_relation_feature(element, site: dict) -> dict | None:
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
        utm = [wgs84_to_utm(lat, lon, site["zone"]) for lon, lat in ring]
        clipped = clip_ring(utm, site)
        if len(clipped) >= 3 and utm_ring_area(clipped) >= MIN_LAKE_AREA_KM2 * 1.0e6:
            lon_lat_rings.append([list(round_deg(e, n, site)) for e, n in clipped])
    if not lon_lat_rings:
        return None

    holes = []
    for ring in inner_rings:
        utm = [wgs84_to_utm(lat, lon, site["zone"]) for lon, lat in ring]
        clipped = clip_ring(utm, site)
        if len(clipped) >= 3:
            holes.append([list(round_deg(e, n, site)) for e, n in clipped])

    # The runtime water mask is a union of polygons and does not model holes;
    # keep holes in the GeoJSON for provenance and future polygon-aware water.
    lon_lat_rings[0] = [lon_lat_rings[0]] + holes
    if len(lon_lat_rings) == 1:
        geometry = {"type": "Polygon", "coordinates": lon_lat_rings[0]}
    else:
        geometry = {"type": "MultiPolygon", "coordinates": lon_lat_rings}
    return {
        "type": "Feature",
        "id": int(element["id"]),
        "properties": properties_from(element),
        "geometry": geometry,
    }


def convert_water(payload: dict, site: dict) -> dict:
    features = []
    for element in payload.get("elements", []):
        element_type = element.get("type")
        if element_type == "way":
            feature = water_way_feature(element, site)
        elif element_type == "relation":
            feature = water_relation_feature(element, site)
        else:
            continue
        if feature is not None:
            features.append(feature)
    features.sort(key=lambda feature: feature["id"])
    return collection(
        name=site["name"].replace("forest", "water"),
        description=(
            "OpenStreetMap natural=water / landuse=reservoir / waterway polygons "
            "and waterway=river|stream|canal centrelines clipped to the "
            f"{site['name'].split('_')[0].capitalize()} scene crop (ODbL)."
        ),
        payload=payload,
        features=features,
        site=site,
        feature_count=len(features),
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    parser.add_argument(
        "--site",
        choices=("all", *SITES),
        default="all",
        help="Scene to fetch (default: all)",
    )
    parser.add_argument("--out", help="Override the output path (single site only)")
    parser.add_argument("--timeout", type=float, default=300.0, help="HTTP timeout in seconds")
    parser.add_argument("--keep-raw", metavar="PATH", help="Also store the raw Overpass response")
    args = parser.parse_args()

    if args.out and args.site == "all":
        parser.error("--out needs a single --site")
    sites = SITES if args.site == "all" else {args.site: SITES[args.site]}

    for key, site in sites.items():
        payload = download(build_water_query(site["bbox"]), args.timeout)
        if args.keep_raw:
            path = f"{args.keep_raw}.{key}.json"
            with open(path, "w", encoding="utf-8") as handle:
                json.dump(payload, handle)
            print(f"[osm] raw response: {path}")
        output = convert_water(payload, site)
        out = args.out or os.path.join(root, "osm", "water", f"{key}_water.geojson")
        write_collection(out, output)
        report(out, output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
