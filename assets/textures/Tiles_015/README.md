# Tiles_015

Yellow and blue ornate tiles; scene texture-array layer 109.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Tiles_015/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 109 and the material system samples them by material
index (see `assets/textures/README.md`).
