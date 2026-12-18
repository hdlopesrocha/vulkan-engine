# `src/core/audio/`

Vulkan-free audio analysis (FFT features, window types) used by the music scene and UI.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `AudioAnalyzer.cpp` | Snap to the supported power-of-two set {512, 1024, 2048, 4096}. |
| `AudioAnalyzer.hpp` | Fast real-time FFT analyser. |
| `AudioFeatures.hpp` | Compact per-frame audio features consumed by the music widget UI and, |
| `AudioWindowType.hpp` | Window function applied before the FFT (reduces spectral leakage). |
