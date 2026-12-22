# `src/world/landmarks/infrastructure/` API

The Ponte 25 de Abril and Aqueduto das Águas Livres models are versioned
`.vkmodel` documents executed by
[`../document/API.md`](../document/API.md); placement is authored in
`assets/scenes/lisbon.vkscene`.

- `ExtractSite` (`ExtractSite.hpp`): `name`, `utmZone`, `centerEasting`, `centerNorthing`, `extentX`, `extentZ`.
- `OsmForestAreas` (`OsmForestAreas.hpp`): `OsmForestAreas(ExtractSite, double cellSize)`; `load(path, error)`, `stats()`, `mask()`, `empty()`, `static resolveDataPath(path)`.
- `OsmWaterAreas` (`OsmWaterAreas.hpp`): `OsmWaterAreas(ExtractSite, HeightFunction&, float rasterPixelSize, float roadWidth)`; `load(path, error)`, `stats()`, `mask()`, `empty()`, `forEachLake()`, `forEachRiver()`, `static resolveDataPath(path)`.
