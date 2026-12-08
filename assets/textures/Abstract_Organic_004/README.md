# Abstract_Organic_004

Bright green organic cell pattern; scene texture-array layer 82.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Abstract_Organic_004/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 82 and the material system samples them by material
index (see `assets/textures/README.md`).
