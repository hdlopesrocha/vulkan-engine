# grid

Debug checker/grid texture used by the debug cube renderer.

| File | Role |
|------|------|
| `COLOR.png` | 512×512 RGBA checkerboard |

This folder is not a material pack. `COLOR.png` is loaded directly by
`vulkan/renderer/debug/DebugCubeRenderer.cpp` as `assets/textures/grid/COLOR.png`,
outside the five scene texture arrays. The build stages it to
`bin/assets/textures/grid/`.
