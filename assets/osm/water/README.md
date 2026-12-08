# OSM inland-water data

OpenStreetMap water extracts for the two real-world scenes: lakes, ponds and
reservoirs as polygons, and rivers, streams and levadas/canals as centrelines.
Each file is a standard GeoJSON FeatureCollection (RFC 7946, WGS84 / CRS84)
clipped to that scene's UTM crop.

| File | Scene | Crop | Features |
|---|---|---|---:|
| `lisbon_water.geojson` | Lisbon | UTM 29N `473600–513600 E`, `4258000–4308000 N` | 1,463 |
| `madeira_water.geojson` | Madeira | UTM 28N `277000–389000 E`, `3582500–3670500 N` | 1,082 |

## Provenance and licence

| Property | Value |
|---|---|
| Source | OpenStreetMap, queried through the Overpass API |
| Query | `natural=water`, `landuse=reservoir`, `waterway=riverbank` and `waterway=river/stream/canal` in the site bbox, `out geom tags` |
| Query timestamp | recorded in each file as `query_timestamp` |
| Licence | © OpenStreetMap contributors, ODbL 1.0 |
| Attribution | <https://www.openstreetmap.org/copyright> |

The extracts are adapted from OpenStreetMap data: riverbank multipolygons are
assembled into rings, geometry is clipped to the scene crop and coordinates
are rounded to 6 decimals (~0.1 m). The full OSM JSON is not committed.

## Runtime use

`LisbonLoader` and `MadeiraLoader` load their file through `OsmWaterAreas`. The
reader:

- projects every ring and river vertex from WGS84 to the scene UTM zone,
- drops polygons smaller than 0.002 km² and centrelines shorter than 300 m,
- drops features whose DEM height is at or below 1 m, so the Tagus estuary and
  the Atlantic are left to the existing sea slabs,
- union-fills lakes and buffered river corridors into a 100 m `WaterMask`
  (`scripts/fetch_osm_water.py` stores the geometry; the runtime mask dilates
  river widths to 160–400 m so they remain visible at the 125/200 m terrain
  leaves).

`scenes/InlandWaterStamp` turns each lake ring into a thin polygon prism and
each river centreline into a ribbon at the sampled DEM water level. Lake
level is the highest shore sample, not the ring-centre sample: a single
centre height left sloping Madeira reservoirs buried. All
features are stamped into the scene's **transparent** layer with
`SimpleBrush(1)`. The same rings/centrelines (padded sideways and one terrain
leaf tall) are then subtracted from the opaque terrain with
`DeleteSignedDistanceOperation`, leaving a hollow so the water surface is
visible; the terrain material stays woodland/LandBrush. A 4 m radius boost
(default, `VULKAN_OSM_WATER_RADIUS=<metres>` to override) widens every lake
edge and river bank on both the water and the carve so the features survive
the 125/200 m terrain leaves.

## Regeneration

```sh
./scripts/fetch_osm_water.py                 # both sites
./scripts/fetch_osm_water.py --site lisbon
./scripts/fetch_osm_water.py --site madeira --keep-raw /tmp/madeira_water.json
```
