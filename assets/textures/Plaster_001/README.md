# Plaster_001

White plaster; scene texture-array layer 93.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1025×1025. The build stages this folder to
`bin/assets/textures/Plaster_001/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 93 and the material system samples them by material
index (see `assets/textures/README.md`).
