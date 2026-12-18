# `src/world/plants/` API

Procedural desert plant catalogue, Fibonacci helpers and model generator.

## Enums

```cpp
namespace plantbiome {
enum class PlantFamily {
    Cactus = 0,
    Agave = 1,
    Yucca = 2,
    Sunflower = 3,
    Count = 4,
};
constexpr size_t kPlantFamilyCount = 4;
constexpr size_t kPlantGenerations = 2;
}
```

## `PlantInfo` (`PlantInfo.hpp`)

```cpp
namespace plantbiome {
struct PlantInfo {
    PlantFamily family = PlantFamily::Cactus;
    size_t generation = 0;
    int patternCount = 0;
    float worldHeight = 1.0f;
    int materialIndex = 82;
    glm::vec3 stemColor{0.30f, 0.42f, 0.20f};
    glm::vec3 foliageTint{1.0f};
    foliage::TreeFamily cardFamily = foliage::TreeFamily::Pine;
    int leafCellBase = 4;
    const char* patternName = "";
};
PlantInfo plantInfo(PlantFamily family, size_t generation);
}
```

| Family | Young / Mature patternCount | worldHeight (m) | cardFamily / leafCellBase | patternName |
|---|---|---|---|---|
| Cactus | 8 / 13 ribs | 3.0 / 5.2 | Pine / 4 (no clusters) | Fibonacci rib spirals |
| Agave | 13 / 21 leaves | 1.4 / 2.2 | Pine / 4 (no clusters) | Golden-angle leaf rosette |
| Yucca | 21 / 34 leaves | 2.2 / 3.8 | Pine / 4 | Fibonacci sword rosette + spiral spike |
| Sunflower | 13 / 21 disc clusters | 1.2 / 2.0 | CorkOak / 0 | Fibonacci phyllotaxis disc |

## Functions

```cpp
namespace plantbiome {
const char* familyName(PlantFamily family);
const char* generationName(PlantFamily family, size_t generation);
const char* layerName(PlantFamily family, size_t generation);
int plantLayerIndexForName(const char* name); // slot index or -1
}
```

- `layerName` returns `"<Family display> - Young|Mature"` (the eight scene
  layer names).
- `plantLayerIndexForName` maps one of those names to
  `family * kPlantGenerations + generation`, or `-1`; `LocalScene::load` uses
  it to restore the reserved plant layer ids 17..24.

```cpp
namespace plantbiome {
inline constexpr float kGoldenAngleRadians = 2.39996322972865332f;
inline constexpr float kGoldenRatio = 1.61803398874989485f;
inline constexpr float kTwoPi = 6.28318530717958648f;

float phyllotaxisAngle(size_t index);
glm::vec2 fibonacciDisc(size_t index, size_t count);
glm::vec3 fibonacciSphere(size_t index, size_t count);
}
```

- `phyllotaxisAngle(i) = i * kGoldenAngleRadians`.
- `fibonacciDisc(i, N)` returns the unit-disc Vogel point with radius
  `sqrt((i + 0.5) / N)` and angle `i * kGoldenAngleRadians`; `count == 0`
  returns the origin.
- `fibonacciSphere(i, N)` returns the `i`-th of `N` unit-sphere points
  (`y = 1 - 2(i+0.5)/N`, golden-angle azimuth).

```cpp
namespace plantbiome {
void generatePlant(PlantFamily family, size_t generation, uint32_t seed,
                   tree::TreeHandler& handler);
}
```

Replaces `handler.params`, `handler.generator.nodes/foliage/field` and
`handler.stats` with a deterministic plant model:

- **Cactus**: 6-segment tapered trunk; 8/13 spiral ribs (3 capsules each,
  golden-angle offsets with a 1.15 rad twist); 21/34 golden-angle spines;
  mature adds two curved arms with 7 spiral spines each.
- **Agave**: 13/21 golden-angle leaves, each two tapered capsules (inner
  leaves upright, outer leaves splayed), base radius 0.042 normalized.
- **Yucca**: 2-capsule short stem; 21/34 golden-angle sword leaves (2
  capsules each); 3-capsule flower stalk; 13/21 flower clusters on a
  phyllotaxis spiral (`params.foliage.enabled = true`).
- **Sunflower**: 4-capsule curved stem; 8/13 golden-angle stem leaves (2
  capsules each); 13/21 foliage clusters laid out on a Fibonacci/Vogel disc
  with golden ratio radius and azimuth spacing (`params.foliage.enabled = true`).

`params.meshMinSize = 0.35f`, `params.foliage.materialIndex = 82`, and
`stats.nodes/segments/foliageClusters` are populated for logs and the atlas
revision. `TreeHandler::segments()` emits one capsule per parented node pair.
