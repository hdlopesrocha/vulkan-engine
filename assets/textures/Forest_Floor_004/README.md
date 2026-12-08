# Forest_Floor_004

Leaf-litter forest floor; scene texture-array layer 67.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

The five maps are 2048×2048. Imported from the December 2026 pack drop by
`scripts/import_textures.py`, which renamed the vendor maps
(`baseColor`/`normal`/`height`/`roughness`/`ambientOcclusion`) to this layout.
The build stages this folder to `bin/assets/textures/Forest_Floor_004/`; `scenes/SceneMaterialTable.cpp`
loads the maps into texture-array layer 67 and the LandBrush palette samples
them by material index (see `assets/textures/README.md`).
