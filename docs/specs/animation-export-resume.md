# Resumable Animation Studio exports

Animation Studio exports are crash-safe and resumable. Every non-streaming
export (PNG/EXR image sequence or two-stage MP4) is backed by a persistent,
atomically updated render manifest and a numbered image sequence. Starting the
same export again automatically validates the previous progress and continues
from the first frame that is not valid, including after manual/ESC
cancellation, application crash/termination, system shutdown/power loss or an
interrupted MP4 encode.

## Stored files and locations

All export files live together in the resolved output directory
(`RenderSettings::outputDirectory`, or `<base>/<sequence-slug>/` for a
standalone sequence export; each queued sequence owns its own slug directory):

| File | Meaning |
|---|---|
| `manifest.json` (`RenderSettings::manifestPath`) | Render manifest v2 (`RenderManifest`). Written atomically (`manifest.json.tmp` → fsync → rename → parent-dir fsync). |
| `frame_000000.png` / `frame_000000.exr` … | Persistent image sequence written atomically (`<file>.tmp` → fsync → rename), one file per output frame index. |
| `animation.mp4` (`RenderSettings::videoPath`) | Final MP4 for two-stage MP4 export. Encoded into `animation.mp4.tmp.mp4` and atomically renamed only after the trailer is written. |
| `animation_project.anim.json` | Project snapshot the autotest writes beside the frames. |

The manifest identity records the animation/project name and content hash, the
sequence name/index, scene identity/content version, render-settings hash,
resolution, frame rate (rational numerator/denominator), output format
(`png`/`exr`), output mode (`image_sequence`/`mp4`), streaming flag, color
space, quality preset, temporal sample count, motion blur/shutter settings,
frame range, video path and per-frame entries. Each completed entry records
its filename, timestamp, timings, byte size and FNV-1a checksum over the final
file. The serialized manifest also carries the computed list of missing frames
and a two-stage `mp4EncodingComplete` flag. Both 64-bit hashes and checksums
are serialized as decimal strings so they survive JSON's double-precision
number model exactly.

## Automatic checkpointing

During rendering (`OfflineEncoder`):

1. The encoder writes the export identity manifest atomically when the export
   starts, so a crash at frame 0 still leaves an identifiable incomplete
   export and no stale manifest from another configuration can be mistaken for
   current progress.
2. Each frame is rendered/read back on the main thread, queued through the
   bounded encoder worker, temporally accumulated and overlay-composited, then
   written to a temporary file.
3. The temporary image is fsynced, atomically renamed over its final name, and
   structurally validated (PNG signature/IHDR/IEND chunk walk or EXR
   magic/version/dataWindow/scanline table) while its byte size and FNV-1a
   checksum are computed.
4. Only after validation succeeds is the frame entry marked `Complete` and the
   manifest atomically saved. A failed write/validation leaves the entry
   `Failed` and removes the bad final image.
5. Cancellation stops scheduling new frames, waits for pending GPU fences and
   readbacks, flushes every already-submitted frame through the encoder,
   finishes and saves the manifest atomically, releases capture/encoder
   resources, restores the interactive renderer and leaves every committed
   frame/manifest on disk. The manifest and image sequence are never deleted by
   cancellation.

## Automatic resume detection

When an export starts (or when the Animation Studio queries recoverable
exports), `ExportRecovery::analyze()` inspects the target export's manifest:

1. It loads the manifest. If the final file is missing/corrupt, a valid
   `manifest.json.tmp` left by an interrupted manifest write is used instead.
2. It compares the manifest identity against the current project/render-plan
   identity built from the existing project content hash, scene identity/version,
   settings hash, sequence identity, resolution, format/mode, frame rate,
   quality preset, temporal/motion-blur settings, frame range and video path.
   Any mismatch is reported with the changed fields; incompatible frames are
   never silently reused.
3. It does **not** resume from the last recorded frame number. Every frame in
   `[startFrame, endFrame]` is checked individually: a frame is reusable only if
   its entry is `Complete`, its file exists and is non-empty, its byte size
   matches the recorded size, its container structure is valid and its checksum
   matches (legacy v1 entries without a checksum still get structural/size
   validation). Missing entries, gaps, truncated/corrupt files and recorded
   entries whose file vanished are collected as missing/invalid and demoted to
   `Pending` in the sanitized manifest; all other valid frames are reused.
