# `shaders/renderer/water/`

Draws the simulated water droplets that splash on the terrain and water plane. The water surface itself is not rasterized: it is a branch of the octree SDF raymarch in [`../octree/`](../octree/), and these shaders cover only the particle lens effect.

**API reference:** [API.md](API.md)

## Contents

| File | Stage | Purpose |
|------|-------|---------|
| `DropletRenderer.vert` | Vertex | Expands each simulated droplet into a camera-facing six-vertex quad covering the sphere's projection and forwards centre, radius and world position. |
| `DropletRenderer.frag` | Fragment | Analytic ray/sphere entry and exit, a short SDF sphere trace, Fresnel mix of refracted and reflected sky taps plus a sun highlight, feathered coverage alpha and exact `gl_FragDepth`. |

## Notes

- Droplets are drawn inside the solid colour pass (colour + depth attachments) with alpha blending, depth test enabled and depth write disabled; the colour is premultiplied and `gl_FragDepth` carries the hit distance.
- Set 1 binding 0 is the droplet state SSBO (scalar layout, the simulation output) and binding 1 the sky/environment texture, sampled with the same direction-to-equirect mapping as the water shading.
- The push constant packs `(particleCount, radiusScale, ior, debugMode)`; the vertex/fragment interface is marked frozen because the host layout must match both stages.
- CPU owners: [`DropletRenderer`](../../../vulkan/renderer/water/DropletRenderer.hpp) for the draw and [`WaterRenderer`](../../../vulkan/renderer/water/WaterRenderer.hpp), the parameter service that uploads `WaterParams`. Simulation and physics: [`docs/specs/water_droplets.md`](../../../docs/specs/water_droplets.md).
