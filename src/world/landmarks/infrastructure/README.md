# `src/world/landmarks/infrastructure/`

Large infrastructure landmark data plus OpenStreetMap area readers. Ponte 25
de Abril and Aqueduto das Águas Livres are `.vkmodel` documents in
[`assets/models/`](../../../../assets/models/README.md); there are no C++
model classes here. `OsmForestAreas` and `OsmWaterAreas` are Vulkan-free
GeoJSON readers used by satellite-DEM scenes for woodland/inland-water masks.

**API reference:** [API.md](API.md)

| File | Role |
|---|---|
| `ExtractSite.hpp` | UTM zone, scene origin and crop half extents of an OSM extract. |
| `OsmForestAreas.hpp/.cpp` | OSM woodland polygon reader, UTM projection and `ForestMask` rasterization. |
| `OsmWaterAreas.hpp/.cpp` | OSM lakes/rivers/canals reader, DEM-height filtering, UTM projection and union `WaterMask` rasterization. |

Landmark documents:

- `assets/models/ponte-25-abril.vkmodel` — 1,012.88 m main span, 190.47 m
  towers, truss, two cable pairs, piers and anchorages.
- `assets/models/aqueduto-aguas-livres.vkmodel` — 13-arch representative
  arcade slice with piers, cornice/gallery, channel and lanterns.

Placement coordinates, yaw, hand-off distances and seeds live in
`assets/scenes/lisbon.vkscene` (`sceneConfiguration.models`).

## Woodland mask and inland water

`OsmForestAreas`/`OsmWaterAreas` are fed by paths from the scene document
(`forestData`, `waterData`); `LisbonTerrain`/`MadeiraTerrain` pass the woodland
mask into `sceneforest::build()` and paint mapped woodland with
`LisbonBrush`/`MadeiraBrush`. Inland lakes are stamped as transparent water
prisms through `src/world/scenes/InlandWaterStamp::stampInlandWater`; rivers
are painted into the opaque terrain octree with
`InlandWaterStamp::paintInlandRivers` (`RiverPaintBrush` + material-only
`PaintSignedDistanceOperation`) and shaded as flowing procedural water over the
terrain surface by `shaders/includes/octree/RiverSurface.glsl`. See
[assets/osm/forest/README.md](../../../../assets/osm/forest/README.md) and
[assets/osm/water/README.md](../../../../assets/osm/water/README.md).
