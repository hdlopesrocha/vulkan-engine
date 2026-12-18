# `shaders/renderer/water/` API

Water-droplet particle interface: a generated camera-facing proxy quad and an analytic/SDF sphere fragment pass shaded with sky refraction and reflection.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `DropletRenderer.vert` | Vertex | none | No vertex attributes; one instance per droplet from `gl_InstanceIndex` and one of six generated quad corners from `gl_VertexIndex`. Set 0 scene UBO (binding 0); set 1 `DropletState` (binding 0, scalar-layout `Droplet[]`); push constant `PC`. Outputs: location 0 `vec3 vCenter`, 1 `float vRadius`, 2 `vec3 vWorldPos`. |
| `DropletRenderer.frag` | Fragment | none | Inputs: locations 0/1/2; set 0 scene UBO (binding 0); set 1 `DropletState` (binding 0), `dropletSkyTex` (binding 1, `sampler2D`); push constant `PC`. Output: location 0 `vec4 outColor` (premultiplied); writes `gl_FragDepth`; `discard`s outside the sphere silhouette or when the ray misses the sphere. |

## Parameters

- Set 1 binding 0 `DropletState`, `layout(std430, scalar)`: 48 B stride — `vec3 position` (0), `float radius` (12), `vec3 velocity` (16), `float mass` (28), `vec3 prevPosition` (32), `uint flags` (44); `flags bit 0` = active.
- Push constant `PC`: `vec4 params` = (x = particleCount, y = radiusScale, z = ior, w = debugMode). `particleCount = 0` uses the full SSBO length; debug modes: 1 = flat normal, 2 = march step heat.
- Scene UBO fields read: `ubo.viewPosition`, `ubo.viewProjection`, `ubo.invViewProjection`, `ubo.lightDirection`, `ubo.lightColor`. Canonical layout: [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl); bindings: [`../../includes/SceneBindings.glsl`](../../includes/SceneBindings.glsl).
- Sky sampling uses the same direction-to-equirect mapping as the water/post paths: `u.x = atan(dir.z, dir.x) / 2π + 0.5`, `u.y = acos(clamp(dir.y, -1, 1)) / π`.

## Contracts

- The vertex stage expands each active droplet to a camera-facing square of half-extent `radius * 1.05` using the inverse view-projection basis; inactive/overflow instances get `gl_Position = vec4(0, 0, -1, 0)` and are culled.
- The fragment stage produces a water-like shaded colour from the droplet surface normal and the sky taps, feathers silhouette coverage, and writes premultiplied `vec4(color * alpha, alpha)` plus `gl_FragDepth` for the exact hit.
- Drawn inside the solid colour pass with alpha blending, depth test enabled and depth write disabled; `gl_FragDepth` carries the exact hit depth. The vertex/fragment interfaces are frozen (attributes 0/1, varyings 0/1/2, set 1 bindings 0/1, push constant) because the host layout must match both stages.
- CPU owners: [`../../../vulkan/renderer/water/DropletRenderer.hpp`](../../../vulkan/renderer/water/DropletRenderer.hpp) and [`../../../vulkan/renderer/water/WaterRenderer.hpp`](../../../vulkan/renderer/water/WaterRenderer.hpp). Water-surface raymarching is owned by [`../octree/API.md`](../octree/API.md); simulation details: [`../../../docs/specs/water_droplets.md`](../../../docs/specs/water_droplets.md).
