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
| `OfflineFrameCapture.hpp/.cpp` | Per-slot offscreen color (swapchain format) + depth (D32) targets, host-visible staging ring, Synchronization2 layout barriers, image-to-buffer copy, fence-submitted offline frames with pending frame-graph timeline waits, ordered completion polling and thread-safe staging release. |
| `OfflineFrameJob.hpp` | Readback job handed from the render thread to the encoder worker (frame/sample metadata, staging pointer and release callback). |
| `OfflineEncoder.hpp/.cpp` | Ordered encoder worker with bounded queue/backpressure, BGRA/RGBA conversion, linear-light temporal accumulation, PNG/EXR image sequence writer, atomic manifest updates, streaming MP4 feed, stats and cancellation/error propagation. |
| `RenderManifest.hpp/.cpp` | JSON render manifest with exact identity hashes, per-frame status/timestamps/timings and atomic save/load for resume and deterministic frame-cache reuse. |
| `Mp4Encoder.hpp/.cpp` | Optional FFmpeg libav H.264/H.265 + AAC MP4 encoder (two-stage PNG-sequence helper and streaming frame API), BT.709 YUV420p, CRF/bitrate, cancellation and error reporting. |
| `AudioClipDecoder.hpp/.cpp` | Optional FFmpeg audio decode to stereo 48 kHz float PCM and waveform peak extraction; stub reports FFmpeg unavailable. |
