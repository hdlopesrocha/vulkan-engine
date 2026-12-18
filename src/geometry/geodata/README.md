# `src/geometry/geodata/`

Vulkan-free georeferenced masks and coordinate helpers (forest/water masks, UTM projection).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ForestMask.cpp` | Test at the cell centre. A polygon edge exactly on the centre is |
| `ForestMask.hpp` | Georeferenced 1-bit area mask used to constrain biome-forest placement to |
| `UtmProjection.cpp` | cpp source |
| `UtmProjection.hpp` | Forward Transverse Mercator on WGS 84 for a northern UTM zone. This is the |
| `WaterMask.cpp` | cpp source |
| `WaterMask.hpp` | Georeferenced 1-bit mask for OpenStreetMap inland water: lakes/reservoirs |
