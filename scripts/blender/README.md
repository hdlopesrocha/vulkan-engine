# `scripts/blender/`

Blender-side tooling for octree exports. The script rebuilds the engine's solid material blending inside Blender so an exported scene can be opened, rendered and inspected without the Vulkan runtime.

## Contents

| File / folder | Purpose |
|---|---|
| `octree_import.py` | Blender importer and material builder for the `.glb` plus `.octree.json` produced by the engine's Blender export. Creates materials, triplanar texturing, per-vertex HSV tint, grass bake and SDF proxy objects, with optional render and `.blend` save. Validates/normalizes the sidecar v2 `"compression"` block (algorithm, preset, error/LOD limits), supports `--compression <Recursive|Symbol|Fourier|Wavelet|LowRank|Hybrid>` and `--compression-preset <...>` overrides and stores the resolved config on scene custom properties (`sdf_compression_algorithm`, `sdf_compression_preset`, `sdf_compression_enabled`, `sdf_compression_config`). |

## Notes

Run it inside Blender 4.x, not with a system Python:

```sh
blender --background --python scripts/blender/octree_import.py -- <config.octree.json | file.glb> [options]
```

Options include `--render <png>`, `--save-blend <path>`, `--engine eevee|cycles`, `--samples <n>`, `--no-grass`, `--no-sdf` and `--no-light`. The material graph ports `SolidSurface`, `Triplanar`, `TangentBasis` and `Hsv` from `shaders/includes/`; lighting, wind, tessellation displacement and ray-marched effects are approximated as described in [../../docs/specs/blender_export.md](../../docs/specs/blender_export.md).
