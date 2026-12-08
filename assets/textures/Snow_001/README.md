# Snow_001

White snow material; scene texture-array layer 9.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Snow_001/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 9 and the material system samples them by material index
(see `assets/textures/README.md`). The dynamic ground-snow shading samples this same
layer (`SNOW_MATERIAL_INDEX = 9`) for its visible albedo, normal, roughness and
AO; the procedural weather field only supplies the depth/coverage.
