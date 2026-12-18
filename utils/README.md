# `utils/`

The remaining Vulkan-free support layer used by the application, the headless
server and the offline exporters: scene layers/impostors/foliage assets,
renderer-independent catalogues, Blender export, brush/grass helpers, raymarch
tables and the file/network helpers those paths need, including the OSM area masks. The scene documents,
loaders and application-side scene lifecycle now live in
[scenes/](../scenes/README.md).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Layer.hpp`, `LayerImpostor.hpp`, `LayerImpostorAtlas.hpp`, `LayerImpostorInstance.hpp`, `LayerFoliage.hpp`, `LayerRendererType.hpp` | One scene layer (octree + renderer kind + independent Render/Impostor gates, plus the app-global flag used by the shared biome tree layers), the immutable shared CPU billboard atlas (premultiplied albedo + mip chain, plus the normal/leaf-mask/AO shading atlas), one world placement per baked instance, and the leaf-card asset with one shared per-model card set, per-layer tint and the source tree/transforms used to rebuild it. |
| `TestShape.hpp` | Procedural test-shape enum used by the UI and `scenes/TestObjectCatalog`; adding a value also needs a display name and a catalogue `applyTestObjectAt` case. `Cube = 0` is the default/first Test shape (128 m box, triplanar mapping, default brush 7); pre-existing entries follow in their original order (index shifted by one). Includes `CompositeBrush` (recursive smooth union), `GrassSandSphere` (50/50 Grass/Sand Texture Mixer brush), `CompositeBlend` (linear Blend of a sphere and box), `VideoSphere1`/`VideoSphere2`/`VideoSphere3` and `VideoCube1`/`VideoCube2`/`VideoCube3` (one analytic-SDF raymarched sphere or cube per video-array slot), `Text` (one extruded font glyph using the shared font-to-SDF path; see `types/TestTextConfig.hpp`), `RevolveX` (the font glyph X revolved around its vertical axis through `text::GlyphProfile2D`), `RevolvedVesica`, `TriangularPrism`, `HexagonalPrism`, `Prism3`..`Prism10` (generic regular N-sided prisms, N=3..10, keeping the earlier two prism definitions), `CappedTorus`, `ChainLink` and the twisted-cube `Twist` shape. |
| `TreeShapeCatalog.hpp` | `TestShape` -> `tree::TreePreset` mapping plus the `isTreeShape`/`treePresetForShape`/`testShapeForTreePreset` helpers. |
| `TreeBiomeFamily.hpp`, `TreeBiomePlacementProfile.hpp`, `TreeBiomeCatalog.hpp` | Three tree families x three generations: the family enum and its display/layer names, the per-family biome placement profile type, and the catalogue helpers (placement profile, bark/trunk material, realistic metre world heights, height-scaled forest-LOD leaf size, forest-LOD parameters). |
| `ForestMask.hpp/.cpp` | Georeferenced 1-bit area mask: world-space XZ rings filled with the even-odd rule (holes supported), rasterized once into a grid and queried in constant time. It is the `BuildSettings::forestMask` gate that keeps scene forests inside OpenStreetMap woodland. |
| `WaterMask.hpp/.cpp` | Georeferenced 1-bit inland-water mask: lake polygons and buffered river/stream/canal corridors are union-filled into a grid and queried in constant time. It is the fast coverage/statistics view of the OSM inland-water extract; the transparent-layer water SDFs are stamped from the extracted rings/centrelines. |
| `GeoJsonValue.hpp/.cpp` | Minimal dependency-free JSON document model and parser for the trusted GeoJSON extracts (`assets/osm/forest/`, `assets/osm/water/`); reports malformed input as an error and keeps property order. |
| `UtmProjection.hpp/.cpp` | Forward Transverse Mercator (WGS84 -> UTM, northern zone) shared by the OSM forest reader; matches the fetch script under `scripts/`. |
| `TreeImpostor.hpp/.cpp`, `TreeImpostorSpot.hpp`, `TreeImpostorSolid.hpp`, `TreeImpostorForestPatch.hpp`, `TreeImpostorFamilyForest.hpp` | Sphere-limited map placement and CPU baking/placement of the nine 12x4-view billboard atlases: tree spots, canonical landmark solids (nested `Solid::Shape`), cohesive forest patches and the per-family forest layout. `findBiomeForests` scatters one tree per 32 m woodland cell when an OSM mask is present (hash-split across the three families, jittered inside the cell) and otherwise falls back to cohesive grove patches (or the same 32 m lattice when `fullDensity` is enabled, as Main/Open World do); it takes an optional `MaterialVegetationContext` that replaces the legacy `landbrush::treeDensity`/spacing constants with the Material Group vegetation rules (density, spacing, clearings/clustering, scale). `bakeAtlas` has a second overload taking an explicit leaf-atlas cell-pair base (0/2/4) for desert plants. The bake draws the branch skeleton plus leaf cards sampled from `assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`, records unlit linear albedo, a tree-space canopy normal with leaf-normal detail, leaf/trunk coverage and depth AO, and generates the premultiplied mip chain. No SDF leaf volume is baked. |
| `BlenderExport.hpp/.cpp` | Offline `.glb`/`.blend` export of the tessellated octree, including materials, grass, water and SDF effect proxies. |
| `GltfWriter.hpp/.cpp` | Minimal self-contained glTF 2.0 binary writer: aligned buffer views, triangle/point primitives, embedded images, PBR materials and float custom attributes. |
| `WsClient.hpp/.cpp`, `WsSha1.hpp` | Blocking masked WebSocket client with fragmentation, ping/pong and gzip payloads; shared RFC 6455 SHA-1/Base64 handshake helper. |
| `GraphicsSettingsCommand.hpp` | Applies the `Maximum`/`Minimal` graphics presets to global `Settings`; Minimal (the default) leaves only the primary octree Solid/Water march on the flat base SDF (tessellation and the true-displacement/3D procedural SDF CSG master off), disables every secondary ray-march technique, wind trails and grass (trees stay), Maximum enables them all plus displacement and tessellation. MyApp additionally switches the renderer-owned atmospheric-rays and wind masters, selects the boot preset headlessly with `VULKAN_GRAPHICS_QUALITY=maximum|minimal` (applied after the Minimal default and after scene loads), and lets explicit headless gate overrides (including `VULKAN_DISPLACEMENT=0|1`) win over the preset. Per-layer water values and `textureArraySize` are left untouched. |
| `Brush3dManager.hpp`, `BrushControlMode.hpp`, `BrushPaintMode.hpp`, `BrushDragMode.hpp` | Brush entry list, selection and the shared control/paint/drag modes used by the radial menu and brush panels. |
| `VegetationClump.hpp` | Header-only deterministic world-space vegetation clumping field (`vegetation::clumpAt(x,y,z)` / `vec3` in [0.55,1]), mirrored by `shaders/includes/vegetation/VegetationClump.glsl` for the `VegetationClump` debug view and consumed by `app/VegetationSampler.cpp` placement. |
| `GrassPlacement.hpp/.cpp`, `GrassInstance.hpp` | Deterministic CPU grass placement and biome gate, the offline twin of `VegetationPlacement.comp`, plus the resolved tuft placement type. Each `Instance` carries the dominant terrain material under the tuft (`material`) in addition to position/normal/variant/rotation, so the renderer can pack it into the instance normal's `.w` for the texture-driven blade tint without extra placement data. |
| `LandBrush.hpp/.cpp` | CPU terrain material classification for the LandBrush sentinel and normal brushes, the twin of `LandBrush.glsl`. |
| `OctreeRaymarchTable.hpp/.cpp`, `OctreeRaymarchNode.hpp`, `OctreeRaymarchRoot.hpp` | CPU-side flattened SDF raymarch table and its shader-mirrored node/root layouts. The table also carries host-only build provenance (`incrementalSafe`, `layerSignature`), per-layer/active procedural brush base lists and raw brush-index lists collected while building/splicing slices (sorted, MSB stripped/stripped-preserved as appropriate; never uploaded) and a deterministic byte hash for full-vs-incremental verification. |
| `RaymarchDirtyRegion.hpp`, `RaymarchBuildMode.hpp` | The paint funnel's dirty layer + world AABB (or whole-layer fallback) consumed by the incremental table/vegetation revision, and the full-vs-incremental build mode the worker reports back for the publish log. |
| `FileReader.hpp/.cpp` | Static whole-file loader returning `std::vector<char>`. |

## Notes

- The folder is deliberately Vulkan-free: the Blender exporter and
  `bin/server` reuse it without linking the renderer. The scene documents and
  loaders now live in [scenes/README.md](../scenes/README.md); they consume the
  layer and raymarch types defined here.
- `Layer` keeps the Render (`enabled`) and Impostor (`impostorEnabled`) gates
  independent. Chunk-meshed layers use the Render gate alone. Impostor-backed
  layers (the shared biome trees and the Lisbon landmarks) draw real geometry
  at every distance when only Render is on, billboards at every distance when
  only Impostor is on, and the automatic near/far hand-off when both are on;
  with both off neither representation is drawn. The real SDF root stays in
  the raymarch table in every mode, so the toggles only change visibility bits
  and the per-asset billboard near-cull distance.
- `GrassPlacement` and `LandBrush` must stay in sync with their GLSL twins; both mask the procedural brush MSB when classifying or looking up the grass mask and preserve it on resolved Land materials;
  `scenes/SceneMaterialTable` must match the texture-array layer order.
- Material-driven placement is optional and CPU-side.
  `treeimpostor::findBiomeForests` uses the supplied
  `MaterialVegetationContext` for the tree density (`density.w`), per-grove
  spacing (`ForestConfiguration::minSpacing`, clamped to 2-60 m), the
  deterministic clearing/clustering gate, the `minNormalY` slope gate and the
  per-spot scale range (`scaleMin`/`scaleMax` instead of the legacy 0.80-1.20).
  Without a context it keeps the historical `landbrush::treeDensity` and
  spacing constants, which is still the Lisbon/Madeira scene-forest path. Grass
  uses the same mix at node level: `MyApp` evaluates `density.x` once per
  raymarch node and scales that node's area-weighted blade slots, so the mix is
  never recomputed per blade.
- A brush edit records one dirty layer + world AABB (`RaymarchDirtyRegion`).
  `scenes/LocalScene::buildRaymarchTableIncremental` rebuilds that layer's
  contiguous BFS slice, splices it into a copy of the published table, patches
  the shifted absolute child bases and later layer roots, and falls back to the
  full walk on any cap, layer-list or structural precondition it cannot prove.
  The untouched layers stay byte-identical, so a full rebuild of the same state
  is the reference (`VULKAN_RAYMARCH_VERIFY=1` compares both and logs
  `VERIFY MATCH`).
- A tree impostor colour atlas is 3072x1024 RGBA8 (12.0 MiB); the full
  12-level premultiplied mip chain is 16.0 MiB, and the half-resolution
  shading atlas (octahedral normal + leaf mask + AO) adds 3.0 MiB. The Main
  scene's nine layers cost about 144 MiB + 27 MiB in the CPU assets and another
  171 MiB in the mirrored GPU images. The bake reads
  `assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png` relative to
  the working directory (the app runs from `bin/`); a missing leaf atlas leaves
  the bake with branches only. The three 2048x1024 maps are cached
  once per process (24 MiB total) and shared by every layer bake.
- `WsClient` is not internally synchronized; `scenes/RemoteScene` gives it a
  single owner. The wire format is documented in
  [docs/specs/agent-api.md](../docs/specs/agent-api.md). Export details live in
  [docs/specs/blender_export.md](../docs/specs/blender_export.md).
