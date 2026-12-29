# Core Voice --- Vocal-Tract and Articulatory Model

Compact language-independent articulatory targets, project-authored GA
phoneme articulatory table, and a practical articulatory-to-acoustic mapping
into the existing formant/noise/nasal synthesis path. See [API.md](API.md)
and [docs/real_time_speech_vocal_tract_articulation.tex](../../../../docs/real_time_speech_vocal_tract_articulation.tex).

| File | Purpose |
|---|---|
| `ArticulatoryTarget.hpp/.cpp` | 13 normalized vocal-tract dimensions (tongue body height/backness, tip/blade, lip rounding/protrusion, jaw, velum, constriction location/degree, sibilance, lateral, rhotic), sanitize/valid, interpolation and distance. |
| `ArticulatoryTable.hpp/.cpp` | Explicit project-authored articulatory targets for all 39 GA phonemes plus diphthong end targets; validation. |
| `VocalTractConfig.hpp/.cpp` | Bounded coupling controls (tongue, lip rounding, nasal, noise center, bandwidth) with sanitize/valid. |
| `VocalTractDiagnostics.hpp` | Optional counts, max/mean formant shift and noise-center shift diagnostics. |
| `VocalTractModel.hpp/.cpp` | Maps articulation to formant target/bandwidth adjustments, place/sibilance noise center+bandwidth, nasal coupling, and projects plans onto articulatory targets while preserving source/timing fields. |
