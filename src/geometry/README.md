# `src/geometry/`

Tier 1 CPU geometry, material and procedural-data modules built on core: geodata, sdf, octree, physics, text, mapping, procedural, materials and brushes.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `brushes/` | Submodule. |
| `geodata/` | Submodule. |
| `character/` | Shared immutable organic character SDF geometry templates and global reference-counted content-hashed `CharacterGeometryLibrary` with COW/dedup/conservative transforms ([README](character/README.md)). |
| `mapping/` | Submodule. |
| `materials/` | Submodule. |
| `octree/` | Submodule. |
| `procedural/` | Submodule. |
| `physics/` | Vulkan-free deterministic SDF rigid-body physics service and SDF brick-wall destruction simulation (analytic wall/fragment SDFs, broad phase, SDF contact detection, sequential-impulse solver, CCD, sleeping, Voronoi fracture, checkpoints). |
| `sdf/` | Submodule. |
| `text/` | Submodule. |
