# `src/core/`

Tier 0 foundation modules with no project dependencies outside core: types, settings, math, events, commands, I/O, theme and audio.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `animation/` | Animation Studio deterministic clock, keyframes/interpolation, modifiers, property registry, camera presets, project JSON model, planetary camera trajectory, lunar/Earth body references. |
| `planetary/` | Multi-scale planetary coordinate/reference-frame foundation: stable Earth/Moon body state, seven frames, double rigid transforms, spherical geodetic/tangent model, local-origin float rebasing ([README](planetary/README.md), [API](planetary/API.md)). |
| `audio/` | Submodule. |
| `voice/` | Submodule: provider-independent voice profiles, normalization/pronunciation, phoneme/viseme mapping and coarticulation, formant/mock/external speech synthesis with cache, WAV codec, playback/recognition/microphone/capture contracts, dialogue, vocalization synthesis and audio fallback ([README](voice/README.md)). |
| `commands/` | CommandManager/Command/ICommandHandler framework. |
| `events/` | Submodule. |
| `io/` | Submodule. |
| `math/` | Submodule. |
| `settings/` | Submodule. |
| `commands/` (Command bus framework), `theme/` | Submodule. |
| `character/` | Human Character Studio persistent definitions: stable anatomical/bone ids, 36 regions, joint taxonomy/constraints, default humanoid skeleton/pose, `CharacterAnatomyProfile` (current schema 4 with `CharacterAnatomySchema` migrations missing/1→2→3→4, 2→3→4 and 3→4, canonical identifier-keyed skin regions with 21 modifiers including the Task 04 chromophore multipliers, persistent `CharacterVariationMetadata` generation block, `SkinPigmentation`/`SkinOpticalModel` reduced-basis linear-light optical model and versioned content hash; incl. `movement`/`interaction`/`social`/`biomechanics`/`morphology` sub-profiles), population reference datasets (`ReferenceDataset`/`ReferenceDatasetLibrary`, `ReferenceTraitDistribution`, `ReferenceCorrelationMatrix`), deterministic correlated sampling (`DeterministicPrng`, `CorrelatedReferenceSampler`) and individual variation generation (`IndividualVariationRequest`, `IndividualVariationGenerator`), `CharacterVoiceProfile`, `CharacterDefinition` JSON and gait parameters ([README](character/README.md)). |
| `expr/` | Deterministic Vulkan-free expression language for scene programs (`Expression`, `ExpressionEvaluator`, `ExpressionValue`, `ExpressionLimits`): literals/operators/vectors/records, math/hash/noise/quaternion built-ins, lexical scopes, AST cache, bounded resources and host function callback. |
| `types/` | Submodule. |
