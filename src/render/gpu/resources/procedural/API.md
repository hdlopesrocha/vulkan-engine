# `src/render/gpu/resources/procedural/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `ProceduralMaterialGenerator.hpp` | `VulkanApp`, `TextureArrayManager`, `MaterialManager`, `MaterialMixLibrary`, `BrushMap`, `ProceduralMaterialGenerator`, `Stats`; `update(VulkanApp*, float)` generates only cache-slot-assigned bases, `flushAssignedNow(VulkanApp*)` synchronously flushes dirty assigned bases for deterministic offline start |
| `ProceduralMaterialActivation.hpp` | `ProceduralMaterialActivation`; Vulkan-free generation-token queue/pin/logical-slot policy shared by generator and CPU tests |

## `ProceduralMaterialActivation` (`ProceduralMaterialActivation.hpp`)

- `explicit ProceduralMaterialActivation(std::uint32_t slotCapacity = 0)`
- `configureSlots(std::uint32_t slotCapacity)`, `clearAll()`
- `beginGeneration(std::uint64_t)`, `endGeneration(std::uint64_t)`, `currentGeneration() const`
- `requestBrush(generation, rawBrush)`, `requestCurrentBrush(rawBrush)`, `takeRequests(generation, std::vector<int>& out, std::string* error = nullptr)` — thread-safe deduplicated, sorted-unique publication; rejects zero/obsolete generations and drains stale requests on generation replacement.
- `pinBase(base, generation, std::string* error = nullptr)`, `isBasePinned`, `isBasePinnedBy`, `unpinGeneration`, `pinnedBaseCount` — generation-scoped pins; exhausted pin capacity reports an error without changing existing pins.
- `assignBase(base, outEvictedBase)` — LRU slot assignment with pinned bases and dedicated stadium bases (199--252) protected from eviction; when no unprotected victim exists it returns `-1` and reports no eviction instead of silently displacing a stadium base. The default cache pool is 33 reused mixer layers + `kProceduralExtraPoolLayers = 10` reserve layers = 43 slots (158 texture-array layers).
- `slotForBase`, `touchBase`, `assignBase(base, std::uint32_t* outEvictedBase = nullptr)`, `slotCapacity` — logical LRU slot table; pinned bases are never eviction victims and all-pinned/full capacity returns `-1` without mutating mappings.

## `ProceduralMaterialGenerator` activation/checking surface

- `bool ensureBase(uint32_t base, bool generateNow = false, std::string* error = nullptr)` and `bool ensureBrush(int brush, bool generateNow = false, std::string* error = nullptr)` — checked slot assignment/generation; diagnostics cover out-of-range bases, unresolvable procedural brush expansion, slot exhaustion, generation failure; non-procedural brushes clear `error` and return true.
- `bool requestBrushActivation(int rawBrush)`, `bool requestBrushActivationForGeneration(uint64_t generation, int rawBrush)` — worker/main-thread-safe plain request publication (no Vulkan/generator work).
- `void beginActivationGeneration(uint64_t)`, `void endActivationGeneration(uint64_t)`, `bool activatePendingBrushes(std::string* error = nullptr, std::vector<int>* activatedBrushes = nullptr)` — main/render-thread lifecycle; drains requests, pins/expands bases, generates and reports failure; texture-recreation refresh handled on next activation.
- `bool ensureBrushForGeneration(int brush, uint64_t generation, bool generateNow = true, std::string* error = nullptr)` — rejects obsolete generation, pins bases before assignment and generates synchronously.
- `bool isActivationReady(uint64_t generation) const`, `uint64_t activationGeneration() const`, `void resetActivationState()` — readiness/ownership queries and reset.
- Failed drains preserve existing pins/mappings and requeue every request for retry while clearing readiness; `isActivationReady(generation)` stays false until a later drain succeeds. `onTextureArraysRecreated()` clears readiness while keeping pins/assignments so the next activation regenerates required bases; `initialize()`/`shutdown()` configure/clear activation state with pool slots.


`ProceduralMaterialGenerator::publishMapping(uint32_t base, uint32_t layer)`
updates the generator's BrushMap pointer and host-visible GPU brush-map buffer.
For every valid base it updates `brushMap[kProceduralBrushMapOffset + base]`;
only for the dedicated stadium material bases 199--252
(`StadiumMaterialProfiles::validMaterialBase(base)`) does it also mirror the
layer into the low `brushMap[base]` fallback slot. Low entries 113--198 remain
owned by terrain mixers/paint/video/extra/texture-mixer brushes. `baseCount()`
is `StadiumMaterialProfiles::kMaterialSlotLimit` (253), and the scene profile
buffer contains 253 records so CPU material bases and GPU profile indices agree
exactly for source 0--112 and stadium 199--252.
