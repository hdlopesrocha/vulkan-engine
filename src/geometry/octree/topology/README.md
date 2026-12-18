# `src/geometry/octree/topology/`

Shared octree topology compute data structures and capacity/target records.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `OctreeGpuNode.hpp` | Flattened octree node uploaded to the GPU triangle-topology pass |
| `OctreeTopologyCapacity.hpp` | CPU-side sizing rules for the GPU topology pass. |
| `OctreeTopologyDemand.hpp` | Sizing demand handed to the target provider before the single geometry |
| `OctreeTopologyInput.hpp` | Everything the GPU topology pass needs for one chunk. `nodes` is the |
| `OctreeTopologyResidentResult.hpp` | Result of one GPU topology build. Only counts come back to the host — the |
| `OctreeTopologyTarget.hpp` | Destination of the GPU topology path: the renderer's packed element pools. |
| `OctreeTopologyTypes.cpp` | The topology types are plain data. The GPU pass writes Cartesian vertices |
| `OctreeTopologyTypes.hpp` | There is no host-side triangle stream: the pass writes Cartesian vertices |
