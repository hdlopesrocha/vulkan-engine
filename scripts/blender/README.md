# `scripts/blender/`

Blender-side tooling for octree exports. The script rebuilds the engine's solid material blending inside Blender so an exported scene can be opened, rendered and inspected without the Vulkan runtime.

## Contents

| File / folder | Purpose |
|---|---|
| `octree_import.py` | Blender importer and material builder for the `.glb` plus `.octree.json` produced by the engine's Blender export. Creates materials, triplanar texturing, per-vertex HSV tint, grass bake and SDF proxy objects, with optional render and `.blend` save. |

## Notes

Run it inside Blender 4.x, not with a system Python:

```sh
blender --background --python scripts/blender/octree_import.py -- <config.octree.json | file.glb> [options]
```

Options include `--render <png>`, `--save-blend <path>`, `--engine eevee|cycles`, `--samples <n>`, `--no-grass`, `--no-sdf` and `--no-light`. The material graph ports `SolidTesc`, `SolidTese`, `SolidSurface`, `Triplanar`, `TangentBasis` and `Hsv` from `shaders/includes/`; lighting, wind, tessellation displacement and ray-marched effects are approximated as described in [../../docs/blender_export.md](../../docs/blender_export.md).
