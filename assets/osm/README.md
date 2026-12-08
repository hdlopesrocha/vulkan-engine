# `assets/osm/`

Real-world geodata for the satellite scenes, staged to `bin/assets/osm/` by every
build and read by the loaders at runtime.

| Folder | Contents |
|---|---|
| `heightmaps/` | Satellite elevation rasters: the Lisbon EU-DEM v1.1 zips and the three Copernicus GLO-30 Madeira tiles. See [heightmaps/README.md](heightmaps/README.md). |
| `forest/` | OpenStreetMap woodland extracts for Lisbon and Madeira (`landuse=forest` / `natural=wood`, ODbL), rasterized into the placement mask that drives each scene forest. See [forest/README.md](forest/README.md). |
| `water/` | OpenStreetMap inland-water extracts for Lisbon and Madeira (`natural=water`, `landuse=reservoir`, `waterway=riverbank` polygons and `waterway=river/stream/canal` centrelines, ODbL), rasterized into a union water mask that paints each scene's inland water. See [water/README.md](water/README.md). |

Each folder keeps its provenance and regeneration instructions in their own
README: `scripts/fetch_madeira_dem.sh`, `scripts/fetch_osm_forest.py` and
`scripts/fetch_osm_water.py`.

The runtime resolves the staged copies from `bin/assets/osm/` (the app runs with
`bin/` as its working directory) and also accepts the source-tree layout when
run from the repository root.
