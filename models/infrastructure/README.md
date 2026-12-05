# `models/infrastructure/`

Large structures and the Lisbon road network. Model compositions are
Vulkan-free and follow the `stamp` + `impostorSolids` contract in
[../README.md](../README.md); `LisbonRoads` is a Vulkan-free source reader and
octree stamper.

**API reference:** [API.md](API.md)

## Files

| File | Role |
|---|---|
| `Ponte25AbrilModel.hpp/.cpp` | Ponte 25 de Abril: 2,277.64 m total suspension bridge (98.64 + 483.42 + 1,012.88 + 483.42 + 2 x 99.64 m), 190.47 m towers, 70 m clearance, 24.5 m deck, Warren truss, two cable pairs, piers and anchorages. |
| `AquedutoAguasLivresModel.hpp/.cpp` | Aqueduto das Águas Livres monumental Alcântara arcade: documented 941 m / 35 arches / Arco Grande 65.29 m high and 28.86 m span; modelled as a 384.86 m representative 13-arch slice with piers, cornice, gallery, water channel and ventilation lanterns. |
| `HighwayClass.hpp` | OSM highway class retained by the road reader (`Motorway`, `Trunk`, `Primary`, their `_link` ramps and the `Count` sentinel). |
| `LisbonRoads.hpp/.cpp` | Dependency-free GeoJSON reader, WGS84 → UTM 29N → scene projection and the additive asphalt-bench stamper for the OSM main-highway network. |

## Road data

`LisbonRoads` reads the plain GeoJSON FeatureCollection in
`roads/lisbon_highways.geojson`, produced by
`scripts/fetch_lisbon_roads.py` from OpenStreetMap
(© OpenStreetMap contributors, ODbL). It keeps motorway/trunk/primary and
their `_link` variants clipped to the scene crop.

Real carriageway widths come from the class defaults widened by the OSM
`lanes` tag: 28 m motorway / 3.6 m lanes, 24 m trunk / 3.5 m, 20 m primary /
3.4 m, links 10–12 m, capped at 44 m. The stamped bench adds a 4 m shoulder on
each side. Stamping is one additive pass into the opaque terrain octree:

1. Each polyline point samples a 3×3 DEM neighbourhood at the bench half-width
   and keeps the maximum, then the run is smoothed and lifted 0.8 m. This keeps
   the bench top above the coarse 125 m terrain across its whole width.
2. The bench prism (road surface down 30 m) carries `Asphalt_001`; its top face
   is the carriageway plus shoulders. There is no cutting pass, so no thin
   slit can open through the coarse leaves.

Major roads (motorway/trunk and their ramps) use 16 m leaves, primary roads
32 m; the road network adds no octree root and shares the terrain layer and
raymarch budget. The wide Lisbon scene measures 2.43M nodes with the global
tree layers against the 3.15M cap (~0.7M headroom); the road pass alone adds
about 341k nodes. Tunnels and bridges stay in the GeoJSON with their OSM tags
but are not stamped: a tunnel has no visible surface, and a DEM-following deck
would sink into the Tagus. Their approach roads still connect, and the Ponte
25 de Abril crossing has its own landmark layer. `VULKAN_LISBON_ROADS=0` disables the network;
`VULKAN_LISBON_ROAD_TILE` / `VULKAN_LISBON_ROAD_MINOR_TILE` override the two
leaf sizes for A/B runs.
