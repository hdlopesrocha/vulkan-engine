# `src/render/passes/wind/`

Visualization of the shared wind field. `WindRenderer` advects GPU particles through `windSVF` and draws fading time-stamped trails; `WindRaymarchRenderer` renders the isosurface where `|wind|` equals a target speed as a fullscreen overlay clipped by scene depth. Both read the same field buffer the vegetation and fire shaders sample.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WindRenderer.hpp`, `.cpp` | Persistent particle state and trail ring, compute advection pass, trail draw, per-frame parameter UBO and descriptor sets. |
| `WindRaymarchRenderer.hpp`, `.cpp` | Fullscreen isosurface march, per-frame UBO parameters, depth-clipped shading and per-slot descriptor refresh. |
| `ParticlePhysicsSim.hpp`, `.cpp` | GPU water-droplet particle simulation over the shared octree SDF collision region (also driven by `DropletController`); `resetDeterministic(seed)` fixes the spawn seed for offline pre-roll/direct-frame determinism. |

## Notes

- `WindRenderer::dispatch()` and `WindRaymarchRenderer::prepare()` record outside any dynamic-rendering scope (compute and host-visibility barriers cannot be recorded inside one); `render()` records the blended overlay after the composite.
- The particle simulation is one persistent device-local state (a trail must survive the frame ring); parameter UBOs and descriptors are per frame in flight.
- Shared field: `../../ubo/WindField.hpp`, set 0 binding 27. The trail sprite geometry is expanded in the vertex shader from a per-particle trail ring.
- Deterministic offline rendering calls `WindRenderer::resetState()` before pre-roll and advances `WindRenderer::dispatch(..., simulate=true)` once per output frame in `MyApp::advanceOfflineParticleSimulation()`; `preRenderPass()` then calls `dispatch(..., simulate=false)` so temporal sub-samples hold the output-frame state instead of stepping repeatedly.
- Shaders: `../../../shaders/renderer/wind/` (`WindTrail.vert/.frag`, `WindRaymarchRenderer.frag`) and compute `../../../shaders/computation/wind/WindParticles.comp`.
