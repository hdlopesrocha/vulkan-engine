# `src/render/passes/foliage/`

Instanced leaf-card renderer for the procedural trees. `FoliageRenderer` owns
the three leaf-atlas arrays, the sampled-image descriptor set, the instanced
unit-quad pipeline, one shared card set per tree model and the compact per-tree
transforms. It draws into an already-begun solid colour+depth scope, after the
terrain and tree impostors, so cards depth-test and depth-write against the same
scene depth.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `FoliageRenderer.hpp`, `.cpp` | Atlas load (stb_image) and split into six 512 px array layers with full mip chains: each atlas cell is repacked into a contiguous `cellWidth x cellHeight` staging slice and uploaded with one `vkCmdCopyBufferToImage` per layer (`bufferRowLength = cellWidth`, `bufferImageHeight = cellHeight`), so source footprints never extend into a neighbouring VMA allocation or overlap in validation; sampler/descriptor/pipeline creation, CPU card upload, wind state, the draw call and the CPU atlas preview used by the editor. |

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

The draw is one indexed instanced call per shared card set (`6` indices, `cardCount × treeCount` instances).
No blend state: alpha cutoff discards, so the cards write depth and are
composited before the post-process pass. Set
`FoliageSettings::cullDistance` to the same hand-off distance used by
`TreeImpostorRenderer` so nearby cards and far billboards meet without a gap.

## Shared leaf cards per tree model

The leaf-card geometry and the per-card arrangement are shared. A model owns
one local-space `FoliageInstance` set (80 B/card, 1,056-1,760 cards for the
nine forest models); every instance of that model reuses the same set and
supplies only its 48 B tree transform (position, scale, rotation). The nine
forest models therefore have nine shared card sets, not one per tree. The unit
quad (4 vertices / 6 indices, 88 B) remains one immutable template for all
leaf types; the atlas layer in `axisZCell.w` selects the species.

`FoliageRenderer::setForest()` uploads the concatenated card sets and tree
transforms once per forest publish. `draw()` issues one indexed instanced draw
per shared card set with `instanceCount = cardCount × treeCount`; the vertex
shader splits `gl_InstanceIndex` into card and tree indices and composes the
world card. A tree instance only contributes its transform, so increasing the
number of instances grows the compact tree buffer, not the shared card data.

| Item | Size | Grows with |
| --- | ---: | --- |
| Quad vertices + indices | 88 B | never |
| Shared card sets | 80 B x model cards | distinct models |
| Tree transforms | 48 B x trees | instances |
| Draw calls | one per shared card set | distinct models |
| Leaf atlases (3 x 6 layers) | fixed | never |

Measured at the shipped 15,000-tree Madeira default: nine shared card sets
(13,472 cards = 1.03 MiB), 15,000 tree transforms (0.69 MiB) and 22,453,296
rendered cards. The previous per-instance card stream would have stored
22,453,296 × 80 B = 1.67 GiB on CPU and GPU; the renderer now uploads ~1.7 MiB
of card/tree data. See the forest density report for the scene-level numbers.

The shared card set is built in normalized tree space (`FoliageSystem::
buildTemplate()`); the per-tree transform rotates/scales it into the scene. The
per-card atlas cell/rank, stiffness and phase survive; a per-tree phase offset
in the vertex shader keeps neighbouring trees from swaying in lockstep. The
renderer never sorts or filters the shared sets; the build-time card LOD is
applied once to the template, and the shader's 16/8/4 projected-height tiers
still drop distant ranks.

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
[API.md](API.md#integration). Assets resolve relative to `bin/`:
`assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png`, staged by the
normal `cp -a textures bin/` build rule, and shaders load from
`shaders/renderer/foliage/Foliage.{vert,frag}.spv`.

## Notes

- `setForest()` uploads static device-local card/tree buffers; call it at scene
  publish, not every frame. Replacing a live buffer requires an idle device.
- `setSettings()` keeps a renderer copy; `FoliageWidget` mirrors edits through
  it. `update()` is the live wind source.
- `atlasPreviewPixel()` exposes the CPU colour-atlas down-sample so the editor
  does not need a second GPU texture/descriptor.
- Alpha-to-coverage is not enabled: the shared pipeline builder targets the
  current single-sample solid pass. The shader emits alpha 1 and uses cutout.
- The tree SDF is branches only; near foliage is either the default runtime
  SDF-repetition leaf-cluster scene (`SDF_PRIM_LEAF_CLUSTER` built by
  `SdfVegetationSceneBuilder`) or, when `sdfLeaves=false`, these instanced
  leaf cards (the card draw is skipped while `MyApp::sdfLeavesActive_` is
  true). The distant impostor bake is a separate representation.
- Shaders: [`../../../shaders/renderer/foliage/`](../../../shaders/renderer/foliage/README.md).
- CPU builder: [`src/world/trees/foliage/`](../../../models/tree/foliage/README.md).
