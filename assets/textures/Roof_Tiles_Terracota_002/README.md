# Roof_Tiles_Terracota_002

Clean orange-red curved terracotta roof tiles; scene texture-array layer 37.
The folder keeps the source pack's `Terracota` spelling.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Roof_Tiles_Terracota_002/`; `scenes/SceneMaterialTable.cpp`
loads the maps into texture-array layer 37 and the material system samples them
by material index (see `assets/textures/README.md`).
