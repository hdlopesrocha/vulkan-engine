# Azulejos_001

Blue and white ornate azulejo; scene texture-array layer 111.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 2048×2048. The build stages this folder to
`bin/assets/textures/Azulejos_001/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 111 and the material system samples them by material
index (see `assets/textures/README.md`).
