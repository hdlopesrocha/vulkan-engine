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

`LisbonTerrain` and `MadeiraTerrain` load their file through `OsmWaterAreas`. The
reader:

- projects every ring and river vertex from WGS84 to the scene UTM zone,
- drops polygons smaller than 0.002 km² and centrelines shorter than 300 m,
- drops features whose DEM height is at or below 1 m, so the Tagus estuary and
  the Atlantic are left to the existing sea slabs,
- union-fills lakes and buffered river corridors into a 100 m `WaterMask`
  (`scripts/fetch_osm_water.py` stores the geometry; river widths default to
  typical OSM channels of 6–16 m, with `width` tags winning and clamped to
  1–120 m).

`scenes/InlandWaterStamp` splits the two feature types:

- **Lakes/reservoirs** become thin water polygon prisms stamped into the
  scene's **transparent** layer on 8 m tiles with `SimpleBrush(1)`. Lake level
  is the highest shore sample, not the ring-centre sample: a single centre
  height left sloping Madeira reservoirs buried. Lakes get the full 28 m
  radius boost (4 m base + 24 m extra; `VULKAN_OSM_WATER_RADIUS=<metres>` to
  override) so small features cover a stamp tile. The opaque terrain is not
  cut.
- **Rivers/streams/levadas** are painted into the **opaque terrain octree**
  with `paintInlandRivers()` and `PaintSignedDistanceOperation`, which only
  repaints material/HSV and leaves every stored terrain SDF value unchanged
  (no carving, no transparent water-layer ribbon). Centrelines longer than
  500 m are resampled every 10 m, widened to at least `riverPaint.width`
  (default 48 m; a wider OSM `width` tag wins) and swept as a vertical ribbon
  slab covering the terrain surface across the corridor, painted at the
  `riverPaint.tile` lattice (default 8 m). `RiverPaintBrush` preserves the
  underlying woodland/`LandBrush` terrain material and writes the reserved HSV
  marker `(-720, 4, 4)`; `shaders/includes/octree/RiverSurface.glsl` composites a
  continuous 3D procedural water texture on top of the terrain texture and
  advects it downhill (`normalize(geomN.xz)`) with scene time (`sky.windTime`)
  and slope-scaled speed, with foam, wet banks, ripple normals, lowered
  roughness and Fresnel reflection response.

`sceneConfiguration.riverPaint` in `lisbon.vkscene`/`madeira.vkscene` accepts
`{enabled, width, flowSpeed, waterColor, foam, wetness, tile}` (defaults
`true, 48, 2.4, [0.045,0.095,0.115], 1, 1, 8`). `VULKAN_NO_INLAND_WATER`
(non-zero first character) skips both lake stamping and river painting for
headless load-time A/B runs.

## Regeneration

```sh
./scripts/fetch_osm_water.py                 # both sites
./scripts/fetch_osm_water.py --site lisbon
./scripts/fetch_osm_water.py --site madeira --keep-raw /tmp/madeira_water.json
```
