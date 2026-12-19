# `shaders/includes/procedural/effects/` — per-effect SDF graph operators

Each effect/operator has its own file, split out of the monolithic
`ProceduralSdfGraph.glsl`.

## Realism effects (shading-only, scope-included bodies)

These files are included directly inside the realism-operator branch scope in
`procGraphEvaluateValueLod` (under `#ifndef OCTREE_PROCEDURAL_GEOMETRY_ONLY`)
and use the shared branch locals `v`, `op`, `strength`, `freq`, `width`, `f3`,
`fbm`, `grain`, `mat`, `useEntryGraphs`, `graphIndex`, `q`, `nodeSeed`. The
geometry-only trace compiles them out and passes realism nodes through.

`ProcGraphEffectWeathering.glsl`, `ProcGraphEffectMoss.glsl`,
`ProcGraphEffectCracks.glsl`, `ProcGraphEffectPuddles.glsl`,
`ProcGraphEffectWetFilm.glsl`, `ProcGraphEffectRust.glsl`,
`ProcGraphEffectCorrosion.glsl`, `ProcGraphEffectInclusions.glsl`,
`ProcGraphEffectSediment.glsl`, `ProcGraphEffectDirectionalWear.glsl`,
`ProcGraphEffectEdgeWear.glsl`, `ProcGraphEffectManufacturingDefects.glsl`,
`ProcGraphEffectCavityDirt.glsl`, `ProcGraphEffectLava.glsl`,
`ProcGraphEffectMineral.glsl`.

## Structural displacement effects (geometry + shading)

One callable file per operator, plus the dispatcher:
`ProcGraphEffectDisplace.glsl`, `ProcGraphEffectStrata.glsl`,
`ProcGraphEffectTerrace.glsl`, `ProcGraphEffectFracture.glsl`,
`ProcGraphEffectErosion.glsl`, and `ProcGraphDisplacement.glsl`
(`procGraphDisplacementDelta`). `Displace`, `Terrace` and `Erosion` consume the
scheduled fBm noise; `Strata` uses the static analytic wave; `Fracture` uses
periodic Voronoi cracks.
