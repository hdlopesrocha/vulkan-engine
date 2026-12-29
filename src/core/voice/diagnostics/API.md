# Objective Speech Diagnostics API

- `struct SpeechAnalysis { sampleRate, sampleCount, durationSeconds, rms, peak, dcOffset, clippedSamples, nonFiniteSamples, maxSampleStep, maxBlockBoundaryStep, blockFramesChecked, spectralCentroidHz, lowBandRatio, midBandRatio, highBandRatio, f0MedianHz, f0MinHz, f0MaxHz, f0RangeSemitones, voicedFraction, estimatedHnrDb, segmentCount, phonemeCount, wordCount, voicedSeconds, unvoicedSeconds, silenceSeconds, stopClosureSeconds, fricativeSeconds; }`
- `class SpeechAnalyzer`
  - `static SpeechAnalysis analyzePcm(const std::vector<float>& pcm, int sampleRate, uint32_t blockFrames = 0)`
  - `static SpeechAnalysis analyzePlan(const FormantSynthesisPlan& plan)`
  - `static std::string describe(const SpeechAnalysis&)`

All values are objective signal/plan diagnostics, not perceptual quality
claims. `analyzePcm` allocates temporary vectors/frames offline and is not an
RT-safe API.
