# `shaders/includes/procedural/effects/` API

### Realism effect body fragments (included in branch scope)

Each `ProcGraphEffect<Name>.glsl` defines an include-guarded body only, not a
function. It reads `inout`-style local record `v` plus shared locals listed in
`README.md`; no direct call signature is emitted.

- `ProcGraphEffectWeathering.glsl`, `ProcGraphEffectMoss.glsl`, `ProcGraphEffectCracks.glsl`, `ProcGraphEffectPuddles.glsl`, `ProcGraphEffectWetFilm.glsl`, `ProcGraphEffectRust.glsl`, `ProcGraphEffectCorrosion.glsl`, `ProcGraphEffectInclusions.glsl`, `ProcGraphEffectSediment.glsl`, `ProcGraphEffectDirectionalWear.glsl`, `ProcGraphEffectEdgeWear.glsl`, `ProcGraphEffectManufacturingDefects.glsl`, `ProcGraphEffectCavityDirt.glsl`, `ProcGraphEffectLava.glsl`, `ProcGraphEffectMineral.glsl`.

### Structural displacement effect functions

- `float procGraphEffectDisplace(float noise, float strength)` — `noise*strength*0.05`.
- `float procGraphEffectStrata(vec3 q, float freq, float nodeSeed, float strength)` — static wave band.
- `float procGraphEffectTerrace(float noise, float strength)` — four-step terrace delta.
- `float procGraphEffectFracture(vec3 q, float freq, float width, float nodeSeed, float strength)` — Voronoi crack delta.
- `float procGraphEffectErosion(float noise, float strength)` — `(0.5-0.5*noise)*strength*0.05`.
- `float procGraphDisplacementDelta(uint op, vec3 q, float noise, float strength, float freq, float width, float nodeSeed)` — dispatches the five operator files.
