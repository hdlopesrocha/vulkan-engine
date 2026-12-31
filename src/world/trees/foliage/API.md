# `src/world/trees/foliage/` API

Public CPU surface of the leaf-card foliage builder: settings, the optional
card-LOD policy, atlas cell / family enums, the world-space card POD and the
deterministic scatter system.

## Classes

### `FoliageSystem` (`FoliageSystem.hpp`)

Deterministic CPU builder around `tree::TreeHandler`; produces the leaf-card
alternative to the default runtime `SDF_PRIM_LEAF_CLUSTER` leaf scene (cards
are drawn only when `Settings::sdfVegetation.sdfLeaves` is false / SDF leaves
are inactive).
- `static std::shared_ptr<const std::vector<FoliageInstance>> buildTemplate(const tree::TreeHandler& tree, TreeFamily family, const FoliageSettings& settings, std::uint32_t seed = 0u, int leafTypeOverride = -1, const glm::vec3& tint = glm::vec3(1.0f), std::optional<float> windResponseOverride = std::nullopt)` — builds ONE immutable local-space card set for a tree model (identity model, near card-LOD tier). Every instance reuses it on the GPU; the per-instance seed is deliberately not applied. `std::nullopt` reads `tree.params.foliage.windResponse`; any supplied value, including `0.0f`, is an explicit override (selected value clamped to `[0.1f, 4.0f]`) rather than a fallback to a possibly shared geometry handler.
- `static std::vector<FoliageInstance> buildTree(const tree::TreeHandler& tree, const Transformation& model, TreeFamily family, const FoliageSettings& settings, std::uint32_t seed = 0u, int leafTypeOverride = -1, const glm::vec3& tint = glm::vec3(1.0f), float viewDistance = 0.0f, std::optional<float> windResponseOverride = std::nullopt)` — forwards to `appendTree` and returns the cards.
- `static void appendTree(std::vector<FoliageInstance>& out, const tree::TreeHandler& tree, const Transformation& model, TreeFamily family, const FoliageSettings& settings, std::uint32_t seed = 0u, int leafTypeOverride = -1, const glm::vec3& tint = glm::vec3(1.0f), float viewDistance = 0.0f, std::optional<float> windResponseOverride = std::nullopt)` — appends one tree's cards to an existing vector. `viewDistance` selects the `FoliageSettings::cardLod` tier for this tree (metres from the view the LOD was chosen for); 0 keeps the near tier.
- `void buildAll(std::span<const FoliageTreeInstance> trees, const FoliageSettings& settings)` — clears and rebuilds every spot into one flat vector.
- `const std::vector<FoliageInstance>& instances() const` / `std::vector<FoliageInstance>& instances()` — the built cards.
- `std::size_t instanceCount() const` — number of cards.
- `void clear()` — drops the built cards.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `LeafType` | `FoliageLeafType.hpp` | `CorkBroadleaf = 0`, `CorkBroadleafVariant`, `Eucalyptus`, `EucalyptusVariant`, `PineCompound`, `PineCompoundVariant`, `Count = 6` | Atlas cell / array layer; each cell holds a deterministic ten-leaf spray around a short stem. |
| `TreeFamily` | `FoliageTreeFamily.hpp` | `CorkOak = 0`, `Eucalyptus`, `Pine`, `Count = 3` | Selects a leaf pair; `foliageFamilyForSpecies(tree::TreeSpeciesId)` maps a species profile to its default atlas family. |
| `FoliageSettings` | `FoliageSettings.hpp` | `bool enabled = true`; builder `float density = 1.0f`, `size = 0.55f`, `sizeJitter = 0.45f`, `int cardsPerCluster = 16`, `int leafTypeOverride = -1`, `std::uint32_t seed = 7u`, `FoliageCardLod cardLod{}`; wind `float windStrength = 1.0f`, `flutterAmplitude = 0.22f`, `flutterFrequency = 3.2f`, `branchSway = 0.18f`, `cullDistance = 2500.0f`, `alphaCutoff = 0.35f`; `glm::vec3 tint{1.0f}` | `operator==` is defaulted. `density` thins whole clusters; `cardsPerCluster <= 0` disables cards; `windStrength` multiplies `update()`'s ambient strength; `cardLod` defaults to every card. `inline std::uint64_t hashSettings(const FoliageSettings&)` is an FNV-1a over the builder-only fields (density/size/jitter/cards/leaf/seed/tint, plus an enabled `cardLod`); `LayerFoliage::settingsHash` compares it before reusing worker-built cards. |
| `FoliageCardLod` | `FoliageCardLod.hpp` | `int nearRanks = kCardRankCount`; `int farRanks = kCardRankCount`; `float distance = 0.0f` | Optional build-time rank cap. `enabled()` is false for the default; `rankLimit(float distanceFromView)` returns the clamped rank limit (cards with rank >= it are not emitted), with `farRanks` used at or beyond `distance` when `distance > 0`. |
| `FoliageInstance` | `FoliageInstance.hpp` | `glm::vec3 center`; `float size`; `glm::vec3 axisX`; `float stiffness`; `glm::vec3 axisY`; `float windPhase`; `glm::vec3 axisZ`; `float atlasCell` (packed cell + rank); `glm::vec3 tint`; `float fade` | 80 bytes, five 16-byte groups; a shared local-space card in the renderer's `FoliageCards` storage buffer. Axes unit length; `stiffness` 1 = rigid, ~0.1 = crown tip; `atlasCell` is a float and uses `packCardCellAndRank()`, never a bare cell index. `fade` is 1 from the builder. |
| `FoliageTreeInstance` | `FoliageTreeInstance.hpp` | `const tree::TreeHandler* tree`; `Transformation transform`; `TreeFamily family`; `int leafTypeOverride = -1`; `std::uint32_t seed = 0u`; `glm::vec3 tint{1.0f}` | `seed = 0` lets `buildAll` derive a deterministic spot seed. |

