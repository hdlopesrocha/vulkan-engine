# Abstract_Organic_005

Pale blue organic maze pattern; scene texture-array layer 83.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Abstract_Organic_005/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 83 and the material system samples them by material
index (see `assets/textures/README.md`).
