# Stylized_Roof_Tiles_001

Hand-painted stylized clay roof tiles in muted grey-brown tones; scene
texture-array layer 35.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Stylized_Roof_Tiles_001/`; `scenes/SceneMaterialTable.cpp` loads
the maps into texture-array layer 35 and the material system samples them by
material index (see `assets/textures/README.md`).
