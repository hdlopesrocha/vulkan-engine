# Core Voice --- Real-Time Streaming Speech Engine

Bounded, worker-backed streaming layer that turns `FormantSynthesisPlan`s into
continuous 48 kHz stereo PCM through a lock-free/allocation-free mixer
callback. Device output is attached to the existing
`MiniaudioSpeechAudioBackend` as a custom miniaudio data source (no competing
audio device). See [API.md](API.md) and
[docs/real_time_speech_streaming_audio_engine.tex](../../../../docs/real_time_speech_streaming_audio_engine.tex).

| File | Purpose |
|---|---|
| `SpeechStreamConfig.hpp/.cpp` | Bounded engine configuration (48 kHz stereo, block frames 480 default, ring blocks/voice 32, max 16 voices, 2 workers, 5 ms fade ramps, job queue capacity, soft-clip threshold) + sanitize/validate/memory accounting. |
| `SpeechStreamDiagnostics.hpp` | Engine-wide atomic snapshot: active voices, produced/consumed/underrun blocks and frames, cancellations/completions/failures, render calls/frames, expressive updates applied, peak mix, worker time, ring memory. |
| `SpeechStreamVoiceDiagnostics.hpp` | Per-voice snapshot: active/paused/worker busy/generation, occupancy/high-water, block counts, underruns, worker time, expressive updates applied/pending, gain/pan. |
| `SpeechStreamingEngine.hpp/.cpp` | Fixed worker pool with round-robin one-block job steps over per-voice `FormantBlockRing` SPSC queues; generation-token submit/replace/stop/pause; queued next-block expressive parameter updates applied on the worker thread; RT stereo mixer with gain/pan/fades/soft clip/underrun handling and no allocation/locks/logging. |
