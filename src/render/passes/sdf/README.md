# `src/render/passes/sdf/`

Generic GPU-driven SDF renderer, independent of the terrain octree. Each SDF container is a proxy-cube instanced draw; the fragment shader traverses the container's SDF definitions, materials and spatial grid for the surface, volume, emissive and transparent modes. It renders into its own per-frame color+depth targets, which the post-process composite layers over the scene. Procedural fire, the smoke bomb and font-to-SDF text are the consumers.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SdfRenderer.hpp`, `.cpp` | Scene upload (fire/smoke/text), per-frame slot buffers, glyph atlas upload, descriptor sets, proxy-cube draw, cull preparation and profile passes, plus offscreen target management; owns the generic and surface-only fragment pipeline variants and the `TextObject`. |
| `SdfFrameSlot.hpp` | `SdfFrameSlot`: the Vulkan buffer handles (staging and device-local twins), glyph-record buffers and the per-slot R16 glyph atlas image/staging buffer for one frame slot. |

## Notes

- Main-scene defaults keep the smoke cloud and automatic bullet disabled (`SdfSmokeConfig::enabled=false`, `SdfBulletConfig::autoFire=false`); Animation Studio sequences own them per shot through `effects.smoke.*`/`effects.bullet.*` tracks and `applySmokeEffectConfig()`, with snapshot restore preserving the pre-preview state.
- All march inputs are frame-slot local, so rewriting scene buffers for frame N cannot race draws still reading slots N-1/N-2. Large arrays are staged to device-local copies; only the small params/smoke blocks stay host-visible. The glyph atlas is per-slot too: its staging buffer is memcpy'd and the image copy is recorded in `recordSlotCopies()` (host→transfer barrier, layout transitions, buffer→image copy), so a text edit never touches an in-flight atlas.
- Text integration: `text::TextObject` builds one container + instance per glyph; `refreshMergedLocked()` merges its `SdfScene` with lava/smoke and remaps glyph indices. The renderer owns the glyph-record SSBO (set=1 binding=11), the R16 atlas (binding=12), `glyphAtlasSampler`, and `applyText()`. Text enables the march even when the optional fire/smoke raymarch setting is off. See [`../../../docs/specs/text-sdf.md`](../../../docs/specs/text-sdf.md).
- GPU-layout structs live in `../../../sdf/types/` (including `SdfGlyphRecord`) and mirror `../../../shaders/types/`; the renderer uploads them without conversion.
- Two fragment pipelines share the vertex module, descriptor layout and pipeline layout: the generic `SdfRenderer.frag` and the surface variant (`SdfRendererSurface.frag`, compiled with `-DSDF_VARIANT=1`). Surface/Transparent modes use the variant when available.
- Shaders: `../../../shaders/renderer/sdf/SdfRenderer.vert`, `.frag`; grid and scene helpers under `../../../shaders/includes/sdf/`.
- `createRenderTargets()` clears every new color+depth target once (transparent black, depth 1.0) and leaves both in `SHADER_READ_ONLY_OPTIMAL`; the post-process composite samples these targets even on frames where the SDF task is elided, so freshly recreated offscreen targets never contain undefined memory.
