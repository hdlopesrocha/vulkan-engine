# `shaders/renderer/foliage/` API

Graphics-stage interface for the instanced leaf-card pipeline.

## Entry points

### `Foliage.vert` — vertex

Vertex attributes (only the shared quad; card/tree data are storage buffers):

| Location | Binding | Format | Meaning |
|---|---|---|---|
| 0 | 0 | `vec2` | quad position, x/y in `[-0.5, 0.5]` |
| 1 | 0 | `vec2` | card UV in `[0, 1]` |

The per-card and per-tree data are read from set 1:

| Binding | Declaration |
|---|---|
| 3 | `readonly buffer FoliageCards { FoliageCard cards[]; }` — 80 B local-space card: `centerSize`, `axisXStiffness`, `axisYPhase`, `axisZCell`, `tintFade` |
| 4 | `readonly buffer FoliageTrees { FoliageTree trees[]; }` — 48 B tree: `position`, `scale`, `rotation` |

`gl_InstanceIndex` is split with the `pc.layer` push constant
(`cardBase, cardCount, treeBase, treeCount`): the card index selects the shared
card, the tree index supplies the transform. The shader composes the world
centre/axes/size, adds a per-tree phase offset and then runs the same cull/LOD/
wind path. There is no per-tree copy of the card set.

Varyings: `vec2 outUV`, `vec3 outWorldPos`, `vec3 outTangent`, `vec3
outBitangent`, `vec3 outNormal`, `vec3 outTint`, `flat uint outCell`.

Behaviour: cards beyond `render.cullDistance` (or with zero size/fade) become
degenerate (`gl_Position = vec4(0, 0, 2, 1)`); the last 8% of the cull range
shrinks the card. Wind combines `foliageSwayOffset()` and
`foliageFlutterOffset()` from [`../../includes/foliage/Wind.glsl`](../../includes/foliage/Wind.glsl).

### Per-card LOD

`card.axisZCell.w` packs the atlas array layer in the low three bits
(`FOLIAGE_CARD_CELL_MASK`) and a deterministic 0..15 rank inside the card's
cluster above it (`FOLIAGE_CARD_RANK_SHIFT`, `FOLIAGE_CARD_RANK_COUNT`), matching
`models/tree/foliage/FoliageLeafType.hpp`. The macros and the `foliageCardCell()` /
`foliageCardRank()` extractors are local to `Foliage.vert` because the fragment
stage only consumes the already-extracted cell. The vertex stage computes the
card's projected height as

```
projectedHeight = 0.5 * size * abs(ubo.viewProjection[1][1]) / max(cameraDistance, 1e-3)
```

which is the fraction of the viewport height the card covers and is independent
of the render resolution (`|P[1][1]| = 1/tan(fovY/2)`). Rank limits:

| Projected height | Rank limit | Cards kept from 16 |
|---|---|---|
| `>= 0.010` (~11 px at 1080p) | 16 | 16 |
| `>= 0.003` (~3 px at 1080p) | 8 | 8 |
| `< 0.003` | 4 | 4 |

The rank is the builder's stochastic scatter order, so high ranks are spread
over the whole cluster ellipsoid; dropping them thins the cluster uniformly and
the nearest, largest cards keep every rank. The LOD is evaluated from the
pre-fade card size, before the cull-range size fade, so the rank limit cannot
flicker while the card shrinks at the far edge. Ranks at or above the limit use
the same degenerate vertex as the distance cull, so they never rasterise.

### `Foliage.frag` — fragment

Inputs mirror the vertex varyings. Output: `location 0 vec4 outColor` (alpha 1).

Bindings:

| Set | Binding | Declaration |
|---|---|---|
| 0 | 0 | `layout(std140) uniform SolidParamsBlock { UniformObject ubo; }` |
| 1 | 0 | `uniform sampler2DArray colorAtlas` |
| 1 | 1 | `uniform sampler2DArray normalAtlas` |
| 1 | 2 | `uniform sampler2DArray paramsAtlas` |

Push constants: include [`FoliageParams.glsl`](../../includes/foliage/FoliageParams.glsl)
(`vec4 wind`, `vec4 flutter`, `vec4 render`; 48 B).

Behaviour: `alpha = color.a * params.b`; below the cutoff the fragment is
discarded. The cutoff is `mix(render.x, 0.02, smoothstep(5, 9, lod))`, where
`lod` is estimated from `dFdx`/`dFdy` of the cell UV, so coarse mips keep a far
silhouette instead of vanishing when transparent margins average into the leaf.
The normal map is evaluated in the card tangent frame and mirrored for back
faces. Lighting is `sunColor * (N·L + 0.22 * backLight) + hemisphere ambient *
AO + weak Blinn specular`, with `applyFoliageTint()` applied to the atlas albedo
first. Scene point lights (`for (i < ubo.lightCounts.y)`) add
`albedo * radiance * (diffuse + 0.22 * backLight) + radiance * specular` with
`radiance = colorShadow.rgb * sceneLightAttenuation(attenuation.xyz, dist)`
(`SceneLighting.glsl`), skipping coincident lights (`d² < 1e-8`) and lights
beyond `positionRange.w` when the range is positive. The point-light diffuse
uses `max(dot(normal, L), 0)`, the back lobe `max(dot(-normal, L), 0) * 0.22`,
and Blinn specular uses `normalize(L + viewDirection)` with the same
`specularPower = mix(64, 8, roughness)` and `(1 - roughness) * 0.18 * ao`
coefficient as the sun, gated on `diffuse > 0`. Cards are unshadowed (no shadow
tracing); with `lightCounts.y == 0` output is unchanged.

## Contracts

- Instance stride is 80 bytes; the CPU `foliage::FoliageInstance` is the GPU
  layout and the five `vec4` attributes must stay in lockstep with it.
- `axisZCell.w` is clamped to 0..5 before use; layers 6-7 are never sampled.
- Card geometry is the shared unit quad (binding 0); every card is an instance
  of it, and no per-tree geometry exists. Species identity is the atlas layer in
  `axisZCell.w`, not a separate template.
- The stage is a cutout: no blending, depth write on, `VK_CULL_MODE_NONE`.
- `render.yzw` are reserved and currently ignored.
- Compile with `make shaders` (`glslc --target-env=vulkan1.3 -Ishaders/includes`).
- See [README.md](README.md), [`../../../models/tree/foliage/API.md`](../../../models/tree/foliage/API.md) and [`../../../vulkan/renderer/foliage/API.md`](../../../vulkan/renderer/foliage/API.md).
