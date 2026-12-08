# Bark_006

Brown, deeply fissured oak bark with moss in the crevices; scene texture-array
layer 29. Used as the generic bark for the tree test shapes.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Bark_006/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 29 and the material system samples them by material index
(see `assets/textures/README.md`).