## Constants

`FoliageLeafType.hpp`: `kLeafTypeCount = 6`, `kAtlasColumns = 4`,
`kAtlasRows = 2`, `kAtlasCellSize = 512`, `kAtlasWidth = 2048`,
`kAtlasHeight = 1024`.

Card-rank packing (also mirrored in `shaders/renderer/foliage/Foliage.vert`):
`kCardCellBits = 3`, `kCardRankBits = 4`, `kCardCellMask = 0x7`,
`kCardRankShift = 3`, `kCardRankCount = 16`, `kCardRankMask = 0xF`.

## Free functions

- `const char* leafTypeName(LeafType type)` — editor label.
- `bool isValidLeafType(int cell)` — true for 0..5.
- `LeafType leafTypeFromCell(int cell)` — clamps invalid cells to `CorkBroadleaf`.
- `int packCardCellAndRank(int cell, int rank)` — packs a 0..5 atlas cell in the low three bits and a 0..15 per-cluster card rank above it.
- `int cardCellFromPacked(int packed)` — extracts the atlas cell from `FoliageInstance::atlasCell`.
- `int cardRankFromPacked(int packed)` — extracts the 0..15 per-cluster card rank.
- `LeafType leafTypeForFamily(TreeFamily family, std::uint32_t variantSeed = 0u)` — base/variant pair chosen by the low bit.
- `glm::vec3 defaultFamilyTint(TreeFamily family)` — multiplicative family tint near white.
- `TreeFamily foliageFamilyForSpecies(tree::TreeSpeciesId species)` — default leaf-atlas family for a species profile (pines/cypress use Pine; willow/olive use Eucalyptus; oaks/birch/poplar/generic broadleaf/shrub use CorkOak).

## Contracts

