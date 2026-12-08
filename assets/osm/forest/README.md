# OSM woodland data

OpenStreetMap woodland extracts for the two real-world scenes, used to constrain
the scene-local biome forests. Each file is a standard GeoJSON FeatureCollection
(`RFC 7946`, WGS84 / CRS84) of `Polygon` / `MultiPolygon` features clipped to
that scene's UTM crop.

| File | Scene | Crop | Features |
|---|---|---|---:|
| `lisbon_forest.geojson` | Lisbon | UTM 29N `473600–513600 E`, `4258000–4308000 N` | 4,023 |
| `madeira_forest.geojson` | Madeira | UTM 28N `277000–389000 E`, `3582500–3670500 N` | 749 |

## Provenance and licence

| Property | Value |
|---|---|
| Source | OpenStreetMap, queried through the Overpass API |
| Query | `way/relation["landuse"="forest"]` and `["natural"="wood"]` in the site bbox, `out geom tags` |
| Query timestamp | recorded in each file as `query_timestamp` |
| Licence | © OpenStreetMap contributors, ODbL 1.0 |
| Attribution | <https://www.openstreetmap.org/copyright> |

The extracts are adapted from OpenStreetMap data: multipolygon relations are
assembled into rings, holes are kept as inner rings, geometry is clipped to the
scene crop and coordinates are rounded to 6 decimals (~0.1 m). The full OSM
JSON is not committed; regenerate with the script below.

## Format

```json
{
  "type": "FeatureCollection",
  "name": "madeira_forest",
  "source": "https://www.openstreetmap.org",
  "attribution": "(c) OpenStreetMap contributors, ODbL 1.0",
  "licence": "https://opendatacommons.org/licenses/odbl/1-0/",
  "query_timestamp": "2026-12-07T12:29:03Z",
  "crs": {"type": "name", "properties": {"name": "urn:ogc:def:crs:OGC:1.3:CRS84"}},
  "bbox": [-17.369848, 32.357211, -16.190457, 33.167616],
  "features": [
    {
      "type": "Feature",
      "id": 1234567,
      "properties": {"osm_id": 1234567, "natural": "wood", "leaf_type": "broadleaved"},
      "geometry": {"type": "Polygon", "coordinates": [[[-17.0, 32.8], ...]]}
    }
  ]
}
```

`osm_id` is the OSM way or relation id; `landuse`, `natural`, `name`,
`leaf_type` and `leaf_cycle` are copied verbatim when present.

## Runtime use

`LisbonLoader` and `MadeiraLoader` load their scene file through
`OsmForestAreas`, which projects the rings to that scene's UTM zone and
rasterizes them into a 100 m `ForestMask`. The mask is passed to
`sceneforest::build` (`BuildSettings::forestMask`) and
`treeimpostor::findBiomeForests` only accepts coarse cells and final trunks
inside it, so the groves follow the mapped woods instead of a procedural noise
field. The placement still rejects water and cliffs, and the procedural
potential only carves clearings inside the mapped areas.

The mask also carries the **density** signal: `ForestMask::coverage(x, z, 600)`
returns the fraction of mapped woodland in a 600 m window (a summed-area table),
and the placement uses it to

- bias the coarse potential (+0.8 at full cover, -0.8 at none),
- weight the grove selection and the per-grove tree quota (component size x
  potential x cover), so solid forest blocks reach the 48-tree quota while thin
  strips keep a handful,
- anchor each grove on the densest cell of its OSM component (components can
  span kilometres), keep the trees in a 220 m core and pick them with a density
  tournament.

The 192-trees-per-family Lisbon budget (576 instances) and the
240-trees-per-family Madeira budget (720 instances) therefore land as dense
stands in the thick mapped forest and sparse ones at the edges, instead of an
even sprinkle over all mapped woodland.

## Current extracts

| Scene | Features | Rings | Woodland |
|---|---:|---:|---:|
| Lisbon | 4,023 | 4,023 | 252.9 km² (10.7% of the 2,000 km² crop) |
| Madeira | 749 | 749 | 161.0 km² (1.63% of the 9,856 km² crop) |

Lisbon is dominated by `natural=wood` (2,775) and `landuse=forest` (1,241),
including Monsanto, the Sintra-side woods and the eucalyptus/pine plantations
of the Tagus valley. Madeira is `natural=wood` (560) and `landuse=forest` (187),
i.e. the north-slope laurisilva and the island's plantations.

## Regeneration

```sh
./scripts/fetch_osm_forest.py                    # both sites
./scripts/fetch_osm_forest.py --site lisbon
./scripts/fetch_osm_forest.py --site madeira --keep-raw /tmp/madeira_forest.json
```

The script tries `overpass-api.de`, `overpass.kumi.systems` and
`overpass.private.coffee` in order, with retries, then assembles multipolygons
and clips the rings. The Makefile stages the whole `assets/osm/` tree to `bin/assets/osm/`
for the runtime application.
