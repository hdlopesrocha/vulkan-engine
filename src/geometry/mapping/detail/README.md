# `src/geometry/mapping/detail/`

Internal surface-mapping build and chart-construction helpers (private implementation detail).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `SurfaceMappingBuild.cpp` | Bound pathological root boxes; the manager already clips the working |
| `SurfaceMappingBuild.hpp` | SDF Surface-Following (Implicit UVs). |
| `SurfaceMappingChartBuilder.cpp` | Solve a tridiagonal system with general diagonal b[0..n-1] and constant |
| `SurfaceMappingChartBuilder.hpp` | Trace the radial curve bundle around a projected surface origin, apply |
| `SurfaceMappingRecords.hpp` | Stable key for one integer lattice cell (the lattice spacing is the mapping |
