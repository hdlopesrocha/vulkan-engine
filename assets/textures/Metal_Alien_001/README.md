# Metal_Alien_001

Black-and-white organic metal cells; scene texture-array layer 88.

The source pack ships a specular map rather than roughness; `ROUGH.jpg` is its
inverted grayscale, so reflective detail reads as lower roughness.

| File | Role |
|------|------|
| `COLOR.jpg` | Albedo / base colour (sRGB) |
| `HEIGHT.jpg` | Height / displacement field |
| `NORMAL.jpg` | Tangent-space normal map |
| `OCC.jpg` | Ambient occlusion |
| `ROUGH.jpg` | Roughness |

All five maps are 1024×1024. The build stages this folder to
`bin/assets/textures/Metal_Alien_001/`; `scenes/SceneMaterialTable.cpp` loads the maps into
texture-array layer 88 and the material system samples them by material
index (see `assets/textures/README.md`).
