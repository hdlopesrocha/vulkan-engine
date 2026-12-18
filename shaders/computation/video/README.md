# `shaders/computation/video/`

Video frame conversion for the video material layer. One dispatch per uploaded frame converts a decoded 4:2:0 frame, packed tightly into a single R8 image, into the RGBA8 layer of the engine's texture array that the video's material samples. The dispatcher is [`src/render/passes/video/VideoTextureService.cpp`](../../../services/VideoTextureService.cpp); the playback pipeline is described in [`docs/specs/videos.md`](../../../docs/specs/videos.md).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `VideoYuvToRgba.comp` | Reads the packed plane (luma rows followed by interleaved U/V chroma pairs, the NV12 byte layout), converts with the host-supplied colour matrix and limited/full range scaling, and writes `targetLayer` (RGBA8). A second `derivedLayer` image receives one R8 roughness value derived from the frame's luma contrast. |

## Notes

- Sampling is `texelFetch` plus manual bilinear filtering: the packed plane is one texture, so hardware filtering would mix luma and chroma at the plane boundary, and interleaved chroma needs per-channel filtering.
- Planar `yuv420p` frames are interleaved into the NV12 layout by the uploader, so the shader has a single layout to handle; the negotiated pixel format is confirmed per clip by the host.
- Bindings are set 0: binding 0 `yuvPlane` (sampler2D), binding 1 `targetLayer` (`rgba8`), binding 2 `derivedLayer` (`r8`).
- The derived array is a single roughness channel, sampled through a `(R,R,R,R)` view so the video layer and shape shaders keep reading `.a`. There is no derived normal or height map. Surface relief is generated from Albedo in [`src/render/passes/video/`](../../../vulkan/renderer/video/); see [`src/render/passes/video/VideoTextureService.hpp`](../../../services/VideoTextureService.hpp).
