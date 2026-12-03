# `vulkan/ssbo/`

CPU mirrors of `std430` storage-buffer element structs. Each file mirrors one GLSL type that is uploaded as an array: the C++ object is copied verbatim, so `sizeof()` is the array stride and every field is a `vec4` (or a sequence of them) to keep CPU and GPU packing identical.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Material.hpp` | 256-byte material palette entry bound at set 0 binding 5; flags, mapping, specular, normal, tessellation, roughness/AO, layer kind, displacement and secondary-pattern blocks. |
| `WaterParams.hpp` | 42 x `vec4` (672 B) water element per layer: optical params, blur, waves, caustics, absorption, refraction, shore zones, region colours and music-reactive audio. |

## Notes

- GLSL twins are `../../shaders/ssbo/Material.glsl` and `../../shaders/ssbo/WaterParams.glsl`; field order and offsets are checked by `static_assert` in both C++ headers.
- `MaterialManager` converts `MaterialProperties` to `Material` and uploads the palette; `WaterRenderer` updates one `WaterParams` element per layer and uploads the array.
- Shaders read named views of these structs (`MaterialNamed`, `WaterParamsNamed` under `shaders/types/`) so component meanings stay documented on the GPU side too.
- Adding a field means updating the C++ struct, the GLSL struct, the named accessor and any code that packs the struct.
