# Stone_Path_002

Worn stone path slabs; scene texture-array layer 76.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

The five maps are 1024×1024. Imported from the December 2026 pack drop by
`scripts/import_textures.py`, which renamed the vendor maps
(`baseColor`/`normal`/`height`/`roughness`/`ambientOcclusion`) to this layout.
The build stages this folder to `bin/assets/textures/Stone_Path_002/`; `scenes/SceneMaterialTable.cpp`
loads the maps into texture-array layer 76 and the LandBrush palette samples
them by material index (see `assets/textures/README.md`).
