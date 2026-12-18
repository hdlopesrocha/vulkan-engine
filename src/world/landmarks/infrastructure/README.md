# `src/world/landmarks/infrastructure/`

Large structures and the OpenStreetMap area readers. Model compositions are
Vulkan-free and follow the `stamp` + `impostorSolids` contract in
[../README.md](../README.md); `OsmForestAreas` and `OsmWaterAreas` are
Vulkan-free source readers that feed the scene-local forest placement and the
inland-water terrain paint.

**API reference:** [API.md](API.md)

## Files

| File | Role |
|---|---|
| `Ponte25AbrilModel.hpp/.cpp` | Ponte 25 de Abril: 2,277.64 m total suspension bridge (98.64 + 483.42 + 1,012.88 + 483.42 + 2 x 99.64 m), 190.47 m towers, 70 m clearance, 24.5 m deck, Warren truss, two cable pairs, piers and anchorages. |
| `AquedutoAguasLivresModel.hpp/.cpp` | Aqueduto das Águas Livres monumental Alcântara arcade: documented 941 m / 35 arches / Arco Grande 65.29 m high and 28.86 m span; modelled as a 384.86 m representative 13-arch slice with piers, cornice, gallery, water channel and ventilation lanterns. |
| `ExtractSite.hpp` | UTM zone, scene origin and crop half extents of an OSM extract. |
| `OsmForestAreas.hpp/.cpp` | OSM `landuse=forest` / `natural=wood` GeoJSON polygon reader, UTM projection and `ForestMask` rasterization. |
| `OsmWaterAreas.hpp/.cpp` | OSM lakes/reservoirs/riverbanks and river/stream/canal GeoJSON reader, DEM-height filtering, UTM projection and union `WaterMask` rasterization. |

## Woodland mask

`OsmForestAreas` reads a scene's woodland extract (`assets/osm/forest/lisbon_forest.geojson`
or `assets/osm/forest/madeira_forest.geojson`), projects the standard GeoJSON
`Polygon`/`MultiPolygon` rings (holes kept) from WGS84 to the scene's UTM zone
and rasterizes them into a 100 m `ForestMask`. `LisbonLoader` and
`MadeiraLoader` pass that mask to `sceneforest::build` through
`BuildSettings::forestMask`; the biome placement
then grows groves only inside mapped woodland, replacing the grass-material gate
with a land/slope gate so the laurisilva can sit on the island's steep slopes.
The local woodland coverage (a summed-area query over the mask) also weights the
grove selection and the per-grove tree quota, so solid OSM forest blocks become
dense groves while thin strips stay sparse. The same mask paints the terrain
through `MadeiraBrush`/`LisbonBrush`: nodes whose cube centre falls inside the
mapped woods receive a forest-floor material, every other node keeps the
LandBrush sentinel. Without a mask (Main, Open World)
the historical biome placement is unchanged.

## Inland water

`OsmWaterAreas` reads `assets/osm/water/<scene>_water.geojson`, projects lake rings
and river centrelines to the scene UTM crop and drops features at or below 1 m
DEM height (the sea slabs already cover the Tagus and the Atlantic). Lakes and
buffered corridors are union-filled into a 100 m `WaterMask` for coverage
stats. The original rings/centrelines are also exposed through
`forEachLake`/`forEachRiver`; `src/world/scenes/InlandWaterStamp` turns them into thin
polygon/ribbon SDFs stamped into the scene's transparent layer with
`SimpleBrush(1)`, above the same DEM heights (rivers fill to the highest
terrain sample across their width, so the coarse terrain leaves cannot bury
them). The opaque terrain is left alone: subtracting the footprint makes the
octree SDF raymarch drop the refined region. River widths use
typical OSM channel sizes (6–16 m, `width` tags win, clamped to 1–120 m) for the
water mask; `InlandWaterStamp` stamps the ribbon at a fixed 48 m width (a wider
tag wins), while lakes get the full 28 m visibility radius.

See [assets/osm/forest/README.md](../../assets/osm/forest/README.md) and
[assets/osm/water/README.md](../../assets/osm/water/README.md) for extract provenance, counts
and regeneration commands.
