# Bark_006_Grey

Grey cork-oak bark with knobbly cork plates; scene texture-array layer 30.
Painted on the cork oak tree family's branch capsules.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Bark_006_Grey/`; `scenes/SceneMaterialTable.cpp` loads the maps
into texture-array layer 30 and the material system samples them by material
index (see `assets/textures/README.md`).
