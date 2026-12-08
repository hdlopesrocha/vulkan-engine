# Bark_Pine_003

Pine bark with layered brown plates; scene texture-array layer 31. Painted on
the pine tree family's branch capsules.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Bark_Pine_003/`; `scenes/SceneMaterialTable.cpp` loads the maps
into texture-array layer 31 and the material system samples them by material
index (see `assets/textures/README.md`).
