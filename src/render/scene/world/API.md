# `src/render/scene/world/` API

Ownership boundary for terrain and chunk state: `World` owns the SDF scene and the chunk rebuild state machine while the renderer owns GPU resources and indirect draw slots.

## Classes

### `World` (`World.hpp`)

Non-copyable owner of `LocalScene` (all layer octrees) and `ChunkManager`; contains no Vulkan code.
- `explicit World(MemoryBudgetController* memoryBudget = nullptr)` / `~World()` — constructs the owned `LocalScene` with the optional app-wide Task 27 memory budget controller shared by every layer octree; teardown relies on normal member destruction.
- `World(const World&) = delete` / `World& operator=(const World&) = delete` — no copying.
- `void stopPools()` — explicitly stops all scene thread pools; must be called before objects captured by enqueued pool tasks are destroyed (for example before the `SceneRenderer` that registered change-handler callbacks).
- `LocalScene& scene()` / `const LocalScene& scene() const` — the underlying local scene with octrees.
- `void setActiveScene(Scene* scene)` — sets the non-owning scene the renderer consumes; called once at startup and must not change mid-frame.
- `Scene& activeScene()` / `const Scene& activeScene() const` — the remote scene while connected, otherwise the local scene; never null.
- `ChunkManager& chunkManager()` / `const ChunkManager& chunkManager() const` — the chunk state machine driving the async rebuild pipeline.

## Contracts

- `World` owns the octrees (`LocalScene` layers) and the chunk state machine (`ChunkManager`); `vulkan/renderer` owns GPU buffers, indirect draws and renderer slot data.
- `activeScene()` returns the non-owning remote scene when one is connected, otherwise the local `LocalScene`. `MyApp` sets it once at startup; it must not change mid-frame.
- `stopPools()` must run before objects captured by queued scene tasks are destroyed; the destructor does not join pools implicitly.
- Chunk rebuilding is asynchronous: `ChunkManager` tracks `Dirty -> Queued -> BuildingCPU -> UploadingGPU -> ReadyToSwap -> Swap`, and the main thread only drains completed swaps.
- See [../scenes/API.md](../scenes/API.md) for `Scene`/`LocalScene`, tab-level ownership and builders, and [../utils/API.md](../utils/API.md) for the layer/catalogue helpers.
