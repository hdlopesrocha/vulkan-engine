# Wood_007

Pale weathered wood planks with vertical grain and knot holes; scene
texture-array layer 38.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Wood_007/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 38 and the material system samples them by material index
(see `assets/textures/README.md`).
