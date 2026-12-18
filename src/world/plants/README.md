# `plants/`

Procedural desert plants for the Desert biome. Four families
(`Cactus`, `Agave`, `Yucca`, `Sunflower`) × two generations (young/mature)
are generated as deterministic Fibonacci-patterned models and packaged into
the same species-neutral `tree::TreeHandler` container as the biome trees, so
the existing whole-plant capsule union, leaf-card template builder and
impostor atlas baker work unchanged:

- one whole-plant SDF stamp per instance (`TreeHandler::applyToOctree`);
- one shared local-space leaf-card template per layer (`FoliageSystem`);
- one baked 12×4 billboard atlas per layer (`treeimpostor::bakeAtlas` plant
  overload), rendered by the existing `TreeImpostorRenderer` and
  `FoliageRenderer`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `PlantFamily.hpp/.cpp` | `enum class PlantFamily` (Cactus, Agave, Yucca, Sunflower, Count), `kPlantFamilyCount = 4`, `kPlantGenerations = 2`, display/layer names and `plantLayerIndexForName()` used by `LocalScene::load` to keep the reserved plant layer ids (17..24). |
| `Fibonacci.hpp/.cpp` | Golden-angle/Fibonacci helpers shared by generation, placement and tests: `kGoldenAngleRadians = 2π(1 − 1/φ)`, `kGoldenRatio`, `phyllotaxisAngle()`, `fibonacciDisc()` (Vogel/sunflower disc) and `fibonacciSphere()`. |
| `PlantInfo.hpp/.cpp` | `struct PlantInfo` catalogue metadata (per family/generation `patternCount`, `worldHeight`, `materialIndex`, `stemColor`, `foliageTint`, leaf-card `cardFamily`/`leafCellBase`, `patternName`) and `plantInfo()`. |
| `PlantGenerator.hpp/.cpp` | `generatePlant(family, generation, seed, handler)` — builds the deterministic Fibonacci skeleton and foliage clusters: cactus rib spirals + spiral spines + golden-angle arms; agave golden-angle leaf rosette; yucca sword rosette + golden-angle flower spike; sunflower Fibonacci disc with spiral stem leaves. |

## Models

| Family | Fibonacci pattern | Young / mature |
|---|---|---|
| Saguaro Cactus | 8 / 13 spiral ribs around the trunk, 21 / 34 golden-angle spines, 0 / 2 curved arms | 3.0 m / 5.2 m, solid capsules only |
| Spiral Agave | 13 / 21 leaves placed at the golden angle, inner upright → outer splayed | 1.4 m / 2.2 m, solid capsules only |
| Flowering Yucca | 21 / 34 sword leaves in a golden-angle rosette; 13 / 21 flower clusters on a golden-angle spiral spike | 2.2 m / 3.8 m, Pine leaf-cell cards tinted cream |
| Desert Sunflower | 13 / 21 flower clusters on a Fibonacci/Vogel disc; 8 / 13 leaves spiralling up the stem | 1.2 m / 2.0 m, Cork-oak leaf-cell cards tinted golden |

All four use the green `Abstract_Organic_004` material (index 82) for the
near SDF and a matching sRGB stem/leaf average for the baked impostor.

## Contracts

- Generation is pure CPU, deterministic per `(family, generation, seed)` and
  requires no GPU or assets.
- `TreeHandler::segments()` yields one capsule per generated segment; root
  nodes (parent `-1`) are standalone capsule starts, not geometry of their own.
- Plant models are normalized with the root at the origin and +Y up; the
  loader's uniform scale (`worldHeight / atlas.canonicalHeight`) maps them to
  world metres. `params.meshMinSize` is 0.35 m so thin leaves/spines stay
  representable in the plant layers' octrees.
- See [docs/specs/plants.md](../../docs/specs/plants.md) for the biome placement,
  instance layering and impostor hand-off.
