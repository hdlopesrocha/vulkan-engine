# Streaming Speech Engine API

- `struct SpeechStreamConfig { sampleRate=48000, channels=2, blockFrames=480, blocksPerVoice=32, maxVoices=16, workerCount=2, fadeFrames=240, jobQueueCapacity=64, softClipThreshold=0.80; sanitize(); valid(error); ringBytesPerVoice(); totalRingBytes(); }`
- `struct SpeechStreamDiagnostics { configured, maxVoices, activeVoices, pendingJobs, sampleRate, blockFrames, producedBlocks, consumedBlocks, underrunBlocks, underrunFrames, cancelledUtterances, completedUtterances, failedJobs, renderCalls, renderedFrames, expressiveUpdatesApplied, peakMixed, workerTotalMs, totalRingBytes; }`
- `struct SpeechStreamVoiceDiagnostics { voiceId, active, paused, workerBusy, generation, queueOccupancyBlocks, queueHighWaterBlocks, producedBlocks, consumedBlocks, underrunBlocks, underrunFrames, workerMs, expressiveUpdatesApplied, expressiveUpdatePending, userGain, pan; }`
- `class SpeechStreamingEngine`
  - `configure(config, error)`, `configured()`, `config()`, `shutdown()`
  - main/control thread: `submitPlan(voiceId, plan, voice, gain=1, pan=0, error)`, `replacePlan(...)`, `stopVoice(id)`, `cancelVoice(id)`, `pauseVoice(id)`, `resumeVoice(id)`, `setVoiceGain(id, gain)`, `setVoicePan(id, pan)`, `updateExpressive(id, ExpressiveConfig, transitionSeconds=0.08f, error)`, `updateExpressiveParams(id, ExpressiveParams, transitionSeconds=0.08f, error)`, `stopAll()`
  - audio thread: `render(float* interleavedStereo, uint32_t frameCount)` (48 kHz stereo float32; no allocation/locks/logging/I/O)
  - diagnostics/accessors: `maxVoices()`, `voiceActive(id)`, `activeGeneration(id)`, `diagnostics()`, `voiceDiagnostics(id)`
- `class MiniaudioSpeechAudioBackend` (existing app backend): added `attachStreamingEngine(SpeechStreamingEngine*)`, `detachStreamingEngine()`, `streamingSourceReady()`. The engine is exposed as an endless 48 kHz stereo float32 `ma_data_source` on the backend's existing `ma_engine`; miniaudio handles device sample-rate/channel conversion. The engine must outlive attachment or be detached before destruction.

#### Policy notes
- One SPSC producer (a single worker step owning the voice ring via an internal producer flag) and one consumer (`render`) per voice. Worker-pool jobs are time-sliced one block per turn for fair 16-voice progress. Main control API is not called from the audio callback.
- Voice ids are fixed `0..maxVoices-1` (max 16); submitting an active voice replaces it with a new generation and fade, no stealing beyond its own slot. Job queue/ring overflow rejects or applies backpressure; render never blocks.
- EOS is carried by a block flag; completion/cancel clears the active generation; stale generation blocks are discarded by the consumer; fades (default 5 ms) avoid clicks at start, stop, replace and pause.
- Expressive updates are queued per active voice under a non-RT mutex (control/worker threads only), applied by the worker before the next synthesized block with smooth per-sample transitions in `FormantSynthesizer::setExpressiveTarget`; already queued ring blocks and other voices are untouched. `submitPlan`/`replacePlan`/`stopVoice` clear pending updates. Full prosody/timing expression changes require rebuilding the plan and replacing it.