4. The remaining work is classified as:
   - `RenderFrames` — some frames are missing/invalid; resume starts at the
     first missing frame while reusing every valid completed frame.
   - `EncodeMp4` — the image sequence is complete and valid but the two-stage
     MP4 is absent/incomplete; only MP4 encoding runs (no frames are rendered,
     no offline GPU capture session is created).
   - Complete — every requested frame (and the finalized MP4 for two-stage MP4)
     is valid; the export is reused without rendering or re-encoding.

Stale `frame_*.tmp`, `*.tmp.mp4` and `manifest.json.tmp` files are cleaned when
the export starts/re-saves its manifest. Direct `startRender()` /
`startRenderSequence()` / `startRenderAllSequences()` calls automatically apply
this validation and reuse valid frames; a matching manifest with an incomplete
export is therefore resumed without any extra user action. A mismatched or
unreadable manifest (when `resume` is enabled and `overwriteExisting` is false)
is refused with an explanation instead of starting silently.

## Animation Studio interface

`AnimationStudioController::exportResumeInfo()` produces an
`AnimationExportResumeInfo` snapshot for the combined export or the active
sequence's standalone MP4 export. When a previous incomplete export is detected
the Animation Studio **Render Progress & Diagnostics** section shows an
**Interrupted Export** panel with:

- animation and sequence name, a clear recoverable-export indication and a
  progress bar;
- completed/remaining frame counts, first missing frame and invalid/missing
  file count;
- previous resolution, frame rate, output format/mode, quality preset,
  temporal sampling/motion blur/shutter angle, frame range, output directory,
  manifest and video paths, and the next stage (render frames or encode MP4);
- **Resume Export** (`startResumeExport()`) — continues from the first missing
  frame, reuses valid completed frames and preserves the existing output
  directory (or re-encodes only the MP4 for an `EncodeMp4` export);
- **Restart Export** (`startRestartExport()`) — opens an explicit confirmation
  dialog, then discards manifest-listed frame images, `frame_*` images,
  manifest/temp files and partial video output and starts fresh from frame 0.

When the stored manifest identity mismatches the current project/render
settings or the manifest is unreadable, the panel explains the mismatch and
offers only a confirmed fresh restart. When no interrupted export exists the
normal export interface is unchanged.

## MP4 two-stage recovery

An interrupted MP4 container cannot be resumed by appending frames. MP4 export
therefore uses two persistent stages:

1. **Stage 1 — image sequence:** render every frame into the resumable image
   sequence + manifest described above. Overlays, crossfades, temporal
   accumulation and frame timestamps are baked into the numbered frames.
2. **Stage 2 — encode:** `Mp4Encoder::encodeImageFiles()` encodes the complete
   image sequence in frame order into `<video>.tmp.mp4`, muxing the project's
   audio tracks with the same timeline offset, codec/CRF/bitrate/preset settings
   used by an uninterrupted export, then fsyncs and atomically replaces the
   final `.mp4` and sets `mp4EncodingComplete = true` in the manifest.

If stage 2 is cancelled, fails, or the process crashes/terminates:

- the temp `.tmp.mp4` is removed/ignored and any previous final MP4 remains
  untouched (aborting never deletes a previously valid final video);
- every rendered image and the manifest remain intact with
  `mp4EncodingComplete = false`;
- the next export (or the explicit **Encode Completed Image Sequence to MP4**
  action) detects `EncodeMp4`, validates the image sequence, and runs only
  stage 2 without rendering frames again;
- after a successful encode the image sequence is kept (`keepImageSequence`
  default/true) or pruned according to the existing cleanup setting. A
  finished MP4 remains reported complete even if the images were cleaned.

Streaming MP4 (`streamingEncode = true`) remains the explicit low-disk
non-resumable mode and is unchanged; the default two-stage MP4 mode is fully
resumable.

## Crash and consistency recovery

