# `src/world/landmarks/infrastructure/` API

The Ponte 25 de Abril and Aqueduto das Águas Livres models are versioned
`.vkmodel` documents executed by
[`../document/API.md`](../document/API.md); placement is authored in
`assets/scenes/lisbon.vkscene`.

- `ExtractSite` (`ExtractSite.hpp`): `name`, `utmZone`, `centerEasting`, `centerNorthing`, `extentX`, `extentZ`.
- `OsmForestAreas` (`OsmForestAreas.hpp`): `OsmForestAreas(ExtractSite, double cellSize)`; `load(path, error)`, `stats()`, `mask()`, `empty()`, `static resolveDataPath(path)`.
- `OsmWaterAreas` (`OsmWaterAreas.hpp`): `OsmWaterAreas(ExtractSite, const HeightFieldSurface&, float cellSize = 100.0f, float minInlandHeight = 1.0f)`; `load(path, error)`, `stats()`, `mask()`, `empty()`, `forEachLake(fn)`, `forEachRiver(fn)`, `static resolveDataPath(path)`. Stats: `features`, `polygons`, `corridors`, `points`, `lakeAreaKm2`, `riverLengthKm`, `coverage`. Callbacks receive world-space XZ geometry (X east, Z south); lakes are closed outer rings, rivers are open centrelines with a scene width in metres.
