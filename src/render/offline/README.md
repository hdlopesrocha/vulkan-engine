# `src/render/offline/`

Dedicated offline capture and encoding stack for deterministic animation
rendering. It reuses the existing Vulkan scene renderer/post-process composite
through a render-extent override and offscreen target, and never replaces the
interactive renderer. Excluded from the headless server build by the
`src/render/` filter; FFmpeg paths are compiled only under `HAVE_FFMPEG` with
stubs otherwise.

**API reference:** [API.md](API.md)

## Files

| File | Purpose |
|---|---|
| `OfflineFrameCapture.hpp/.cpp` | Per-slot offscreen color (swapchain format) + depth (D32) targets, host-visible staging ring, Synchronization2 layout barriers, image-to-buffer copy, fence-submitted offline frames with pending frame-graph timeline waits, `subpass` tagging for crossfade shot pairs, ordered completion polling and thread-safe staging release. |
| `OfflineFrameJob.hpp` | Readback job handed from the render thread to the encoder worker (frame/sample metadata, staging pointer and release callback). |
| `OfflineEncoder.hpp/.cpp` | Ordered encoder worker with bounded queue/backpressure, BGRA/RGBA conversion, linear-light temporal accumulation, deterministic CPU 2D overlay compositing (editable image/video/text layers with opacity and chroma key via `OverlayCompositor` at each frame timestamp), PNG/EXR image sequence writer (EXR: uncompressed A/B/G/R HALF scanlines, header attributes and offset table validated, linearized sRGB color + linear alpha, both written and decoded consistently), atomic manifest updates, streaming MP4 feed, stats and cancellation/error propagation. |
| `OverlayCompositor.hpp/.cpp` | CPU sRGB source-over overlay compositor for exported frames: caches stb_image PNG/RGBA layers, opens Video layers, rasterizes stb_truetype multiline text bitmaps (fixed line-height boxes, UTF-8, optional drop shadow), bilinear image/video scaling, bottom-left pixel coordinates, per-layer opacity/ordering and dominant-channel chroma-key matte with key un-premultiplication and spill suppression (green-screen removal for Image/Video layers). |
| `OverlayVideoDecoder.hpp/.cpp` | Optional FFmpeg `libavformat`/`libavcodec`/`libswscale` sequential RGBA8 video frame reader for Video overlays: timestamp selection, loop restore/hold-last, lookahead frame queue and clear stub when FFmpeg is unavailable. |
| `RenderManifest.hpp/.cpp` | JSON render manifest with exact identity hashes, per-frame status/timestamps/timings and atomic save/load for resume and deterministic frame-cache reuse. |
| `Mp4Encoder.hpp/.cpp` | Optional FFmpeg libav H.264/H.265 + AAC MP4 encoder (two-stage `encodeImageFiles` accepting completed PNG RGBA8 or offline half-float EXR frames, with `encodePngFiles` retained as an alias, plus streaming frame API), BT.709 YUV420p, CRF/bitrate, cancellation and error reporting. |
| `AudioClipDecoder.hpp/.cpp` | Optional FFmpeg audio decode to stereo 48 kHz float PCM and waveform peak extraction; stub reports FFmpeg unavailable. |


### Readback memory coherence
- `OfflineFrameCapture::pollCompleted()` calls `vmaInvalidateAllocation()` on the mapped staging allocation before CPU pixel readback so VMA allocations without `HOST_COHERENT` return the GPU-written frame bytes reliably on all devices.
