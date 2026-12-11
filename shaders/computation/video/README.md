# `shaders/computation/video/`

Video frame conversion for the video material layer. One dispatch per uploaded frame converts a decoded 4:2:0 frame, packed tightly into a single R8 image, into the RGBA8 layer of the engine's texture array that the video's material samples. The dispatcher is [`services/VideoTextureService.cpp`](../../../services/VideoTextureService.cpp); the playback pipeline is described in [`docs/videos.md`](../../../docs/videos.md).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `VideoYuvToRgba.comp` | Reads the packed plane (luma rows followed by interleaved U/V chroma pairs, the NV12 byte layout), converts with the host-supplied colour matrix and limited/full range scaling, and writes `targetLayer` (RGBA8). A second `derivedLayer` image receives the tangent-space normal XY, height and roughness derived from the frame. |

## Notes

- Sampling is `texelFetch` plus manual bilinear filtering: the packed plane is one texture, so hardware filtering would mix luma and chroma at the plane boundary, and interleaved chroma needs per-channel filtering.
- Planar `yuv420p` frames are interleaved into the NV12 layout by the uploader, so the shader has a single layout to handle; the negotiated pixel format is confirmed per clip by the host.
- Bindings are set 0: binding 0 `yuvPlane` (sampler2D), binding 1 `targetLayer`, binding 2 `derivedLayer` (both rgba8 images).
- The video layer reads only the derived roughness channel; its normal/height channels remain available to the Textures panel previews. Surface relief is generated from Albedo in [`vulkan/renderer/video/`](../../../vulkan/renderer/video/); see [`services/VideoTextureService.hpp`](../../../services/VideoTextureService.hpp).
