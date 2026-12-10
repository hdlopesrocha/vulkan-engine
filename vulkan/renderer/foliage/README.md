# `vulkan/renderer/foliage/`

Instanced leaf-card renderer for the procedural trees. `FoliageRenderer` owns
the three leaf-atlas arrays, the sampled-image descriptor set, the instanced
unit-quad pipeline and one static instance buffer. It draws into an
already-begun solid colour+depth scope, after the terrain and tree impostors, so
cards depth-test and depth-write against the same scene depth.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `FoliageRenderer.hpp`, `.cpp` | Atlas load (stb_image) and split into six 512 px array layers with full mip chains, sampler/descriptor/pipeline creation, CPU card upload, wind state, the draw call and the CPU atlas preview used by the editor. |

## Pass placement

```
solid dynamic-rendering scope (colour + D32 depth)
  sky
  octree SDF terrain / shade
  tree impostors
  foliageRenderer->draw(...)   <-- after terrain/impostors
  droplets
end
```

The draw is one indexed instanced call (`6` indices, `instanceCount` cards).
No blend state: alpha cutoff discards, so the cards write depth and are
composited before the post-process pass. Set
`FoliageSettings::cullDistance` to the same hand-off distance used by
`TreeImpostorRenderer` so nearby cards and far billboards meet without a gap.

## Shared leaf-card template

The only leaf-card geometry in GPU memory is one unit quad: 4 vertices
(`QuadVertex` = position xy + UV, 16 B each = 64 B) and 6 `uint32` indices
(24 B), 88 B total. `FoliageRenderer::createPipeline()` creates those two
buffers once; every tree instance references them and no per-tree or
per-species vertex/index buffer exists. Species identity is the atlas array
layer stored in the per-card `atlasCell`, so cork oak, eucalyptus and pine share
the same geometry while sampling different 512 px leaf sprays.

Only the instance buffer grows with foliage. `FoliageInstance` is 80 B (five
16-byte vec4 groups: center+size, axisX+stiffness, axisY+windPhase,
axisZ+atlasCell, tint+fade) and is uploaded verbatim, with no second CPU
record copy. The renderer keeps one global list for the scene and draws it with
one `vkCmdDrawIndexed(6, visibleCards, 0, 0, 0)`; the static 88 B of geometry is
independent of tree count.

Memory scaling for `N` cards over `T` trees:

| Item | Size | Grows with |
| --- | ---: | --- |
| Quad vertices + indices | 88 B | never |
| Card instance buffer | 80 B x `N` | cards |
| Draw calls | 1 | never |
| Leaf atlases (3 x 6 layers) | fixed | never |

For the measured forest sizes that is about 13 MB of instances at the
161,664-card overdraw capture, 129 MB at 1,080 trees (1.6M cards) and 796 MB at
the 7,200-tree / 9.95M-card cap, while the static geometry stays 88 B. Before
this upload path `setInstances()` allocated a second 80 B-per-card vector and
repacked every field into it; that extra buffer and pack measured about 75 ms
for 1.6M cards on the development host and are gone, while the staging copy
that actually reaches the device is unchanged.

The per-card instance is a leaf card, not a tree: a tree's cards share the
whole-tree SDF skeleton and the same quad, but keep per-card position, card
frame, size, tint and wind phase so species scatter, wind flutter and the
per-card LOD survive. Different leaf types are atlas array layers in
`atlasCell`, not separate geometry buffers, so all species share the template;
a future species with a genuinely different card shape would get its own
template buffer and an instance range/draw per batch.

`setInstances()` forwards the packed cell + rank in `axisZCell.w`; the vertex
shader masks the cell and uses the rank for a per-card LOD (16/8/4 cards by
projected height). The renderer itself never sorts or filters the buffer, so
the same settings/seed keep the same card order and ranks. A builder-side rank
cap (`FoliageSettings::cardLod`, see
[`docs/foliage.md`](../../../docs/foliage.md#build-time-card-lod)) can already
have removed whole ranks before upload; the renderer draws exactly what was
uploaded and `instanceCount()` reports that reduced count.

## Wind

`update(time, windDirection, windStrength)` stores the frame clock and
horizontal ambient wind; `FoliageSettings::windStrength` multiplies that
ambient value at draw time (the editor's user-facing strength slider). The
vertex shader combines:
- a whole-card sway along the wind, scaled by `settings.branchSway`,
  `1 - stiffness` and a slow gust;
- per-corner flutter along the card normal / wind / card up, scaled by
  `settings.flutterAmplitude` and `settings.flutterFrequency`.

The builder lowers stiffness toward the crown, so high cards move more. The SDF
branch geometry stays static; branch sway does not deform the tree.

## Atlas layout

The PNGs are 2048x1024 with eight 512 px cells; cells 0-5 are populated. The
renderer copies those six cells into one 2D-array image per map (colour sRGB,
normal linear, params linear) and generates a mip chain per layer. Array layers
+ clamp-to-edge make the mip chain safe: no cell can bleed into a neighbour at
any LOD. The shader still insets the card UV by 1.5 texels to avoid the
transparent cell border.

## Integration

The renderer is deliberately not constructed by `MyApp`. The integrator adds it
to `SceneRenderer` and calls it from the solid pass; the exact steps are in
[API.md](API.md#integration-contract). Assets resolve relative to `bin/`:
`assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`, staged by the
normal `cp -a textures bin/` build rule, and shaders load from
`shaders/renderer/foliage/Foliage.{vert,frag}.spv`.

## Notes

- `setInstances()` uploads a static device-local buffer; call it at scene
  publish, not every frame. Replacing a live buffer requires an idle device.
- `setSettings()` keeps a renderer copy; `FoliageWidget` mirrors edits through
  it. `update()` is the live wind source.
- `atlasPreviewPixel()` exposes the CPU colour-atlas down-sample so the editor
  does not need a second GPU texture/descriptor.
- Alpha-to-coverage is not enabled: the shared pipeline builder targets the
  current single-sample solid pass. The shader emits alpha 1 and uses cutout.
- The tree SDF is branches only; the renderer is the sole near foliage
  representation. The distant impostor bake is a separate representation.
- Shaders: [`../../../shaders/renderer/foliage/`](../../../shaders/renderer/foliage/README.md).
- CPU builder: [`models/tree/foliage/`](../../../models/tree/foliage/README.md).
