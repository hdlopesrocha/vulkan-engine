# `src/core/animation/`

Tier-0, Vulkan-free Animation Studio model: deterministic clock, typed values,
keyframes/interpolation, procedural modifiers, property registry, cinematic
camera splines/presets, multi-sequence project documents, render settings,
audio clip metadata and deterministic JSON project serialization. No project
namespaces; one public type per header.

**API reference:** [API.md](API.md)

## Files

| File | Purpose |
|---|---|
| `AnimationClock.hpp/.cpp`, `AnimationClockMode.hpp` | Rational frame rate, frame->time (`t = frame*den/num`), deterministic/realtime modes, loop/range/evaluateTime. |
| `AnimationValue.hpp/.cpp`, `AnimationValueType.hpp` | Typed float/vec2/vec3/vec4/color/quat/bool/int value with component access and normalization. |
| `AnimationKeyframe.hpp`, `InterpolationMode.hpp` | Keyframe fields (time, value, per-segment interpolation, Hermite tangents, Bezier handles) and interpolation-mode names. |
| `AnimationTrack.hpp/.cpp` | Ordered keyframes, per-property default interpolation, constant/linear/smoothstep/ease/bezier/Hermite/Catmull-Rom evaluation and modifier stack; keyframe add/remove/move/copy helpers. |
| `AnimationModifier.hpp/.cpp`, `AnimationModifierType.hpp`, `AnimationModifierBlend.hpp` | Deterministic procedural modifiers: Sine, Oscillation, Perlin, FBM, Circular, Spring/Damping, Smooth Random, Deterministic Random with Add/Multiply/Replace blending. |
| `AnimationPropertyDescriptor.hpp`, `AnimationPropertyRegistry.hpp/.cpp` | Property metadata and extensible registry (camera, sun/environment/clouds/wind/water/settings built-ins; scene lights/layers/procedural properties added dynamically by the controller). |
| `AnimationSequence.hpp/.cpp`, `AnimationCameraConfig.hpp`, `SequenceTransition.hpp` | Named sequence with duration, camera config, render settings, transition and tracks; evaluation helpers. |
| `CameraPreset.hpp`, `CameraPresetFactory.hpp/.cpp` | Eight editable camera presets (Flythrough, Orbit, Dolly, Landscape Reveal, Forest Flight, Sunrise/Sunset, Close-up, Wide Establishing) generating normal keyframes. |
| `RenderSettings.hpp`, `OutputMode.hpp`, `ImageFormat.hpp`, `VideoCodec.hpp`, `RenderQualityPreset.hpp` | Export/quality settings and enums (PNG/EXR, H.264/H.265, streaming/two-stage, temporal sampling, custom overrides). |
| `AudioClip.hpp`, `AudioTrack.hpp` | Timeline audio clip/track metadata (position, trim, volume, fades, waveform peak cache). |
| `AnimationProject.hpp/.cpp` | Project document: multi-sequence timeline with clamped `CrossFade` overlaps (overlap/start/sample queries and blended `evaluateAtTime`), sequence management, deterministic pretty-JSON save/load, content hash. |
| `AnimationStudioRenderState.hpp`, `AnimationStudioDiagnostics.hpp` | Shared render-job state enum and diagnostics snapshot used by the controller and UI. |