- Card generation is deterministic for a given `(tree, transform, family, settings, seed)`. The RNG is `std::mt19937` seeded by a SplitMix64 mix of the caller seed, `settings.seed`, the tree seed and the cluster count. `buildTemplate()` uses the identity transform and one model-level seed, so all instances of a model share exactly the same cards; each instance supplies its own `Transformation` on the GPU. `tree.params.foliage.windResponse` scales card stiffness (default 1.0 keeps historical stiffness exactly) while keeping the 80-byte `FoliageInstance` layout and atlas-cell/rank packing unchanged. Callers using `BiomeTreeModel` pass `model->foliageWindResponse` as `windResponseOverride` because geometry artifacts are shared across material-only views; presence is represented by `std::optional` so an explicit view value of `0.0f` remains engaged and is clamped to `0.1f` rather than reading the shared geometry handler. `std::nullopt` (omitted argument) uses the tree handler parameter. Explicit non-finite overrides (`NaN`, `±inf`) resolve deterministically to neutral `1.0f` at the override-resolution boundary and never fall back to `tree.params`; finite overrides and tree values keep the existing `[0.1f, 4.0f]` clamp and stiffness formula.
- An enabled `FoliageCardLod` cap is applied after the card's RNG draws: the emitted vector is exactly the uncapped vector minus whole ranks, so the surviving cards keep the same centres, sizes, tints and packed cells. A capped build therefore changes card counts, not the meaning of a given `(settings, seed)`.
- `FoliageTreeInstance::tree` is borrowed and must outlive the `buildAll()` call; the builder never owns or regenerates trees.
- The model transform uses the engine convention `world = translate + quaternion * (scale * local)`.
- Cluster axes are re-orthonormalized after the model transform; non-uniform model scales change the card extents but keep the card square.
- `atlasCell` is the packed cell + rank, never a bare cell index: the low three bits are always a valid 0..5 cell and bits 3..6 a 0..15 rank. `fade` is 1 from the builder and is available to builders for LOD cross-fades.
- The rank is deterministic for a given `(tree, transform, family, settings, seed)` and is emitted in scatter order, so it is uniformly distributed over the cluster ellipsoid.
- The draw-time tiers in `shaders/renderer/foliage/Foliage.vert` are fixed at 16/8/4 ranks by projected card height and are not configurable from `FoliageSettings`; `FoliageCardLod` is the only knob that can remove cards, and its default keeps all 16. The T13 decision (why the default is unchanged) and the gate to run before changing it are in [README.md](README.md#runtime-card-lod-default-and-the-t13-decision).
- The static `buildTree()` / `appendTree()` functions are re-entrant; `buildAll()` mutates the owning object and must not be called concurrently on the same instance.
- See [README.md](README.md), [../API.md](../API.md) and [../../../vulkan/renderer/foliage/API.md](../../../vulkan/renderer/foliage/API.md).


## Botanical evolution additions

- `FoliageParameters` new fields: morphology `marginSerration`, `tipPointedness`,
  `leafCurvature`, `midribDepth`, `veinDensity`, `compoundLeaflets`; fill and
  orientation `innerDensity`, `outerDensity`, `sunDensity`, `shadowDensity`,
  `orientationTilt`, `clusterOverlap`, `leafAttachAngleDeg`; seasonal palette
  `youngColor`, `oldColor`, `sunColor`, `shadowColor`, `springColor`,
  `winterColor`; seasonal density scales `springDensityScale`,
  `autumnDensityScale`, `winterDensityScale`; `evergreen`. All defaults neutral.
- `FoliageShape` adds `Compound`, `Serrated`, `Palmate`, `Cordate`, `Paddle`.
- `FoliageCluster` new fields `ageTint`, `sunTint`, `season`, `leafShape`,
  `color` (zero color derives legacy palette in previews).
- `FoliageSystem` card ABI, atlas cells and impostor bake contract are
  unchanged; existing `buildTree/appendTree/buildTemplate/buildAll` methods
  continue to consume clusters, axes, half extents and tint.
