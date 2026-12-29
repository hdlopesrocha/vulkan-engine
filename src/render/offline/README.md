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
| `OfflineEncoder.hpp/.cpp` | Ordered encoder worker with bounded queue/backpressure, BGRA/RGBA conversion, linear-light temporal accumulation, deterministic CPU 2D overlay compositing (editable image/video/text layers with opacity, decoded alpha and optional chroma key via `OverlayCompositor` at each frame timestamp), PNG/EXR image sequence writer (EXR: uncompressed A/B/G/R HALF scanlines, header attributes and offset table validated, linearized sRGB color + linear alpha, both written and decoded consistently), atomic manifest updates, streaming MP4 feed, stats and cancellation/error propagation. |
| `OverlayCompositor.hpp/.cpp` | CPU sRGB overlay compositor for exported frames: evaluates optional per-layer time windows (`startTimeSeconds`/`endTimeSeconds`) and fade-in/fade-out opacity envelopes at the frame timestamp, caches stb_image PNG/RGBA layers, opens Video layers, rasterizes stb_truetype multiline text bitmaps (fixed line-height boxes, UTF-8, optional drop shadow), bilinear image/video scaling, bottom-left pixel coordinates, per-layer opacity/ordering, per-layer `MaterialBlendMode` matching all 19 Photoshop/W3C blend modes from `shaders/includes/BlendModes.glsl` (Normal source-over, Screen `1 - (1 - dst) * (1 - src)`, Multiply, Darken, Color Burn, Linear Burn, Darker Color, Lighten, Color Dodge, Lighter Color, Overlay, Difference, Exclusion, Subtract, Divide, Hue, Saturation, Color, Luminosity; `dst*(1-a) + B(dst,src)*a` with transparent source pixels leaving the frame unchanged and destination alpha 255), decoded image/video alpha, and an optional dominant-channel chroma-key matte with key un-premultiplication and spill suppression applied only when the layer enables `chromaKey` (green-screen footage). |
| `OverlayVideoDecoder.hpp/.cpp` | Optional FFmpeg `libavformat`/`libavcodec`/`libswscale` sequential top-down RGBA8 video frame reader for Video overlays: preserves VP9 WebM alpha by forcing the `libvpx-vp9` decoder (native `vp9` drops alpha), supports MP4 fallback input, timestamp selection, loop restore/hold-last, lookahead frame queue and clear stub when FFmpeg is unavailable. |
| `RenderManifest.hpp/.cpp` | JSON render manifest v2 with exact identity hashes (animation/sequence/scene, settings, mode, resolution, frame rate, quality/temporal settings, frame range, video path), per-frame status/timestamps/timings/byte size/FNV-1a checksum, computed missing-frame list, two-stage MP4 completion marker and crash-safe save/load (temp write + fsync + atomic rename + parent-directory fsync) for resume and deterministic frame-cache reuse. |
| `ExportRecovery.hpp/.cpp` | Crash-resilient export recovery: FNV-1a file checksums, PNG (signature/IHDR/IEND chunk walk) and EXR (magic/dataWindow/offset table) structural validation, per-frame manifest scan that demotes missing/corrupt entries, temp-manifest fallback after interrupted manifest writes, identity mismatch explanation, MP4-only re-encode classification, atomic file finalization, stale temp cleanup and confirmed-restart progress discard. |
| `Mp4Encoder.hpp/.cpp` | Optional FFmpeg libav H.264/H.265 + AAC MP4 encoder (two-stage `encodeImageFiles` accepting completed PNG RGBA8 or offline half-float EXR frames, with `encodePngFiles` retained as an alias, plus streaming frame API), BT.709 YUV420p, CRF/bitrate, cancellation and error reporting. Writes to `<output>.tmp.mp4` and atomically replaces the final path only after the trailer is written so interrupted/failed encodes preserve the previous output and never leave a partial MP4. |
| `AudioClipDecoder.hpp/.cpp` | Optional FFmpeg audio decode to stereo 48 kHz float PCM and waveform peak extraction; stub reports FFmpeg unavailable. |


### Crash-safe resumable exports
- `OfflineEncoder` writes the atomic manifest identity marker when a non-streaming export starts, writes each frame to `frame_XXXXXX.<ext>.tmp`, fsyncs and atomically renames it, then validates container structure + computes its byte size/checksum before marking the manifest entry `complete` and atomically saving the manifest. Cancellation/failure preserves every committed frame and manifest entry.
- A resumed export loads a pre-validated manifest (or validates it through `ExportRecovery::analyze`), scans every frame in the requested range individually (gaps and corrupt files are re-rendered, valid frames are reused) and supports two-stage MP4 resume: when the image sequence is complete but the MP4 is missing/incomplete, only `Mp4Encoder::encodeImageFiles` runs again; the final video appears via atomic `.tmp.mp4` rename.
- Manifest and image/video temp files left by a crash are cleaned on the next start; a valid `manifest.json.tmp` can recover an interrupted manifest write when the final manifest is missing/corrupt. Project/sequence/scene/settings/mode/resolution/frame-rate/quality/temporal/range changes fail identity comparison instead of silently mixing incompatible frames.

### Readback memory coherence
- `OfflineFrameCapture::pollCompleted()` calls `vmaInvalidateAllocation()` on the mapped staging allocation before CPU pixel readback so VMA allocations without `HOST_COHERENT` return the GPU-written frame bytes reliably on all devices.
