# `src/core/settings/`

Shared configuration aggregates and pure POD settings types moved down from `types/` and tree foliage so core modules never include world headers.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `FoliageCardLod.hpp` | Optional builder-side leaf-card density tier, used by the card-overdraw |
| `FoliageLeafType.hpp` | Leaf-card atlas cells. The three source leaf sets from AmbientCG are packed |
| `FoliageSettings.hpp` | CPU-side knobs shared by the card builder and the renderer. The builder uses |
| `SdfWallDestructionSettings.hpp/.cpp` | Per-sequence serializable SDF brick-wall destruction controls (wall/brick/mortar, dense projectile sphere, Voronoi fracture, physics/solver/sleeping, visual dust/debris/shadows), clamp/validate/contentHash, JSON write/read and fixed-step helpers (`substepSeconds`, `fixedStepsForDuration`). Default disabled; 120 Hz / 1 substep fixed step. |
| `Settings.hpp` | Grass representation selector (Settings widget: "Grass"): |
