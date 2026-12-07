# `models/infrastructure/`

Large structures and the OpenStreetMap woodland mask. Model compositions are
Vulkan-free and follow the `stamp` + `impostorSolids` contract in
[../README.md](../README.md); `OsmForestAreas` is a Vulkan-free source reader
that feeds the scene-local forest placement.

**API reference:** [API.md](API.md)

## Files

| File | Role |
|---|---|
| `Ponte25AbrilModel.hpp/.cpp` | Ponte 25 de Abril: 2,277.64 m total suspension bridge (98.64 + 483.42 + 1,012.88 + 483.42 + 2 x 99.64 m), 190.47 m towers, 70 m clearance, 24.5 m deck, Warren truss, two cable pairs, piers and anchorages. |
| `AquedutoAguasLivresModel.hpp/.cpp` | Aqueduto das Águas Livres monumental Alcântara arcade: documented 941 m / 35 arches / Arco Grande 65.29 m high and 28.86 m span; modelled as a 384.86 m representative 13-arch slice with piers, cornice, gallery, water channel and ventilation lanterns. |
| `ExtractSite.hpp` | UTM zone, scene origin and crop half extents of an OSM extract. |
| `OsmForestAreas.hpp/.cpp` | OSM `landuse=forest` / `natural=wood` GeoJSON polygon reader, UTM projection and `ForestMask` rasterization. |

## Woodland mask

`OsmForestAreas` reads a scene's woodland extract (`osm/forest/lisbon_forest.geojson`
or `osm/forest/madeira_forest.geojson`), projects the standard GeoJSON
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

See [osm/forest/README.md](../../osm/forest/README.md) for the extract provenance,
counts and regeneration command.
