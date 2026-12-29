# Core Voice --- Glottal Source and Excitation

Compact, original LF-inspired glottal flow/derivative excitation model used by
`FormantSynthesizer`. Bounded source controls, separate shaped aspiration noise
path, persistent streaming state and deterministic cycle variation. See
[API.md](API.md) and
[docs/real_time_speech_glottal_source.tex](../../../../docs/real_time_speech_glottal_source.tex).

| File | Purpose |
|---|---|
| `GlottalSourceParams.hpp/.cpp` | Bounded source parameters (open quotient, closing phase ratio, spectral tilt, voicing strength, breathiness, jitter, roughness), sanitize/valid, neutral defaults and allocation-free `fromVoice(FormantVoice)` mapping. |
| `GlottalSourceModel.hpp/.cpp` | Stateful streaming glottal generator: asymmetric raised-cosine flow pulse differentiated to excitation, first-order spectral tilt blend, deterministic cycle F0/amplitude variation, shaped band-limited aspiration return, phase/F0/sample-rate safe. |