- **Missing/corrupted frame files:** demoted to `Pending`; only those frames
  are re-rendered, all valid frames are reused.
- **Incomplete manifest writes:** atomic temp+fsync+rename keeps the previous
  manifest valid; if the final manifest is missing/corrupt and `.tmp` parses
  with matching identity, the temp manifest is recovered.
- **Stale temporary files:** frame/video/manifest temp files are removed on
  resume/restart.
- **Changed project/settings/scene version:** identity comparison fails and
  explains the mismatching fields; no old frames are reused. The user must
  confirm Restart Export (or explicitly overwrite) for a fresh export.
- **Interrupted encoder operations:** preserve the image sequence + manifest;
  MP4 re-encoding is independent of rendering.

## Deterministic rendering on resume

Resume never simply seeks the animation clock to the first missing frame.
During the render loop, every output ordinal is still visited in order: skipped
completed frames call `prepareOutputFrame()` (advancing the replayable command
runtime, recipe/log replay, fixed-step simulation, weather/wind/water/cloud
state, deterministic video playback, droplets/wind particles and
destruction/masonry/matrix runtimes with their checkpoint/seek mechanisms) so
the simulation state at the first rendered frame matches an uninterrupted run.
Temporal samples re-render the full sample set per output frame and accumulate
in linear light; crossfade frames render both outgoing and incoming shots and
dissolve in linear light before encoding. The animation clock remains derived
from exact rational frame timestamps.

## Batch sequence exports

`startRenderAllSequences()` queues each sequence with its own slug directory,
manifest and MP4. On interruption the completed sequences keep their frames and
MP4s, the currently interrupted sequence keeps its partial manifest/frames, and
re-running the batch:

- skips sequences whose manifest is complete (valid frames + finalized MP4)
  without re-rendering or re-encoding them;
- resumes the interrupted sequence from its first missing frame;
- continues with the remaining sequences.

## API summary

- `RenderManifest` (`src/render/offline/RenderManifest.hpp`): manifest v2
  identity/entry/checksum/missing-frame/mp4-state fields and atomic save/load.
- `ExportRecovery` (`src/render/offline/ExportRecovery.hpp`): file validation,
  checksums, manifest analysis/sanitization, identity mismatch descriptions,
  atomic finalization, stale-temp cleanup and restart progress discard.
- `OfflineEncoder::buildIdentity(config)`, `OfflineEncoder::Config::
  hasResumeManifest/resumeManifest`, validated atomic frame writes.
- `Mp4Encoder`: temp `.tmp.mp4` output with atomic final replacement and
  temp-only abort cleanup.
- `AnimationStudioController`: `exportResumeInfo()`, `startResumeExport(error)`,
  `startRestartExport(error)`, automatic resume in `startRender*`, `EncodeMp4`
  stage-2 shortcut, manifest `mp4EncodingComplete` updates, batch skip/resume.
- `AnimationStudioUiHost` / `AnimationStudioWidget`: resume panel with
  confirm-restart modal.

## Automated coverage

`tests/animation_offline_test.cpp` (CPU, 173 checks) covers manifest v2
serialization/identity, exact 64-bit hashes/checksums, per-frame missing and
corrupted/truncated PNG detection, interior gaps, temp-manifest recovery,
corrupt manifest rejection, MP4 encode-only classification, finished-MP4
cleanup semantics, atomic finalize, stale-temp cleanup and restart discard.

`scripts/test_animation_studio.sh --gpu` drives the real Maximum-quality
headless pipeline for: uninterrupted PNG export + manifest checksums; manual
cancel + resume; simulated ESC cancel + resume; restart-in-a-new-process +
resume; missing-frame recovery; corrupted-frame recovery; identity mismatch
(refusal + explained fields) and confirmed fresh restart; MP4 encode
interruption preserving the image sequence and MP4-only re-encode without
re-rendering (source frames checksum-unchanged and matching the reference);
batch interruption preserving sequence 0 while resuming the interrupted
particle-physics sequence deterministically; 4-sample temporal accumulation
after resume; and crossfade dissolve frames after resume, all compared against
uninterrupted reference renders with validation-clean logs under
`logs/animation-studio/`.
