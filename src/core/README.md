# `src/core/`

Tier 0 foundation modules with no project dependencies outside core: types, settings, math, events, commands, I/O, theme and audio.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `animation/` | Animation Studio deterministic clock, keyframes/interpolation, modifiers, property registry, camera presets, project JSON model. |
| `audio/` | Submodule. |
| `commands/` | CommandManager/Command/ICommandHandler framework. |
| `events/` | Submodule. |
| `io/` | Submodule. |
| `math/` | Submodule. |
| `settings/` | Submodule. |
| `commands/` (Command bus framework), `theme/` | Submodule. |
| `expr/` | Deterministic Vulkan-free expression language for scene programs (`Expression`, `ExpressionEvaluator`, `ExpressionValue`, `ExpressionLimits`): literals/operators/vectors/records, math/hash/noise/quaternion built-ins, lexical scopes, AST cache, bounded resources and host function callback. |
| `types/` | Submodule. |
