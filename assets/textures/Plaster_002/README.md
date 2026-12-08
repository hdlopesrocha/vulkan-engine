# Plaster_002

Beige fine plaster; scene texture-array layer 92.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 256×256. The build stages this folder to
`bin/assets/textures/Plaster_002/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 92 and the material system samples them by material
index (see `assets/textures/README.md`).
