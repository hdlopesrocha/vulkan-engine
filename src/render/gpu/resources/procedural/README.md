# `src/render/gpu/resources/procedural/`

GPU procedural material/texture table generator and upload helper.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `ProceduralMaterialGenerator.cpp` | Why: publish compute image writes before the next compute stage reads |
| `ProceduralMaterialGenerator.hpp` | GPU-only procedural texture generator for every source material in the catalogue, including checked `ensureBase`/`ensureBrush`, thread-safe procedural-brush activation queue and render-thread activation/pinning lifecycle. |
| `ProceduralMaterialActivation.hpp/.cpp` | Vulkan-free, mutex-backed queue/pin/logical-slot policy shared by the generator and CPU tests: generation-token request dedup/rejection, active-base pin ownership and LRU victim selection that never evicts pinned bases (capacity exhaustion returns explicit failure). |
| `ProceduralMaterialGenerator` offline hooks | `update()` only generates bases currently assigned to a cache slot; `flushAssignedNow(app)` synchronously generates every dirty assigned base so deterministic offline frame 0 sees stable cache tables. |

- **Dedicated stadium material bases / brush-map fallback:** `baseCount_` is
  `StadiumMaterialProfiles::kMaterialSlotLimit` (253). `publishMapping()` writes
  the generated cache layer to `brushMap[4096 + base]` and, only for the
  dedicated stadium material bases 199--252, also to the low `brushMap[base]`
  fallback slot. Low entries 113--198 are never overwritten because they belong
  to terrain mixers, paint/video/extra materials and texture-mixer brushes.
  Source bases 0--112 keep their loaded layers; the reserved 113--198 profile
  slots are skipped during initialization. The procedural pool reuses 33 mixer
  layers plus 10 appended reserve layers (43 slots; 158 texture-array layers)
  so all 43 active stadium bases fit simultaneously. Dedicated stadium bases
  (199--252) are never chosen as LRU eviction victims in
  `ProceduralMaterialActivation::assignBase()`: overflow fails loudly with
  capacity exhausted instead of silently evicting a stadium base or returning
  cache layer 0. Generation/preview/state logs resolve stadium
  names and families through `StadiumMaterialProfiles::profileNameForMaterialBase()`
  / `entryForMaterialBase()` instead of the 113-entry source catalogue.


## Semantic tree material activation

`ProceduralMaterialGenerator::ensureBase()`/`ensureBrush()` now return `bool`
and an optional diagnostic `std::string*` (out-of-range base, brush expanding
to no catalogue base, slot capacity exhaustion/pinned pool, generation failure).
The generator remains render/main-thread affine: workers may only call
`requestBrushActivation(rawBrush)` / `requestBrushActivationForGeneration()`
which enqueue plain raw brush IDs in `ProceduralMaterialActivation`'s mutex
queue. `MyApp` owns the scene generation token: `prepareLoadOptions()` bumps it
and calls `beginActivationGeneration()`, `update()` and `preRenderPass()` drain
pending requests on the main/render thread via `activatePendingBrushes()`,
and shutdown releases ownership with `endActivationGeneration()`. The cache's
`setMaterialActivationCallback` forwards semantic plans' procedural brushes into
that queue from forest/validation/foreground workers without touching Vulkan or
generator slot state.

Activation drains requests in sorted-unique order, expands every procedural
brush to its catalogue/material-group bases, pins those bases for the active
generation before slot assignment, generates them synchronously and reports
failures with the failing brush/base/generation. `ProceduralMaterialActivation`
protects pinned bases and dedicated stadium material bases from LRU eviction;
if every shared pool slot is pinned/occupied by protected bases, assignment
fails explicitly without evicting or
corrupting existing mappings. `beginActivationGeneration()`/`endActivationGeneration()`
release previous-generation pins, reject obsolete queued requests and discard
stale pending work after cancellation/scene replacement. Failed drains preserve already-pinned bases/mappings, keep every requested
brush pending for retry and clear readiness; `MyApp` gates raymarch-table
publication/active scene brushes on readiness. `onTextureArraysRecreated()`
clears activation readiness so the next drain regenerates still-assigned/pinned
bases after texture recreation; `resetActivationState()`/`clearAll()` restore
initial state.
