# `osm/`

Real-world geodata for the satellite scenes, staged to `bin/osm/` by every
build and read by the loaders at runtime.

| Folder | Contents |
|---|---|
| `heightmaps/` | Satellite elevation rasters: the Lisbon EU-DEM v1.1 zips and the three Copernicus GLO-30 Madeira tiles. See [heightmaps/README.md](heightmaps/README.md). |
| `forest/` | OpenStreetMap woodland extracts for Lisbon and Madeira (`landuse=forest` / `natural=wood`, ODbL), rasterized into the placement mask that drives each scene forest. See [forest/README.md](forest/README.md). |

Both folders keep their provenance and regeneration instructions in their own
README: `scripts/fetch_madeira_dem.sh` and `scripts/fetch_osm_forest.py`.

The runtime resolves the staged copies from `bin/osm/` (the app runs with
`bin/` as its working directory) and also accepts the source-tree layout when
run from the repository root.
