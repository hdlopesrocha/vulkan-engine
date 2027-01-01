# `src/render/scene/world/`

Ownership boundary for terrain and chunk state. `World` owns the SDF scene and
the chunk rebuild state machine, while the renderer owns the GPU resources and
indirect draw slots; the class itself contains no Vulkan code.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `World.hpp` | Declares `World`: non-copyable owner of `LocalScene` (all layer octrees) and `ChunkManager`, plus `stopPools()`, `scene()`, `activeScene()` and `chunkManager()` accessors. Optional `MemoryBudgetController*` constructor argument forwards the app-wide Task 27 controller to `LocalScene`. |
| `World.cpp` | Constructs the owned `LocalScene` with the optional controller, forwards `stopPools()` to it, and relies on normal member destruction for teardown. |

## Notes

- `World` owns the octrees (`LocalScene` layers) and the chunk state machine (`ChunkManager`); `vulkan/renderer` owns GPU buffers, indirect draws and renderer slot data.
- `activeScene()` returns the non-owning remote scene when one is connected, otherwise the local scene. `MyApp` sets it once at startup; it must not change mid-frame.
- `stopPools()` must be called before objects captured by queued scene tasks are destroyed (for example before the renderer unregisters change handlers). The destructor does not join pools implicitly.
- Chunk rebuilding is asynchronous: `ChunkManager` tracks `Dirty -> Queued -> BuildingCPU -> UploadingGPU -> ReadyToSwap -> Swap`, and the main thread only drains completed swaps.
